"""Measure PB0 digital readback, not acoustic output."""
import time

import pytest


def check_cadence(dut):
    start = time.monotonic()
    changes = []
    while time.monotonic() - start < 3.2:
        line = dut.query("read BUZZER")
        assert line in ("BUZZER=0", "BUZZER=1"), line
        if not changes or changes[-1][1] != line:
            changes.append((round(time.monotonic() - start, 3), line))
        time.sleep(0.05)
    print(f"PB0 transitions (seconds): {changes}")
    assert len(changes) >= 6, f"Missing PB0 transitions: {changes}"
    # The first sample can land anywhere in a half-cycle.
    for (a, _), (b, _) in zip(changes[1:], changes[2:]):
        assert 0.35 <= b - a <= 0.65, f"Expected 500 ms between edges: {changes}"


@pytest.mark.hardware
def test_reverse_buzzer(jig, dut):
    jig.set_speed(0)
    jig.set_reverse(False)
    jig.set_ignition(False)
    jig.set_charger(False)
    time.sleep(1.4)  # Clear the ignition latch and complete the speed window.
    jig.set_ignition(True)
    time.sleep(0.15)
    idle = dut.query("read BUZZER")
    jig.set_reverse(True)
    try:
        time.sleep(0.15)
        state = [dut.query(cmd) for cmd in (
            "standby", "read CHARGER_STOP_SIG", "read IGNITION_ON_SIG",
            "read REV_SIG", "read RELAY_K1", "speed 10000",
        )]
        contact = jig.read_relay()
        print(f"Before sampling: {idle}, {state}, K1 contact={contact}")
        assert "RELAY_K1=1" in state, f"Reverse did not engage: {state}"

        check_cadence(dut)
        end = dut.query("read RELAY_K1")
    finally:
        jig.set_reverse(False)
        jig.set_ignition(False)

    time.sleep(0.15)
    stopped = dut.query("read BUZZER")
    assert end == "RELAY_K1=1", f"Reverse dropped during sampling: {end}"
    assert idle == stopped == "BUZZER=1", f"PB0 not released: {idle}, {stopped}"
    assert contact, "PB0 toggled but D7 did not report K1 closure"


@pytest.mark.hardware
def test_reverse_buzzer_mute(jig, dut):
    assert dut.query("buzzer reverse") == "buzzer reverse=on"
    time.sleep(0.5)  # Complete the initial speed window before engagement.
    jig.set_ignition(True)
    jig.set_reverse(True)
    try:
        time.sleep(0.15)
        assert dut.query("read BUZZER") == "BUZZER=0", "Expected an active beep before mute"
        assert jig.read_relay()
        assert dut.query("buzzer reverse off") == "buzzer reverse=off"
        assert dut.query("read BUZZER") == "BUZZER=1"
        for invalid in ("buzzer reverse on extra", "buzzer reverse yes", "buzzer on"):
            assert dut.query(invalid).startswith("ERR"), invalid
        assert dut.query("buzzer reverse") == "buzzer reverse=off"
        for _ in range(12):
            assert dut.query("read BUZZER") == "BUZZER=1"
            time.sleep(0.1)
        assert jig.read_relay()
        assert dut.query("buzzer reverse on") == "buzzer reverse=on"
        assert dut.query("read BUZZER") == "BUZZER=0"
        check_cadence(dut)
        assert jig.read_relay(), "K1 opened while re-enabling the buzzer"
    finally:
        jig.set_ignition(False)
        jig.set_reverse(False)


@pytest.mark.hardware
def test_reverse_buzzer_reset(jig, dut):
    assert dut.query("buzzer reverse off") == "buzzer reverse=off"
    try:
        for enabled in (True, False, True):
            jig.set_ignition(enabled)
            time.sleep(0.2)
            assert dut.query("read IGNITION_ON_SIG") == f"IGNITION_ON_SIG={int(not enabled)}"
            assert dut.query("buzzer reverse") == "buzzer reverse=off"
        jig.set_reverse(True)
        time.sleep(0.15)
        assert jig.read_relay()
        for _ in range(12):
            assert dut.query("read BUZZER") == "BUZZER=1", "Mute lost after ignition cycle"
            time.sleep(0.1)
        jig.set_reverse(False)
        jig.set_ignition(False)
        dut.reboot(jig)
        assert dut.query("buzzer reverse") == "buzzer reverse=on"
        assert dut.query("read BUZZER") == "BUZZER=1", "Unexpected beep at idle"
        # Power cycling the jig output also resets charger permission.
        jig.set_charger(False)
        time.sleep(0.4)
        jig.set_ignition(True)
        jig.set_reverse(True)
        time.sleep(0.15)
        assert jig.read_relay()
        check_cadence(dut)
    finally:
        jig.set_reverse(False)
        jig.set_ignition(False)
