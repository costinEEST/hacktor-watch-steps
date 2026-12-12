#!/usr/bin/env python3
"""Fake watches: MQTT clients that behave like the workshop firmware.

Use them to rehearse the laptop side (hub, quiz, projector page) with a full
room of watches before any real watch is connected:

    python3 tools/fakewatch.py -n 25

Each fake watch publishes its status every 10 s, leaves an "offline" last
will, and answers quiz questions after a random delay with a random choice.
"""

from __future__ import annotations

import argparse
import random
import sys
import threading
import time

import paho.mqtt.client as mqtt

STATUS_PERIOD_S = 10

class FakeWatch:
    def __init__(self, watch_id: str, args: argparse.Namespace):
        self.id = watch_id
        self.args = args
        self.battery = random.randint(35, 100)
        self.steps = random.randint(0, 400)
        self.skill = random.uniform(0.3, 0.9)      # chance to pick the option it "knows"
        self.speed = random.uniform(0.15, 0.6)     # typical share of the time limit used
        self.time_seen = False

        self.client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id=watch_id)
        self.client.will_set(f"hacktor/status/{watch_id}", "offline", retain=True)
        self.client.on_connect = self.on_connect
        self.client.on_message = self.on_message

    def start(self) -> None:
        self.client.connect(self.args.broker, self.args.port, keepalive=20)
        self.client.loop_start()

    def stop(self) -> None:
        # Leave like a watch that loses power: no clean disconnect, so the will fires.
        self.client.loop_stop()
        sock = self.client.socket()
        if sock is not None:
            sock.close()

    def on_connect(self, client, userdata, flags, reason_code, properties) -> None:
        if reason_code.is_failure:
            print(f"{self.id}: refused: {reason_code}")
            return
        client.subscribe([
            ("hacktor/time", 0),
            ("hacktor/notify/all", 0),
            (f"hacktor/notify/{self.id}", 0),
            ("hacktor/quiz/question", 0),
            (f"hacktor/quiz/result/{self.id}", 0),
            ("hacktor/quiz/end", 0),
        ])
        self.publish_status()

    def publish_status(self) -> None:
        self.steps += random.randint(0, 12)
        if random.random() < 0.1 and self.battery > 1:
            self.battery -= 1
        self.client.publish(f"hacktor/status/{self.id}",
                            f"{self.args.step} {self.battery} {self.steps}", retain=True)

    def on_message(self, client, userdata, msg) -> None:
        payload = msg.payload.decode("ascii", errors="replace")
        topic = msg.topic
        if topic == "hacktor/time":
            if not self.time_seen:
                self.time_seen = True
                self.say(f"time set: {payload}")
        elif topic.startswith("hacktor/notify/"):
            self.say(f"notification: {payload}")
        elif topic == "hacktor/quiz/question":
            self.on_question(payload)
        elif topic.startswith("hacktor/quiz/result/"):
            self.say(f"result: {payload}")
        elif topic == "hacktor/quiz/end":
            self.say("I WON!" if payload == self.id else f"winner is {payload}")

    def on_question(self, payload: str) -> None:
        try:
            qid, options, limit_ms = (int(part) for part in payload.split())
        except ValueError:
            self.say(f"bad question: {payload}")
            return
        if random.random() < self.args.absent:
            return  # looked away, never answers

        reaction_ms = int(limit_ms * min(max(random.gauss(self.speed, 0.15), 0.05), 1.2))
        # A fake watch does not know the right answer. Pretend option (qid % options)
        # is the one it believes in, so answers cluster instead of being uniform.
        believed = qid % options
        choice = believed if random.random() < self.skill else random.randrange(options)
        reported_ms = 1 if self.args.cheat == self.id else reaction_ms

        def answer() -> None:
            self.client.publish(f"hacktor/quiz/answer/{self.id}",
                                f"{qid} {choice} {reported_ms}", qos=1)

        timer = threading.Timer(reaction_ms / 1000.0, answer)
        timer.daemon = True
        timer.start()

    def say(self, text: str) -> None:
        if self.args.verbose or self.id == self.args.watch_one:
            print(f"[{time.strftime('%H:%M:%S')}] {self.id}: {text}", flush=True)

def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("-n", "--count", type=int, default=20, help="number of fake watches")
    parser.add_argument("--broker", default="localhost")
    parser.add_argument("--port", type=int, default=1883)
    parser.add_argument("--prefix", default="sim", help="ids are <prefix>01, <prefix>02, ...")
    parser.add_argument("--step", type=int, default=11, help="workshop step to report")
    parser.add_argument("--absent", type=float, default=0.1,
                        help="chance that a watch ignores a question")
    parser.add_argument("--cheat", metavar="ID", default="",
                        help="this watch claims a reaction time of 1 ms")
    parser.add_argument("--seconds", type=float, default=0,
                        help="stop after this many seconds (default: run until Ctrl-C)")
    parser.add_argument("-v", "--verbose", action="store_true", help="log every watch")
    args = parser.parse_args()
    args.watch_one = f"{args.prefix}01"

    watches = [FakeWatch(f"{args.prefix}{i:02d}", args) for i in range(1, args.count + 1)]
    try:
        for watch in watches:
            watch.start()
    except OSError as error:
        print(f"cannot reach the broker at {args.broker}:{args.port}: {error}", file=sys.stderr)
        return 1

    print(f"{len(watches)} fake watches running ({watches[0].id}..{watches[-1].id}). "
          f"Ctrl-C to stop. Messages of {args.watch_one} are shown; -v shows all.")
    started = time.monotonic()
    try:
        while args.seconds <= 0 or time.monotonic() - started < args.seconds:
            time.sleep(STATUS_PERIOD_S if args.seconds <= 0 else min(STATUS_PERIOD_S, args.seconds))
            for watch in watches:
                watch.publish_status()
    except KeyboardInterrupt:
        pass
    for watch in watches:
        watch.stop()
    return 0

if __name__ == "__main__":
    sys.exit(main())
