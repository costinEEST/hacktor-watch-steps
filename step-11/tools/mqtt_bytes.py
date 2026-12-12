#!/usr/bin/env python3
"""Print the bytes of an MQTT 3.1.1 CONNECT + PUBLISH (QoS 0) + DISCONNECT, for nc to send.

    python3 -I mqtt_bytes.py TOPIC TEXT CLIENT_ID | nc BROKER 1883
"""

import sys


def utf8(s: str) -> bytes:
    b = s.encode()
    return len(b).to_bytes(2, "big") + b


def packet(kind: int, body: bytes) -> bytes:
    n, rl = len(body), bytearray()
    while True:
        byte, n = n % 128, n // 128
        rl.append(byte | (0x80 if n else 0))
        if not n:
            break
    return bytes([kind]) + bytes(rl) + body


topic, text, client_id = sys.argv[1:4]
connect = utf8("MQTT") + bytes([4, 0x02]) + (30).to_bytes(2, "big") + utf8(client_id)
sys.stdout.buffer.write(
    packet(0x10, connect) + packet(0x30, utf8(topic) + text.encode()) + packet(0xE0, b"")
)
