"""Full-system checks against the STM32 console and the attached display EEPROM."""
import re

import pytest

pytestmark = pytest.mark.hardware


def read_image(dut, target):
    size = {"cc": 512, "display": 256}[target]
    response = dut.query(f"eeprom read {target} 00 {size}")
    data = bytearray()
    for line in response.splitlines():
        match = re.fullmatch(r"0x([0-9A-F]{3}) ((?:[0-9A-F]{2},){15}[0-9A-F]{2})", line)
        assert match, f"{target} malformed dump row: {line!r}"
        assert int(match[1], 16) == len(data), f"{target} missing or repeated row: {line}"
        data.extend(bytes.fromhex(match[2].replace(",", " ")))
    assert len(data) == size
    return bytes(data)


def record_report(data, offset, length):
    low = data[offset:offset + length]
    high = data[offset + 128:offset + 128 + length]
    a, b = sum(low) % 256 == 0, sum(high) % 256 == 0
    if not (a or b):
        return "invalid"
    if a and b and low != high:
        return "conflict"
    label = "match" if a and b else "low-only" if a else "high-only"
    value = int.from_bytes((low if a else high)[:-1], "big")
    return f"{label} raw={value}"


def check_status(dut, cc, panel):
    lines = dut.query("eeprom sync status").splitlines()
    for name, image in (("cc", cc), ("display", panel)):
        for addr, length in ((0, 5), (5, 3), (8, 5), (16, 5)):
            expected = f"{name} 0x{addr:02X} {record_report(image, addr, length)}"
            assert expected in lines, (expected, lines)
    diffs = [f"0x{i:02X} cc={a:02X} display={b:02X}"
             for i, (a, b) in enumerate(zip(cc, panel)) if a != b]
    assert [line for line in lines if line.startswith("0x")] == diffs
    state = "different" if diffs else "equal"
    assert lines[-1] == f"sync={state} differences={len(diffs)}"


def test_compare_and_reboot(jig, dut):
    cc = read_image(dut, "cc")
    panel = read_image(dut, "display")
    check_status(dut, cc, panel)
    dut.reboot(jig)
    assert read_image(dut, "cc") == cc
    assert read_image(dut, "display") == panel
    check_status(dut, cc, panel)


def test_read_limits(jig, dut):
    for target, last in (("cc", "1FF"), ("display", "FF")):
        result = dut.query(f"eeprom read {target} {last}")
        assert re.fullmatch(rf"0x{int(last, 16):03X} [0-9A-F]{{2}}", result), result
        for args in (f"{last} 2", "00 0", "00 -1", "xyz"):
            assert dut.query(f"eeprom read {target} {args}").startswith("ERR")
    assert dut.query("eeprom read 00 5") == dut.query("eeprom read cc 00 5")


@pytest.fixture
def backup_dir(request, tmp_path):
    if not request.config.getoption("--eeprom-writes"):
        pytest.skip("Requires --eeprom-writes and a spare panel")
    return tmp_path


@pytest.mark.eeprom_write
def test_sync_and_restore(backup_dir, jig, dut):
    cc = read_image(dut, "cc")
    panel = read_image(dut, "display")
    assert cc[:256] == panel, "Resolve existing differences before testing writes"
    assert "from_cc|from_display" in dut.query("help"), "Update controller firmware first"
    (backup_dir / "cc.bin").write_bytes(cc)
    (backup_dir / "display.bin").write_bytes(panel)
    print(f"Pre-test EEPROM backups in {backup_dir}")

    def write(target, addr, data):
        cmd = f"eeprom write {target} {addr:X} {data.hex(',')}"
        assert dut.query(cmd) == "OK", cmd

    # Last two shared bytes are for this spare panel only. Their production
    # meaning is unknown. Use the local tail to detect unintended full copies.
    changed = bytes(b ^ 0xFF for b in cc[254:256])
    local = bytes(b ^ 0x55 for b in cc[510:])
    try:
        write("cc", 510, local)
        write("cc", 254, changed)
        edited = cc[:254] + changed + cc[256:510] + local
        dut.reboot(jig)
        assert read_image(dut, "cc") == edited
        assert read_image(dut, "display") == panel
        check_status(dut, edited, panel)

        assert dut.query("eeprom sync from_display") == "OK synced display -> cc"
        expected = cc[:510] + local
        assert read_image(dut, "cc") == expected
        assert read_image(dut, "display") == panel
        check_status(dut, expected, panel)

        write("display", 254, changed)
        assert read_image(dut, "display") == panel[:254] + changed
        assert read_image(dut, "cc") == expected
        check_status(dut, expected, panel[:254] + changed)
        assert dut.query("eeprom sync from_cc") == "OK synced cc -> display"
        assert read_image(dut, "display") == panel
        assert read_image(dut, "cc") == expected
        check_status(dut, expected, panel)
    finally:
        # Restore each range independently even if another restore fails.
        errors = []
        for target, addr, original in (("display", 254, panel[254:]),
                                       ("cc", 254, cc[254:256]), ("cc", 510, cc[510:])):
            try:
                write(target, addr, original)
            except Exception as exc:
                errors.append(str(exc))
        assert not errors, f"Restore failed, backups in {backup_dir}: {errors}"
        assert read_image(dut, "cc") == cc
        assert read_image(dut, "display") == panel


def test_synchronized_record_health(jig, dut):
    """Acceptance check for a paired CC and panel with the four legacy records."""
    cc = read_image(dut, "cc")
    panel = read_image(dut, "display")
    check_status(dut, cc, panel)
    differences = [f"0x{i:02X}" for i, (a, b) in enumerate(zip(cc, panel)) if a != b]
    assert not differences, f"CC and display disagree at {differences}"
    for addr, length in ((0, 5), (5, 3), (8, 5), (16, 5)):
        report = record_report(cc, addr, length)
        assert report.startswith("match "), f"Record 0x{addr:02X}: {report}"
