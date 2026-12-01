from pydantic import create_model
from langchain_core.tools import StructuredTool


def convert_mcp_tool(
    mcp_tool,
    session
):

    fields = {}

    properties = (
        mcp_tool.input_schema.get(
            "properties",
            {}
        )
    )

    required = (
        mcp_tool.input_schema.get(
            "required",
            []
        )
    )

    for name, info in properties.items():

        if info.get("type") == "integer":
            python_type = int

        elif info.get("type") == "number":
            python_type = float

        elif info.get("type") == "boolean":
            python_type = bool

        else:
            python_type = str


        if name in required:

            fields[name] = (
                python_type,
                ...
            )

        else:

            fields[name] = (
                python_type | None,
                None
            )


    ArgsModel = create_model(
        f"{mcp_tool.name}Args",
        **fields
    )


    async def call_mcp_tool(**kwargs):

        print(
            f"\n[MCP Tool] 开始执行："
            f"{mcp_tool.name}"
        )

        print(
            f"[MCP Tool] 参数：{kwargs}"
        )

        result = await session.call_tool(
            mcp_tool.name,
            kwargs
        )

        tool_result = (
            result.content[0].text
        )

        print(
            f"[MCP Tool] 返回："
            f"{tool_result}"
        )

        return tool_result


    return StructuredTool.from_function(
        coroutine=call_mcp_tool,
        name=mcp_tool.name,
        description=mcp_tool.description,
        args_schema=ArgsModel
    )


def create_mcp_tools(
    tools_result,
    session
):

    tools = []

    for mcp_tool in tools_result.tools:

        converted_tool = convert_mcp_tool(
            mcp_tool,
            session
        )

        tools.append(
            converted_tool
        )

    return tools