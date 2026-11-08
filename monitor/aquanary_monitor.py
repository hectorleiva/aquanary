#!/usr/bin/env python3
"""Watch the aquanary receiver over USB serial and run a script on another
machine when the measured distance drops below a threshold, the sender's
battery runs low, or readings stop arriving."""

import argparse
import logging
import re
import shlex
import subprocess
import time

import serial

# Matches the receiver's serial output, for example:
#   #42  distance 87.4 cm  battery 3.91 V  (RSSI -42 dBm  SNR 9.8)
READING_RE = re.compile(r"^#(\d+)\s+distance\s+(-?\d+(?:\.\d+)?) cm\s+battery\s+(-?\d+(?:\.\d+)?) V\b")

RECONNECT_DELAY_S = 5
SSH_CONNECT_TIMEOUT_S = 10
REMOTE_COMMAND_TIMEOUT_S = 60
SERIAL_READ_TIMEOUT_S = 1
SILENCE_RETRY_DELAY_S = 60
BATTERY_CLEAR_MARGIN_V = 0.2
MIN_BATTERY_V = 2.5  # lower readings mean no battery is connected

log = logging.getLogger("aquanary")


def parse_reading(line):
    """Return (seq, distance_cm, battery_v) for a reading line, or None for anything else."""
    match = READING_RE.match(line.strip())
    if match is None:
        return None
    return int(match.group(1)), float(match.group(2)), float(match.group(3))


class ThresholdDetector:
    """Fires once each time a value stays below the threshold.

    It re-arms only after the value rises back above threshold + clear_margin,
    so readings hovering around the threshold don't fire repeatedly.
    """

    def __init__(self, threshold, consecutive, clear_margin):
        self.threshold = threshold
        self.consecutive = consecutive
        self.clear_margin = clear_margin
        self.armed = True
        self.below_count = 0

    def update(self, value):
        """Process one reading and return True if the alert should fire."""
        if not self.armed:
            if value >= self.threshold + self.clear_margin:
                self.armed = True
                self.below_count = 0
            return False

        if value >= self.threshold:
            self.below_count = 0
            return False

        self.below_count += 1
        if self.below_count < self.consecutive:
            return False
        self.armed = False
        return True

    def retry_on_next_reading(self):
        """Fire again on the next reading below the threshold."""
        self.armed = True
        self.below_count = self.consecutive - 1


class SilenceDetector:
    """Fires once when no reading has arrived for limit_s seconds."""

    def __init__(self, limit_s, now):
        self.limit_s = limit_s
        self.last_reading = now
        self.next_alert = now + limit_s  # None once the alert has been sent

    def record_reading(self, now):
        """Note a reading and return True if it ends an alerted silence."""
        was_alerted = self.next_alert is None
        self.last_reading = now
        self.next_alert = now + self.limit_s
        return was_alerted

    def update(self, now):
        """Return True if the alert should fire."""
        if self.next_alert is None or now < self.next_alert:
            return False
        self.next_alert = None
        return True

    def silent_minutes(self, now):
        return (now - self.last_reading) / 60

    def retry_after(self, now, delay_s):
        """Fire again after delay_s, unless a reading arrives first."""
        self.next_alert = now + delay_s


def run_remote_script(host, command, value):
    """Run the command over SSH with the value (a string) as its last argument."""
    remote_command = f"{command} {shlex.quote(value)}"
    ssh_command = [
        "ssh",
        "-o", "BatchMode=yes",
        "-o", f"ConnectTimeout={SSH_CONNECT_TIMEOUT_S}",
        host,
        remote_command,
    ]
    try:
        result = subprocess.run(ssh_command, timeout=REMOTE_COMMAND_TIMEOUT_S)
    except (OSError, subprocess.TimeoutExpired) as error:
        log.error("Remote script failed: %s", error)
        return False
    if result.returncode != 0:
        log.error("Remote script exited with code %d", result.returncode)
        return False
    return True


