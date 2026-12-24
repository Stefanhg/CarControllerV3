"""Read-only controller diagnostics while the jig changes the inputs."""
import re
import time

import pytest

pytestmark = pytest.mark.hardware


def test_status_io(jig, dut):
    pins = dut.query("list")
    report = dut.query("status")
    assert "State: IGNITION OFF" in report
    assert "Drive: BLOCKED" in report
    assert "+72 V: UNKNOWN" in report
    assert "Charging current: UNKNOWN" in report
    assert "K3 cutoff pin: ON" in report
    assert "conversion failed" not in report
    rows = re.findall(r"^P[A-Z]\d+\s+(\w+)\s+", report, re.MULTILINE)
    assert rows and rows == [line.split()[0] for line in pins.splitlines()]
    assert re.search(r"PA4 +12V_SENSE_ADC +ADC +\d+ / 4095", report)
    assert dut.query("faults clear").startswith("ERR")


def test_drive_diagnostics(jig, dut):
    def check(state, *details):
        time.sleep(0.2)
        report = dut.query("faults")
        assert f"State: {state} " in report, report
        assert "--- I/O" not in report
        for detail in details:
            assert detail in report, report

    jig.set_charger(True)
    check("CHARGER INTERLOCK", "[BLOCK] PB15", "[BLOCK] PB12")
    jig.set_ignition(True)
    check("CHARGER INTERLOCK", "Drive: BLOCKED")
    jig.set_charger(False)
    check("RESTART REQUIRED", "Restart latch")
    jig.set_ignition(False)
    check("IGNITION OFF", "[BLOCK] PB12")
    jig.set_ignition(True)
    check("FORWARD", "NO KNOWN SOFTWARE BLOCK")
    jig.set_speed(50)
    time.sleep(1.4)
    jig.set_reverse(True)
    check("DIRECTION HELD", "Requested: REVERSE", "K1 pin: FORWARD", "[HOLD]")
    assert not jig.read_relay()
    jig.set_speed(0)
    time.sleep(1.4)
    check("REVERSE", "K1 pin: REVERSE")
    assert jig.read_relay()
    jig.set_charger(True)
    check("CHARGER INTERLOCK", "K3 cutoff pin: ON")
    assert not jig.read_relay()
