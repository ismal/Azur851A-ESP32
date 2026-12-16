# Azur851A-ESP32

WiFi web remote for the **Cambridge Audio Azur 851A** amplifier, built on an ESP32 talking to the
amp's rear-panel RS232 port.

Protocol reference: [Azur 851A Serial Control Protocol V1.0 (PDF, Cambridge Audio)](https://www.cambridgeaudio.com/sites/default/files/compliance/doc/Azur%20851A%20Serial%20Protocol%20V1.0.pdf)

<p align="center">
  <img src="docs/webui.png" alt="Web UI screenshot" width="420"><br>
  <sub>Web UI (shown with sample data)</sub>
</p>

Open `http://azur851a.local` (or the ESP32's IP) on any phone or PC to control:

- Power, volume (slider, tap to step, hold to ramp), mute
- Input 1–7 (balanced or unbalanced for inputs 1 and 2), input up/down, tape monitor
- Bass, treble, balance, Direct mode
- Speakers A / A+B / B, LCD brightness
- Input names (sent to the amp, remembered by the ESP32)
- Live status from the amp: headphones, A-BUS source, software version, error alerts
- Serial log plus a raw command box for testing

## Hardware

| Part | Notes |
|---|---|
| Waveshare ESP32-S3-Zero | Other ESP32 boards also work: change the pins in `config.h` |
| MAX3232 RS232 module | **Required.** RS232 runs at about ±12 V and will destroy an ESP32 pin connected directly |
| DB9 cable / connector | Goes to the amp's RS232 port |

### Wiring (ESP32-S3-Zero)

```
ESP32-S3-Zero    MAX3232 module          Azur 851A RS232 (DB9)
3V3  ----------- VCC
GND  ----------- GND  ------------------ pin 5 (GND)
pin 6 (TX) ----- T1IN   T1OUT ---------- pin 3 (amp RX)
pin 5 (RX) ----- R1OUT  R1IN  ---------- pin 2 (amp TX)
```

Pins "5" and "6" are on the left edge (USB-C at the top), just below 3V3, 1, 2, 3 and 4.
Don't use the pins labelled TX/RX (GPIO43/44): the chip prints its boot log on them.

- The amp is wired like a PC peripheral: it talks to a PC through a straight-through cable.
  If you see nothing arriving in the serial log, **swap pins 2 and 3** (or use a null-modem adapter).
  That is the most common problem.
- Many MAX3232 modules already have a DB9 socket. Use a straight-through cable first, then a null-modem adapter if that doesn't work.
- Classic ESP32 DevKit: set `AMP_RX_PIN 16` and `AMP_TX_PIN 17` in `config.h` and select "ESP32 Dev Module".

## Software setup (Arduino IDE)

1. Install the **esp32 by Espressif Systems** board package (Boards Manager), version 3.x.
2. Open `Azur851A-ESP32/Azur851A-ESP32.ino`.
3. Copy `secrets.example.h` to `secrets.h` and enter your WiFi name and password.
   `secrets.h` is git-ignored, so your password is never committed. Other settings, such as pins and `VOLUME_LIMIT`, are in `config.h`.
4. **Tools → Board → esp32 → Waveshare ESP32-S3-Zero**. Check these settings:
   - USB CDC On Boot: **Enabled**
   - Flash Size: 4MB, Partition Scheme: Default 4MB with spiffs (1.2MB APP)
5. Choose the COM port and upload. If the port doesn't appear or the upload fails, hold **BOOT**, plug in the USB-C
   cable, release BOOT, upload, then press **RESET**.
6. Open the Serial Monitor at 115200 baud to see the IP address.

### Status LED

| Colour | Meaning |
|---|---|
| Blinking yellow | Connecting to WiFi |
| Blue | Access-point mode (couldn't join your WiFi) |
| Orange | WiFi connection lost |
| Red | Running, but nothing received from the amp yet (press **Ping amp**; check wiring / swap pins 2 & 3) |
| Green | Amp link OK |
| Cyan flash | Message received from the amp |

Brightness is set by `LED_BRIGHTNESS` in `config.h`.

No extra libraries are needed. After the first upload you can also update over WiFi: the board
appears as a network port named `azur851a` in Arduino IDE.

If the ESP32 can't join your WiFi, it creates its own network, `Azur851A-Setup` (password `azur851a`),
with the UI at `http://192.168.4.1`.

## Using it

- The green dot next to the title means the ESP32 has received data from the amp. Press
  **Ping amp** to request the software and protocol versions. A reply confirms the wiring is correct.
- **Status starts as "–".** The protocol has no commands to read the amp's settings. The amp only reports
  a setting when it changes, whether from the front panel, the IR remote or this UI. Each field fills in the first time that setting
  changes. Nudging the volume and touching each control once fills everything in.
- **Volume safety:** holding −/+ makes the amp ramp. The browser sends keep-alives while you hold the button, and the
  ESP32 stops the ramp within 0.7 s if they stop arriving (for example a lost WiFi connection or a closed tab). `VOLUME_LIMIT` caps
  the volume the UI can set and pulls the amp back down if it's turned above the limit.
- **Input names:** the amp can't report its stored names, so the UI shows the names you set from here.
- In the Serial Monitor you can type raw frames such as `#1,13,20` to send them to the amp.

## HTTP API

The UI uses a small API that you can also call from scripts, Home Assistant `rest_command`, Node-RED and so on.

- `GET /api/state`: JSON with all known state (`-1` = unknown)
- `POST /api/cmd` (form fields):

| `c` | Other fields | Action |
|---|---|---|
| `power` | `v=0/1` | Standby / on |
| `mute` | `v=0/1` | Mute off / on |
| `volume` | `v=0..96` | Go to volume |
| `volstep` | `v=+1/-1` | Step volume |
| `volup` / `voldown` / `volhold` / `volstop` | | Ramp (needs `volhold` every < 0.7 s) |
| `input` | `v=1..7`, `b=1` balanced | Select input |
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
| `raw` | `s=#1,13,20` | Send a raw frame |

Example: `curl -X POST -d "c=volume&v=30" http://azur851a.local/api/cmd`

## Protocol notes

Based on Cambridge Audio's
[Azur 851A Serial Control Protocol V1.0](https://www.cambridgeaudio.com/sites/default/files/compliance/doc/Azur%20851A%20Serial%20Protocol%20V1.0.pdf).

- 9600 baud, 8N1, no handshake. Frames are `#<group>,<nn>,<data>\r`.
- Group 1 = control, 2 = setup, 3 = setup replies, 4 = status updates, 5 = errors.
- The V1.0 document contradicts itself on the mute command value. This code uses `1 = mute on`, which matches
  the document's example and the amp's replies. If mute works backwards on your amp, swap the values in
  `Azur851A::setMute()`.

## Files

| File | Purpose |
|---|---|
| `Azur851A-ESP32.ino` | WiFi, web server, API, safety logic |
| `Azur851A.h/.cpp` | Protocol driver (reusable on its own) |
| `webpage.h` | Web UI (HTML, CSS and JS stored in flash) |
| `config.h` | Pins, hostname, LED, volume limit |
| `secrets.example.h` | Template for `secrets.h` (WiFi and OTA passwords, git-ignored) |
