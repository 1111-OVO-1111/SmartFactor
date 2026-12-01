"""Qt server -> Agent: UTF-8 JSON, one request/response per newline."""
import asyncio
import json
import logging


HOST = "127.0.0.1"
PORT = 12346
MAX_FRAME = 64 * 1024
MAX_MESSAGE = 16 * 1024


class AgentTcpServer:
    def __init__(self, agent, *, timeout=180):
        self.agent = agent
        self.timeout = timeout
        # The graph, MCP session and long-term memory are shared.
        self._lock = asyncio.Lock()
        self._server = None
        self._tasks = set()
        self._writers = set()

    async def start(self, port=PORT):
        self._server = await asyncio.start_server(
            self._handle, HOST, port, limit=MAX_FRAME
        )
        return self._server.sockets[0].getsockname()[1]

    async def close(self):
        if self._server is not None:
            self._server.close()
        tasks = list(self._tasks)
        for task in tasks:
            task.cancel()
        for writer in list(self._writers):
            writer.close()
        if tasks:
            await asyncio.gather(*tasks, return_exceptions=True)
        if self._server is not None:
            await self._server.wait_closed()

    @staticmethod
    def _error(request_id, session_id, code, message):
        return {
            "type": "error", "request_id": request_id,
            "session_id": session_id, "code": code, "message": message,
        }

    async def _dispatch(self, raw):
        request_id = None
        session_id = None
        try:
            request = json.loads(raw.decode("utf-8"))
            if not isinstance(request, dict):
                raise ValueError("request must be an object")
            for key in ("request_id", "session_id"):
                value = request.get(key)
                if not isinstance(value, str) or not value.strip() or len(value) > 128:
                    raise ValueError("invalid identifier")
            request_id = request["request_id"]
            session_id = request["session_id"]
            message = request.get("message")
            if (request.get("type") != "chat" or not isinstance(message, str)
                    or not message.strip() or len(message) > MAX_MESSAGE):
                raise ValueError("invalid chat message")
        except (ValueError, UnicodeError, RecursionError):
            return self._error(request_id, session_id, "invalid_request",
                               "请求格式错误，请检查 JSON 和必填字段。")

        if self._lock.locked():
            return self._error(request_id, session_id, "busy",
                               "Agent 正在处理其他问题，请稍后再发送。")
        async with self._lock:
            try:
                result = await asyncio.wait_for(
                    self.agent.ainvoke(
                        {"messages": [{"role": "user", "content": message}]},
                        config={"configurable": {"thread_id": session_id}},
                    ), timeout=self.timeout,
                )
                content = result["messages"][-1].content
                if isinstance(content, list):
                    content = "\n".join(
                        block if isinstance(block, str) else block.get("text", "")
                        for block in content if isinstance(block, (str, dict))
                    )
                if not isinstance(content, str):
                    raise ValueError("Agent returned non-text content")
                return {"type": "reply", "request_id": request_id,
                        "session_id": session_id, "reply": content}
            except asyncio.TimeoutError:
                return self._error(request_id, session_id, "timeout",
                                   "Agent 处理超时，执行状态需确认，请勿自动重发。")
            except Exception:
                logging.exception("Agent invocation failed")
                return self._error(request_id, session_id, "agent_error",
                                   "Agent 处理失败，请查看 Python 终端日志。")

    async def _send(self, writer, response):
        packet = (json.dumps(response, ensure_ascii=False) + "\n").encode("utf-8")
        writer.write(packet)
        await asyncio.wait_for(writer.drain(), timeout=10)

    async def _handle(self, reader, writer):
        task = asyncio.current_task()
        self._tasks.add(task)
        self._writers.add(writer)
        try:
            while True:
                try:
                    raw = await reader.readline()
                except ValueError:
                    await self._send(writer, self._error(
                        None, None, "frame_too_large", "请求超过长度限制。"))
                    break
                if not raw:
                    break
                # A partial final line is not a complete request.
                if not raw.endswith(b"\n"):
                    break
                await self._send(writer, await self._dispatch(raw))
        except (ConnectionError, OSError, asyncio.TimeoutError):
            pass
        finally:
            writer.close()
            try:
                await asyncio.wait_for(writer.wait_closed(), timeout=2)
            except (ConnectionError, OSError, asyncio.TimeoutError):
                writer.transport.abort()
            self._writers.discard(writer)
            self._tasks.discard(task)


async def serve_agent(agent):
    bridge = AgentTcpServer(agent)
    try:
        await bridge.start()
        print(f"[Agent TCP] 已就绪，监听 {HOST}:{PORT}", flush=True)
        print("[Agent TCP] 等待 Qt server 连接；按 Ctrl+C 停止。", flush=True)
        await asyncio.Future()
    finally:
        await bridge.close()
