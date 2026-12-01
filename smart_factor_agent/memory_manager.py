import aiosqlite

from langchain_core.tools import StructuredTool


class MemoryManager:

    def __init__(
        self,
        db_path="long_term_memory.db",
        user_id="宝贝"
    ):

        self.db_path = db_path
        self.user_id = user_id
        self.db = None


    # ========================================================
    # 初始化数据库
    # ========================================================

    async def initialize(self):

        self.db = await aiosqlite.connect(
            self.db_path
        )

        await self.db.execute(
            """
            CREATE TABLE IF NOT EXISTS memories (
                user_id TEXT NOT NULL,
                memory_key TEXT NOT NULL,
                memory_value TEXT,
                PRIMARY KEY (user_id, memory_key)
            )
            """
        )

        await self.db.commit()

        await self.migrate_memory_keys()


    # ========================================================
    # Memory Key标准化
    # ========================================================

    def normalize_memory_key(
        self,
        key: str
    ) -> str:

        normalized_key = key.strip().lower()

        key_mapping = {

            "默认舵机角度":
                "default_servo_angle",

            "舵机默认角度":
                "default_servo_angle",

            "默认角度":
                "default_servo_angle",

            "default_servo_angle":
                "default_servo_angle",

            "温度报警阈值":
                "temperature_threshold",

            "温度阈值":
                "temperature_threshold",

            "temperature_threshold":
                "temperature_threshold"
        }

        return key_mapping.get(
            normalized_key,
            normalized_key
        )


    # ========================================================
    # 迁移旧Memory Key
    # ========================================================

    async def migrate_memory_keys(self):

        cursor = await self.db.execute(
            """
            SELECT memory_key, memory_value
            FROM memories
            WHERE user_id = ?
            """,
            (self.user_id,)
        )

        rows = await cursor.fetchall()

        for old_key, value in rows:

            new_key = self.normalize_memory_key(
                old_key
            )

            if new_key == old_key:
                continue

            print(
                f"[Memory Migration] "
                f"{old_key} -> {new_key}"
            )

            await self.db.execute(
                """
                INSERT INTO memories (
                    user_id,
                    memory_key,
                    memory_value
                )
                VALUES (?, ?, ?)

                ON CONFLICT(user_id, memory_key)
                DO UPDATE SET
                    memory_value = excluded.memory_value
                """,
                (
                    self.user_id,
                    new_key,
                    value
                )
            )

            await self.db.execute(
                """
                DELETE FROM memories
                WHERE user_id = ?
                AND memory_key = ?
                """,
                (
                    self.user_id,
                    old_key
                )
            )

        await self.db.commit()


    # ========================================================
    # 保存Memory
    # ========================================================

    async def save_memory(
        self,
        key: str,
        value: str
    ) -> str:

        normalized_key = (
            self.normalize_memory_key(key)
        )

        print(
            "\n[Memory Tool] 开始保存长期记忆"
        )

        print(
            f"[Memory Tool] key = {key}"
        )

        print(
            f"[Memory Tool] 标准key = "
            f"{normalized_key}"
        )

        print(
            f"[Memory Tool] value = {value}"
        )

        await self.db.execute(
            """
            INSERT INTO memories (
                user_id,
                memory_key,
                memory_value
            )
            VALUES (?, ?, ?)

            ON CONFLICT(user_id, memory_key)
            DO UPDATE SET
                memory_value = excluded.memory_value
            """,
            (
                self.user_id,
                normalized_key,
                value
            )
        )

        await self.db.commit()

        print(
            "[Memory Tool] SQLite保存成功"
        )

        return (
            f"已经记住："
            f"{normalized_key} = {value}"
        )


    # ========================================================
    # 删除Memory
    # ========================================================

    async def delete_memory(
        self,
        key: str
    ) -> str:

        normalized_key = (
            self.normalize_memory_key(key)
        )

        print(
            "\n[Memory Tool] 开始删除长期记忆"
        )

        print(
            f"[Memory Tool] 原始key = {key}"
        )

        print(
            f"[Memory Tool] 标准key = "
            f"{normalized_key}"
        )

        cursor = await self.db.execute(
            """
            DELETE FROM memories
            WHERE user_id = ?
            AND memory_key = ?
            """,
            (
                self.user_id,
                normalized_key
            )
        )

        await self.db.commit()

        if cursor.rowcount == 0:

            print(
                "[Memory Tool] "
                "没有找到这条长期记忆"
            )

            return (
                f"没有找到长期记忆："
                f"{normalized_key}"
            )

        print(
            "[Memory Tool] 长期记忆删除成功"
        )

        return (
            f"已经删除长期记忆："
            f"{normalized_key}"
        )


    # ========================================================
    # 读取Memory
    # ========================================================

    async def load_all_memories(self):

        cursor = await self.db.execute(
            """
            SELECT memory_key, memory_value
            FROM memories
            WHERE user_id = ?
            """,
            (self.user_id,)
        )

        rows = await cursor.fetchall()

        memories = {}

        for key, value in rows:
            memories[key] = value

        return memories


    # ========================================================
    # 创建LangChain Memory Tools
    # ========================================================

    def create_tools(self):

        save_tool = StructuredTool.from_function(
            coroutine=self.save_memory,
            name="save_memory",
            description=(
                "保存用户的长期记忆。"
                "只有当用户明确表达需要长期记住、"
                "以后继续使用、或者设置长期默认值"
                "和偏好时，才调用此工具。"
                "临时操作、一次性命令、"
                "普通聊天内容不要保存。"
                "key表示记忆名称，"
                "value表示需要长期保存的内容。"
            )
        )

        delete_tool = StructuredTool.from_function(
            coroutine=self.delete_memory,
            name="delete_memory",
            description=(
                "删除用户已经保存的长期记忆。"
                "只有当用户明确要求忘记、删除、"
                "取消某个长期设置或偏好时使用。"
                "key必须是需要删除的长期记忆名称。"
            )
        )

        return [
            save_tool,
            delete_tool
        ]


    # ========================================================
    # 释放数据库
    # ========================================================

    async def close(self):

        if self.db is not None:

            await self.db.close()

            self.db = None