def check_silence(silence, args):
    if silence is None:
        return

    now = time.monotonic()
    if silence.update(now):
        minutes = silence.silent_minutes(now)
        log.warning("No readings for %.1f minutes, running silence script", minutes)
        if not run_remote_script(args.host, args.silence_command, f"{minutes:.1f}"):
            silence.retry_after(now, SILENCE_RETRY_DELAY_S)


def handle_line(line, detector, battery_detector, silence, args):
    reading = parse_reading(line)
    if reading is None:
        return

    # Any reading proves the radio link is alive, even a no-echo one.
    if silence is not None and silence.record_reading(time.monotonic()):
        log.info("Readings have resumed")

    seq, distance_cm, battery_v = reading
    if distance_cm < 0:  # -1.0 means the sensor got no echo
        log.info("#%d no echo, battery %.2f V", seq, battery_v)
    else:
        log.info("#%d distance %.1f cm, battery %.2f V", seq, distance_cm, battery_v)

        if detector.update(distance_cm):
            log.warning("%.1f cm is below %.1f cm, running remote script", distance_cm, args.threshold)
            if not run_remote_script(args.host, args.command, f"{distance_cm:.1f}"):
                detector.retry_on_next_reading()

    if battery_detector is not None and battery_v >= MIN_BATTERY_V and battery_detector.update(battery_v):
        log.warning("Battery at %.2f V is below %.2f V, running battery script", battery_v, args.battery_low)
        if not run_remote_script(args.host, args.battery_command, f"{battery_v:.2f}"):
            battery_detector.retry_on_next_reading()


def monitor(args):
    detector = ThresholdDetector(args.threshold, args.consecutive, args.clear_margin)
    battery_detector = None
    if args.battery_command is not None:
        battery_detector = ThresholdDetector(args.battery_low, args.consecutive, BATTERY_CLEAR_MARGIN_V)

    silence = None
    if args.silence_command is not None:
        silence = SilenceDetector(args.silence_minutes * 60, time.monotonic())

    while True:
        try:
            with serial.Serial(args.port, args.baud, timeout=SERIAL_READ_TIMEOUT_S) as port:
                log.info("Listening on %s", args.port)
                buffer = b""
                while True:
                    # readline returns a partial line if the read times out.
                    buffer += port.readline()
                    if buffer.endswith(b"\n"):
                        handle_line(buffer.decode("utf-8", errors="replace"), detector, battery_detector, silence, args)
                        buffer = b""
                    check_silence(silence, args)
        except (serial.SerialException, OSError) as error:
            log.error("Serial error: %s; retrying in %d s", error, RECONNECT_DELAY_S)
            time.sleep(RECONNECT_DELAY_S)
            check_silence(silence, args)


def parse_args():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", default="/dev/ttyUSB0", help="receiver's serial port (default: %(default)s)")
    parser.add_argument("--baud", type=int, default=115200, help="serial speed (default: %(default)s)")
    parser.add_argument("--threshold", type=float, required=True, help="alert when the distance in cm is below this")
    parser.add_argument("--host", required=True, help="SSH destination, for example user@server")
    parser.add_argument("--command", required=True, help="command to run on the host; receives the distance as its last argument")
    parser.add_argument("--consecutive", type=int, default=2, help="readings in a row needed to alert (default: %(default)s)")
    parser.add_argument("--clear-margin", type=float, default=2.0, help="cm above the threshold needed to re-arm (default: %(default)s)")
    parser.add_argument("--silence-command", help="command to run on the host when readings stop; receives the minutes of silence as its last argument")
    parser.add_argument("--silence-minutes", type=float, default=20.0, help="minutes without a reading before running --silence-command (default: %(default)s)")
    parser.add_argument("--battery-command", help="command to run on the host when the sender's battery is low; receives the voltage as its last argument")
    parser.add_argument("--battery-low", type=float, default=3.5, help="battery voltage that counts as low (default: %(default)s)")
    return parser.parse_args()


def main():
    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(levelname)s %(message)s")
    try:
        monitor(parse_args())
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
