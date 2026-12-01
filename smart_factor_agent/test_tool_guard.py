from safety import validate_tool_arguments


# ============================================================
# 测试辅助函数
# ============================================================

def run_test(
    test_name,
    tool_name,
    arguments,
    expected_valid
):

    valid, reason = validate_tool_arguments(
        tool_name,
        arguments
    )

    print(
        f"{test_name}: "
        f"参数={arguments}, "
        f"结果={valid}, "
        f"原因={reason}"
    )

    assert valid == expected_valid


# ============================================================
# 开始测试
# ============================================================

print("\n========== Tool Guard Unit Test ==========")


# ------------------------------------------------------------
# 正常值
# ------------------------------------------------------------

run_test(
    "测试1:最小合法角度",
    "set_servo_angle",
    {"angle": 0},
    True
)


run_test(
    "测试2:正常角度",
    "set_servo_angle",
    {"angle": 90},
    True
)


run_test(
    "测试3:最大合法角度",
    "set_servo_angle",
    {"angle": 180},
    True
)


# ------------------------------------------------------------
# 超出范围
# ------------------------------------------------------------

run_test(
    "测试4:小于最小值",
    "set_servo_angle",
    {"angle": -1},
    False
)


run_test(
    "测试5:超过最大值",
    "set_servo_angle",
    {"angle": 181},
    False
)


run_test(
    "测试6:严重超出范围",
    "set_servo_angle",
    {"angle": 999},
    False
)


# ------------------------------------------------------------
# 参数类型错误
# ------------------------------------------------------------

run_test(
    "测试7:字符串参数",
    "set_servo_angle",
    {"angle": "abc"},
    False
)


# ------------------------------------------------------------
# 缺少参数
# ------------------------------------------------------------

run_test(
    "测试8:缺少angle",
    "set_servo_angle",
    {},
    False
)

run_test(
    "测试9:布尔类型参数",
    "set_servo_angle",
    {"angle": True},
    False
)


print("==========================================")
print("所有Tool Guard单元测试全部通过!")