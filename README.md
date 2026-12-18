# aquanary

Homebrew implementation of a water level sensor to provide public information about rising water levels to local communities.

Inspired by [Floodnet NYC](https://www.floodnet.nyc/)

## Mission Statement

The goal with this project is to provide a low-cost method for tracking elements in our environment that may impact our neighborhoods due to climate change.

The first of these projects is _aquanary_ which is meant to:

- Track water levels at certain locations (sonar sensor)
- Report the water levels via radio (meshtastic frequencies)
- Remain operational with a low maintenance cost (solar panel + battery)

![Map of an implementation of Aquanary with sensors positioned along a river and receiving station receiving the signal from both](multimedia/aquanary_map_example.png)

![Contents of hardware necessary for running a remote sonar sensor that transmits data via Meshtastic](multimedia/aquanary_inside_prototype.jpg)

![Closed enclosure with hardware inside and a solar panel and battery on a technician work bench](multimedia/aquanary_on_bench.jpg)

## Hardware

- 2 × [Heltec WiFi LoRa 32 V3](https://heltec.org/project/wifi-lora-32-v3/) (ESP32-S3 + SX1262 LoRa radio + 0.96" OLED). Use the 863–928 MHz version in the US and EU.
  - One of these will be the "sender", the other will be the "receiver" connected to a computing device of your choosing.
- 2 × [antennas for the matching band](https://www.amazon.com/dp/B0DLVW8HVQ?lv=shuf&channelId=500&plpRedirect=mhFallback)
- [JSN-SR04T waterproof ultrasonic distance sensor](https://www.amazon.com/dp/B07FQCNXPP) (transducer + driver board)
- 1 kΩ and 2 kΩ resistors (for the Echo voltage divider). A 2.2 kΩ resistor in place of the 2 kΩ also works.
- [5V 5W Solar Panel](https://www.adafruit.com/product/5367)
- [Adafruit MiniBoost 5V @ 1A](https://www.adafruit.com/product/4654)
- [Adafruit Universal USB / DC / Solar Lithium Ion/Polymer charger - bq24074](https://www.adafruit.com/product/4755)
- [Waterproof Ultrasonic Module JSN-SR04T Water Proof Integrated Distance Measuring Transducer Sensor](https://www.amazon.com/dp/B07FQCNXPP)
- [Raspberry Pi 3 B+](https://www.amazon.com/dp/B07P4LSDYV)

## Overall wiring & device connection

> **Always connect the antenna before powering a board.** Transmitting without an antenna can damage the LoRa radio.

- A **sender** board next to the water reads a JSN-SR04T ultrasonic sensor and transmits the distance over LoRa.
- A **receiver** board somewhere else picks up the readings and shows them on its OLED display and the serial monitor.

```
JSN-SR04T ──► Heltec V3 (sender) ~~~ LoRa 917 MHz ~~~► Heltec V3 (receiver) ──► OLED + serial
```

## Wiring the sender

The JSN-SR04T comes in two parts: the waterproof transducer on a cable, and a small driver board. The driver board connects to the sender Heltec. The receiver needs no wiring beyond its antenna.

| JSN-SR04T | Heltec V3 (sender)                                                   | Notes                                                                                                                             |
| --------- | -------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------- |
| **5V**    | **5V** for USB bench testing, or a **5V boost converter** on battery | The Heltec's 5V pin only has 5V with USB plugged in. Don't use 3V3: most sensor board versions give unreliable readings below 5V. |
| **GND**   | **GND**                                                              |                                                                                                                                   |
| **Trig**  | **48**                                                               | A 3.3V signal is enough to trigger it.                                                                                            |
| **Echo**  | **47** through a voltage divider                                     | Echo outputs 5V, and the ESP32-S3's GPIO pins are not 5V tolerant.                                                                |

Echo voltage divider (5V → about 3.3V):

```
Echo ──[ 1kΩ ]──┬── 47
                │
             [ 2kΩ ]
                │
               GND
```

Check the pin labels against Heltec's pinout diagram for your board before wiring. Avoid these pins for the sensor:

- **8–14**: the onboard LoRa radio
- **17, 18, 21**: the onboard OLED
- **0, 3, 45, 46**: boot-mode (strapping) pins
- **35, 36**: the onboard LED and the Vext power switch

### Running on battery

On battery, the Heltec's 5V pin is not powered: it measured about 1.3V with only the battery connected. A sensor wired to it reports `-1.0` (no echo) for every reading. The sender uses this setup:

```
3.7V Li-ion battery ──► bq24074 charger (LIPO)
                        bq24074 OUT ──┬──► Heltec battery connector
                                      └──► 5V boost converter IN ──► 5V OUT ──► JSN-SR04T 5V
GND: all boards connected together
```

- Powering the Heltec through its battery connector lets it report the battery voltage.
- Don't plug USB into the sender Heltec while it's wired this way, because its own charger would try to charge the bq24074's output.
- Check connector polarity with a multimeter before plugging anything in. Battery connector wiring differs between brands.

## Wiring up the receiver

The receiver will be indoors and connected to a machine via USB-C

## Software setup for both sender and receiver

1. Install the **esp32** board package by Espressif using the Arduino IDE Boards Manager.
2. Install these libraries using the Library Manager:
   - **RadioLib** by Jan Gromeš, version 8.0 or newer (older versions use a different `begin()`, so the sketches won't compile)
   - **ESP8266 and ESP32 OLED driver for SSD1306 displays** by ThingPulse (receiver only)
3. Select the **Heltec WiFi LoRa 32(V3)** board.
4. Upload [`sender/sender.ino`](sender/sender.ino) to the board wired to the sensor, and [`receiver/receiver.ino`](receiver/receiver.ino) to the other board.
5. Open the Serial Monitor at **115200 baud** on either board.

The sender prints:

```
aquanary sender
LoRa ready
Sent: aquanary,0,87.4,3.91
```

The receiver prints this, and shows the latest distance on its OLED:

```
aquanary receiver
Listening
#0  distance 87.4 cm  battery 3.91 V  (RSSI -42 dBm  SNR 9.8)
```

### Radio settings

The radio settings are at the top of both sketches and **must match** on the sender and receiver:

| Setting          | Value     | Notes                                                                     |
| ---------------- | --------- | ------------------------------------------------------------------------- |
| Frequency        | 917.0 MHz | US ISM band, clear of Meshtastic's default channels. Use 868.0 in the EU. |
| Bandwidth        | 125 kHz   |                                                                           |
| Spreading factor | 10        | Higher (up to 12) reaches further but each packet takes longer to send.   |
| Coding rate      | 4/7       |                                                                           |
| TX power         | 20 dBm    | The SX1262 can go up to 22 dBm.                                           |

### Message format

Each packet is plain text: `aquanary,<seq>,<distance_cm>,<battery_v>`, for example `aquanary,42,87.4,3.91`.

- `seq` counts up from 0 each time the sender boots. A gap in the numbers on the receiver means packets were lost.
- `distance_cm` is the median of 5 pings. `-1.0` means none of the pings got an echo.
- `battery_v` is the sender's battery voltage. It is only meaningful with a battery connected: expect a value near 0, or a charging voltage, on USB power alone.
- The receiver ignores packets that don't match this format, so re-upload both boards together when it changes.

The sender transmits every 10 seconds (`SEND_INTERVAL_MS`) for field testing. Change it to 300000 (5 minutes) once deployed.

### How the distance is measured

1. The sketch sends a 20 µs HIGH pulse on Trig, which makes the sensor emit an ultrasonic ping.
2. The sensor holds Echo HIGH for the round-trip time of that ping.
3. `pulseIn` measures that time, and the sketch converts it to distance: `distance_cm = duration_us * 0.0343 / 2`. The speed of sound is about 0.0343 cm/µs, and the division by 2 accounts for the trip out and back.

## Deployment: range and sharing the band

The target is at least **1.5 km through a suburban landscape**. The sketches are set up for that, except for the send interval, which stays short until the field test is done:

| Setting          | Value                        | Why                                                                                         |
| ---------------- | ---------------------------- | ------------------------------------------------------------------------------------------- |
| Frequency        | 917.0 MHz                    | Avoids overlapping Meshtastic's MediumSlow channel. No effect on range compared to 915 MHz. |
| Spreading factor | 10, or 11 if needed          | About 3 dB more range margin per step than SF9. Must match on both boards.                  |
| TX power         | 20 dBm                       | 6 dB more range margin than 14 dBm.                                                         |
| Send interval    | 10 s for testing, then 300 s | Keeps the channel free most of the time once deployed. No effect on range.                  |

### Link budget

Link budget is TX power minus receiver sensitivity (approximate SX1262 figures at 125 kHz), before antenna gain. Airtime is for a 24-byte packet, and the last column assumes one packet every 5 minutes.

| Spreading factor | Sensitivity | Budget at 14 dBm | Budget at 20 dBm | Airtime | Channel use |
| ---------------- | ----------- | ---------------- | ---------------- | ------- | ----------- |
| 9                | -129 dBm    | 143 dB           | 149 dB           | 255 ms  | 0.08%       |
| 10               | -132 dBm    | 146 dB           | 152 dB           | 453 ms  | 0.15%       |
| 11               | -134.5 dBm  | 148.5 dB         | 154.5 dB         | 1020 ms | 0.34%       |
| 12               | -137 dBm    | 151 dB           | 157 dB           | 1810 ms | 0.60%       |

With both antennas about 2 m off the ground, 1.5 km of suburban clutter is roughly **130–145 dB** of path loss. That is a rule-of-thumb estimate (a two-ray ground model plus 15–30 dB for houses and trees), so confirm it with a field test.

### Antennas

Antenna height and quality matter more than any radio setting:

- Raise both antennas as high as practical, ideally above rooftops. In the two-ray model, doubling the height of one antenna is worth about 6 dB.
- Mount the receiver's antenna high, such as in an attic or on a roof or mast, and keep metal and walls out of the way.
- Use a 915 MHz-tuned antenna with a few dBi of gain and keep any coax run short.
- Mount antennas vertically, in the same orientation on both ends.

### Field test

1. Keep the 10-second send interval, and put the sender in its final position with its final antenna.
2. Take the receiver to its final position. Use the message numbers to check for gaps.
3. Aim for almost no lost packets and at least 10 dB of margin above the sensitivity in the table. For SF10, that means an RSSI of about -122 dBm or better.
4. If it's marginal, raise the antennas first, then increase the spreading factor.

### Sharing the band with Meshtastic

Meshtastic's US default channel is LongFast at 906.875 MHz. These are the default channels nearest the frequencies used here, calculated from the firmware's slot formula:

| Preset     | Frequency range                                               |
| ---------- | ------------------------------------------------------------- |
| LongFast   | 906.75–907.00 MHz                                             |
| MediumSlow | 914.75–915.00 MHz (the reason these sketches avoid 915.0 MHz) |
| ShortFast  | 918.75–919.00 MHz                                             |

- Keep the private sync word (`0x12`). Meshtastic uses `0x2B`, so its nodes won't decode these packets. Transmissions on the same frequency can still collide.
- Once the link is reliable with margin to spare, reduce TX power if you can.
- Meshtastic users can choose custom channels anywhere in 902–928 MHz. If there's an active mesh nearby, find out which frequency it uses.

## Recording and alerting from a computer

[`monitor/aquanary_monitor.py`](monitor/aquanary_monitor.py) runs on a computer connected to the receiver by USB, such as a Raspberry Pi. It reads the receiver's serial output, and can:

- save every reading to a CSV file (`--csv`)
- run a script on another machine over SSH when the distance drops below a threshold, the sender's battery runs low, or readings stop arriving

A smaller distance means the water is closer to the sensor, so the level is higher.

### Setup

1. Install the dependency: `sudo apt install python3-serial` on Raspberry Pi OS or Debian, or `pip install pyserial` elsewhere
2. On Linux, give your user access to the serial port, then log out and back in: `sudo usermod -aG dialout $USER`
3. Set up key-based SSH to the other machine (`ssh-keygen`, then `ssh-copy-id user@server`). The monitor can't answer password prompts.
4. Close the Arduino Serial Monitor, since only one program can use the port at a time.

### Recording readings

```
python3 monitor/aquanary_monitor.py \
--port /dev/ttyUSB0 \ # Or wherever your USB device is setup on (e.g. $ lsusb)
--csv ~/aquanary-data/readings.csv
```

Create the folder first (`mkdir -p ~/aquanary-data`). Each reading is appended as a row:

```
time,seq,distance_cm,battery_v,rssi_dbm,snr_db
2026-11-25T10:15:02-08:00,42,87.4,3.91,-98.0,6.5
```

- `distance_cm` is blank when the sensor got no echo.
- `seq` restarts at 0 whenever the sender reboots.
- Each row is written to disk immediately, so a power cut loses at most the reading being written.
- At one reading every 5 minutes, the file grows by about 15 KB a day.

### Alerts

```
python3 monitor/aquanary_monitor.py \
--port /dev/ttyUSB0 \ # Or wherever your USB device is setup on (e.g. $ lsusb)
--threshold 50 \
--host user@server \
--command /path/to/script.sh
```

The script receives the distance in cm as its last argument (`$1` in a shell script with no other arguments).

To be alerted when the sender's battery runs low, add `--battery-command /path/to/battery.sh`. The script receives the voltage as its last argument. The default low level is 3.5 V (`--battery-low`), which is close to empty for a LiPo.

To also be alerted when readings stop arriving, add a silence script:

```
python3 monitor/aquanary_monitor.py \
--port /dev/ttyUSB0 \ # Or wherever your USB device is setup on (e.g. $ lsusb)
--threshold 50 \
--host user@server \
--command /path/to/script.sh \
--silence-command /path/to/silence.sh \
--silence-minutes 20
```

The silence script receives the minutes since the last reading as its last argument. Set `--silence-minutes` to several send intervals, so that a few lost packets don't set it off. The default of 20 minutes allows for 3 missed packets at a 5-minute send interval.

Every option can be combined: for example, `--csv` with any of the alerts. `--threshold` and `--command` go together, and every alert needs `--host`.

### Running on a Raspberry Pi

[`monitor/aquanary-monitor.service`](monitor/aquanary-monitor.service) starts the monitor when the Pi boots and restarts it if it stops.

#### Requirements

**Hardware**

- Any Raspberry Pi with a USB port, running Raspberry Pi OS. On a Pi Zero, you'll also need a USB OTG adapter.
- A USB-C **data** cable from the Pi to the receiver Heltec. Some USB-C cables only carry power; with one of those the receiver gets power but never appears as a serial port.
- A reliable power supply for the Pi, since it also powers the receiver.
- A network connection, so the Pi can set its clock (see [Clock](#clock)) and reach the alert host.

**Software**

| Requirement                                | Needed for                            | How to install or check                                                                                                                                                                                                       |
| ------------------------------------------ | ------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Python 3.6 or newer (newer is encouraged!) | Everything                            | Preinstalled on Raspberry Pi OS. Check with `python3 --version`.                                                                                                                                                              |
| **pyserial**                               | Everything                            | `sudo apt install python3-serial`. Check with `python3 -c "import serial; print(serial.__version__)"`. Don't use `pip install pyserial` here: Raspberry Pi OS blocks it with an "externally-managed-environment" error.       |
| Serial port access                         | Everything                            | `sudo usermod -aG dialout $USER`, then log out and back in. Check that `groups` lists `dialout`.                                                                                                                              |
| systemd                                    | Starting at boot                      | Preinstalled on Raspberry Pi OS.                                                                                                                                                                                              |
| SSH client and key-based login             | Alerts only                           | The SSH client is usually preinstalled; if `ssh -V` fails, run `sudo apt install openssh-client`. Then run `ssh-keygen` and `ssh-copy-id user@server`, and check that `ssh user@server true` works without a password prompt. |
| git                                        | Optional, for copying this repository | `sudo apt install git`                                                                                                                                                                                                        |

#### Clock

The CSV timestamps come from the Pi's clock. Most Raspberry Pi models have no battery-backed clock, so after a power cut the time is wrong until the Pi syncs over the network. Check with `timedatectl`: it should show `System clock synchronized: yes`. Without a network connection, add a real-time clock module (or, on a Pi 5, a battery for its built-in clock).

#### Installing

1. Copy this repository to the Pi, for example to `~/aquanary`.
2. Install the [requirements](#requirements) and create the data folder: `mkdir -p ~/aquanary-data`
3. Find the receiver's permanent port name with `ls /dev/serial/by-id/`. The name `/dev/ttyUSB0` can change if other USB serial devices are plugged in; the `/dev/serial/by-id/...` name doesn't. `ls` prints only the name, so put `/dev/serial/by-id/` in front of it. For example, if `ls` prints:
   ```
   usb-Silicon_Labs_CP2102_USB_to_UART_Bridge_Controller_0001-if00-port0
   ```
   the port to use is:
   ```
   --port /dev/serial/by-id/usb-Silicon_Labs_CP2102_USB_to_UART_Bridge_Controller_0001-if00-port0
   ```
   Without the `/dev/serial/by-id/` prefix, the monitor logs `could not open port ... No such file or directory` every 5 seconds.
4. Edit `monitor/aquanary-monitor.service`: replace `YOUR_USER` with your username (run `whoami`), set `--port` to the port from step 3, and add any alert options to the `ExecStart` line.
5. Install and start it:
   ```
   sudo cp monitor/aquanary-monitor.service /etc/systemd/system/
   sudo systemctl daemon-reload
   sudo systemctl enable --now aquanary-monitor
   ```
6. Check that it's running and receiving readings: `systemctl status aquanary-monitor` and `journalctl -u aquanary-monitor -f`

After editing the service file again, repeat step 5's `cp` and `daemon-reload`, then `sudo systemctl restart aquanary-monitor`.

### Behavior

- **Noise:** the distance must be below the threshold for 2 valid readings in a row (`--consecutive`). At a 5-minute send interval, an alert can take up to 10 minutes.
- **One alert per event:** after alerting, it won't alert again until the distance rises 2 cm above the threshold (`--clear-margin`).
- **No echo:** readings of `-1.0` are logged but never trigger an alert.
- **Failed scripts:** if the SSH command fails, it tries again on the next reading below the threshold.
- **Lost connection:** if the USB connection drops, it retries every 5 seconds.
- **Low battery:** with `--battery-command`, it runs that script once when the voltage is below `--battery-low` for 2 readings in a row, and again only after the voltage has recovered by 0.2 V. Readings under 2.5 V are treated as no battery connected and are ignored.
- **Silence:** with `--silence-command`, it runs that script once when no reading has arrived for `--silence-minutes`, including if none ever arrive after starting. If the script fails, it retries every 60 seconds. The timer also keeps running while the USB connection is down. When readings come back it logs that and watches for the next silence.
- **What silence can't tell you:** it could mean the sender lost power, the radio link failed, or the receiver or its USB connection failed. Falling battery readings just before the silence point to power loss. Any valid reading counts as proof of life, including a no-echo reading, so a failed sensor with working radio is not reported as silence.
- **The monitor has to be running:** if the computer running it is off or the program has stopped, no alerts can fire and no readings are recorded.

## Gotchas

1. **Blind zone.** The JSN-SR04T can't measure anything closer than about **20–25 cm**. Inside that range you get junk or a fixed value. Mount the sensor at least 25 cm above the highest level the water can reach.
2. **Point it at a flat, wide surface** when testing, like a wall or ceiling. The beam is fairly wide, and narrow objects or angled surfaces give erratic readings.
3. **Temperature affects the speed of sound** by about 0.17% per °C. For better accuracy, add a temperature sensor such as a DS18B20 and use `speed = 331.3 + 0.606 * tempC` (m/s).
4. **Mode resistor.** Newer sensor boards (v2/v3) have a resistor pad, often labeled R27, that switches the output mode, for example to serial UART output. Leave it unpopulated to get the standard trigger/echo mode these sketches use.
5. **Always pass a timeout to `pulseIn`.** It blocks until the echo arrives or the timeout expires. Without one, a missing echo could block for up to a second.
6. **Ping interval.** Leave at least ~60 ms between pings so old echoes die down.
7. **Range testing.** Start with both boards in the same room, then move the receiver away while watching RSSI and message numbers. See [Field test](#field-test) for what to aim for.
8. **OLED upside down?** Add `display.flipScreenVertically();` after `display.init();` in the receiver.
