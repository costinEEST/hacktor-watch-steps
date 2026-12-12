#!/usr/bin/env python3
"""Hacktor workshop hub: the laptop side of the workshop network.

One process that
  - publishes the time on hacktor/time every few seconds,
  - follows hacktor/status/# and serves a live board for the projector,
  - sends notifications to the watches,
  - runs the quiz: asks, collects answers, scores, sends results.

Run it next to the broker:

    mosquitto -c tools/mosquitto.conf -v
    python3 tools/hub.py tools/questions.example.txt

then open http://localhost:8000 full screen on the projector.

Commands, typed in this terminal:

    n <text>          notification to every watch
    n @<id> <text>    notification to one watch
    test [n] [sec]    practice question (not scored), n options, sec seconds
    start             start the quiz (resets the scores)
    <Enter>           next: close the question / show the next one
    end               end the quiz now and announce the winner
    lobby             back to the status board
    q                 quit
"""

from __future__ import annotations

import argparse
import http.server
import json
import pathlib
import random
import socketserver
import sys
import threading
import time

import paho.mqtt.client as mqtt

TOPIC_TIME = "hacktor/time"
TOPIC_NOTIFY = "hacktor/notify/"
TOPIC_STATUS = "hacktor/status/"
TOPIC_QUESTION = "hacktor/quiz/question"
TOPIC_ANSWER = "hacktor/quiz/answer/"
TOPIC_RESULT = "hacktor/quiz/result/"
TOPIC_END = "hacktor/quiz/end"

NOTIFY_MAX = 64          # bytes the watch shows
ANSWER_GRACE_MS = 1000   # accepted after the deadline, for network delay
MIN_REACTION_MS = 150    # nobody reads and taps faster than this
MAX_LATENCY_MS = 1000    # a reported time may be at most this much shorter than what we saw
LETTERS = "ABCD"

class Question:
    def __init__(self, text: str, options: list[str], correct: int, seconds: int):
        self.text = text
        self.options = options
        self.correct = correct
        self.seconds = seconds

def load_questions(path: pathlib.Path, default_seconds: int) -> list[Question]:
    questions: list[Question] = []
    text, options, correct, seconds = None, [], None, default_seconds

    def flush(line_no: int) -> None:
        nonlocal text, options, correct, seconds
        if text is None:
            return
        if not 2 <= len(options) <= 4:
            raise ValueError(f"{path}:{line_no}: '{text}' needs 2 to 4 options")
        if correct is None:
            raise ValueError(f"{path}:{line_no}: '{text}' has no option marked with *")
        questions.append(Question(text, options, correct, seconds))
        text, options, correct, seconds = None, [], None, default_seconds

    line_no = 0
    for line_no, raw in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        line = raw.strip()
        if not line:
            flush(line_no)
            continue
        if line.startswith("#"):
            continue
        key, sep, value = line.partition(":")
        key, value = key.strip(), value.strip()
        if not sep or not value:
            raise ValueError(f"{path}:{line_no}: expected 'Q: ...', 'A: ...' or 'T: ...'")
        starred = key.startswith("*")
        key = key.lstrip("*").upper()
        if key == "Q":
            flush(line_no)
            text = value
        elif key == "T":
            seconds = int(value)
        elif key in LETTERS and len(key) == 1:
            if text is None:
                raise ValueError(f"{path}:{line_no}: option before any 'Q:' line")
            if LETTERS.index(key) != len(options):
                raise ValueError(f"{path}:{line_no}: options must come in order A, B, C, D")
            if starred:
                if correct is not None:
                    raise ValueError(f"{path}:{line_no}: two options marked with *")
                correct = len(options)
            options.append(value)
        else:
            raise ValueError(f"{path}:{line_no}: unknown key '{key}'")
    flush(line_no + 1)
    return questions

