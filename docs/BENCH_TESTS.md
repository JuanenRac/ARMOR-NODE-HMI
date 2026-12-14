# Bench tests

The software of these checks is done and tested on a computer; what is left needs a real board, a real phone or the CM5. Nothing here has been run on hardware yet.

## Touch panel

| Check | Connect | Run | Expected |
|---|---|---|---|
| Acknowledging with a PIN | the real screen and a server with a panel account that has a PIN | touch "Acknowledge all": the keypad opens; type a wrong PIN, then the right one, then the duress PIN; then set `controls.ack` to `confirm` and to `off` and touch again | a wrong PIN says so in the footer and acknowledges nothing; the right one says "sending" and then "confirmed" and a critical alarm stops being escalated; the duress PIN acknowledges but the server keeps escalating; `confirm` asks a yes or a no and the server takes the order as unverified; `off` sends at once; the keypad closes by itself after 30 seconds and when the screen sleeps |
| End of speech | the audio board and the speech service | turn `voice.end_of_speech` on; ask a short question and then stay quiet; ask a question with pauses of a second; stay quiet from the start; do it again with a fan or music on | the recording ends about the quiet time after the last word, not in the pauses between words; with nobody speaking nothing is sent and the screen says so; with noise the level of the room is measured at the start, and a room louder than the voice needs `voice.level_percent` and `voice.min_level` adjusted (the numbers of the room and the verdict come from `core/speech_end.hpp`) |
| Cancelled voice answer | the audio board | cancel a voice answer half way and speak again | no leftover audio and no blocking |
| Alarm tones by origin | the audio board and a server with a spoken sentence and an uploaded sound for two origins | set `audio.tone_by_source` to the notice tone, the alarm tone, the siren, `spoken` and `custom` for one origin each, raise one alarm of each origin, then stop the server and raise a `spoken` one again | each origin sounds what it is set to; with the server stopped the usual tone of the alarm plays instead of silence; a siren is never replaced by the audio of a lesser alarm |
| Siren and voice together | the audio board | sound the siren while the assistant speaks | the audio does not block the screen loop |
| Log-in on the screen | the screen | sign in | the interface does not freeze during the password derivation |
| Memory after a day | the screen | leave the panel open for 24 hours and read the free internal memory | no fragmentation (the minimum free does not fall below 70 % of the first reading) |
| Graphics memory | the build | read the generated `sdkconfig` | `CONFIG_LV_USE_CUSTOM_MALLOC` and `LV_MEM_SIZE` are what the build guide says |
| Settings PIN | the screen | make the PIN after signing in as administrator, leave and come back, wait past the chosen time, type a wrong PIN three times, restart | asked once per session; the lock lasts and survives the restart |
| Sound and microphone test | the screen | Settings, Screen and sound: sound test, microphone test, speak, stop | the tone is heard, the bar follows the voice, no restart or stack warning |
| Panel battery | the screen with its cell and a meter | turn `power.enabled` on and compare the voltage on GPIO53 | the charge shown agrees with the cell; calibration corrects it |
| microSD with the radio | the screen on Wi-Fi with a card | turn `card.enabled` on, save and apply the settings, pull the card out and in | the Wi-Fi link does not drop; the card is found again when asked |
| Update from the card | the screen and a signed image on a card | Settings, Updates, install it; try one of another board and an unsigned one | only the right signed image is installed |
| Audio and touch | the board | read the four-slot audio and the GT911 address | both match the board |
| Network page of the screen | the board and two Wi-Fi networks | give a wrong fixed address from the web page and restart; on the panel touch *Network*, sign in, choose the automatic address, save; then search, join the other network typing its password, save; type a wrong password for it and correct it again from the screen | the panel comes back each time with no web page and no BOOT button; the search lists the networks also while a wrong one is being joined; the keyboard is usable on the real touch panel; the page closes after three minutes |
| Voice upload | the board, and the speech service directly | speak to the panel | the new multipart format is used; if it fails the panel returns to the old one and remembers it for 10 minutes |

## Checks every node needs on a real board

Connect the board by USB, open the console at 115200 baud and note the result of each line (OK or FAIL, with the log).

| Check | Connect | Run | Expected |
|---|---|---|---|
| Bluetooth session isolation | the node and a phone with the app | connect and disconnect over Bluetooth 50 times in a row (open "Set up a node", close it) | no restart (the uptime in the node state never drops); the next session never receives an answer meant for the previous one |
| Settings survive an update | a node with the previous firmware | save settings, then update over the air to a firmware that adds a field or makes a value invalid | it starts, keeps the valid settings, drops only the bad field and says so in the log; it does not fall back to factory settings |
| Update for another board | a node of one board (for example Ethernet) | upload through the web panel the image of the other board of the same project | today the manual upload only compares the project name and accepts it; the update from GitHub must refuse it. After the change both must refuse with 422 |
| Backup broker | a node with two brokers configured | stop the main broker while the backup one is active, then bring it back | no lost readings, no 30 s without data every 30 minutes, and the node returns to the main broker |
| Router that does not answer ping | a node behind such a router | leave it running 10 minutes | the network watchdog does not disconnect the Wi-Fi |
| Network scan on Ethernet + access point | an Ethernet board in the Ethernet + access point mode | start a scan from the panel | the log shows the empty station is not reconnected and the Ethernet link does not drop |
| Log in a small task | any board | write logs in a loop from a task with a 3 KiB stack (panel, Log) | no stack overflow (high-water mark above 512 bytes) |
| Pins during a scan | a pulse generator on a spare pin | pulse the pin while the network scan runs | no blocking and no watchdog restart |
| Set-up from the browser | a new board and ESP Web Tools | install and give the Wi-Fi credentials | the page says "provisioned" only after the node joined the network and shows the panel address; with a wrong password it says it could not connect after 45 s |
| Session MAC | a wired board | open `/api/v1/session` | the MAC is the one printed with the set-up code on the console |
| Sealed secrets | a node with the option | turn `security.seal_secrets` on and restart | the secrets keep working; without eFuses the key stays in the same flash, which the panel says plainly |
