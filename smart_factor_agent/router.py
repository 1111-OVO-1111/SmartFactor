import json


class Router:

    def __init__(self, llm):

        self.llm = llm


    # ========================================================
    # Router Node
    #
    # 只负责判断：
    #
    # chat
    #     普通聊天 / 通用知识
    #
    # rag
    #     与智能家居项目、设备原理、项目文档有关的问题
    #
    # agent
    #     真正需要执行 Tool / 控制设备 /
    #     保存或删除 Memory 的请求
    #
    # Router本身绝对不执行Tool
    # ========================================================

    async def router_node(
        self,
        state
    ):

        print(
            "\n========== Router Node =========="
        )


        # ----------------------------------------------------
        # 1. 获取本轮最新用户输入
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
            "[Router] 当前请求：",
            user_text
        )


        # ----------------------------------------------------
        # 2. Router Prompt
        # ----------------------------------------------------

        router_messages = [

            {
                "role": "system",

                "content": (
                    "你是智能家居Agent的请求路由器。"
                    "你只负责分类，不能回答问题，"
                    "不能调用任何工具。\n\n"

                    "你必须把用户当前请求分类为"
                    "以下三种之一：\n\n"

                    "1. chat\n"
                    "普通聊天、闲聊、通用知识、"
                    "与当前智能家居项目知识库无关的问题。\n\n"

                    "2. rag\n"
                    "询问智能家居项目代码、"
                    "项目文档、设备原理、驱动说明、"
                    "DHT11、SR04、SG90、LED、"
                    "Qt智能家居项目等需要查询"
                    "项目知识库的问题。\n\n"

                    "3. agent\n"
                    "用户要求查询设备实际数据或执行实际操作，"
                    "例如查询最新温湿度、查询历史温湿度、"
                    "控制设备、设置舵机、打开LED、"
                    "保存长期记忆、删除长期记忆。\n\n"

                    "查询真实温湿度数据属于agent，"
                    "即使用户使用疑问句也一样。"
                    "询问传感器原理或代码属于rag。\n"
                    "例如：\n"
                    "'现在温湿度多少？' -> agent\n"
                    "'昨天中午12点的温度是多少？' -> agent\n"
                    "'2026-09-24 18:39:50的湿度是多少？' -> agent\n"
                    "'DHT11如何测量温度？' -> rag\n\n"

                    "重要规则：\n"

                    "询问某个设备如何工作,属于rag;"
                    "真正要求控制这个设备,属于agent。\n\n"

                    "例如：\n"
                    "'SG90是什么?' -> rag\n"
                    "'SG90怎么控制?' -> rag\n"
                    "'把舵机转到90度' -> agent\n"
                    "'打开LED' -> agent\n"
                    "'以后默认舵机角度是90度' -> agent\n"
                    "'忘掉我的默认舵机角度' -> agent\n"
                    "'你好' -> chat\n"
                    "'C语言指针是什么' -> chat\n\n"

                    "必须只返回JSON。"
                    "不要Markdown,不要解释。\n\n"

                    "格式：\n"
                    "{\"route\":\"chat\"}\n"
                    "或者\n"
                    "{\"route\":\"rag\"}\n"
                    "或者\n"
                    "{\"route\":\"agent\"}"
                )
            },

            {
                "role": "user",
                "content": user_text
            }
        ]


        # ----------------------------------------------------
        # 3. 调用普通LLM
        # ----------------------------------------------------

        response = await self.llm.ainvoke(
            router_messages
        )


        router_text = (
            response.content.strip()
        )


        print(
            "[Router] LLM原始结果:",
            router_text
        )


        # ----------------------------------------------------
        # 4. JSON解析
        # ----------------------------------------------------

        try:

            router_result = json.loads(
                router_text
            )

            route = router_result.get(
                "route",
                "agent"
            )

        except Exception as e:

            print(
                "[Router] JSON解析失败:",
                e
            )

            # Fail Safe：
            # Router无法判断时，
            # 进入具有Authorization + Guard的Agent路径。
            route = "agent"


        # ----------------------------------------------------
        # 5. 防止LLM返回非法Route
        # ----------------------------------------------------

        allowed_routes = {
            "chat",
            "rag",
            "agent"
        }


        if route not in allowed_routes:

            print(
                "[Router] 非法route:",
                route
            )

            route = "agent"


        print(
            "[Router] 最终路由：",
            route
        )

        print(
            "================================="
        )


        return {
            "route": route
        }