class Watch:
    def __init__(self, watch_id: str):
        self.id = watch_id
        self.online = False
        self.step = 0
        self.battery = 0
        self.steps = 0
        self.score = 0
        self.correct = 0

class Hub:
    def __init__(self, args: argparse.Namespace, questions: list[Question]):
        self.args = args
        self.questions = questions
        self.lock = threading.RLock()
        self.watches: dict[str, Watch] = {}
        self.phase = "lobby"       # lobby | question | reveal | end
        self.quiz_running = False
        self.index = -1            # position in self.questions
        self.qid = 0               # unique per question asked, practice included
        self.current: Question | None = None
        self.practice = False
        self.started = 0.0         # time.monotonic() when the question went out
        self.answers: dict[str, tuple[int, int]] = {}   # id -> (choice, reaction_ms)
        self.last_reveal: dict = {}
        self.winner = ""
        self.close_timer: threading.Timer | None = None

        self.client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id="hacktor-hub")
        self.client.on_connect = self.on_connect
        self.client.on_message = self.on_message
        self.client.on_disconnect = self.on_disconnect

    # ------------------------------------------------------------------ MQTT

    def connect(self) -> None:
        self.client.connect(self.args.broker, self.args.port, keepalive=30)
        self.client.loop_start()

    def on_connect(self, client, userdata, flags, reason_code, properties) -> None:
        if reason_code.is_failure:
            log(f"broker refused the connection: {reason_code}")
            return
        log(f"connected to broker {self.args.broker}:{self.args.port}")
        client.subscribe([(TOPIC_STATUS + "+", 0), (TOPIC_ANSWER + "+", 1)])

    def on_disconnect(self, client, userdata, flags, reason_code, properties) -> None:
        log(f"broker connection lost ({reason_code}), reconnecting")

    def on_message(self, client, userdata, msg) -> None:
        payload = msg.payload.decode("ascii", errors="replace").strip()
        if msg.topic.startswith(TOPIC_STATUS):
            self.on_status(msg.topic[len(TOPIC_STATUS):], payload)
        elif msg.topic.startswith(TOPIC_ANSWER):
            self.on_answer(msg.topic[len(TOPIC_ANSWER):], payload)

    def watch(self, watch_id: str) -> Watch:
        if watch_id not in self.watches:
            self.watches[watch_id] = Watch(watch_id)
        return self.watches[watch_id]

    def on_status(self, watch_id: str, payload: str) -> None:
        with self.lock:
            known = watch_id in self.watches
            watch = self.watch(watch_id)
            was_online = watch.online
            if payload == "offline":
                watch.online = False
                if was_online:
                    log(f"- {watch_id} went offline")
                return
            try:
                step, battery, steps = (int(part) for part in payload.split())
            except ValueError:
                log(f"? bad status from {watch_id}: '{payload}'")
                return
            watch.online = True
            watch.step, watch.battery, watch.steps = step, battery, steps
            if not known or not was_online:
                log(f"+ {watch_id} online (step {step}, battery {battery}%)")

    # ------------------------------------------------------------------ time

    def time_loop(self) -> None:
        while True:
            # Publish right after a second boundary, so the watches agree to the second.
            now = time.time()
            time.sleep(1.0 - (now % 1.0) + 0.005)
            now = time.time()
            if int(now) % self.args.time_period == 0:
                offset_min = time.localtime(now).tm_gmtoff // 60
                self.client.publish(TOPIC_TIME, f"{int(now)} {offset_min}")

    # --------------------------------------------------------- notifications

    def notify(self, target: str, text: str) -> None:
        data = text.encode("ascii", errors="replace")[:NOTIFY_MAX]
        self.client.publish(TOPIC_NOTIFY + target, data)
        log(f"notify {target}: {data.decode('ascii')}")

    # ------------------------------------------------------------------ quiz

    def ask(self, question: Question, practice: bool) -> None:
        with self.lock:
            self.cancel_close_timer()
            self.qid += 1
            self.current = question
            self.practice = practice
            self.answers = {}
            self.phase = "question"
            limit_ms = question.seconds * 1000
            self.started = time.monotonic()
            self.client.publish(TOPIC_QUESTION,
                                f"{self.qid} {len(question.options)} {limit_ms}", qos=1)
            self.close_timer = threading.Timer((limit_ms + ANSWER_GRACE_MS) / 1000.0,
                                               self.close_question, args=(self.qid,))
            self.close_timer.daemon = True
            self.close_timer.start()
            label = "practice" if practice else f"question {self.index + 1}/{len(self.questions)}"
            log(f"? {label}: {question.text}  [{question.seconds} s, "
                f"answer {LETTERS[question.correct]}]")

    def on_answer(self, watch_id: str, payload: str) -> None:
        with self.lock:
            elapsed_ms = int((time.monotonic() - self.started) * 1000)
            try:
                qid, choice, reported_ms = (int(part) for part in payload.split())
            except ValueError:
                log(f"? bad answer from {watch_id}: '{payload}'")
                return
            if self.phase != "question" or self.current is None or qid != self.qid:
                log(f"  {watch_id}: answer for question {qid} ignored (not open)")
                return
            limit_ms = self.current.seconds * 1000
            if elapsed_ms > limit_ms + ANSWER_GRACE_MS:
                log(f"  {watch_id}: too late")
                return
            if watch_id in self.answers:
                return  # the first answer counts
            if not 0 <= choice < len(self.current.options):
                log(f"  {watch_id}: choice {choice} does not exist")
                return
            # The watch measures its own reaction time, so the network does not decide
            # the ranking. Trust it only within what we observed ourselves.
            reaction_ms = max(reported_ms, MIN_REACTION_MS, elapsed_ms - MAX_LATENCY_MS)
            reaction_ms = min(reaction_ms, limit_ms)
            if reaction_ms != reported_ms:
                log(f"  {watch_id}: reported {reported_ms} ms, counted as {reaction_ms} ms")
            self.watch(watch_id).online = True
            self.answers[watch_id] = (choice, reaction_ms)

    def close_question(self, qid: int | None = None) -> None:
        with self.lock:
            if self.phase != "question" or self.current is None:
                return
            if qid is not None and qid != self.qid:
                return  # a timer left over from an earlier question
            self.cancel_close_timer()
            question = self.current
            limit_ms = question.seconds * 1000
            earned: dict[str, tuple[bool, int]] = {}
            for watch_id, (choice, reaction_ms) in self.answers.items():
                correct = choice == question.correct
                points = round(500 + 500 * (1 - reaction_ms / limit_ms)) if correct else 0
                earned[watch_id] = (correct, points)
                if not self.practice:
                    watch = self.watch(watch_id)
                    watch.score += points
                    watch.correct += int(correct)

            ranks = self.ranks()
            for watch_id, watch in self.watches.items():
                if not watch.online and watch_id not in earned:
                    continue
                correct, points = earned.get(watch_id, (False, 0))
                self.client.publish(TOPIC_RESULT + watch_id,
                                    f"{self.qid} {int(correct)} {points} {ranks[watch_id]}", qos=1)

            counts = [0] * len(question.options)
            for choice, _ in self.answers.values():
                counts[choice] += 1
            fastest = sorted(((ms, wid) for wid, (choice, ms) in self.answers.items()
                              if choice == question.correct))[:3]
            self.last_reveal = {
                "correct": question.correct,
                "counts": counts,
                "fastest": [{"id": wid, "ms": ms} for ms, wid in fastest],
            }
            self.phase = "reveal"
            right = sum(1 for correct, _ in earned.values() if correct)
            log(f"= {len(self.answers)} answers, {right} correct. "
                f"Enter for the {'board' if self.practice else 'next question'}.")

    def ranks(self) -> dict[str, int]:
        ordered = sorted(self.watches.values(), key=lambda w: (-w.score, w.id))
        ranks: dict[str, int] = {}
        for position, watch in enumerate(ordered, 1):
            # Equal scores share a rank.
            if position > 1 and watch.score == ordered[position - 2].score:
                ranks[watch.id] = ranks[ordered[position - 2].id]
            else:
                ranks[watch.id] = position
        return ranks

    def cancel_close_timer(self) -> None:
        if self.close_timer is not None:
            self.close_timer.cancel()
            self.close_timer = None

    def start_quiz(self) -> None:
        with self.lock:
            if not self.questions:
                log("no questions loaded: pass a questions file on the command line")
                return
            for watch in self.watches.values():
                watch.score = 0
                watch.correct = 0
            self.quiz_running = True
            self.index = -1
            self.winner = ""
            log(f"quiz started: {len(self.questions)} questions")
            self.advance()

    def advance(self) -> None:
        """The Enter key: move the quiz one step forward."""
        with self.lock:
            if self.phase == "question":
                self.close_question()
            elif self.phase == "reveal" and self.practice:
                self.phase = "lobby"
            elif self.quiz_running:
                if self.index + 1 < len(self.questions):
                    self.index += 1
                    self.ask(self.questions[self.index], practice=False)
                else:
                    self.end_quiz()
            else:
                self.phase = "lobby"

    def practice_question(self, options: int, seconds: int) -> None:
        with self.lock:
            if self.quiz_running:
                log("the quiz is running: 'end' it first")
                return
            options = max(2, min(4, options))
            correct = random.randrange(options)
            names = ["red", "blue", "amber", "green"]
            question = Question(
                f"Practice round: tap {names[correct].upper()} ({LETTERS[correct]})",
                [names[i].capitalize() for i in range(options)], correct, seconds)
            self.ask(question, practice=True)

    def end_quiz(self) -> None:
        with self.lock:
            if self.phase == "question":
                self.close_question()
            ordered = sorted(self.watches.values(), key=lambda w: (-w.score, w.id))
            self.winner = ordered[0].id if ordered and ordered[0].score > 0 else ""
            self.quiz_running = False
            self.phase = "end"
            self.client.publish(TOPIC_END, self.winner or "nobody", qos=1)
            log(f"quiz over. Winner: {self.winner or 'nobody'}")
            for position, watch in enumerate(ordered[:10], 1):
                log(f"  {position:2}. {watch.id:<12} {watch.score:6} points, "
                    f"{watch.correct} correct")

    # ------------------------------------------------------------- projector

    def state(self) -> dict:
        with self.lock:
            ranks = self.ranks()
            watches = [{
                "id": w.id, "online": w.online, "step": w.step, "battery": w.battery,
                "steps": w.steps, "score": w.score, "correct": w.correct, "rank": ranks[w.id],
            } for w in sorted(self.watches.values(), key=lambda w: w.id)]
            state: dict = {
                "phase": self.phase,
                "quiz_running": self.quiz_running,
                "broker": f"{self.args.broker}:{self.args.port}",
                "clock": time.strftime("%H:%M:%S"),
                "watches": watches,
                "winner": self.winner,
            }
            if self.current is not None and self.phase in ("question", "reveal"):
                limit_ms = self.current.seconds * 1000
                elapsed_ms = int((time.monotonic() - self.started) * 1000)
                state["question"] = {
                    "number": self.index + 1,
                    "total": len(self.questions),
                    "practice": self.practice,
                    "text": self.current.text,
                    "options": self.current.options,
                    "limit_ms": limit_ms,
                    "left_ms": max(limit_ms - elapsed_ms, 0) if self.phase == "question" else 0,
                    "answered": len(self.answers),
                    "online": sum(1 for w in self.watches.values() if w.online),
                }
            if self.phase == "reveal":
                state["reveal"] = self.last_reveal
            return state

