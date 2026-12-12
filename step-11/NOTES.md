# Step 11: my notes

The official `README.md` in this folder describes the workshop firmware; this file describes what I changed in
step 11. Every command and its full output is in the journal:
[setup-log §24](https://github.com/costinEEST/smartwatch-with-zephyr/blob/main/.claude/skills/hacktor-watch-mentor/references/setup-log.md#24-workshop-day-step-by-step-2026-12-12),
"Step 11", points 1-4.

## Start: two things lost in `main.c`

The organisers added `src/quiz.c`/`quiz.h` and put their own answers to TODOs 10.2-10.5 in `src/main.c`. Where
their lines won, two things of mine went with them:

- **The read receipt** (step 10 bonus): `on_popup_tap()` and the `notify_set_tap_handler(on_popup_tap)` line.
  What stayed, `reply_topic`, built without a warning and did nothing. Only `diff` against my step 10 showed it.
- **The long alert** for a notification: theirs is `HAPTIC_DOUBLE_CLICK`, which is the quiz's "right answer" buzz.

Both put back. Their `on_time()` replaced mine; it also refuses a time of 0 or less, so I kept theirs.

## TODOs 11.1-11.2 (`src/quiz.c`)

- **11.1** (`on_question()`): `sscanf()` must read all three numbers; 2-4 options and 1-120 s, or the question is
  refused and logged.
- **11.2** (`panel_pressed_cb()`): right half +1, bottom half +2, so A 0, B 1, C 2, D 3. A tap on a quadrant that
  isn't offered is ignored. The answer `"<qid> <choice> <reaction_ms>"` goes out on `hacktor/quiz/answer/<id>`
  with QoS 1, and a `printk()` (mine) shows it on the console.

## On the watch

No compiler warnings, flash 1082524 B. `screenshots/step11_quiz4.png` and `step11_quiz2.png`: the quadrants from
the shell's `quiz 4 20` and `quiz 2 20`.

Taps: `answered D in 3355 ms`, `answered B in 3729 ms`, and in a second run `answered B in 4628 ms` with the black
half of a 2-option question ignored. A subscriber on my laptop received `0 3 3355` and `0 1 4628` from the broker.
(It missed the first B: my subscriber promised a 30 s keep-alive and sent nothing, so the broker closed it.)

11.1 is tested only by the instructor's real quiz: a question from my laptop would go to every watch in the room.

## Accessibility decisions

- Letters on the quadrants, so colour is never the only cue; the projector shows the same letters.
- An answer is confirmed by a click and by the other quadrants fading.
- A notification keeps the long alert, so it doesn't feel like a right answer.
- Noted, not changed: the white letter on amber C has the weakest contrast.
