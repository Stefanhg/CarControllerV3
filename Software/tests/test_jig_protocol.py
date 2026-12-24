from unittest.mock import Mock

import pytest

from utils.software_test_jig_sw.test_jig import Jig


@pytest.mark.parametrize("enabled", [False, True])
def test_direction_commands(enabled):
    jig = Jig.__new__(Jig)
    state = "on" if enabled else "off"
    jig._command = Mock(side_effect=[f"ignition={state}", f"reverse={state}", f"relay={state}"])
    jig.set_ignition(enabled)
    jig.set_reverse(enabled)
    assert jig.read_relay() is enabled
    assert [call.args[0] for call in jig._command.call_args_list] == [
        f"ignition {state}", f"reverse {state}", "relay"
    ]


def test_bad_feedback_is_not_off():
    jig = Jig.__new__(Jig)
    jig._command = Mock(return_value="reverse=off")
    with pytest.raises(RuntimeError):
        jig.read_relay()
    with pytest.raises(ValueError):
        jig.set_reverse("off")


@pytest.mark.parametrize("plugged,state", [(True, "on"), (False, "off")])
def test_charger_command(plugged, state):
    jig = Jig.__new__(Jig)
    jig._command = Mock(return_value=f"charger={state}")
    jig.set_charger(plugged)
    jig._command.assert_called_once_with(f"charger {state}")