def log(text: str) -> None:
    print(f"[{time.strftime('%H:%M:%S')}] {text}", flush=True)

class ProjectorServer(http.server.ThreadingHTTPServer):
    daemon_threads = True

    def server_bind(self) -> None:
        # The stock HTTPServer looks up its own host name here. On a LAN without
        # DNS that lookup can hang for half a minute, so skip it.
        socketserver.TCPServer.server_bind(self)
        self.server_name = "localhost"
        self.server_port = self.server_address[1]

def make_http_handler(hub: Hub, page: pathlib.Path):
    class Handler(http.server.BaseHTTPRequestHandler):
        def do_GET(self) -> None:
            if self.path.startswith("/state"):
                body = json.dumps(hub.state()).encode("utf-8")
                content_type = "application/json"
            elif self.path in ("/", "/index.html"):
                body = page.read_bytes()
                content_type = "text/html; charset=utf-8"
            else:
                self.send_error(404)
                return
            self.send_response(200)
            self.send_header("Content-Type", content_type)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, fmt, *args) -> None:
            pass  # keep the terminal for the quiz log

    return Handler

def command_loop(hub: Hub) -> None:
    for raw in sys.stdin:
        line = raw.strip()
        word, _, rest = line.partition(" ")
        rest = rest.strip()
        if line == "":
            hub.advance()
        elif word == "n" and rest.startswith("@"):
            target, _, text = rest[1:].partition(" ")
            if target and text.strip():
                hub.notify(target, text.strip())
            else:
                log("usage: n @<id> <text>")
        elif word == "n" and rest:
            hub.notify("all", rest)
        elif word == "test":
            numbers = [int(part) for part in rest.split() if part.isdigit()]
            hub.practice_question(numbers[0] if numbers else 4,
                                  numbers[1] if len(numbers) > 1 else 10)
        elif word == "start":
            hub.start_quiz()
        elif word == "end":
            hub.end_quiz()
        elif word == "lobby":
            with hub.lock:
                hub.cancel_close_timer()
                hub.quiz_running = False
                hub.phase = "lobby"
        elif word in ("q", "quit", "exit"):
            return
        else:
            log("commands: n <text> | n @<id> <text> | test [n] [sec] | start | <Enter> | "
                "end | lobby | q")

