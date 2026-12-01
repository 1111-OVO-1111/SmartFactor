from langgraph.graph import (
    StateGraph,
    START,
    END
)

from langgraph.prebuilt import ToolNode

from state import AgentState

from router import Router


def should_continue(state: AgentState):

    last_message = (
        state["messages"][-1]
    )

    if last_message.tool_calls:
        return "guard"

    return "end"


def after_guard(state: AgentState):

    if state["tool_allowed"]:
        return "tools"

    if state["confirmation_required"]:
        return "confirmation"

    return "blocked"


def after_tools(state: AgentState):

    for message in reversed(
        state["messages"]
    ):

        if getattr(
            message,
            "tool_calls",
            None
        ):

            tool_names = [
                tool_call["name"]
                for tool_call
                in message.tool_calls
            ]

            print(
                "\n[Tool Router] "
                "本轮执行的工具：",
                tool_names
            )

            if (
                "save_memory" in tool_names
                or
                "delete_memory" in tool_names
            ):

                print(
                    "[Tool Router] "
                    "长期Memory发生变化,"
                    "重新读取Memory"
                )

                return "memory"

            print(
                "[Tool Router] "
                "长期Memory没有变化,"
                "直接返回Agent"
            )

            return "agent"

    return "agent"


def route_confirmation(
    state: AgentState
):

    action = (
        state["confirmation_action"]
    )

    if action == "confirm":
        return "confirm"

    if action == "cancel":
        return "cancel"

    if action == "waiting":
        return "waiting"

    return "normal"

def route_request(
    state: AgentState
):

    return state["route"]


def build_graph(
    nodes,
    tools,
    llm
):

    tool_node = ToolNode(tools)

    router = Router(llm)

    graph = StateGraph(
        AgentState
    )


    # ========================================================
    # 注册Node
    # ========================================================

    graph.add_node(
        "router",
        router.router_node
    )

    graph.add_node(
        "chat",
        nodes.chat_node
    )

    graph.add_node(
        "rag",
        nodes.rag_node
    )

    graph.add_node(
        "authorization",
        nodes.authorization_node
    )

    graph.add_node(
        "memory",
        nodes.memory_node
    )

    graph.add_node(
        "agent",
        nodes.agent_node
    )

    graph.add_node(
        "guard",
        nodes.tool_guard_node
    )

    graph.add_node(
        "blocked",
        nodes.blocked_node
    )

    graph.add_node(
        "tools",
        tool_node
    )

    graph.add_node(
        "confirmation_check",
        nodes.confirmation_check_node
    )

    graph.add_node(
        "confirmation",
        nodes.confirmation_node
    )

    graph.add_node(
        "execute_confirmed",
        nodes.confirmed_tool_node
    )

    graph.add_node(
        "cancelled",
        nodes.cancelled_node
    )


    # ========================================================
    # Graph入口
    # ========================================================

    graph.add_edge(
        START,
        "confirmation_check"
    )


    # ========================================================
    # 二次确认入口路由
    # ========================================================

    graph.add_conditional_edges(
        "confirmation_check",
        route_confirmation,
        {
            "confirm":
                "execute_confirmed",

            "cancel":
                "cancelled",

            "waiting":
                "confirmation",

            "normal":
                "router"
        }
    )

    # ========================================================
    # Router条件路由
    # ========================================================

    graph.add_conditional_edges(
        "router",
        route_request,
        {
            "chat": "chat",
            "rag": "rag",
            "agent": "authorization"
        }
    )


    # 普通聊天完成直接结束
    graph.add_edge(
        "chat",
        END
    )


    # 当前RAG还没有正式接入
    # 暂时使用Chat Node回答
    graph.add_edge(
        "rag",
        END
    )


    # ========================================================
    # 正常Agent流程
    # ========================================================

    graph.add_edge(
        "authorization",
        "memory"
    )

    graph.add_edge(
        "memory",
        "agent"
    )


    # ========================================================
    # 二次确认结束
    # ========================================================

    # 已确认的敏感Tool执行完成后，
    # 本轮直接结束。
    graph.add_edge(
        "execute_confirmed",
        END
    )

    graph.add_edge(
        "cancelled",
        END
    )

    graph.add_edge(
        "confirmation",
        END
    )


    # ========================================================
    # Agent路由
    # ========================================================

    graph.add_conditional_edges(
        "agent",
        should_continue,
        {
            "guard": "guard",
            "end": END
        }
    )


    # ========================================================
    # Guard路由
    # ========================================================

    graph.add_conditional_edges(
        "guard",
        after_guard,
        {
            "tools": "tools",
            "confirmation":
                "confirmation",
            "blocked": "blocked"
        }
    )

    graph.add_edge(
        "blocked",
        END
    )


    # ========================================================
    # Tool执行后路由
    # ========================================================

    graph.add_conditional_edges(
        "tools",
        after_tools,
        {
            "memory": "memory",
            "agent": "agent"
        }
    )


    return graph