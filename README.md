# aquanary

Measure water levels on a small body of water to message out the current water levels via radio.

A **sender** board next to the water reads a JSN-SR04T ultrasonic sensor and transmits the distance over LoRa. A **receiver** board somewhere else picks up the readings and shows them on its OLED display and the serial monitor.

```
JSN-SR04T ──► Heltec V3 (sender) ~~~ LoRa 915 MHz ~~~► Heltec V3 (receiver) ──► OLED + serial
```

## Hardware

- 2 × [Heltec WiFi LoRa 32 V3](https://heltec.org/project/wifi-lora-32-v3/) (ESP32-S3 + SX1262 LoRa radio + 0.96" OLED). Use the 863–928 MHz version in the US and EU.
- 2 × antennas for the matching band (usually included)
- JSN-SR04T waterproof ultrasonic distance sensor (transducer + driver board)
- 1 kΩ and 2 kΩ resistors (for the Echo voltage divider). A 2.2 kΩ resistor in place of the 2 kΩ also works.

> **Always connect the antenna before powering a board.** Transmitting without an antenna can damage the LoRa radio.

## Wiring the sender

The JSN-SR04T comes in two parts: the waterproof transducer on a cable, and a small driver board. The driver board connects to the sender Heltec. The receiver needs no wiring beyond its antenna.

| JSN-SR04T | Heltec V3 (sender) | Notes |
|---|---|---|
| **5V** | **5V** | Live when USB is plugged in. Don't use 3V3: most sensor board versions give unreliable readings below 5V. |
| **GND** | **GND** | |
| **Trig** | **47** | A 3.3V signal is enough to trigger it. |
| **Echo** | **48** through a voltage divider | Echo outputs 5V, and the ESP32-S3's GPIO pins are not 5V tolerant. |

Echo voltage divider (5V → about 3.3V):

```
Echo ──[ 1kΩ ]──┬── 48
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

Both boards can run from a 3.7V LiPo on the battery connector. Test whether the 5V pin still has power on battery alone with a multimeter. If it doesn't, power the sensor from a 5V boost converter fed by the battery, and connect the converter's ground to GND.

## Software setup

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
Sent: aquanary,0,87.4
```

The receiver prints this, and shows the latest distance on its OLED:

```
aquanary receiver
Listening
#0  distance 87.4 cm  (RSSI -42 dBm  SNR 9.8)
```

### Radio settings

The radio settings are at the top of both sketches and **must match** on the sender and receiver:

| Setting | Value | Notes |
|---|---|---|
| Frequency | 915.0 MHz | US ISM band. Use 868.0 in the EU. |
| Bandwidth | 125 kHz | |
| Spreading factor | 9 | Higher (up to 12) reaches further but each packet takes longer to send. |
| Coding rate | 4/7 | |
| TX power | 14 dBm | The SX1262 can go up to 22 dBm. |

### Message format

Each packet is plain text: `aquanary,<seq>,<distance_cm>`, for example `aquanary,42,87.4`.

- `seq` counts up from 0 each time the sender boots. A gap in the numbers on the receiver means packets were lost.
- `distance_cm` is the median of 5 pings. `-1.0` means none of the pings got an echo.
- The receiver ignores packets that don't start with `aquanary,`.

The sender transmits every 10 seconds (`SEND_INTERVAL_MS`).

### How the distance is measured

1. The sketch sends a 20 µs HIGH pulse on Trig, which makes the sensor emit an ultrasonic ping.
2. The sensor holds Echo HIGH for the round-trip time of that ping.
3. `pulseIn` measures that time, and the sketch converts it to distance: `distance_cm = duration_us * 0.0343 / 2`. The speed of sound is about 0.0343 cm/µs, and the division by 2 accounts for the trip out and back.

## Gotchas

1. **Blind zone.** The JSN-SR04T can't measure anything closer than about **20–25 cm**. Inside that range you get junk or a fixed value. Mount the sensor at least 25 cm above the highest level the water can reach.
2. **Point it at a flat, wide surface** when testing, like a wall or ceiling. The beam is fairly wide, and narrow objects or angled surfaces give erratic readings.
3. **Temperature affects the speed of sound** by about 0.17% per °C. For better accuracy, add a temperature sensor such as a DS18B20 and use `speed = 331.3 + 0.606 * tempC` (m/s).
4. **Mode resistor.** Newer sensor boards (v2/v3) have a resistor pad, often labeled R27, that switches the output mode, for example to serial UART output. Leave it unpopulated to get the standard trigger/echo mode these sketches use.
5. **Always pass a timeout to `pulseIn`.** It blocks until the echo arrives or the timeout expires. Without one, a missing echo could block for up to a second.
6. **Ping interval.** Leave at least ~60 ms between pings so old echoes die down.
7. **Range testing.** Start with both boards in the same room, then move the receiver away while watching RSSI. Below about -120 dBm, packets start getting lost. Raise the spreading factor (on both boards) for more range.
8. **OLED upside down?** Add `display.flipScreenVertically();` after `display.init();` in the receiver.

## Feather HUZZAH ESP8266 test sketch

[`aquanary/aquanary.ino`](aquanary/aquanary.ino) is the original single-board test for an [Adafruit Feather HUZZAH ESP8266](https://learn.adafruit.com/adafruit-feather-huzzah-esp8266/overview). It reads the sensor and prints the distance to serial, with no radio. Wire the sensor's 5V to the Feather's **USB** pin, Trig to **14**, and Echo to **12** through the same voltage divider.
