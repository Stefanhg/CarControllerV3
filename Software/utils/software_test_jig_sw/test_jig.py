import re
import time

from serial import Serial


class Jig:
    def __init__(self, port="/dev/ttyUSB1"):
        self.serial = Serial(port, baudrate=115200, timeout=0.2, write_timeout=1)
        time.sleep(2)  # Opening the Uno's serial port resets it.
        self.serial.reset_input_buffer()

    def _command(self, command):
        self.serial.write(f"{command}\n".encode("ascii"))
        self.serial.flush()
        deadline = time.monotonic() + 3
        while time.monotonic() < deadline:
            line = self.serial.readline().decode("ascii").strip()
            if line.startswith("ERR"):
                raise RuntimeError(f"Test jig rejected command: {line}")
            if line:
                return line

        raise TimeoutError(f"Timed out waiting for test jig response to {command!r}")

    def set_speed(self, speed_kmh):
        if not isinstance(speed_kmh, int) or not 0 <= speed_kmh <= 1000:
            raise ValueError("speed must be an integer from 0 to 1000 km/h")

        line = self._command(f"speed {speed_kmh}")
        match = re.fullmatch(
            r"speed=(\d+) km/h target=\d+\.\d+ Hz "
            r"\(10000 pulses/km, bench test\)",
            line,
        )
        if not match or int(match.group(1)) != speed_kmh:
            raise RuntimeError(f"Unexpected test jig response: {line}")
        return line

    def set_power(self, enabled):
        self._switch("power", enabled)

    def set_ignition(self, enabled):
        self._switch("ignition", enabled)

    def set_reverse(self, enabled):
        self._switch("reverse", enabled)

    def set_charger(self, plugged):
        self._switch("charger", plugged)

    def read_relay(self):
        line = self._command("relay")
        if line not in ("relay=on", "relay=off"):
            raise RuntimeError(f"Unexpected test jig response: {line}")
        return line == "relay=on"

    def _switch(self, name, enabled):
        if not isinstance(enabled, bool):
            raise ValueError(f"{name} requires a boolean")
        state = "on" if enabled else "off"
        line = self._command(f"{name} {state}")
        if line != f"{name}={state}":
            raise RuntimeError(f"Unexpected test jig response: {line}")

    def close(self):
        self.serial.close()
