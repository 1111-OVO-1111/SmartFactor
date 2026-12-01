from typing import TypedDict, Annotated
from langgraph.graph.message import add_messages


class AgentState(TypedDict):

    # 对话消息
    messages: Annotated[list, add_messages]

    # 当前用户长期Memory
    long_term_memories: dict

    # Guard最终判断
    tool_allowed: bool

    # 当前轮用户明确授权的Tool
    authorized_tools: list

    # Guard拒绝原因
    block_reason: str

    # 是否等待二次确认
    confirmation_required: bool

    # 等待确认的具体Tool
    pending_tool_calls: list

    # none / confirm / cancel / waiting
    confirmation_action: str

    # Router判断出的请求类型
    # chat / rag / agent
    route: str