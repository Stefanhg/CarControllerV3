import pytest

from conftest import DUT


class FakeSerial:
    def __init__(self, response):
        self.response = response
        self.written = b""

    def write(self, data):
        self.written += data

    def flush(self):
        pass

    def read_until(self, expected):
        assert expected == b"\r\n> "
        return self.response


def test_help_reads_complete_response():
    dut = DUT.__new__(DUT)
    dut.enable_log = False
    dut.serial = FakeSerial(b"help\r\nCommands:\r\n  help show commands\r\n> ")

    response = dut.help()

    assert dut.serial.written == b"help\n"
    assert "Commands:" in response
    assert "show commands" in response


def test_echo_without_response_times_out():
    dut = DUT.__new__(DUT)
    dut.enable_log = False
    dut.serial = FakeSerial(b"help\r\n")

    with pytest.raises(TimeoutError, match="waiting for UART prompt"):
        dut.help()


def test_sync_arrow_is_not_a_prompt():
    dut = DUT.__new__(DUT)
    dut.enable_log = False
    dut.serial = FakeSerial(b"\r\nOK synced cc -> display\r\n> ")
    assert dut.query("eeprom sync from_cc") == "OK synced cc -> display"


@pytest.fixture
def reboot_dut(monkeypatch):
    from unittest.mock import Mock

    monkeypatch.setattr("conftest.time.sleep", lambda _: None)
    dut = DUT.__new__(DUT)
    dut.enable_log = False
    dut.serial = Mock()
    return dut


@pytest.mark.parametrize("noise", [b"", b"\x00\x0c\n> ", b"\xff\x80, 8-N-1. Type help.\r\n> "])
def test_reboot_ignores_startup_noise(reboot_dut, noise):
    from unittest.mock import Mock, call

    serial = reboot_dut.serial
    replies = [b"OK\r\n> ", b"fill=0\r\n> "]
    serial.read_until.side_effect = lambda delimiter: replies.pop(0)
    serial.reset_input_buffer.side_effect = replies.clear

    def power(on):
        if on:
            replies.append(noise)

    def send(data):
        if not replies:
            replies.append(b"fill=3\r\n> ")

    serial.write.side_effect = send
    jig = Mock()
    jig.set_power.side_effect = power
    reboot_dut.reboot(jig)
    assert jig.set_power.call_args_list == [call(False), call(True)]
    assert serial.write.call_args_list == [call(b"C2,0\n"), call(b"C0,2\n"), call(b"C0,2\n")]


@pytest.mark.parametrize("reply,error", [
    (b"fill=0\r\n> ", AssertionError),
    (b"fill=2\r\n> ", AssertionError),
    (b"\r\n> ", AssertionError),
    (b"", TimeoutError),
])
def test_reboot_requires_reset_marker(reboot_dut, reply, error):
    from unittest.mock import Mock

    reboot_dut.serial.read_until.side_effect = [b"OK\r\n> ", b"fill=0\r\n> ", reply]
    with pytest.raises(error):
        reboot_dut.reboot(Mock())


def test_failed_marker_stops_before_power_cycle(reboot_dut):
    from unittest.mock import Mock

    jig = Mock()
    reboot_dut.serial.read_until.side_effect = [b"OK\r\n> ", b"fill=3\r\n> "]
    with pytest.raises(AssertionError, match="did not latch"):
        reboot_dut.reboot(jig)
    jig.set_power.assert_not_called()
