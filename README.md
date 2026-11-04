# aquanary

Measure water levels on a small body of water to message out the current water levels via radio.

## Hardware

- [Adafruit Feather HUZZAH ESP8266](https://learn.adafruit.com/adafruit-feather-huzzah-esp8266/overview)
- JSN-SR04T waterproof ultrasonic distance sensor (transducer + driver board)
- 1 kΩ and 2 kΩ resistors (for the Echo voltage divider)

## Wiring

The JSN-SR04T comes in two parts: the waterproof transducer on a cable, and a small driver board. The driver board connects to the ESP8266.

| JSN-SR04T | Feather HUZZAH ESP8266 | Notes |
|---|---|---|
| **5V** | **USB** | This pin carries the 5V from the micro USB jack, so it is only live when USB is plugged in. Don't use 3V: most sensor board versions give unreliable readings below 5V. |
| **GND** | **GND** | |
| **Trig** | **14** (GPIO14) | A 3.3V signal is enough to trigger it. |
| **Echo** | **12** (GPIO12) through a voltage divider | Echo outputs 5V, and the Feather's GPIO pins are not 5V compatible. |

Echo voltage divider (5V → about 3.3V):

```
Echo ──[ 1kΩ ]──┬── 12 (GPIO12)
                │
             [ 2kΩ ]
                │
               GND
```

A 10k/20k pair or a logic-level shifter also works.

**Avoid pins 0, 2 and 15** for Trig and Echo. Those are boot-mode pins, and an attached sensor can stop the board from booting. Also leave RX and TX alone, since they connect to the USB-to-serial chip.

### Running on battery

The Feather has no 5V output when running from a LiPo battery: the USB pin is only live with USB plugged in, and BAT follows the battery voltage (nominally 3.7V). To run the sensor on battery, power it from a 5V boost converter fed by BAT, and connect the converter's ground to GND.

## Running the sketch

The sketch is in [`aquanary/aquanary.ino`](aquanary/aquanary.ino).

1. Install the [ESP8266 Arduino core](https://github.com/esp8266/Arduino) using the Arduino IDE Boards Manager.
2. Open `aquanary/aquanary.ino`, select the *Adafruit Feather HUZZAH ESP8266* board and the serial port, then upload.
3. Open the Serial Monitor at **115200 baud**. It prints a distance every half second:

   ```
   JSN-SR04T hello world
   Distance: 87.4 cm
   Distance: 87.6 cm
   ```

   If the sensor gets no echo, the line reads `No echo (out of range or check wiring)`.

### How it works

1. The sketch sends a 20 µs HIGH pulse on Trig, which makes the sensor emit an ultrasonic ping.
2. The sensor holds Echo HIGH for the round-trip time of that ping.
3. `pulseIn` measures that time, and the sketch converts it to distance: `distance_cm = duration_us * 0.0343 / 2`. The speed of sound is about 0.0343 cm/µs, and the division by 2 accounts for the trip out and back.

## Gotchas

1. **Blind zone.** The JSN-SR04T can't measure anything closer than about **20–25 cm**. Inside that range you get junk or a fixed value. Mount the sensor at least 25 cm above the highest level the water can reach.
2. **Point it at a flat, wide surface** when testing, like a wall or ceiling. The beam is fairly wide, and narrow objects or angled surfaces give erratic readings.
3. **Readings are noisy.** Take 5–7 readings about 60 ms apart and use the **median**. That removes most of the outliers.
4. **Temperature affects the speed of sound** by about 0.17% per °C. For better accuracy, add a temperature sensor such as a DS18B20 and use `speed = 331.3 + 0.606 * tempC` (m/s).
5. **Mode resistor.** Newer boards (v2/v3) have a resistor pad, often labeled R27, that switches the output mode, for example to serial UART output. Leave it unpopulated to get the standard trigger/echo mode this sketch uses.
6. **Watchdog.** `pulseIn` blocks until the echo arrives or the timeout expires, so always pass a timeout. Without one, a missing echo could block for up to a second and cause watchdog resets once WiFi is in use.
7. **Ping interval.** Leave at least ~60 ms between pings so old echoes die down. 250–500 ms is comfortable.
