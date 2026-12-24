import re
import time

import pytest

pytestmark = pytest.mark.hardware


def test_speedometer(jig, dut):
    for speed in (0, 5, 20, 50, 80, 0):
        jig.set_speed(speed)
        time.sleep(0.35)
        dut.send_command("speed 10000")
        response = dut.read_response()
        match = re.search(
            r"^speed=(\d+\.\d+) km/h pulses=(\d+) elapsed_ms=(\d+)\r?$",
            response,
            re.MULTILINE,
        )
        assert match is not None, f"Unexpected controller response: {response!r}"
        measured = float(match.group(1))
        if speed == 0:
            assert measured == 0, response
        else:
            assert measured == pytest.approx(speed, abs=4.5), response


def test_reverse_relay(jig, dut):
    def query(command):
        dut.send_command(command)
        return dut.read_response()

    def check(stage, ignition, reverse, speed, expected):
        time.sleep(0.15)  # Allow the contacts to settle.
        pins = {}
        for name in ("IGNITION_ON_SIG", "REV_SIG", "RELAY_K1"):
            response = query(f"read {name}")
            match = re.search(rf"^{name}=([01])\r?$", response, re.MULTILINE)
            assert match, f"{stage}: expected {name}, received {response!r}"
            pins[name] = int(match[1])

        contact = int(jig.read_relay())
        # U16 and U11 invert the independent D5 and D6 signals.
        if (pins["IGNITION_ON_SIG"] != 1 - ignition
                or pins["REV_SIG"] != 1 - reverse
                or pins["RELAY_K1"] != expected or contact != expected):
            measured = query("speed 10000")
            pytest.fail(
                f"{stage}\n"
                f"Jig D5 ignition={ignition} D6 reverse={reverse} speed={speed} km/h\n"
                f"MCU PB12={pins['IGNITION_ON_SIG']} PB4={pins['REV_SIG']} "
                f"(expected PB12={1 - ignition} PB4={1 - reverse}) PD6={pins['RELAY_K1']} contact D7={contact} expected K1={expected}\n"
                f"MCU speed sample: {measured}"
            )

    # Establish a known baseline even if opening the serial port did not reset the Uno.
    jig.set_ignition(False)
    jig.set_reverse(False)
    jig.set_speed(0)
    time.sleep(1.3)
    check("idle", 0, 0, 0, 0)
    jig.set_reverse(True)
    check("reverse with ignition off", 0, 1, 0, 0)
    jig.set_ignition(True)
    check("engage at rest", 1, 1, 0, 1)
    jig.set_reverse(False)
    check("release at rest", 1, 0, 0, 0)

    jig.set_speed(50)
    time.sleep(1.3)
    jig.set_reverse(True)
    check("block engagement at speed", 1, 1, 50, 0)
    jig.set_speed(5)
    time.sleep(1.3)
    check("engage after slowing", 1, 1, 5, 1)
    jig.set_speed(50)
    time.sleep(1.3)
    jig.set_reverse(False)
    check("hold reverse at speed", 1, 0, 50, 1)
    jig.set_ignition(False)
    check("ignition cutoff at speed", 0, 0, 50, 0)
    jig.set_reverse(True)
    jig.set_ignition(True)
    check("restart at speed", 1, 1, 50, 0)
    jig.set_speed(0)
    time.sleep(1.3)
    check("engage after stopping", 1, 1, 0, 1)
    jig.set_ignition(False)
    check("ignition cutoff at rest", 0, 1, 0, 0)


def test_charger_standby(jig, dut):
    def check(plugged, standby, reverse, cutoff):
        time.sleep(0.15)
        for name, value in (("CHARGER_STOP_SIG", plugged), ("standby", standby),
                            ("RELAY_K3", cutoff), ("RELAY_K1", reverse)):
            dut.send_command("standby" if name == "standby" else f"read {name}")
            response = dut.read_response()
            assert f"{name}={value}" in response.splitlines(), response
        assert jig.read_relay() == bool(reverse)

    time.sleep(0.4)  # Complete the initial speed window.
    jig.set_reverse(True)
    jig.set_ignition(True)
    check(0, 0, 1, 0)
    jig.set_speed(50)
    time.sleep(1.3)
    jig.set_charger(True)
    check(1, 1, 0, 1)
    jig.set_speed(0)
    time.sleep(1.3)
    check(1, 1, 0, 1)
    jig.set_charger(False)
    check(0, 1, 0, 1)
    jig.set_ignition(False)
    check(0, 0, 0, 1)
    jig.set_ignition(True)
    check(0, 0, 1, 0)


def test_direction_speed_threshold(jig, dut):
    """Bracket the 48-pulse threshold with margin for sample timing."""
    jig.set_speed(18)
    time.sleep(1.5)
    jig.set_ignition(True)
    jig.set_reverse(True)
    for speed, expected in ((18, 0), (12, 1)):
        if speed == 12:
            jig.set_speed(speed)
        time.sleep(1.5)
        sample = dut.query("speed 10000")
        match = re.search(r"speed=([\d.]+) km/h", sample)
        assert match and float(match[1]) == pytest.approx(speed, abs=4.5), sample
        assert dut.query("read RELAY_K1") == f"RELAY_K1={expected}", sample
        assert jig.read_relay() == bool(expected), sample
