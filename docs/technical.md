# Technical notes

For setting it up and using it, see the [README](../README.md).

## How the volume is kept safe

- **Volume safety:** the amp's own Volume Up command keeps raising the volume until it is told to stop, so this project never
  sends it. Tapping or holding −/+ sends single "go to volume" steps, so if the browser, WiFi, ESP32 or serial cable fails, the
  volume stays where it is. One hold raises it by at most 30 steps. `VOLUME_LIMIT` in `config.h` caps every volume command, and pulls the amp back down if it reports a level
  above the limit: first a step down to see where it really is, then to the limit if it is still above it. It is set to 60 of 96;
  use 96 for no limit. The ESP32 can only react to what the amp reports, so someone at the amp or with the IR remote can go above
  the limit for a moment, and an ESP32 that is off or unplugged can't limit anything. An input that is set to **FIXED INP** in the amp's
  menu has a fixed level: neither the volume controls nor the limit work there.
- **Old volume levels are not trusted:** when the amp stops answering, for example because the cable is out, the ESP32 forgets the
  volume. A step or drag is worked out at the moment it is sent, from the last level the amp reported. If that report is more than
  half a second old, the ESP32 asks first, with a Volume Stop. If the answer has no level, the last report counts. If there is no
  answer, nothing changes until the amp reports a level. The slider only works when the current level is certain, and a change that
  starts from an outdated level is refused. What remains is turning the knob in the split second in which the
  report of it or a command is still on its way. The ESP32 can also be busy for some seconds, for example when a phone disappears
  while it is loading the page. It then does nothing, so the volume stays where it is, but the limit works later than usual.
- **Unmuting** waits until a volume change that you asked for just before is confirmed. If that change fails while it is
  waiting, the amp stays muted and you have to press Mute again. While **−** is held down, it waits until that is released.
- **Muting** goes first: the volume is not raised while a command to mute is still waiting to be sent.
- **Unknown volume:** until the amp has reported its volume the slider is disabled, and −/+ only work with an amp that answers Volume Stop with its
  level. Otherwise someone has to turn the knob first.
- **− and + while muted** also unmute, and go on from the volume that the amp had. If that volume isn't known, it stays muted.
- In the Serial Monitor you can type raw frames such as `#1,13,20` to send them to the amp. Volume Up and Down (`#1,14,` and `#1,15,`) are blocked and
  `#1,13` obeys `VOLUME_LIMIT`, the same as in the web UI.

## HTTP API

The UI uses a small API that you can also call from scripts, Home Assistant `rest_command`, Node-RED and so on.

- `GET /api/state`: JSON with all known state (`-1` = unknown)
- `POST /api/cmd` (form fields). A missing or out-of-range `v` is refused:

| `c` | Other fields | Action |
|---|---|---|
| `power` | `v=0/1` | Standby / on |
| `mute` | `v=0/1` | Mute off / on |
| `volume` | `v=0..96`, optional `was` | Go to volume (capped at `VOLUME_LIMIT`). With `was`, the level you are changing from, it is refused (409) if the volume is no longer that |
| `volstep` | `v=+1/-1` | Step volume |
| `volup` / `voldown` / `volhold` / `volstop` | optional `id` | Keep stepping (needs `volhold` every < 0.7 s, at most 30 steps up). Use a new number as `id` for every hold, so that two phones can't keep each other's hold going. A hold that was already stopped is not started again |
| `input` | `v=1..7`, optional `b=1` balanced / `b=0` unbalanced (inputs 1 and 2) | Select input; without `b` the socket used last |
| `inputup` / `inputdown` | | Next / previous input |
| `tape` | `v=0/1` | Tape monitor |
| `bass` / `treble` | `v=0..30` (15 = flat) | Tone. Not on the page: a real 851A refuses these |
| `balance` | `v=0..16` (8 = centre) | Balance |
| `balleft` / `balright` | | Balance step |
| `direct` | `v=0/1` | Direct mode |
| `speakers` | `v=0` A, `1` A+B, `2` B | Speaker select |
| `lcd` | `v=0` off, `1` dim, `2` bright | Display |
| `name` | `i=1..8`, `n=name` (max 8 chars) | Rename input (8 = tape) |
| `versions` | | Ask the amp for its versions |
| `raw` | `s=#1,13,20` | Send a raw frame. `#1,14,` and `#1,15,` are refused, because they go on until they are stopped |

| Reply | Meaning |
|---|---|
| 200 | Accepted. Not a promise: a volume step, a change with `was` and unmuting are cancelled if the amp doesn't confirm its volume in time, or if someone changes it first. `GET /api/state` shows what the amp reported |
| 400 | Wrong or missing field |
| 403 | The request came from another web site, or used a host name that isn't the ESP32's |
| 409 | `was` is not the current volume, or the volume is not known at the moment |
| 503 | Too many commands waiting, try again |

