"""Manual smoke client. Run while main.py --tcp is running."""
import json
import socket
import uuid


def main():
    session_id = input("会话 ID（直接回车使用 qt-test）: ").strip() or "qt-test"
    try:
        with socket.create_connection(("127.0.0.1", 12346), timeout=5) as sock:
            sock.settimeout(200)
            with sock.makefile("rb") as stream:
                while True:
                    message = input("问题（exit 退出）: ")
                    if message.lower() == "exit":
                        break
                    if not message.strip():
                        continue
                    request_id = str(uuid.uuid4())
                    request = {"type": "chat", "request_id": request_id,
                               "session_id": session_id, "message": message}
                    sock.sendall((json.dumps(request, ensure_ascii=False) + "\n").encode("utf-8"))
                    line = stream.readline()
                    if not line:
                        print("Agent 已断开连接。")
                        break
                    response = json.loads(line)
                    if response.get("request_id") != request_id:
                        raise ValueError("回复请求 ID 不匹配")
                    if response.get("type") == "reply":
                        print("Agent:", response["reply"])
                    else:
                        print("错误:", response.get("code"), response.get("message"))
    except (OSError, ValueError) as exc:
        print("测试未完成:", exc)
    except (EOFError, KeyboardInterrupt):
        print("\n测试结束。")


if __name__ == "__main__":
    main()
