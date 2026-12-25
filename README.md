# Azur851A-ESP32

WiFi web remote for the **Cambridge Audio Azur 851A** amplifier, built on an ESP32 talking to the
amp's rear-panel RS232 port.

Protocol reference: [Azur 851A Serial Control Protocol V1.0 (PDF, Cambridge Audio)](https://www.cambridgeaudio.com/sites/default/files/compliance/doc/Azur%20851A%20Serial%20Protocol%20V1.0.pdf)

<p align="center">
  <img src="docs/webui.png" alt="Web UI screenshots" width="640"><br>
  <sub>Web UI (shown with sample data)</sub>
</p>

Open `http://azur851a.local` (or the ESP32's IP) on any phone or PC to control:

- Power, volume (slider, tap to step, hold to ramp), mute
- Input 1–7 (balanced or unbalanced for inputs 1 and 2), input up/down, tape monitor
- Bass, treble, balance, Direct mode
- Speakers A / A+B / B, LCD brightness
- Input names (sent to the amp, remembered by the ESP32)
- WiFi setup from the web page: search for networks, join one, change the setup password, factory reset
- Live status from the amp: headphones, A-BUS source, software version, error alerts
- Serial log plus a raw command box for testing

## Hardware

| Part | Notes |
|---|---|
| Waveshare ESP32-S3-Zero | Other ESP32 boards also work: change the pins in `config.h` |
| MAX3232 RS232 module | **Required.** RS232 runs at about ±12 V and will destroy an ESP32 pin connected directly |
| DB9 cable / connector | Goes to the amp's RS232 port, which has pins: you need a *socket* (holes) at that end |

### Wiring (ESP32-S3-Zero)

**Unplug the ESP32 and switch the amp off** before you connect or change any wire.

```
ESP32-S3-Zero    MAX3232 module          Azur 851A RS232 (DB9)
3V3  ----------- VCC
GND  ----------- GND  ------------------ pin 5 (GND)
pin 6 (TX) ----- T1IN   T1OUT ---------- pin 2 (amp RX)
pin 5 (RX) ----- R1OUT  R1IN  ---------- pin 3 (amp TX)
```

**Use the 3V3 pin for the module, not the 5V pin**: at 5 V the module would send 5 V to the ESP32, which can damage it.

Pins "5" and "6" are on the left edge (USB-C at the top), just below 3V3, 1, 2, 3 and 4.
Don't use the pins labelled TX/RX (GPIO43/44): the chip prints its boot log on them.

- According to its service manual the amp is wired like a PC: it sends on pin 3 and receives on pin 2. This has not been tried on a
  real amp yet. If nothing arrives in the serial log, **swap pins 2 and 3** (or add a null-modem adapter). That does no harm.
- Many MAX3232 modules already have a DB9 connector. A module with a *socket* (holes) is usually made to be plugged into a PC, so it
  plugs straight into the amp, or use a **straight-through** cable. A module with a *plug* (pins) is usually wired like a PC itself, so use
  a **null-modem** cable with a socket at both ends. If it doesn't work, try the other kind.
- Some modules are labelled TXD and RXD on the ESP32 side instead of T1IN and R1OUT, and not all makers mean the same by that. Look up in
  the seller's description which one is the module's *input*: that one goes to ESP32 pin 6, the output to pin 5. Don't just try it, because
  two outputs could then be connected to each other.
- Classic ESP32 DevKit: select "ESP32 Dev Module". It then uses GPIO16 (RX) and GPIO17 (TX) instead of pins 5 and 6.

## Software setup (Arduino IDE)

1. Install the **esp32 by Espressif Systems** board package (Boards Manager), version 3.3.6 or newer.
2. Get this project with `git clone`, or download the ZIP and rename the unpacked folder from `Azur851A-ESP32-main` to
   `Azur851A-ESP32`: Arduino wants the folder and the sketch to have the same name. Open `Azur851A-ESP32.ino`.
3. Check `config.h` for settings such as the pins. **Set `VOLUME_LIMIT` to 40** until you have done the checklist
   [First use with your amp](#first-use-with-your-amp). Your WiFi details are not needed here, you enter them
   later in the web UI. Optional: copy `secrets.example.h` to `secrets.h` (git-ignored) to set the password
   for uploads over WiFi. Without one they are switched off. Do this before the first upload. If you add or remove `secrets.h` later,
   also change something in `config.h`, such as a space in a comment: otherwise the Arduino IDE may not notice it.
4. **Tools → Board → esp32 → Waveshare ESP32-S3-Zero**. Check these settings:
   - USB CDC On Boot: **Enabled**
   - Partition Scheme: Default 4MB with spiffs (1.2MB APP)
5. Choose the COM port and upload. If the port doesn't appear or the upload fails, hold **BOOT**, plug in the USB-C
   cable, release BOOT, upload, then press **RESET**.
6. Continue with the WiFi setup below. After that the ESP32 needs power all the time, for example from a USB charger.

### WiFi setup

1. On your phone or PC, join the WiFi network **`CA851A`** with password **`cambridge-audio`**.
2. Open `http://192.168.4.1`. If the phone warns that this network has no internet, stay connected. If the page doesn't open,
   switch off mobile data.
3. In the **WiFi** section at the top enter the same password to unlock the settings. Press **Search for networks**, choose yours, enter its password and press **Connect**.
   The ESP32 only supports 2.4 GHz networks. The details are saved once the connection has worked.
4. Join your own network again and open `http://azur851a.local`, or the address the page showed.
   `CA851A` switches off a minute later. If neither works, look for `azur851a` in your router's list of devices, or open the
   Serial Monitor (115200 baud) and press **RESET**: the address appears as soon as the ESP32 is connected.
5. Change the `CA851A` password in the **WiFi** section, which is now folded away further down the page. The default one is
   public, and this password also protects the WiFi settings and the factory reset.

If your network can't be reached for about 20 seconds, `CA851A` comes back so you can still control the amp or choose
another network. The ESP32 keeps trying your network, with a pause of 30 seconds, except while someone on `CA851A` is using the page.
The first device that joins `CA851A` also gets 5 minutes to open the page.

**Factory reset** erases the WiFi network, the `CA851A` password, the input names and the balanced choice stored in the ESP32. Use the button in
the WiFi section or, if you can't get in or forgot the password, hold the **BOOT** button for 10 seconds while the ESP32 is running (the LED turns white).

### First use with your amp

The simulated amp in the tests is based on the protocol document, which leaves some things open. So check these once, in this
order, with `VOLUME_LIMIT` at 40 and the serial log open on the page. Start with the volume low and no music, and use speakers, not headphones. If something is different, don't use **+**
or the slider until you know why.

1. Switch the amp on: in standby it may not answer. Press **Ping amp**: the dot next to the title turns green. If not, swap pins 2 and 3.
2. The amp shows its volume in dB unless you change that: hold **Mode** on the amp to open its menu and switch **VOL DB** off, so that it shows
   0 to 96 like the page. Turn the knob a step up and down: the volume on the page matches the amp's display.
3. Send `#1,16,` with the raw command box. An answer like `#4,16,30` is best: the ESP32 can then always ask for the volume. Without
   it, it sometimes has to turn the volume down a step to find out.
4. Press **−**: one step quieter. If nothing happens, or only sometimes, the amp may need more time between commands: change `TX_GAP_MS`
   in `Azur851A.h` from 40 to 100.
5. Drag the slider down a little. The volume should jump, or move there without stopping half way.
6. Play soft music. **Mute** really mutes. The document contradicts itself about the direction. If it works backwards, swap the
   values in `Azur851A::setMute()` before using the rest, because unmuting would then happen at the wrong moment too.
7. While muted, press **−**. If that switches the sound back on, remember that the volume buttons also unmute your amp.
8. Unmute, press **+** once, then hold it for a second: it goes up a few steps and stops when you let go.
9. Press **Mute**, put the amp in standby and switch it on again: **Mute** and the volume buttons still work. If the page has Mute wrong,
   press Mute on the amp's remote twice: the amp then reports it.
10. Stop the music and turn the knob a few steps above 40: the ESP32 turns it back down to 40.
11. Set `VOLUME_LIMIT` to the highest volume you want (it was 60) and upload again. **Turn the volume down before you play music.**
12. The amp normally goes to standby by itself after 30 minutes without music. Check that it still does, and stays there: the ESP32
    contacts it every few seconds, and the document doesn't say whether that keeps it awake.

### Status LED

| Colour | Meaning |
|---|---|
| Blinking yellow | Connecting to WiFi |
| Blue | The `CA851A` network is on (first setup, or your WiFi can't be reached) |
| Orange | WiFi connection lost, reconnecting |
| White | BOOT button held, keep holding for a factory reset |
| Red | Running, but no reply from the amp. That may be normal in standby. Otherwise press **Ping amp** and check the wiring (swap pins 2 & 3) |
| Green | Amp link OK |
| Cyan flash | Message received from the amp |

Brightness is set by `LED_BRIGHTNESS` in `config.h`.

No extra libraries are needed. If you set `OTA_PASSWORD` in `secrets.h`, you can also update over WiFi after the first
upload: the board appears as a network port named `azur851a` in Arduino IDE. If an upload fails half way, the old firmware keeps running: just
try again. Without a password this is switched off, because anyone on your network could replace the firmware.

## Using it

- The green dot next to the title means the amp is answering. The ESP32 checks this every few seconds. Press
  **Ping amp** to request the software and protocol versions. A reply confirms the wiring is correct.
- **Status starts as "–".** The protocol has no commands to read the amp's settings. The amp only reports
  a setting when it changes, whether from the front panel, the IR remote or this UI. Each field fills in the first time that setting
  changes. Nudging the volume and touching each control once fills in
  most of it. Headphones and the A-BUS source can only be changed at the amp.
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
  waiting, the amp stays muted and you have to press Mute again.
- **Unknown volume:** until the amp has reported its volume the slider is disabled. The first tap on −/+ asks for the level with
  a Volume Stop and, if the amp doesn't answer that, by briefly turning the volume *down*. If that isn't answered either,
  the amp is probably at 0, and **+** sets it to 1. That can take a few taps.
- **Sliders** follow the distance you drag. Touching the track or scrolling the page over them does nothing.
- **Balanced inputs:** for inputs 1 and 2 the ESP32 remembers whether you last used the balanced or the unbalanced socket,
  so selecting the input again keeps it, from any phone.
- **Lost connection:** the page turns grey and says so. A tap that got no answer shows a message and is not sent again.
  On a slow connection at most three taps wait, for at most a second, and Mute goes before them.
- **Input names:** the amp can't report its stored names, so the UI shows the names you set from here.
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
| `bass` / `treble` | `v=0..30` (15 = flat) | Tone |
| `balance` | `v=0..16` (8 = centre) | Balance |
| `balleft` / `balright` | | Balance step |
| `direct` | `v=0/1` | Direct mode |
| `speakers` | `v=0` A, `1` A+B, `2` B | Speaker select |
| `lcd` | `v=0` off, `1` dim, `2` bright | Display |
| `name` | `i=1..8`, `n=name` (max 8 chars) | Rename input (8 = tape) |
| `versions` | | Ask the amp for its versions |
| `raw` | `s=#1,13,20` | Send a raw frame (`#1,14,` is refused) |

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
- The V1.0 document contradicts itself on the mute command value. This code uses `1 = mute on`, which matches
  the document's example and the amp's replies. If mute works backwards on your amp, swap the values in
  `Azur851A::setMute()`.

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
| `tests/` | Tests that run on a PC, and a simulated amp to try the page |
| `secrets.example.h` | Template for the optional `secrets.h` (OTA password, git-ignored) |
