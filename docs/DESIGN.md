# ARMOR-NODE-HMI - design

ARMOR-NODE-HMI is the touch panel of an A.R.M.O.R. installation: a 7-inch screen on a wall that shows the state of the system, lets a person arm, disarm and acknowledge from there, and
is the place where the voice assistant will live. It is two things at once, and the design keeps them apart:

1. **A node of the family.** Like ARMOR-NODE-RADAR, ARMOR-NODE-SOLAR and ARMOR-NODE-ELECTRICAL it keeps its settings and its users in flash, joins the Wi-Fi, has its own web page for the
   settings, can be set up from a phone over Bluetooth, can be updated from its page (with a roll-back if the new firmware does not come up) and tells ARMOR-SERVER that it
   exists. All of that is `ARMOR-COMMON/firmware_base`, synchronised into this repository (`python ../ARMOR-COMMON/tools/sync_firmware_base.py check`).
2. **A client of ARMOR-SERVER**, like the Android app and Studio. It signs in with a user an administrator made for it and asks the server what it needs to draw.

The panel decides nothing. What it shows is what the server says; arming and disarming are the person's, confirmed on the screen, and the server's (it authenticates and authorises
every order exactly as it does for the Android app).

Disarming asks for a PIN on the screen. It is the PIN of the panel's own account on the server (an administrator sets it in Studio, Configuration > Users); the server checks it, locks the account after three wrong ones and, if the duress PIN is typed, disarms while it raises a critical alarm in silence. The digits are drawn as dots and wiped from memory once sent.

## What is tested where

| Part | Where | How |
| --- | --- | --- |
| The settings (`core/hmi_config.hpp`) | the computer | `tests/test_config.cpp`: defaults, the link to the server, the screen, the voice, the stored document, passwords that never leave |
| What the panel knows of the server (`core/server_view.hpp`) | the computer | `tests/test_view.cpp`: the summary, the state of the link, when data is stale, what is new, the colour of the screen, the night brightness |
| The voice conversation (`core/voice_session.hpp`, `core/voice_answer.hpp`) | the computer | `tests/test_voice.cpp`: the order of the steps, the time limits, what a touch does, the answer of the service with its long audio |
| The pins of the board (`core/board_s3.hpp`) | the computer | `tests/test_board.cpp` and a `static_assert`: no two functions share a GPIO and none is a pin the chip keeps |
| The words of the screen (`core/screen_text.hpp`) | the computer | `tests/test_board.cpp`: every row in eight languages; `tests/check_font_glyphs.py`: every character the screen can draw has its glyph in the font of its language |
| The web page (`panel/`) | a real browser | `node tools/panel_browser_test.mjs` against `tools/panel_mock.mjs`: every page in eight languages |
| The firmware (`main/`) | **boots on a real board** | it has built with ESP-IDF 5.5.5 (`tools/build_node.sh generic`, or `idf.py` on the machine; the continuous integration does not build it); the screen, the touch, the sound and the voice are not confirmed |

## The link to the server

```
panel                                     ARMOR-SERVER
  | POST /api/v1/studio/session {user, password}        -> 201 + cookie
  | GET  /api/v1/panel/summary  (every poll_s seconds)  -> {mode, nodes{online,total}, alarms{active, unacknowledged, items[<=6]}}
  | WS   /api/v1/panel/events   (the same summary when it changes, and at least every heartbeat_ms)  -> {type:"summary", heartbeat_ms, summary:{...}}
  | POST /api/v1/mode {"mode":"armed"|"disarmed","pin":"..."}  (after the person confirms on the screen; a disarm carries the PIN typed on the keypad, which the server checks)
  | POST /api/v1/alarms/acknowledge {"pin":"..."}        (the button "Acknowledge all": after the keypad, by default; see below)
```

