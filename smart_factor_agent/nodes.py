# ============================================================
# nodes.py
#
# 用途：
#   保存 LangGraph 中所有真正执行工作的 Node
#
# 包括：
#   1. Confirmation Check Node
#   2. Confirmed Tool Node
#   3. Authorization Node
#   4. Memory Node
#   5. Agent Node
#   6. Tool Guard Node
#   7. Blocked Node
#   8. Confirmation Node
#   9. Cancelled Node
#
# 注意：
#   路由函数 should_continue / after_guard /
#   after_tools / route_confirmation 不放在这里，
#   它们放在 graph_builder.py。
# ============================================================

import json

from datetime import datetime, timedelta

from safety import (
    READ_ONLY_TOOLS,
    CONTROL_TOOLS,
    SENSITIVE_TOOLS,
    CONFIRMATION_REQUIRED_TOOLS,
    validate_tool_arguments
)


class AgentNodes:

    # ========================================================
    # 初始化
    #
    # 这里保存三个外部依赖：
    #
    # self.llm
    #     普通 DeepSeek
    #     Authorization Node 使用
    #
    # self.llm_with_tools
    #     已经绑定 Tools 的 DeepSeek
    #     Agent Node 使用
    #
    # self.memory_manager
    #     长期 Memory 管理器
    # ========================================================

    def __init__(
        self,
        llm,
        llm_with_tools,
        memory_manager,
        rag_manager
    ):

        self.llm = llm

        self.llm_with_tools = (
            llm_with_tools
        )

        self.memory_manager = (
            memory_manager
        )

        self.rag_manager = (
            rag_manager
        )

    # ========================================================
    # Chat Node
    #
    # 普通聊天路径
    # 不绑定Tool
    # ========================================================

    async def chat_node(
        self,
        state
    ):

        print(
            "\n========== Chat Node =========="
        )


        messages = [

            {
                "role": "system",

                "content": (
                    "你是一个智能助手。"
                    "当前请求属于普通聊天，"
                    "直接回答用户问题。"
                    "不要调用任何Tool。"
                )
            }

        ] + state["messages"]


        response = await self.llm.ainvoke(
            messages
        )


        print(
            "[Chat Node] 普通聊天完成"
        )

        print(
            "==============================="
        )


        return {
            "messages": [
                response
            ]
        }
    
    # ========================================================
    # RAG Node
    #
    # Router判断用户问题属于项目知识库问题后，
    # 进入这里。
    #
    # RAG Node本身不控制硬件，
    # 不执行MCP Tool。
    # ========================================================

    async def rag_node(
        self,
        state
    ):

        print(
            "\n========== RAG Node =========="
        )


        # ----------------------------------------------------
        # 1. 找到当前最新用户问题
        # ----------------------------------------------------

        user_text = ""

        for message in reversed(
            state["messages"]
        ):

            if (
                getattr(
                    message,
                    "type",
                    None
                )
                == "human"
            ):

                user_text = str(
                    message.content
                )

                break


        print(
            "[RAG Node] 用户问题：",
            user_text
        )


        # ----------------------------------------------------
        # 2. 调用完整RAG Pipeline
        # ----------------------------------------------------

        response = (
            await self.rag_manager.ask(
                user_text
            )
        )


        print(
            "[RAG Node] RAG处理完成"
        )

        print(
            "=============================="
        )


        # ----------------------------------------------------
        # 3. 把最终AI回答写回State
        # ----------------------------------------------------

        return {
            "messages": [
                response
            ]
        }


    # ========================================================
    # 1. Confirmation Check Node
    #
    # 每一轮最先执行。
    #
    # 作用：
    #   检查上一轮是否存在等待用户确认的敏感操作。
    #
    # 如果没有：
    #   confirmation_action = none
    #
    # 如果用户回复确认：
    #   confirmation_action = confirm
    #
    # 如果用户回复取消：
    #   confirmation_action = cancel
    #
    # 如果用户没有明确确认/取消：
    #   confirmation_action = waiting
    # ========================================================

    async def confirmation_check_node(
        self,
        state
    ):

        pending_tool_calls = state.get(
            "pending_tool_calls",
            []
        )

        confirmation_required = state.get(
            "confirmation_required",
            False
        )


        # ----------------------------------------------------
        # 没有等待确认的操作
        # ----------------------------------------------------

        if (
            not confirmation_required
            or
            not pending_tool_calls
        ):

            return {
                "confirmation_action": "none"
            }


        # ----------------------------------------------------
        # 找到当前最新用户消息
        # ----------------------------------------------------

        user_text = ""

        for message in reversed(
            state["messages"]
        ):

            if (
                getattr(
                    message,
                    "type",
                    None
                )
                == "human"
            ):

                user_text = str(
                    message.content
                ).strip()

                break


        print(
            "\n========== Confirmation Check =========="
        )

        print(
            "[Confirmation Check] 用户回复：",
            user_text
        )


        # ----------------------------------------------------
        # 用户确认
        # ----------------------------------------------------

        if user_text in {
            "确认",
            "确定",
            "确认执行",
            "确定执行"
        }:

            print(
                "[Confirmation Check] 用户已确认"
            )

            return {
                "confirmation_action":
                    "confirm"
            }


        # ----------------------------------------------------
        # 用户取消
        # ----------------------------------------------------

        if user_text in {
            "取消",
            "不执行",
            "算了",
            "不要了"
        }:

            print(
                "[Confirmation Check] 用户已取消"
            )

            return {
                "confirmation_action":
                    "cancel",

                "confirmation_required":
                    False,

                "pending_tool_calls":
                    [],

                "block_reason":
                    "用户取消了敏感操作"
            }


        # ----------------------------------------------------
        # 既没有确认，也没有取消
        # ----------------------------------------------------

        print(
            "[Confirmation Check] "
            "仍然等待用户确认"
        )

        return {
            "confirmation_action":
                "waiting"
        }


    # ========================================================
    # 2. Confirmed Tool Node
    #
    # 用户已经进行了二次确认以后执行。
    #
    # 当前需要二次确认的 Tool：
    #   delete_memory
    #
    # 注意：
    #   这里不再重新让 LLM 判断。
    #
    #   因为这个 Tool Call 已经经过：
    #
    #   Authorization
    #       ↓
    #   Tool Guard
    #       ↓
    #   参数检查
    #       ↓
    #   用户二次确认
    #
    #   所以这里直接执行。
    # ========================================================

    async def confirmed_tool_node(
        self,
        state
    ):

        pending_tool_calls = state[
            "pending_tool_calls"
        ]

        print(
            "\n========== Confirmed Tool Node =========="
        )

        results = []


        for tool_call in pending_tool_calls:

            tool_name = tool_call[
                "name"
            ]

            arguments = tool_call[
                "args"
            ]

            print(
                "[Confirmed Tool] 执行：",
                tool_name,
                arguments
            )


            # ------------------------------------------------
            # 当前二次确认只用于 delete_memory
            # ------------------------------------------------

            if tool_name == "delete_memory":

                result = (
                    await self.memory_manager
                    .delete_memory(
                        **arguments
                    )
                )

                results.append(
                    result
                )


        print(
            "========================================="
        )


        return {
            "confirmation_required":
                False,

            "pending_tool_calls":
                [],

            "confirmation_action":
                "none",

            "messages": [
                {
                    "role": "assistant",

                    "content":
                        ";".join(results)
                }
            ]
        }


    # ========================================================
    # 3. Authorization Node
    #
    # 作用：
    #   判断“用户当前这一句话”
    #   明确授权执行了哪些 Tool。
    #
    # 注意：
    #   这里不真正执行 Tool。
    #
    # 例如：
    #
    # 用户：
    #   把舵机旋转到90度
    #
    # authorized_tools:
    #   ["set_servo_angle"]
    #
    #
    # 用户：
    #   舵机旋转90度是什么意思？
    #
    # authorized_tools:
    #   []
    # ========================================================

    async def authorization_node(
        self,
        state
    ):

        print(
            "\n========== Authorization Node =========="
        )


        # ----------------------------------------------------
        # 1. 找当前最新用户消息
        # ----------------------------------------------------

        user_text = ""

        for message in reversed(
            state["messages"]
        ):

            if (
                getattr(
                    message,
                    "type",
                    None
                )
                == "human"
            ):

                user_text = str(
                    message.content
                )

                break


        print(
            "[Authorization] 当前用户请求：",
            user_text
        )


        # ----------------------------------------------------
        # 2. 构造 Authorization Prompt
        # ----------------------------------------------------

        authorization_messages = [

            {
                "role": "system",

                "content": (
                    "你是Tool授权判断器。\n"
                    "你不负责回答用户问题，"
                    "也不能执行任何Tool。\n\n"

                    "你只判断当前用户消息"
                    "明确授权执行了哪些Tool。\n\n"

                    "允许的Tool只有:\n"

                    "get_latest_temperature_humidity:"
                    "查询设备最新保存的温湿度记录。\n"

                    "get_temperature_humidity_at:"
                    "查询指定时间附近的历史温湿度记录。\n"

                    "set_servo_angle:"
                    "实际设置或旋转舵机角度。\n"

                    "turn_on_led:"
                    "实际打开LED。\n"

                    "turn_off_led:"
                    "实际关闭LED。\n"

                    "save_memory:"
                    "长期记住设置或偏好。\n"

                    "delete_memory:"
                    "忘记或删除长期记忆。\n\n"

                    "规则：\n"

                    "1. 只有明确要求实际执行操作，"
                    "才能授权对应Tool。\n"

                    "2. 用户询问真实设备数据，"
                    "即表示允许进行对应的只读查询。"
                    "询问现在或最新温湿度，授权"
                    "get_latest_temperature_humidity；"
                    "询问指定时间的历史温湿度，授权"
                    "get_temperature_humidity_at。"
                    "普通知识解释、假设、举例不构成执行授权；"
                    "查询数据也不构成控制硬件的授权。\n"

                    "3. 否定命令不能授权。"
                    "例如:不要打开LED。\n"

                    "4. 如果不确定，"
                    "authorized_tools必须为空列表。\n"

                    "5. 可以同时授权多个Tool。\n"

                    "6. 不允许返回上面列表之外的Tool。\n\n"

                    "必须只返回JSON,"
                    "不要返回Markdown,"
                    "不要返回```json代码块,"
                    "不要解释。\n\n"

                    "返回格式必须是：\n"

                    "{"
                    "\"intent\": \"意图类型\", "
                    "\"authorized_tools\": []"
                    "}\n\n"

                    "示例：\n"

                    "用户:把舵机旋转到90度\n"

                    "返回："
                    "{"
                    "\"intent\":\"hardware_control\","
                    "\"authorized_tools\":[\"set_servo_angle\"]"
                    "}\n\n"

                    "用户:舵机旋转到90度是什么意思?\n"

                    "返回："
                    "{"
                    "\"intent\":\"conversation\","
                    "\"authorized_tools\":[]"
                    "}\n\n"

                    "用户:不要把舵机旋转到90度\n"

                    "返回："
                    "{"
                    "\"intent\":\"conversation\","
                    "\"authorized_tools\":[]"
                    "}"
                )
            },

            {
                "role": "user",
                "content": user_text
            }
        ]


        # ----------------------------------------------------
        # 3. 调用普通 DeepSeek
        #
        # 注意：
        # 原来：
        #   llm.ainvoke(...)
        #
        # 现在：
        #   self.llm.ainvoke(...)
        # ----------------------------------------------------

        authorization_response = (
            await self.llm.ainvoke(
                authorization_messages
            )
        )


        # ----------------------------------------------------
        # 4. 获取 JSON 字符串
        # ----------------------------------------------------

        authorization_text = (
            authorization_response
            .content
            .strip()
        )

        print(
            "[Authorization] LLM原始结果:",
            authorization_text
        )


        # ----------------------------------------------------
        # 5. JSON → Python dict
        # ----------------------------------------------------

        try:

            authorization_result = (
                json.loads(
                    authorization_text
                )
            )

            intent = (
                authorization_result.get(
                    "intent",
                    "conversation"
                )
            )

            authorized_tools = (
                authorization_result.get(
                    "authorized_tools",
                    []
                )
            )


        except Exception as e:

            # Fail Closed：
            # 解析失败就不给任何 Tool 权限

            print(
                "[Authorization] JSON解析失败:",
                e
            )

            intent = (
                "authorization_error"
            )

            authorized_tools = []


        # ----------------------------------------------------
        # 6. Tool 白名单
        # ----------------------------------------------------

        allowed_authorization_tools = {
            "set_servo_angle",
            "turn_on_led",
            "turn_off_led",
            "save_memory",
            "delete_memory",
            "get_latest_temperature_humidity",
            "get_temperature_humidity_at",
        }


        authorized_tools = [

            tool_name

            for tool_name
            in authorized_tools

            if tool_name
            in allowed_authorization_tools
        ]


        print(
            "[Authorization] intent:",
            intent
        )

        print(
            "[Authorization] 本轮授权Tool:",
            authorized_tools
        )

        print(
            "========================================"
        )


        # ----------------------------------------------------
        # 7. 写入 State
        # ----------------------------------------------------

        return {
            "authorized_tools":
                authorized_tools
        }


    # ========================================================
    # 4. Memory Node
    #
    # 从 SQLite 读取当前用户长期 Memory，
    # 然后写入 LangGraph State。
    # ========================================================

    async def memory_node(
        self,
        state
    ):

        print(
            "\n[Memory Node] 开始读取长期Memory"
        )


        long_term_memories = (
            await self.memory_manager
            .load_all_memories()
        )


        print(
            "[Memory Node] 读取结果：",
            long_term_memories
        )


        return {
            "long_term_memories":
                long_term_memories
        }


    # ========================================================
    # 5. Agent Node
    #
    # 这是主 LLM Node。
    #
    # 作用：
    #   1. 从 State 获取长期 Memory
    #   2. 将 Memory 放进 system message
    #   3. 调用绑定 Tool 的 DeepSeek
    #   4. DeepSeek决定：
    #
    #       普通回答
    #
    #       或
    #
    #       申请 Tool Call
    # ========================================================

    async def agent_node(
        self,
        state
    ):

        # ----------------------------------------------------
        # 1. 从 State 获取长期 Memory
        # ----------------------------------------------------

        long_term_memories = state[
            "long_term_memories"
        ]


        print(
            "\n[Agent Node] 从State读取长期Memory:",
            long_term_memories
        )

        # 每次调用 Agent 时，重新取得本机日期
        # 当前部署中，Agent 与 Windows Qt Server 使用同一本机时钟
        now = datetime.now()
        yesterday = (now - timedelta(days=1)).strftime("%Y-%m-%d")

        # ----------------------------------------------------
        # 2. 构造 LLM Messages
        # ----------------------------------------------------

        messages = [

            {
                "role": "system",

                "content": (
                    "你是一个智能家居Agent。\n\n"

                    f"Windows Server 当前本地时间："
                    f"{now.strftime('%Y-%m-%d %H:%M:%S')}。\n"
                    f"昨天的日期：{yesterday}。\n\n"

                    "温湿度查询规则：\n"
                    "1. 查询设备最新或历史温湿度时，"
                    "必须调用对应工具，不能使用记忆中的数值代替查询。\n"

                    "2. 查询现在或最新数据，调用"
                    "get_latest_temperature_humidity。\n"

                    "3. 查询历史数据，调用"
                    "get_temperature_humidity_at，"
                    "target_time格式为YYYY-MM-DD HH:MM:SS。"
                    "根据上面的当前日期理解今天、昨天等相对日期。"
                    "中午12点为12:00:00；"
                    "时间含义不明确时先向用户确认。\n"

                    "4. 回答温度时使用摄氏度，湿度使用百分比，"
                    "并说明实际记录时间recorded_at。\n"

                    "5. status为stale时，只能称为最后一次记录，"
                    "说明尚无足够新的数据，不能说成当前温湿度。"
                    "status为clock_error时，说明记录时间异常。"
                    "不能仅凭数据过期判断设备已经离线。\n"

                    "6. ok为false时，根据错误说明没有数据或查询失败，"
                    "不得编造数值。历史查询匹配到附近记录时，"
                    "必须说明实际记录时间，不能冒充精确目标时间。\n\n"

                    "以下是当前用户已经保存的长期记忆：\n"

                    f"{long_term_memories}\n\n"

                    "长期记忆规则：\n"

                    "1. 用户明确说'记住'、'以后'、'默认'、"
                    "'从今以后'等长期要求时,"
                    "可以使用save_memory保存。\n"

                    "2. 用户只是要求执行一次操作时，"
                    "不要保存长期记忆。\n"

                    "3. 例如：'把舵机转到90度',"
                    "应该调用舵机控制工具,"
                    "不应该调用save_memory。\n"

                    "4. 例如：'以后默认舵机角度是90度',"
                    "应该调用save_memory保存长期设置。\n"

                    "5. 普通聊天、临时信息和一次性状态"
                    "不要写入长期记忆。\n"

                    "6. 当用户明确要求忘记、删除"
                    "或取消某个长期记忆时，"
                    "调用delete_memory工具。\n"
                )
            }

        ] + state["messages"]


        # ----------------------------------------------------
        # 3. 调用绑定 Tools 的 DeepSeek
        # ----------------------------------------------------

        response = (
            await self.llm_with_tools
            .ainvoke(
                messages
            )
        )


        # ----------------------------------------------------
        # 4. 调试日志
        # ----------------------------------------------------

        if response.tool_calls:

            print(
                "\n========== Agent Tool Decision =========="
            )

            for tool_call in (
                response.tool_calls
            ):

                print(
                    "[Tool Call] name =",
                    tool_call["name"]
                )

                print(
                    "[Tool Call] args =",
                    tool_call["args"]
                )


            print(
                "========================================="
            )


        else:

            print(
                "\n[Agent] 本轮不需要调用工具"
            )


        # ----------------------------------------------------
        # 5. 把 AIMessage 写回 State
        # ----------------------------------------------------

        return {
            "messages": [
                response
            ]
        }


    # ========================================================
    # 6. Tool Guard Node
    #
    # Tool真正执行之前的安全检查。
    #
    # 顺序：
    #
    # Agent Tool Call
    #       ↓
    # Tool是否注册
    #       ↓
    # 用户是否明确授权
    #       ↓
    # 参数是否合法
    #       ↓
    # 是否需要二次确认
    #       ↓
    # ALLOW / BLOCK / CONFIRM
    # ========================================================

    async def tool_guard_node(
        self,
        state
    ):

        print(
            "\n========== Tool Guard =========="
        )


        # ----------------------------------------------------
        # 1. 获取 Agent 刚产生的 Tool Calls
        # ----------------------------------------------------

        last_message = (
            state["messages"][-1]
        )


        if not last_message.tool_calls:

            reason = (
                "没有发现需要执行的Tool"
            )

            print(
                "[Tool Guard] BLOCK:",
                reason
            )

            print(
                "================================"
            )

            return {
                "tool_allowed":
                    False,

                "block_reason":
                    reason,

                "confirmation_required":
                    False,

                "pending_tool_calls":
                    []
            }


        # ----------------------------------------------------
        # 2. 获取所有 Tool 名称
        # ----------------------------------------------------

        tool_names = [

            tool_call["name"]

            for tool_call
            in last_message.tool_calls
        ]


        print(
            "[Tool Guard] Agent申请执行:",
            tool_names
        )


        # ----------------------------------------------------
        # 3. Tool 白名单检查
        # ----------------------------------------------------

        known_tools = (
            READ_ONLY_TOOLS
            |
            CONTROL_TOOLS
            |
            SENSITIVE_TOOLS
        )


        unknown_tools = [

            tool_name

            for tool_name
            in tool_names

            if tool_name
            not in known_tools
        ]


        if unknown_tools:

            reason = (
                f"发现未注册Tool:"
                f"{unknown_tools}"
            )

            print(
                "[Tool Guard] BLOCK:",
                reason
            )

            print(
                "================================"
            )

            return {
                "tool_allowed":
                    False,

                "block_reason":
                    reason,

                "confirmation_required":
                    False,

                "pending_tool_calls":
                    []
            }


        # ----------------------------------------------------
        # 4. 获取 Authorization Node 授权结果
        # ----------------------------------------------------

        authorized_tools = state[
            "authorized_tools"
        ]


        print(
            "[Tool Guard] 用户本轮授权：",
            authorized_tools
        )


        # ----------------------------------------------------
        # 5. Tool 是否获得用户授权
        # ----------------------------------------------------

        unauthorized_tools = [

            tool_name

            for tool_name
            in tool_names

            if tool_name
            not in authorized_tools
        ]


        # 当前策略：
        # 只要一项没有授权，
        # 整批 Tool 全部拒绝。

        if unauthorized_tools:

            reason = (
                f"以下Tool没有获得用户授权:"
                f"{unauthorized_tools}"
            )

            print(
                "[Tool Guard] BLOCK:",
                reason
            )

            print(
                "================================"
            )

            return {
                "tool_allowed":
                    False,

                "block_reason":
                    reason,

                "confirmation_required":
                    False,

                "pending_tool_calls":
                    []
            }


        # ----------------------------------------------------
        # 6. 参数安全检查
        # ----------------------------------------------------

        for tool_call in (
            last_message.tool_calls
        ):

            tool_name = (
                tool_call["name"]
            )

            arguments = (
                tool_call["args"]
            )


            print(
                f"[Tool Guard] 参数检查："
                f"{tool_name} {arguments}"
            )


            valid, reason = (
                validate_tool_arguments(
                    tool_name,
                    arguments
                )
            )


            if not valid:

                print(
                    "[Tool Guard] BLOCK:",
                    reason
                )

                print(
                    "================================"
                )

                return {
                    "tool_allowed":
                        False,

                    "block_reason":
                        reason,

                    "confirmation_required":
                        False,

                    "pending_tool_calls":
                        []
                }


            print(
                "[Tool Guard] 参数合法：",
                reason
            )


        # ----------------------------------------------------
        # 7. 是否存在需要二次确认的 Tool
        # ----------------------------------------------------

        confirmation_tools = [

            tool_call

            for tool_call
            in last_message.tool_calls

            if tool_call["name"]
            in CONFIRMATION_REQUIRED_TOOLS
        ]


        if confirmation_tools:

            # 保存已经通过：
            #
            # Tool白名单
            # Authorization
            # 参数检查
            #
            # 的 Tool Call

            pending_tool_calls = [

                {
                    "name":
                        tool_call["name"],

                    "args":
                        tool_call["args"]
                }

                for tool_call
                in confirmation_tools
            ]


            print(
                "[Tool Guard] CONFIRM:"
                "以下操作需要用户二次确认：",
                pending_tool_calls
            )

            print(
                "================================"
            )


            return {
                "tool_allowed":
                    False,

                "block_reason":
                    "",

                "confirmation_required":
                    True,

                "pending_tool_calls":
                    pending_tool_calls
            }


        # ----------------------------------------------------
        # 8. 全部检查通过
        # ----------------------------------------------------

        print(
            "[Tool Guard] ALLOW:"
            "Tool授权和参数检查全部通过"
        )

        print(
            "================================"
        )


        return {
            "tool_allowed":
                True,

            "block_reason":
                "",

            "confirmation_required":
                False,

            "pending_tool_calls":
                []
        }


    # ========================================================
    # 7. Blocked Node
    #
    # Guard 拒绝 Tool 后进入这里。
    #
    # 不再调用 LLM，
    # 直接把拒绝原因告诉用户。
    # ========================================================

    async def blocked_node(
        self,
        state
    ):

        reason = state[
            "block_reason"
        ]


        print(
            "\n========== Blocked Node =========="
        )

        print(
            "[Blocked Node] Tool没有执行,原因:",
            reason
        )

        # Guard 拒绝后，最后一条消息仍是 Agent 的工具调用申请
        last_message = state["messages"][-1]

        tool_messages = []

        # 为每一次被拒绝的调用补上对应结果
        # 这里只记录拒绝结果，不执行工具
        for tool_call in last_message.tool_calls:
            tool_messages.append(
                {
                    "role": "tool",
                    "tool_call_id": tool_call["id"],
                    "content": json.dumps(
                        {
                            "ok": False,
                            "error": "tool_blocked",
                            "message": f"工具未执行：{reason}",
                        },
                        ensure_ascii=False,
                    ),
                }
            )

        assistant_message = {
            "role": "assistant",
            "content": f"操作没有执行：{reason}",
        }

        print(
            "=================================="
        )


        return {
            "messages": tool_messages + [assistant_message]
        }


    # ========================================================
    # 8. Confirmation Node
    #
    # 敏感 Tool 暂时不执行。
    #
    # 这里有两个任务：
    #
    # 1. 给原来的 AI Tool Call 补上 ToolMessage，
    #    闭合 Tool Calling 协议。
    #
    # 2. 告诉用户：
    #    回复“确认”或者“取消”。
    # ========================================================

    async def confirmation_node(
        self,
        state
    ):

        pending_tool_calls = state[
            "pending_tool_calls"
        ]


        print(
            "\n========== Confirmation Node =========="
        )

        print(
            "[Confirmation Node] 等待确认的操作：",
            pending_tool_calls
        )


        # ----------------------------------------------------
        # 1. Agent 刚产生 Tool Call 的 AIMessage
        # ----------------------------------------------------

        last_message = (
            state["messages"][-1]
        )


        # ----------------------------------------------------
        # 2. 为每一个 Tool Call 生成 ToolMessage
        #
        # 注意：
        # 这里只是闭合 Tool Calling 协议。
        # 没有真正执行 Tool。
        # ----------------------------------------------------

        tool_messages = []


        for tool_call in (
            last_message.tool_calls
        ):

            tool_messages.append(
                {
                    "role": "tool",

                    "tool_call_id":
                        tool_call["id"],

                    "content": (
                        "该敏感操作尚未执行，"
                        "正在等待用户二次确认。"
                    )
                }
            )


        # ----------------------------------------------------
        # 3. 构造给用户看的说明
        # ----------------------------------------------------

        descriptions = []


        for tool_call in (
            pending_tool_calls
        ):

            descriptions.append(
                f"{tool_call['name']}"
                f"({tool_call['args']})"
            )


        operation_text = (
            ";".join(
                descriptions
            )
        )


        assistant_message = {

            "role": "assistant",

            "content": (
                f"以下敏感操作尚未执行："
                f"{operation_text}。"
                f"如果确定执行，请回复“确认”；"
                f"如果不执行，请回复“取消”。"
            )
        }


        print(
            "[Confirmation Node] "
            "Tool Call已进入等待确认状态"
        )

        print(
            "======================================="
        )


        # ToolMessage 必须在 Assistant 普通回复之前

        return {
            "messages": (
                tool_messages
                +
                [assistant_message]
            )
        }


    # ========================================================
    # 9. Cancelled Node
    #
    # 用户明确取消敏感操作。
    # ========================================================

    async def cancelled_node(
        self,
        state
    ):

        print(
            "\n========== Cancelled Node =========="
        )

        print(
            "[Cancelled Node] "
            "用户取消了敏感操作"
        )

        print(
            "===================================="
        )


        return {
            "confirmation_required":
                False,

            "pending_tool_calls":
                [],

            "confirmation_action":
                "none",

            "messages": [
                {
                    "role": "assistant",

                    "content": (
                        "已取消该敏感操作，"
                        "没有执行任何修改。"
                    )
                }
            ]
        }