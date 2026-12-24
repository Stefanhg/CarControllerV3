import os
import time
from pathlib import Path

from serial import Serial
import pytest

from utils.software_test_jig_sw.test_jig import Jig

DUT_SERIAL = os.environ.get("DUT_SERIAL", "/dev/ttyUSB0")
JIG_SERIAL = os.environ.get("TEST_JIG_SERIAL", "/dev/ttyUSB1")
PROMPT = b"\r\n> "


def pytest_addoption(parser):
    parser.addoption("--eeprom-writes", action="store_true",
                     help="Run reversible EEPROM writes on a spare bench panel")


def require_port(port):
    if port.startswith("/dev/") and not Path(port).exists():
        pytest.skip(f"Hardware port {port} unavailable")


class DUT:
    def __init__(self, enable_log=True):
        self.enable_log = enable_log
        self.serial = Serial(
            DUT_SERIAL,
            baudrate=115200,
            timeout=5,
            write_timeout=1,
        )
        self.serial.reset_input_buffer()

    def debug(self, message: str):
        if self.enable_log:
            print(message)

    def send_command(self, command: str):
        if "\n" not in command:
            command += "\n"
        self.debug(f"Sending command: {command}")
        self.serial.write(command.encode())
        self.serial.flush()

    def reboot(self, jig):
        # Panel fill is RAM-only and starts at 3. Prove a reset independently
        # of the boot banner, which can be lost while the UART powers up.
        assert self.query("C2,0") == "OK", "Could not set the RAM reboot marker"
        time.sleep(0.1)
        assert self.query("C0,2") == "fill=0", "RAM reboot marker did not latch"

        jig.set_power(False)
        time.sleep(1)
        jig.set_power(True)
        time.sleep(1)
        self.serial.reset_input_buffer()

        response = self.query("C0,2")
        if response == "fill=0":
            raise AssertionError("RAM marker survived power cycle. Check DUT power and backfeeding.")
        if response != "fill=3":
            raise AssertionError(f"Expected boot default fill=3, received {response!r}")

    def read_response(self):
        raw = self.serial.read_until(PROMPT)
        if not raw.endswith(PROMPT):
            raise TimeoutError(f"Timed out waiting for UART prompt; received {raw!r}")
        resp = raw.decode("utf-8").strip()
        self.debug(f"Received response: {resp}")
        return resp

    def query(self, command):
        self.send_command(command)
        return self.read_response().removesuffix("\r\n>").strip()

    def help(self):
        self.send_command("help")
        return self.read_response()


@pytest.fixture
def jig():
    require_port(DUT_SERIAL)
    require_port(JIG_SERIAL)
    assert os.path.realpath(DUT_SERIAL) != os.path.realpath(JIG_SERIAL)
    jig = Jig(JIG_SERIAL)
    try:
        jig.set_power(False)
        time.sleep(0.3)
        jig.set_power(True)
        jig.set_charger(False)
        time.sleep(1)
        yield jig
    finally:
        try:
            jig.set_power(False)  # Also clears ignition, reverse and speed.
        finally:
            jig.close()


@pytest.fixture
def dut():
    require_port(DUT_SERIAL)
    device = DUT()
    try:
        yield device
    finally:
        device.serial.close()
