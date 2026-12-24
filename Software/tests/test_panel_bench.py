import time

import pytest

pytestmark = pytest.mark.hardware


def test_panel_transfers(jig, dut):
    jig.set_ignition(True)
    time.sleep(0.15)
    # Exercise all five drivers. ACKs can be tested, visible segments cannot.
    for command in ("display refresh", "display demo", "C2,0", "S100", "B100",
                    "O99999", "T0001", "E2", "C2,3", "display live 10000"):
        assert dut.query(command) == "OK", command
        time.sleep(0.1)
        status = dut.query("display")
        assert "display=ready pending=0x00 failed=0x00" in status, (command, status)
        if command.startswith("C2,"):
            assert dut.query("C0,2") == f"fill={command[-1]}"
    assert "pulses/km=10000" in status
    jig.set_speed(50)
    time.sleep(0.5)
    assert "failed=0x00" in dut.query("display")
    for bad in ("S101", "B101", "E3", "O100000", "T10000", "C2,4", "display live 0"):
        assert dut.query(bad).startswith("ERR"), bad


def test_charger_blocks_drive_at_boot(jig, dut):
    # Power-off resets D4 to charger connected. Keep it there through boot.
    dut.reboot(jig)
    jig.set_reverse(True)
    jig.set_ignition(True)
    time.sleep(1.5)
    for command, expected in (("read CHARGER_STOP_SIG", "CHARGER_STOP_SIG=1"),
                              ("standby", "standby=1"),
                              ("read RELAY_K3", "RELAY_K3=1"),
                              ("read RELAY_K1", "RELAY_K1=0")):
        assert dut.query(command) == expected
    assert not jig.read_relay()
    jig.set_charger(False)
    time.sleep(0.2)
    assert dut.query("standby") == "standby=1"
    assert dut.query("read RELAY_K3") == "RELAY_K3=1"
    assert not jig.read_relay()


def test_panel_ignition(jig, dut):
    for enabled in (False, True, False, True):
        jig.set_ignition(enabled)
        time.sleep(0.15)
        assert dut.query("read IGNITION_ON_SIG") == f"IGNITION_ON_SIG={int(not enabled)}"
        status = dut.query("display")
        assert "display=ready pending=0x00 failed=0x00" in status, status
        assert f"ignition={'on' if enabled else 'off'}" in status, status
        if not enabled:
            assert dut.query("display demo") == "OK"
            time.sleep(0.1)
            assert "ignition=off" in dut.query("display")
