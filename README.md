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
- Balance and Direct mode (bass and treble only with the knobs on the amp, see [Using it](#using-it))
- Speakers A / A+B / B, LCD brightness
- Input names (sent to the amp, remembered by the ESP32)
- WiFi setup from the web page: search for networks, join one, change the setup password, factory reset
- Live status from the amp: headphones, A-BUS source, software version, error alerts
- Serial log plus a raw command box for testing

Work in this order: [software](#software-setup-arduino-ide), [WiFi](#wifi-setup), [wiring](#wiring-esp32-s3-zero), and then the checklist
[First use with your amp](#first-use-with-your-amp).

## Hardware

| Part | Notes |
|---|---|
| Waveshare ESP32-S3-Zero | Other ESP32 boards also work: change the pins in `config.h` |
| MAX3232 RS232 module | **Required.** RS232 runs at about ±12 V and will destroy an ESP32 pin connected directly |
| DB9 cable / connector | Goes to the amp's RS232 port, which has pins: you need a *socket* (holes) at that end |
| Jumper wires | The pin headers of the ESP32 and the module have to be soldered on, or buy them with headers |

<p align="center">
  <img src="docs/photo-case.jpg" alt="Grey 3D-printed case, with the DB9 socket sticking out at the front" height="230">
  <img src="docs/photo-inside.jpg" alt="The open back of the case: the RS232 module above the ESP32, with its USB-C port facing out" height="230">
  <img src="docs/photo-boards.jpg" alt="The RS232 module with its DB9 socket, joined to the ESP32-S3-Zero with short soldered wires" height="230"><br>
  <sub>A real one: in its 3D-printed case, the open back with the USB-C port, and the two boards outside the case</sub>
</p>

The case is [ESP32-C3 Supermini RS232 Sensorcase](https://makerworld.com/en/models/2409780-esp32-c3-supermini-rs232-sensorcase) by christian.brosius on
MakerWorld ([CC BY-NC-SA 4.0](https://creativecommons.org/licenses/by-nc-sa/4.0/)). It is made for the ESP32-C3 Supermini, but as the photos show, the
ESP32-S3-Zero fits too. RS232 modules differ in size, so compare yours before you print it.

## Software setup (Arduino IDE)

1. Install the **esp32 by Espressif Systems** board package (Boards Manager), version 3.3.6 or newer. No extra libraries are needed.
2. Get this project with `git clone`, or download the ZIP and rename the unpacked folder from `Azur851A-ESP32-main` to
   `Azur851A-ESP32`: Arduino wants the folder and the sketch to have the same name. Open `Azur851A-ESP32.ino`.
3. Check `config.h` for settings such as the pins. **Set `VOLUME_LIMIT` to 40** until you have done the checklist
   [First use with your amp](#first-use-with-your-amp). Your WiFi details are not needed here, you enter them
   later in the web UI. Optional: copy `secrets.example.h` to `secrets.h` (git-ignored) to set the password
   for uploads over WiFi. Without one they are switched off (see
   [Uploads over WiFi](#uploads-over-wifi-optional)).
4. **Tools → Board → esp32 → Waveshare ESP32-S3-Zero**. Check these settings:
   - USB CDC On Boot: **Enabled**
   - Partition Scheme: Default 4MB with spiffs (1.2MB APP)
5. Choose the COM port and upload. If the port doesn't appear or the upload fails, hold **BOOT**, plug in the USB-C
   cable, release BOOT, upload, then press **RESET**.
6. Continue with the WiFi setup below. After that the ESP32 needs power all the time, for example from a USB charger.

## WiFi setup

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

There are two passwords, and neither is the one of your home WiFi:

| Password | What it opens | Where you set it |
|---|---|---|
| `CA851A` password | the `CA851A` network, the WiFi settings and the factory reset | **WiFi** section; until then it is the default one above |
| Update password | firmware updates over WiFi | `OTA_PASSWORD` in `secrets.h`, see [below](#uploads-over-wifi-optional) |

**Factory reset** erases the WiFi network, the `CA851A` password, the input names, and the balanced choice and Direct setting of each input stored in the ESP32. Use the button in
the WiFi section or, if you can't get in or forgot the password, hold the **BOOT** button for 10 seconds while the ESP32 is running (the LED turns white).

## Wiring (ESP32-S3-Zero)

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
- Is your module labelled TXD and RXD on the ESP32 side, instead of T1IN and R1OUT? Not all makers mean the same by that, and connecting two
  outputs to each other can damage them. This finds out safely, because ESP32 pin 5 only listens:
  1. Leave ESP32 pin 6 unconnected and connect pin 5 to TXD. Switch everything on, open the page and turn the amp's volume knob a little.
  2. If lines with `<<` appear in the serial log, this is the right one for pin 5. Connect the other one to pin 6.
  3. If not, try pin 5 on RXD. Still nothing? Swap pins 2 and 3 of the DB9 and start again at 1.

  Unplug the ESP32 and switch the amp off before each change.
- Classic ESP32 DevKit: select "ESP32 Dev Module". It then uses GPIO16 (RX) and GPIO17 (TX) instead of pins 5 and 6.

## Status LED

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

## First use with your amp

This has not been tried on a real amp yet, so check these once, in this order, with `VOLUME_LIMIT` at 40 and the serial log open on the
page. Use speakers, not headphones, and don't play music yet. If something is different, don't use **+** or the slider until you know why.

**The amp normally shows its volume in dB, and there 0 is the loudest.** Start near **-80 dB**.
The page shows dB too. The serial log, the raw commands and `VOLUME_LIMIT` count from 0 to 96 instead: that is the dB value plus 96, so 40 is -56 dB.

1. Switch the amp on: in standby it may not answer. Press **Ping amp**: the dot next to the title turns green. If not, swap pins 2 and 3.
2. Turn the knob a step up and down: the page shows the same dB value as the amp. If the amp shows a number from 0 to 96 instead, it can be
   changed: with the amp already on, hold **Mode** until its menu appears, switch **VOL DB** on, change nothing else and press **Mode** to
   leave. Don't hold Mode while you switch on the mains: that opens a service menu.
3. Send `#1,16,` with the raw command box. The answer `#4,16,` or `#4,16,30` is fine. The ESP32 asks this before it changes the
   volume. If there is no answer, or `#5,08`, **−** and **+** don't work.
4. With the volume at -90 dB or louder, press **−**: one step quieter. If nothing happens, or only sometimes, the amp may need more time between
   commands: change `TX_GAP_MS` in `Azur851A.h` from 40 to 100.
5. Drag the slider down a little. The volume should jump, or move there without stopping half way.
6. Play soft music. **Mute** really mutes, and pressing it again brings the sound back. Some amps have the two commands for that the other way
   round. The ESP32 notices that by itself at the first press, which can then take a second.
7. While muted, press **−**: the sound comes back, one step quieter than before. **+** does the same, one step louder.
8. Unmute, press **+** once, then hold it for a second: it goes up a few steps and stops when you let go.
9. Press **Mute**, put the amp in standby and switch it on again: the volume returns to its old level, and **Mute** and the volume buttons still
   work. If the page has Mute wrong, press Mute on the amp's remote twice: the amp then reports it.
10. Stop the music and turn the knob a few steps above -56 dB: the ESP32 turns it back down to -56 dB.
11. Set `VOLUME_LIMIT` to the highest volume you want (it was 60, which is -36 dB) and upload again. **Turn the volume down before you play music.**
12. The amp normally goes to standby by itself after 30 minutes without music. Check that it still does, and stays there: the ESP32
    contacts it every few seconds, and the document doesn't say whether that keeps it awake.

## Using it

- The green dot next to the title means the amp is answering. The ESP32 checks this every few seconds. Press
  **Ping amp** to request the software and protocol versions. A reply confirms the wiring is correct.
- **Status starts as "–".** The protocol has no commands to read the amp's settings. The amp only reports
  a setting when it changes, whether from the front panel, the IR remote or this UI. Each field fills in the first time that setting
  changes. Turning the volume knob and touching each control once fills in
  most of it. Headphones and the A-BUS source can only be changed at the amp.
- **Direct** is a separate setting for each input in the amp, and the protocol has no command to read it. The ESP32 remembers what the amp last reported
  for each input and shows that when you switch. Until then the page says "Not known yet for this input". If Direct was changed at the amp while
  the ESP32 was off, the page can be wrong until you press Direct.
- **Bass and treble** can only be set with the knobs on the amp, and only work while Direct is off. Cambridge Audio's document lists commands for
  them, but [another project](https://github.com/errestan/cambridge-audio-azur-851) found that a real 851A refuses those and never reports the
  settings, so they aren't on the page.
- **Volume:** every change is a single "go to this level" command, so the volume stays where it is if the browser, WiFi, ESP32 or cable
  fails. One hold raises it by at most 30 steps. `VOLUME_LIMIT` in `config.h` (60 of 96, which is -36 dB; use 96 for no limit) caps every change and turns
  the amp back down if it goes above it. Someone at the amp or with its remote can still go above it for a moment, and an ESP32 that is off can't
  limit anything. An input set to **FIXED INP** in the amp's menu has a fixed level: neither the volume controls nor the limit work there.
- **Unknown volume:** until the amp has reported its volume the slider is disabled. The amp can't be asked for it, so after
  a restart of the ESP32 turn the volume knob on the amp a little, or switch the amp off and on.
- **dB or 0–96:** the page always shows dB. What the amp itself shows is a setting of the amp: **VOL DB** in its System Configure menu.
- **Unmuting** waits until a volume change that you asked for just before is confirmed. If that fails, the amp stays muted: press Mute again.
- **Sliders** follow the distance you drag. Touching the track or scrolling the page over them does nothing.
- **Balanced inputs:** for inputs 1 and 2 the ESP32 remembers whether you last used the balanced or the unbalanced socket,
  so selecting the input again keeps it, from any phone.
- **Lost connection:** the page turns grey and says so. A tap that got no answer shows a message and is not sent again.
  On a slow connection at most three taps wait, for at most a second, and Mute goes before them.
- **Input names:** the amp can't report its stored names, so the UI shows the names you set from here.

More about the volume, the HTTP API for scripts and Home Assistant, the protocol, the tests and the files: [docs/technical.md](docs/technical.md).

## Uploads over WiFi (optional)

Copy `secrets.example.h` to `secrets.h` (git-ignored) and set `OTA_PASSWORD`, best before the first upload. After that there are two ways:

- **From the Arduino IDE:** the board appears as a network port named `azur851a`.
- **From the web page:** in the IDE choose **Sketch → Export Compiled Binary**. Open **Firmware update** at the bottom of the page, choose
  `Azur851A-ESP32.ino.bin` from the new `build` folder, enter the password and press **Update**. The other files there, such as `merged.bin`,
  are for the USB cable and the page refuses them. Don't share these files, because your password is in them.

Your settings are kept. If an upload fails half way, the old firmware keeps running: just try again. If a new firmware starts but doesn't work,
you need the USB cable. Keep the Partition Scheme the same: it can only be changed with the cable. Without a
password this is switched off, because anyone on your network could replace the firmware.

If you add or remove `secrets.h` later, also change something in `config.h`, such as a space in a comment: otherwise the Arduino IDE may not
notice it.
