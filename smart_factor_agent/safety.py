# ============================================================
# Tool安全等级
# ============================================================

# Level 1：只读Tool
READ_ONLY_TOOLS = {
    "get_temperature",
    "get_distance",
    "get_light",
    "get_latest_temperature_humidity",
    "get_temperature_humidity_at"
}


# Level 2：普通控制Tool
CONTROL_TOOLS = {
    "set_servo_angle",
    "turn_on_led",
    "turn_off_led",
}


# Level 3：敏感Tool
SENSITIVE_TOOLS = {
    "save_memory",
    "delete_memory"
}


# Level 4：必须经过二次确认
CONFIRMATION_REQUIRED_TOOLS = {
    "delete_memory"
}


# ============================================================
# Tool参数安全检查
# ============================================================

def validate_tool_arguments(
    tool_name: str,
    arguments: dict
):

    if tool_name == "set_servo_angle":

        if "angle" not in arguments:
            return False, "缺少angle参数"

        angle = arguments["angle"]

        if isinstance(angle, bool) or not isinstance(
            angle,
            (int, float)
        ):
            return False, "angle必须是数字"

        if angle < 0 or angle > 180:
            return (
                False,
                f"angle={angle}超出允许范围0~180度"
            )

    return True, "参数检查通过"