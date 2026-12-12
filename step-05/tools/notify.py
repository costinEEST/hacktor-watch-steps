#!/usr/bin/env python3
"""Send a notification to the watches.

    python3 tools/notify.py "Pizza is here"          every watch
    python3 tools/notify.py --to w07 "Look up"       one watch

The watch shows up to 64 ASCII characters and vibrates.
"""

import argparse
import sys

import paho.mqtt.publish as publish

NOTIFY_MAX = 64

def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("text", help="the message, ASCII only")
    parser.add_argument("--to", default="all", metavar="ID", help="watch id (default: all)")
    parser.add_argument("--broker", default="localhost")
    parser.add_argument("--port", type=int, default=1883)
    args = parser.parse_args()

    payload = args.text.encode("ascii", errors="replace")
    if len(payload) > NOTIFY_MAX:
        print(f"text cut to {NOTIFY_MAX} characters", file=sys.stderr)
        payload = payload[:NOTIFY_MAX]

    try:
        publish.single(f"hacktor/notify/{args.to}", payload, hostname=args.broker, port=args.port)
    except OSError as error:
        print(f"cannot reach the broker at {args.broker}:{args.port}: {error}", file=sys.stderr)
        return 1
    return 0

if __name__ == "__main__":
    sys.exit(main())
