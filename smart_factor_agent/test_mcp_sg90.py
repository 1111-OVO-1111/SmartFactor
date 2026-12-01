import json
import socket


angle = int(input("输入窗帘角度（0～180）："))

request = {
    "command": "set_curtain",
    "angle": angle,
}

packet = (json.dumps(request) + "\n").encode("utf-8")

with socket.create_connection(("127.0.0.1", 12347), timeout=3) as connection:
    connection.settimeout(8)
    connection.sendall(packet)

    with connection.makefile("rb") as stream:
        reply = stream.readline(4097)

    if not reply.endswith(b"\n") or len(reply) > 4096:
        raise RuntimeError("没有收到完整回执，执行结果未确认，请勿自动重发。")

    print(json.loads(reply.decode("utf-8")))