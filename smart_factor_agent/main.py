import os
import asyncio
import argparse
import sys

from agent_tcp import serve_agent

import aiosqlite

from mcp import (ClientSession,StdioServerParameters)

from mcp.client.stdio import (stdio_client)

from langchain_openai import ChatOpenAI

from langgraph.checkpoint.sqlite.aio import (AsyncSqliteSaver)

from memory_manager import MemoryManager

from mcp_manager import create_mcp_tools

from rag_manager import RAGManager

from nodes import AgentNodes

from graph_builder import build_graph



async def main(tcp_mode=False):

    # ========================================================
    # 1. MCP Server配置
    # ========================================================

    server_params = StdioServerParameters(
        command=sys.executable,
        args=["server.py"]
    )


    # ========================================================
    # 2. 打开MCP连接
    # ========================================================

    async with stdio_client(
        server_params
    ) as (read, write):

        async with ClientSession(
            read,
            write
        ) as session:

            await session.initialize()

            tools_result = (
                await session.list_tools()
            )


            # =================================================
            # 3. 初始化长期Memory
            # =================================================

            memory_manager = MemoryManager(
                db_path="long_term_memory.db",
                user_id="宝贝"
            )

            await memory_manager.initialize()


            # =================================================
            # 4. 创建全部Tools
            # =================================================

            mcp_tools = create_mcp_tools(
                tools_result,
                session
            )

            memory_tools = (
                memory_manager.create_tools()
            )

            tools = (
                mcp_tools
                + memory_tools
            )


            # =================================================
            # 5. 创建DeepSeek
            # =================================================

            llm = ChatOpenAI(
                model="deepseek-v4-flash",
                api_key=os.getenv(
                    "DEEPSEEK_API_KEY"
                ),
                base_url=(
                    "https://api.deepseek.com"
                )
            )

            llm_with_tools = (
                llm.bind_tools(tools)
            )

            # =================================================
            # 创建真实项目RAG
            # =================================================

            rag_manager = RAGManager(
                llm=llm,
                knowledge_base_path="knowledge_base",
                index_path="rag_index"
            )


            # =================================================
            # 6. 创建所有Agent Nodes
            # =================================================

            nodes = AgentNodes(
                llm=llm,
                llm_with_tools=llm_with_tools,
                memory_manager=memory_manager,
                rag_manager=rag_manager
            )


            # =================================================
            # 7. 创建Graph
            # =================================================

            graph = build_graph(
                nodes,
                tools,
                llm
            )


            # =================================================
            # 8. Short-term Memory
            # =================================================

            checkpoint_db = (
                await aiosqlite.connect(
                    "agent_memory.db"
                )
            )

            checkpointer = (
                AsyncSqliteSaver(
                    checkpoint_db
                )
            )


            agent = graph.compile(
                checkpointer=checkpointer
            )


            # =================================================
            # 9. 多轮会话
            # =================================================

            if tcp_mode:
                try:
                    await serve_agent(agent)
                finally:
                    await memory_manager.close()
                    await checkpoint_db.close()
                return

            thread_id = input(
                "请输入会话ID:"
            )

            config = {
                "configurable": {
                    "thread_id":
                        thread_id
                }
            }


            try:

                while True:

                    try:

                        user_input = input(
                            "\n宝贝:"
                        )

                    except EOFError:

                        print(
                            "输入流结束，程序退出"
                        )

                        break


                    if user_input.lower() in [
                        "exit",
                        "quit",
                        "退出"
                    ]:

                        print(
                            "大美女:再见"
                        )

                        break


                    try:

                        result = (
                            await agent.ainvoke(
                                {
                                    "messages": [
                                        {
                                            "role":
                                                "user",

                                            "content":
                                                user_input
                                        }
                                    ]
                                },
                                config=config
                            )
                        )

                        print(
                            "\n大美女:"
                        )

                        print(
                            result[
                                "messages"
                            ][-1].content
                        )


                    except Exception as e:

                        print(
                            "\n大美女运行出错:",
                            e
                        )


            finally:

                # =============================================
                # 10. 无论正常退出还是异常，都释放数据库
                # =============================================

                await memory_manager.close()

                await checkpoint_db.close()


if __name__ == "__main__":

    parser = argparse.ArgumentParser(description="Smart-home Agent")
    parser.add_argument("--tcp", action="store_true",
                        help="Listen on 127.0.0.1:12346 for Qt server")
    options = parser.parse_args()
    try:
        asyncio.run(main(tcp_mode=options.tcp))
    except KeyboardInterrupt:
        print("\nAgent 已停止。")