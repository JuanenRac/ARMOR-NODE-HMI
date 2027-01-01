#!/usr/bin/env python3
"""Source checks of what only runs on the board or in a browser: an alarm cuts the microphone, the card is not listed during an install, the volume applies at once and the page says when it is old."""
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]


def read(*parts):
    return ROOT.joinpath(*parts).read_text(encoding="utf-8")


failures = []


def check(condition, message):
    if not condition:
        failures.append(message)


AUDIO, VOICE, UI = read("main", "audio.cpp"), read("main", "voice.cpp"), read("main", "settings_ui.cpp")
APP, API, PAGE = read("main", "app_main.cpp"), read("main", "api_shared.cpp"), read("panel", "app.js")
record = AUDIO[AUDIO.index("std::size_t record("):AUDIO.index("void play(const")]
check("g_urgent.load() == urgent_before" in record, "a recording must let go of the line when an alarm sounds")
check("audio::urgent_count() != urgent_before" in VOICE, "the conversation must end when an alarm cut it")
check("finish_listening(" in VOICE, "a recording that ends by its time limit must be sent")
build = UI[UI.index("void build_updates()"):UI.index("void build_content()")]
check(build.index("github_update::progress()") < build.index("card_images()"), "the card must not be listed while an update is installing")
check("audio::set_volume(volume)" in APP, "a saved volume must apply without a restart")
check("a->display = b->display;" in API, "the screen's settings must not ask for a restart")
check("S.misses >= 2" in PAGE, "the web page must say when what it shows is old")

for failure in failures:
    print("FAIL", failure)
print("screen sources:", "OK" if not failures else f"{len(failures)} failure(s)")
sys.exit(1 if failures else 0)