`GET /api/v1/panel/summary` was added for small screens (ARMOR-SERVER 0.3.7): a few hundred bytes whatever the installation holds, with the alarms nobody has acknowledged first.
**The live channel.** With `server.live_events` on (the default) the panel opens a WebSocket at `/api/v1/panel/events` with the same session cookie and the same trust as its requests (the fingerprint, the pinned certificate or the usual authorities for `wss://`). The server sends the summary when the socket opens, whenever something in it changes, and again every few seconds (`heartbeat_ms` in the frame says how often), and nothing else: the channel is read-only and carries no more than the panel could ask for. While frames arrive the panel does not ask; when they do not (the channel has not connected yet, the server is older and has none, the connection dropped, the frames stopped for three heartbeats) it asks every `poll_s` seconds as always, and tries the socket again after a wait that grows from five seconds to five minutes. The summary counts as stale after three heartbeats without news while listening, and after four polls while asking. An administrator turns the channel off on the server (`panel.live_events`): the socket is closed with the code 4403 and the panel does not try it again for ten minutes; a close with 4401 means the login ended and the panel signs in again. The decisions are in `core/panel_feed.hpp`; `main/server_link.cpp` only opens the socket and passes on what happens to it.

**Acknowledging.** Anyone who can touch the panel can acknowledge, and acknowledging a critical alarm stops the server from going on warning people, so the panel asks first. `controls.ack` chooses what: `pin` (the default) opens the keypad of the disarm and sends the PIN of the panel's account with the order, `{"pin": "..."}`, which the server checks under the same lockout as a disarm (a wrong PIN is refused with 403 `wrong_pin` and nothing is acknowledged, too many answer 429 `pin_locked`, the right one counts as a person standing there and the escalation of a critical alarm stops, and the duress PIN acknowledges without that); `confirm` asks a yes or a no and sends `{}`, which the server takes as an unverified acknowledgement; `off` sends at once, as the panel always did. The rules are in `core/ack_flow.hpp` and the same function says what any answer to an order means (`order_error`), for this order and for arming and disarming; `tests/test_ack_flow.cpp` also compares the order with the OpenAPI of ARMOR-COMMON and the route of ARMOR-SERVER when they are next to this repository. The screen is the same question that arming and disarming use (`main/ui.cpp`); nothing of it has been seen on the real screen.

