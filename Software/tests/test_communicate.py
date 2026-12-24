import pytest

pytestmark = pytest.mark.hardware


def test_help_command(jig, dut):
    response = dut.help()
    assert "help" in response.lower()