Example: `curl -X POST -d "c=volume&v=30" http://azur851a.local/api/cmd`

Requests from other web sites are refused. For the same reason the ESP32 only answers to its IP address, `azur851a`,
`azur851a.local` and common router suffixes such as `.lan` and `.home`. Anyone on your
network can control the amp; only the WiFi settings, the factory reset and firmware updates need a password.

WiFi setup. All except the first need the header `X-Azur851A: 1`, so that other web sites can't send them, and the field `key` with
the `CA851A` password. A wrong password gives 401. After five wrong ones that device is refused for a minute (429). The page and the API use plain HTTP, so on a
network you share with people you don't trust, passwords can be overheard.

| Request | Fields | Action |
|---|---|---|
| `GET /api/wifi` | | WiFi status (never includes passwords) |
| `POST /api/wifi/unlock` | | Only checks the password |
| `POST /api/wifi/scan` | `start=1` starts a new search | Networks in range |
| `POST /api/wifi/connect` | `ssid`, `pass` | Join a network and remember it if that works |
| `POST /api/wifi/ap` | `pass` | Change the `CA851A` password |
| `POST /api/factory-reset` | | Erase all stored settings and restart |

Firmware updates. These need the same header, and `OTA_PASSWORD` in the header `X-Update-Key`, with special characters written like in a web
address (`%20`). Wrong passwords are counted separately from those above.

| Request | Body | Action |
|---|---|---|
| `POST /api/update/check` | | Only checks the password |
| `POST /api/update` | The `.bin` file itself, not a form | Install it and restart. 400 = not a program for the ESP32, too big or damaged: nothing changes |

The amp can't be controlled during an update, but the volume limit still works. The page also checks that the file is firmware of this project.

## Protocol notes

Based on Cambridge Audio's
[Azur 851A Serial Control Protocol V1.0](https://www.cambridgeaudio.com/sites/default/files/compliance/doc/Azur%20851A%20Serial%20Protocol%20V1.0.pdf).

- 9600 baud, 8N1, no handshake. Frames are `#<group>,<nn>,<data>\r`.
- Group 1 = control, 2 = setup, 3 = setup replies, 4 = status updates, 5 = errors.
- Mute: the amp reports `#4,12,1` when it is muted. The V1.0 document contradicts itself about the command, and real amps differ: `#1,12,1` mutes
  the amp below, while [another project](https://github.com/errestan/cambridge-audio-azur-851) found that `#1,12,0` mutes. So the ESP32 starts with
  `#1,12,1`, compares the report with what was asked for, and swaps the two if needed.
- Seen on a real 851A (software 2.0, protocol 1.6):
  - Volume Stop (`#1,16,`) is answered with `#4,16,`, without a level. The same project found one that does give its level.
  - When it mutes it also reports `#4,13,00`, and when it unmutes the real level again. The report of mute itself comes after 130 to 150 ms.
  - Going to a level (`#1,13,NN`) also unmutes it. For **−** and **+** the ESP32 makes sure of that, also at the limit, where the level doesn't change.
  - Every step of a volume change is reported with `#4,13,NN`, whatever caused it.
  - Volume Down (`#1,15,`) goes on, 150 ms per step, until Volume Stop. "Go to level" (`#1,13,NN`) in between doesn't end it.
  - A command that comes right behind another one is missed, and answered with `#5,08`. An empty line gets that answer too.
- So the ESP32 never sends Volume Up or Volume Down, and leaves at least 40 ms between commands.
- That project also found that a real 851A refuses bass and treble (`#1,24` and `#1,25`).

## Tests

The tests run on a PC with simulated hardware: an amp, a WiFi radio and flash memory. They also test the script
of the web page. They need Python, Node.js and a C++ compiler (g++, clang++ or the Visual Studio Build Tools):

    python tests/run_tests.py

To try the page without an ESP32 or amp (needs Node.js), run this and open <http://localhost:8851>. The settings password is
`cambridge-audio`, the one for updates is `update`:

    node tests/mock_server.js

## Files

| File | Purpose |
|---|---|
| `Azur851A-ESP32.ino` | Web server, API, factory reset, firmware updates |
| `WifiSetup.h/.cpp` | Access point, joining and remembering your WiFi network |
| `Azur851A.h/.cpp` | Protocol driver (reusable on its own) |
| `VolumeControl.h/.cpp` | All volume changes: stepping, limit, checks on raw commands |
| `webpage.h` | Web UI (HTML, CSS and JS stored in flash) |
| `config.h` | Pins, hostname, setup network, LED, volume limit |
| `docs/` | These notes, and the pictures in the README |
| `tests/` | Tests that run on a PC, and a simulated amp to try the page |
| `secrets.example.h` | Template for the optional `secrets.h` (OTA password, git-ignored) |