**The check before arming (`controls.preflight`, off by default).** When the person presses Arm, the panel asks the server for `GET /api/v1/preflight` and the confirmation shows what it found: the findings that block first (a node that does not answer, a silent alarm panel, an open zone, a door or window that is open, an alarm nobody has seen), then the warnings, five lines at most and "and more" after them. The button says "Arm anyway" while something is found. The check informs and never stops the person: if the server does not answer within eight seconds, refuses this account (the server's option `panel.preflight` is off) or sends something else, the confirmation is the old one and the panel arms exactly as before. The words are in the eight languages (`pf_*`).

**The countdown of the delays (`controls.countdown_beeps`, off by default for the beeps).** When the summary carries `delay` (the exit delay after arming, or the entry delay of a door that opened while armed), a bar over the screen says "Leave the house" or "Disarm now" with the seconds left, counted on the panel's own clock between two summaries; with the setting on it beeps once a second, twice a second in the last five. A summary without a countdown ends it at once.

**The Wi-Fi coverage icon and the refresh icon of the header.** Left of the clock the header shows four bars for the signal of the Wi-Fi network (levels of -85, -75, -67 and -55 dBm; a bar is lost only when the signal is more than 3 dB under its level, so an icon on the line between two levels does not flicker; green from two bars, amber with one or none) and a mark beside them so that nothing is told by colour alone: a grey cross when no Wi-Fi network is set up, a red cross when the panel is not joined to it, a warning triangle when it is joined but the server does not answer; with the cable carrying the traffic the bars are replaced by a green "LAN". The signal is the mean of the last four readings (three seconds apart), a reading that fails is replaced by the last good one for 15 seconds while the network still has its address, and a network that is lost is shown at once (`core/wifi_smooth.hpp`, `core/wifi_cover.hpp`). The refresh icon to its left (only while a server is set up) asks the link for a turn now, without the growing pause between turns: blue arrows while it tries, a green tick when the server answered or a red cross when it did not (shown 4 seconds; a try that has not come out after 25 seconds counts as failed), then back to rest (`core/manual_retry.hpp`). The About page also lists the network name and the signal in dBm. The thresholds and the times are constants of `core/` for now, not settings. Tried in the screen simulator and on a computer only, not on a board.

**The camera picture (`camera.enabled`, off by default).** With `camera.id` set to the id of a camera in Studio, a Camera button opens its picture over the screen; while it is open the link asks the server for `GET /api/v1/cameras/{id}/snapshot` every `camera.refresh_s` seconds (2 to 60; a failure waits longer, up to a minute) and keeps only the latest, which is freed when it is closed. The panel accepts a baseline JPEG of at most 1 MiB and 640 x 480 pixels and says "No picture" otherwise. The server must allow it (its option `panel.camera_view`, off by default). The decoding uses the small JPEG decoder of LVGL (`CONFIG_LV_USE_TJPGD`); it has been tried on a computer only, not on the screen.

**The battery of the panel (`power.enabled`, off by default).** The board has no fuel gauge: with the setting on, the voltage of the cell is read on GPIO53 through a 68 k / 100 k divider (`power.calibration`, in thousandths, corrects it), the charge is estimated from a discharge curve (`power.curve`, `power.capacity_mah`, `core/battery_level.hpp`), drawn under the clock, and a charge at or below `power.low_percent` is shown in red and logged. Whether the mains is there cannot be told on this board. Nothing of it has run on a board.

**The record of events (`storage.enabled`, off by default).** The events above are written, one line each (`<unix seconds> <code> <detail>`), to files of the flash partition `storage` (`events.log`, `events.1`, ...) that rotate: `storage.max_kb` each (16 to 4096, 256 by default), `storage.keep` of them (2 to 10, 4 by default), and nothing is written when the partition has less than 64 KiB free. An administrator downloads it from the panel page (`GET /api/v1/events-log`, 404 `events_log_off` while it is off). The first mount formats the partition, which can take a while.

**The microSD card (`card.enabled`, off by default).** Mounted on SDMMC slot 0 by a task of its own that looks a few times after the start and then only when it is asked for, because the radio chip is on slot 1 of the same controller (`core/sd_plan.hpp`, `main/sdmmc_share.c`). It holds the copy of the settings and firmware images; nothing on it is run. Not verified on a board.

**The Settings menu of the screen.** One button of the main screen opens it, behind a PIN of 4 to 10 digits that is asked once and then stays good for 1, 5 or 60 minutes (`controls.pin_unlock_min`) or until the screen sleeps. The PIN is first chosen (and chosen again when forgotten) after an administrator of the panel signs in. Only a salted PBKDF2 hash and the count of wrong tries are stored; by default three wrong tries lock for one minute, each next lock doubling up to fifteen minutes; the tries (3 to 10, `controls.pin_attempts`), the first lock (10 to 3600 s, `controls.pin_lock_s`) and the longest (up to 86400 s, never below the first, `controls.pin_lock_max_s`) are settings of the web page, and the count survives a restart (`core/settings_pin.hpp`). The sections are on the left (`main/settings_ui.cpp`); what is changed is saved through the same checks as the web page. It closes after two minutes without a touch, when the screen sleeps and while an exit or entry countdown runs. The microphone test of the *Screen and sound* section keeps only the peak of the levels (nothing is recorded) and, when it is stopped, says whether the microphone heard nothing, a sound or too much; the two limits are settings (`audio.mic_silent_level`, 0 to 30, default 3, and `audio.mic_loud_level`, 50 to 100, default 90; `core/audio_test.hpp`), also in the *Sound* page of the web panel.

**The public address of the server (`server.public`, off by default).** The house address is always tried first; the public one, always HTTPS, is used when it does not answer, and through it the panel only reads: it sends no order (`core/server_route.hpp`).

**Updates from the server and from the card.** Besides GitHub and the upload of the web page, the screen can take an image from the ARMOR server (`GET /api/v1/panel/firmware?type=hmi`, only when the server offers images for this kind of panel) or from the card (`<image>.bin` with its `<image>.bin.sig2`), with the same checks of signature and board as any update (`core/local_update.hpp`).

**The copy of the settings.** A file (downloaded from the web page or written to the card as `armor-settings.json`) without any password, or, with `card.passwords` on and a passphrase of 10 characters or more, with the passwords, encrypted with PBKDF2 and ChaCha20-Poly1305. Over the web a passphrase needs HTTPS. Applying a file never turns on changes from the web or switches a protection off (`core/config_backup.hpp`). A file that moves the server without bringing its password turns the link off: the password is typed again.

**Refused orders and alarms.** When the server refuses to arm because no zones are assigned, the screen says so and asks whether to arm anyway. An alarm sound cuts the voice assistant's recording or answer.

The panel never asks for the whole state: a 64 KB limit of its JSON reader would make a large installation impossible to read.

The state of the link is a small machine (`LinkTracker`): *not set up*, *no network*, *connecting*, *online*, *stale* (four polls without an answer: what is on the screen is old, and
the button to arm or disarm is disabled so that nobody acts on old news; the same goes when there is no network or the login was refused, which show what the panel knew, dimmed, and give no orders) and *denied* (the server refused the login twice in a row, or answered 403: someone has to fix the user in the
settings). After a failure the panel waits longer each time (up to a minute), so that a server that is down is not asked every three seconds.

The panel also publishes `armor/node/<id>/health` (with `"kind":"panel"`, so the server keeps it apart from the radars: it is listed in the services as a wall panel, it does not count as a radar node and its silence is not a node down) and, now and then, `armor/node/<id>/info` (its name, firmware and the address of its page) over MQTT, so that Studio lists it with a
link to its web page like any other node.

## The screen

800 by 480, drawn with LVGL 9: the mode of the system in the colour of the worst alarm nobody has seen, a large button to arm or disarm (with a question first), the number of nodes
online, the alarms (the unseen first, six at most) with a button to acknowledge them all, the microphone and a line at the bottom that says what is wrong (no server in the settings,
the server not answering, or how to set the panel up). The *Web* button holds the switches of the web access (`core/web_access.hpp`), and on a panel with no user it is *Create account*. The night hours dim it, a period without a touch puts it to sleep, and a touch or a new alarm wakes it; a new alarm also plays a
tone. The words are in eight languages (`core/screen_text.hpp`); Japanese and Chinese are drawn with fonts generated for exactly the characters the texts use (see [FONTS](FONTS.md)).

## What is not here

The wake word ("armor"), a view of the cameras on the screen, and a first power-up of the firmware. See
[VOICE](VOICE.md) and [HARDWARE](HARDWARE.md).

## Internal and external memory

The internal memory is what the radio, the cable, the transfers to the panel and every flash write need. Out of it: every allocation above 128 bytes, the memory and draw buffers of LVGL, the frame buffer, TLS, Wi-Fi and lwIP where they can, the settings copies, the sign-in throttles, the ring of the log and the stacks of the tasks made with `memory::start_task` (`main/psram_mem.hpp` says which task may).

What stays, and why: the stacks of the tasks that save settings, write or read the flash (the external RAM cannot be read while the flash is busy), run an interrupt or hand buffers to a driver; DMA buffers; interrupt data; the kernel's objects; the `.data` that cannot move. Putting `.bss` outside needs a setting that makes a board whose external RAM does not answer stop at the start, so it stays off. Each build writes a size report and fails above 48 KB of static data in the internal memory. The `memory:` line of the log gives the figures of a board; the gain of these changes has not been measured on one.
