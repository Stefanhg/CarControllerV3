# Testing approach

## Test in layers

Keep the vehicle's traction system isolated during firmware and jig testing.
Record the board revision, firmware build, wiring, test input, and observed
output so that a pass is reproducible.

1. **Build check** — from `Software/`, build the sole PlatformIO environment:

   ```sh
   pio run -e firmware
   ```

   Upload only when explicitly intended, using the ST-LINK:

   ```sh
   pio run -e firmware --target upload
   ```

2. **Host-side C checks** — the speedometer and charge-pump C checks use local
   HAL stubs and can run without DUT hardware. From `Software/`:

   ```sh
   cc -std=c11 -Wall -Wextra -I tests/speedometer \
     tests/speedometer/test_speedometer.c src/speedometer.c src/stm32c0xx_it.c \
     -o /tmp/test-speedometer && /tmp/test-speedometer

   cc -std=c11 -Wall -Wextra -I tests/charge_pump \
     tests/charge_pump/test_charge_pump.c src/charge_pump.c \
     -o /tmp/test-charge-pump && /tmp/test-charge-pump
   ```

   These are standalone executables, not pytest tests. A zero exit status means
   the assertions passed.

3. **DUT serial checks** — the firmware command interface runs at 115200 baud,
   8-N-1. `help`, `list`, `read`, and `speed` can inspect the current firmware;
   `write` and `mode` can change pin states/configuration and should only be
   used with the intended bench wiring.

4. **Speedometer hardware test** — this is the existing pytest hardware test.
   It opens the jig on `/dev/ttyUSB0` by default and the DUT on `/dev/ttyUSB1`.
   It powers the DUT on, checks generated speeds 0, 5, 20, 50, 80, and 0 km/h,
   then stops the signal and switches DUT power off in fixture cleanup. From
   `Software/`, with the project's Python environment and serial dependencies
   installed:

   ```sh
   TEST_JIG_SERIAL=/dev/ttyUSB0 .venv/bin/python -m pytest -q tests/test_speed.py
   ```

   Change `TEST_JIG_SERIAL` if the jig is on another port. The DUT port is
   currently fixed in `tests/conftest.py` at `/dev/ttyUSB1`.

## Hardware setup and interpretation

- Load the Uno sketch and the DUT firmware before running the hardware test.
- Connect the common ground and the jig's pin 3 pulse output to the DUT's
  speed-signal input. Confirm the input electrical interface is appropriate
  before connecting. In particular, do not apply 5 V to PA3 while the MCU is
  unpowered.
- Keep traction hardware disconnected/disabled. The test exercises the pulse
  input and speed report, not vehicle direction or traction behavior.
- The jig assumes **10,000 pulses/km solely for bench testing**. At this
  calibration its target frequency is `speed_kmh * 10000 / 3600` Hz. This is
  not the vehicle's established calibration.
- The DUT counts falling edges on PA3 and reports a recent sample. The sample
  is an interval average; low speeds have pulse quantization, and software EXTI
  may miss edges at sufficiently high frequencies or during long interrupt
  masking. The hardware test allows 4.5 km/h absolute error.
- Opening the Uno serial connection resets the jig. The Python jig client waits
  two seconds after opening its port for this reset.

## What has and has not been demonstrated

The owner reported that a 50 km/h jig setting produced approximately
50.40 km/h, and separately confirmed that the pulse reached the intended PCB
input at the expected frequency. Those are useful bench observations, not
calibration of the vehicle's sensor or proof of all speed ranges.

The original-firmware reference describes a 71.111 ms timer cadence, an 8-bit
counter delta, a 16-entry rolling sum divided by eight, and direction logic
that branches at processed count 5. The current replacement source instead
counts PA3 falling edges in a 32-bit software counter and forms approximately
100 ms samples. The direction table and original driving scheduler are not
implemented in this firmware as of these notes. See
[`project-notes.md`](project-notes.md) and the
[firmware reference](../Documentation/reverse_engineering/kewet-firmware-reference.md).

Do not treat a passing speedometer test as verification of the relay wiring,
direction behavior, ignition/charger transitions, EEPROM compatibility, or
other protections. Those are separate validation items.
