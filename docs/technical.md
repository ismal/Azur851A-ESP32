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
  half a second old, the ESP32 asks first, with a Volume Stop. An amp that never answers that is turned *down* a step to make it
  report its level, at most once every 2 seconds. The slider only works when the current level is certain, and a change that
  starts from an outdated level is refused. What remains is turning the knob in the split second in which the
  report of it or a command is still on its way. The ESP32 can also be busy for some seconds, for example when a phone disappears
  while it is loading the page. It then does nothing, so the volume stays where it is, but the limit works later than usual.
- **Unmuting** waits until a volume change that you asked for just before is confirmed. If that change fails while it is
  waiting, the amp stays muted and you have to press Mute again. While **−** is held down, it waits until that is released.
- **Muting** goes first: the volume is not raised while a command to mute is still waiting to be sent.
- **Unknown volume:** until the amp has reported its volume the slider is disabled. The first tap on −/+ asks for the level with
  a Volume Stop and, if the amp doesn't answer that, by briefly turning the volume *down*. If that isn't answered either,
  the amp is probably at 0, and **+** sets it to 1. That can take a few taps.
- In the Serial Monitor you can type raw frames such as `#1,13,20` to send them to the amp. Volume Up (`#1,14,`) is blocked and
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
| `bass` / `treble` | `v=0..30` (15 = flat) | Tone. A real 851A may refuse these |
| `balance` | `v=0..16` (8 = centre) | Balance |
| `balleft` / `balright` | | Balance step |
| `direct` | `v=0/1` | Direct mode |
| `speakers` | `v=0` A, `1` A+B, `2` B | Speaker select |
| `lcd` | `v=0` off, `1` dim, `2` bright | Display |
| `name` | `i=1..8`, `n=name` (max 8 chars) | Rename input (8 = tape) |
| `versions` | | Ask the amp for its versions |
| `raw` | `s=#1,13,20` | Send a raw frame (`#1,14,` is refused). Mute is the other way round here: `#1,12,0` mutes |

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
network can control the amp; only the WiFi settings and the factory reset need a password.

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

## Protocol notes

Based on Cambridge Audio's
[Azur 851A Serial Control Protocol V1.0](https://www.cambridgeaudio.com/sites/default/files/compliance/doc/Azur%20851A%20Serial%20Protocol%20V1.0.pdf).

- 9600 baud, 8N1, no handshake. Frames are `#<group>,<nn>,<data>\r`.
- Group 1 = control, 2 = setup, 3 = setup replies, 4 = status updates, 5 = errors.
- As a command, `#1,12,0` mutes and `#1,12,1` unmutes, but the amp reports `#4,12,1` when it is muted. The V1.0 document contradicts itself about
  the command. [Another project](https://github.com/errestan/cambridge-audio-azur-851) found this on a real 851A. The two values are `MUTE_ON` and
  `MUTE_OFF` in `Azur851A.h`.
- The same project found that a real 851A answers Volume Stop (`#1,16,`) with its level, and refuses bass and treble (`#1,24` and `#1,25`).

## Tests

The tests run on a PC with simulated hardware: an amp, a WiFi radio and flash memory. They also test the script
of the web page. They need Python, Node.js and a C++ compiler (g++, clang++ or the Visual Studio Build Tools):

    python tests/run_tests.py

To try the page without an ESP32 or amp (needs Node.js), run this and open <http://localhost:8851>. The settings password is
`cambridge-audio`:

    node tests/mock_server.js

## Files

| File | Purpose |
|---|---|
| `Azur851A-ESP32.ino` | Web server, API, factory reset |
| `WifiSetup.h/.cpp` | Access point, joining and remembering your WiFi network |
| `Azur851A.h/.cpp` | Protocol driver (reusable on its own) |
| `VolumeControl.h/.cpp` | All volume changes: stepping, limit, checks on raw commands |
| `webpage.h` | Web UI (HTML, CSS and JS stored in flash) |
| `config.h` | Pins, hostname, setup network, LED, volume limit |
| `docs/` | These notes, and the picture in the README |
| `tests/` | Tests that run on a PC, and a simulated amp to try the page |
| `secrets.example.h` | Template for the optional `secrets.h` (OTA password, git-ignored) |
