import asyncio
import sys
from pathlib import Path

from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client


async def main():
    server_path = Path(__file__).resolve().with_name("server.py")

    parameters = StdioServerParameters(
        command=sys.executable,
        args=[str(server_path)],
    )

    async with stdio_client(parameters) as (read, write):
        async with ClientSession(read, write) as session:
            await session.initialize()

            tool_list = await session.list_tools()

            print("已注册的 MCP 工具：")
            for tool in tool_list.tools:
                print("-", tool.name)

            print("\n通过 MCP 查询最新温湿度：")
            result = await session.call_tool(
                "get_latest_temperature_humidity",
                {},
            )
            print(result)

            print("\n通过 MCP 查询指定时间：")
            result = await session.call_tool(
                "get_temperature_humidity_at",
                {"target_time": "2026-09-24 18:39:50"},
            )
            print(result)


if __name__ == "__main__":
    asyncio.run(main())