def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("questions", nargs="?", type=pathlib.Path,
                        help="questions file (see questions.example.txt)")
    parser.add_argument("--broker", default="localhost", help="MQTT broker host")
    parser.add_argument("--port", type=int, default=1883, help="MQTT broker port")
    parser.add_argument("--http", type=int, default=8000, help="port of the projector page")
    parser.add_argument("--seconds", type=int, default=20,
                        help="time limit for questions without a T: line")
    parser.add_argument("--time-period", type=int, default=5,
                        help="publish hacktor/time every this many seconds")
    args = parser.parse_args()

    questions: list[Question] = []
    if args.questions is not None:
        try:
            questions = load_questions(args.questions, args.seconds)
        except (OSError, ValueError) as error:
            print(error, file=sys.stderr)
            return 1

    hub = Hub(args, questions)
    try:
        hub.connect()
    except OSError as error:
        print(f"cannot reach the broker at {args.broker}:{args.port}: {error}", file=sys.stderr)
        return 1

    page = pathlib.Path(__file__).with_name("projector.html")
    server = ProjectorServer(("0.0.0.0", args.http), make_http_handler(hub, page))
    threading.Thread(target=server.serve_forever, daemon=True).start()
    threading.Thread(target=hub.time_loop, daemon=True).start()

    log(f"{len(questions)} questions loaded. Projector page: http://localhost:{args.http}")
    log("commands: n <text> | n @<id> <text> | test [n] [sec] | start | <Enter> | end | lobby | q")
    try:
        command_loop(hub)
    except KeyboardInterrupt:
        pass
    hub.client.loop_stop()
    return 0

if __name__ == "__main__":
    sys.exit(main())
