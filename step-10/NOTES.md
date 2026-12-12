# Step 10: my notes

The official `README.md` in this folder describes the workshop firmware; this file describes what I changed in
step 10. Every command and its full output is in the journal:
[setup-log §24](https://github.com/costinEEST/smartwatch-with-zephyr/blob/main/.claude/skills/hacktor-watch-mentor/references/setup-log.md#24-workshop-day-step-by-step-2026-12-12),
"Step 10", points 1-6.

## Start: the biggest merge so far

The organisers changed six of the files I had touched. `step.py`'s messages were all right:

- NOTE, `app.overlay`, `prj.conf`, `haptic.c`: only my TODO 9.x solutions, replaced. Harmless.
- NOTE, `CMakeLists.txt`: my `src/chime.c` line (step 9 bonus) was gone.
- WARNING, `main.c`: the `chime_init()` call and the `steps_reset` and `wake_threshold` commands (steps 7-8) gone.
- WARNING, `watchface.c`: `show_distance()`, the distance label and `blink_timer_cb()` gone, their calls still there.

I put each piece back, copied from `step-09`. New in this step: Wi-Fi, the network stack and MQTT (`prj.conf`,
`app.overlay`), `src/net.c` (Wi-Fi and MQTT on their own thread; incoming messages are handed to the UI thread) and
`src/notify.c` (the popup).

## TODOs 10.1-10.5

- **10.1** (`local.conf`, not in git): the watch id (`costi`: no sticker on my watch, and only lowercase letters and
  digits are accepted), the open network `UPB-Guest`, and the broker's address.
- **10.2** (`on_time()`): two numbers with `strtoll()` and `strtol()`; a payload that isn't two numbers leaves the
  clock alone.
- **10.3** (`on_notify()`): the popup, the long alert vibration (different from the boot click and the hourly
  chime), and the display kept on.
- **10.4-10.5**: subscribe to `hacktor/time`, `hacktor/notify/all` and `hacktor/notify/<id>`, and start the network.

On the watch: `Wi-Fi up` 3-10 s after boot, `MQTT connected`, my id on the projector, the clock "from the network",
the Wi-Fi icon lit (`screenshots/step10_face.png`), the popup from the console (`screenshots/step10_notify.png`),
and a message sent from my laptop showed the popup and buzzed.

RAM: 86.5 % used, almost double step 9: the Wi-Fi buffers.

## Bonus

- **A message from the laptop:** `tools/mqtt_bytes.py` (mine, standard library only) prints the bytes of an MQTT
  CONNECT and PUBLISH, and `nc` sends them. Not Python's own socket: on this Mac it got `No route to host`, most
  likely macOS's Local Network privacy setting; the system's `nc` is allowed.

  ```bash
  python3 -I tools/mqtt_bytes.py hacktor/notify/<id> "Hello" <id>-laptop | nc -w 2 <broker> 1883
  ```

  I sent only to my own watch: `all` would buzz every watch in the room, a neighbour's needs their OK.
- **A read receipt:** tapping the popup publishes `seen: <text>` on `hacktor/reply/<id>`.
  `notify_set_tap_handler()` in `notify.c`, `on_popup_tap()` in `main.c`. Tested with a subscriber on the laptop: it
  received `seen: Tap me please`.

## Accessibility decisions

- A notification vibrates with the long alert, so it feels different from the boot click and the hourly chime.
- The read receipt tells the sender a message was seen.
- Noted, not changed: texts over 24 characters are shown in 14 px.

## On the watch

No compiler warnings. Flash 1035984 B with the TODOs, 1036016 B with the bonus.
