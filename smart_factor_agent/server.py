import json

import socket

from mcp.server import MCPServer

from temperature_db import (
    get_latest_temperature_humidity as query_latest, 
    get_temperature_humidity_at as query_at,
)

mcp = MCPServer("smart-home")

def send_led_command(on: bool) -> str:
    """向 Qt Server 发送命令，并返回执行回执。"""
    request = {
        "command": "set_led",
        "on": on,
    }

    packet = (json.dumps(request) + "\n").encode("utf-8")

    try:
        with socket.create_connection(
            ("127.0.0.1", 12347), timeout=3
        ) as connection:
            connection.settimeout(8)
            connection.sendall(packet)

            with connection.makefile("rb") as stream:
                reply = stream.readline(4097)

        if not reply.endswith(b"\n") or len(reply) > 4096:
            raise ValueError("没有收到完整回执")

        result = json.loads(reply.decode("utf-8"))

    except (OSError, ValueError) as error:
        result = {
            "ok": False,
            "detail": "communication_error",
            "message": (
                f"通信失败，执行结果未确认，请勿自动重发：{error}"
            ),
        }

    return json.dumps(result, ensure_ascii=False)

def send_curtain_command(angle: int) -> str:
    """向 Qt Server 发送窗帘角度命令，并返回执行回执。"""
    request = {
        "command": "set_curtain",
        "angle": angle,
    }

    packet = (json.dumps(request) + "\n").encode("utf-8")

    try:
        with socket.create_connection(
            ("127.0.0.1", 12347), timeout=3
        ) as connection:
            connection.settimeout(8)
            connection.sendall(packet)

            with connection.makefile("rb") as stream:
                reply = stream.readline(4097)

        if not reply.endswith(b"\n") or len(reply) > 4096:
            raise ValueError("没有收到完整回执")

        result = json.loads(reply.decode("utf-8"))

    except (OSError, ValueError) as error:
        result = {
            "ok": False,
            "detail": "communication_error",
            "message": (
                f"通信失败，执行结果未确认，请勿自动重发：{error}"
            ),
        }

    return json.dumps(result, ensure_ascii=False)

@mcp.tool()
def get_latest_temperature_humidity() -> str:
    """
    查询设备最新保存的温湿度记录。

    返回温度（摄氏度）、湿度（百分比）、记录时间及数据状态。
    status 为 fresh 时，表示记录在五秒内；
    stale 表示数据已过期，只能作为最后一次记录回答；
    clock_error 表示记录时间异常。
    回答必须注明记录时间，不能把过期记录说成当前温湿度。
    """
    result = query_latest()

    return json.dumps(result, ensure_ascii=False)


@mcp.tool()
def get_temperature_humidity_at(target_time: str) -> str:
    """
    查询指定时间前后一分钟内，距离目标最近的温湿度记录。

    target_time 必须是 Windows Server 本地时间，
    格式为 YYYY-MM-DD HH:MM:SS。
    回答必须使用实际返回的 recorded_at 说明记录时间。
    如果返回 no_data，明确说明该时间附近没有记录。
    """
    result = query_at(target_time)

    return json.dumps(result, ensure_ascii=False)


#注册工具
@mcp.tool()
def turn_on_led() -> str:
    """
    打开 LED。
    根据返回的 ok 和 detail 如实回答。
    ok 为 false 时不能声称成功；结果未确认时不要自动重试。
    """
    return send_led_command(True)


@mcp.tool()
def turn_off_led() -> str:
    """
    关闭 LED。
    根据返回的 ok 和 detail 如实回答。
    ok 为 false 时不能声称成功；结果未确认时不要自动重试。
    """
    return send_led_command(False)

@mcp.tool()
def set_servo_angle(angle: int) -> str:
    """
    设置窗帘舵机角度，允许范围是 0 到 180 度。

    根据返回的 ok 和 detail 如实回答。
    detail 为 AUTO_MODE 时，说明窗帘处于自动控制模式，
    手动角度命令没有执行。
    ok 为 false 时不能声称设置成功。
    """
    return send_curtain_command(angle)


if __name__ == "__main__":
    mcp.run()