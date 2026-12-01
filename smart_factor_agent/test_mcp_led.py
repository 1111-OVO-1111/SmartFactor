import json
import socket


choice = input("输入 on 打开，off 关闭：").strip().lower()

if choice not in ("on", "off"):
    raise SystemExit("只允许输入 on 或 off。")

request = {
    "command": "set_led",
    "on": choice == "on",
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