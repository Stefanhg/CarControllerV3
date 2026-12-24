# Manual bench checklist

Date ________   Board revision ________   Firmware ________   Tester ________

Copy this checklist for each run. Tick a box only after observing the expected
result. Record failures and anything skipped in the log below. The automated
[bench suite](README.md#hardware-bench-suite) complements these checks.

## Set up

1. Keep the vehicle, traction supply and motor controller disconnected. Use
   the isolated bench setup. Leave J4 disconnected from all external voltages.
2. Upload the STM32 firmware with `pio run -e firmware -t upload`. The current
   Uno sketch already supports these commands. Stop pytest before opening
   the serial ports.
3. Identify the adapters with `ls -l /dev/serial/by-id/` or
   `ls -l /dev/serial/by-path/`. Linux can swap the ttyUSB numbers.
   Open two serial monitors at **115200 baud, 8-N-1, newline (LF)**.
   Opening the Uno port resets the jig. Keep that monitor open.
4. Send one command at a time. **Jig** means the Uno, whose `help` lists
   `power`, `ignition`, `reverse`, `charger` and `relay`. **CC** means the
   controller with the `>` prompt. It responds after DUT power is on.

### Starting state

Run this block on the **jig** before each section. Wait one second between
power off and power on. Wait two seconds at the end for the speed window.

```text
power off
power on
ignition off
reverse off
speed 0
charger off
relay
```

Expect `relay=off`, a dark panel and silence. On the CC, `standby` should
report `standby=0` once the unplugged, ignition-off state is recognized.
The charger interlock and display blanking are independent.

## Reverse buzzer and K1

Before testing reverse, check the buzzer current rating or measure it
separately on a current-limited 5 V supply with the buzzer disconnected
from PB0. The board routes J6 pin 9 directly to PB0. The STM32C092
specifies 6 mA normal GPIO drive, up to 15 mA with relaxed output levels.
Use an external driver if the load exceeds the GPIO operating limits.
Keep the panel and MCU powered together.

Start from the block above. Follow the rows in order. Send commands from
left to right on the jig. After each speed change wait two seconds before
the next action. Use jig `relay` to check the actual K1 contact as needed.

| ID | Jig commands | Expected observation |
| --- | --- | --- |
| B1 | `reverse on` | Ignition off, K1 open and silent. |
| B2 | `ignition on` | K1 closes. Beeping starts immediately. Count about ten beeps in ten seconds, each half a second on and half a second off. K1 stays closed throughout the gaps. |
| B3 | `reverse off`, then `reverse on` | Sound stops on release. Each new engagement starts with sound. |
| B4 | `speed 50`, wait, `reverse off` | K1 holds reverse and beeping continues. |
| B5 | `speed 0` | After the speed window clears, K1 opens and beeping stops. |
| B6 | `speed 50`, wait, `reverse on` | Reverse request is blocked. K1 stays open and silent. |
| B7 | `speed 0`, wait, `ignition off` | Beeping starts after slowing, then stops as soon as ignition goes off. |
| B8 | `ignition on`, then `charger on` during a beep | Beeping resumes, then stops on charger connection. K1 opens. |
| B9 | `charger off`, wait, `ignition off`, `ignition on` | Unplugging alone stays silent. Cycling ignition allows beeping again. Finish with `reverse off`. |

- [ ] **B10** With reverse engaged at rest, send CC `buzzer reverse off`.
      Expect silence and jig `relay` still reporting on. CC `buzzer reverse`
      should report `buzzer reverse=off`. Send CC `buzzer reverse on` to
      resume beeping. The setting resets to on at MCU restart.
- [ ] B1–B3 Normal operation and cadence
- [ ] B4–B6 Speed hold and blocked engagement
- [ ] B7–B9 Ignition cutoff, charger cutoff and restart

For a digital check with the panel attached, close both serial monitors
and run the following from Software. The test sets up reverse at rest,
checks K1 and samples PB0 for 3.2 seconds. It cannot measure voltage or sound.

```sh
.venv/bin/python -m pytest -s tests/test_buzzer_bench.py
```

**If the sound is missing or continuous**, compare CC `read RELAY_K1` with
jig `relay`. The buzzer follows the commanded K1 state. The jig does not
measure sound. CC `read BUZZER` samples PB0 at one instant. For timing, scope
TP68 relative to controller ground. The schematic routes PB0 to J6 pin 9.
PB0 is open-drain. Check both buzzer terminals relative to ground with
ignition off and again with ignition on in forward. The supply should be
near 5 V and TP68 should rise toward that supply when released, leaving
close to 0 V across the buzzer. A disconnected PB0 can float.
Reverse starts LOW (BUZZER=0) and alternates every 500 ms. If TP68 stays
low when idle, disconnect the panel and check the wiring for a ground path.
The firmware assumes an active-low, self-sounding buzzer. If the waveform
is correct but you hear clicks, check the panel buzzer type and polarity.

## Display and speed

Use the starting state again. No EEPROM write commands are needed.

- [ ] **D1** Send CC `display demo` with ignition off. The panel stays dark.
      Send jig `ignition on`. Expect speed 50, odometer 12345, trip 6789,
      battery 75% and Normal. Check for swapped digits or bars.
- [ ] **D2** Send jig `ignition off`, then `ignition on`. All LEDs go dark
      and the same frame returns. Check for flicker or stale digits.
- [ ] **D3** Send CC `x` to illuminate every wired segment, then `X` to
      clear. Inspect the panel for missing or stuck segments.
- [ ] **D4** Send CC `display live 10000`. On the jig send `speed 20`,
      `speed 50`, `speed 80`, then `speed 0`, pausing at each setting.
      Check the bar follows the simulated speed. The first LED remains on
      at zero. This uses the jig calibration only.
- [ ] **D5** Power cycle using the starting state and send jig `ignition on`.
      Check the stored odometer and trip return instead of demo values.
      Compare with CC `eeprom sync status`. The odometer shows the last
      five digits after integer division by ten. Trip shows four raw digits.

## Motor cutoff and charge pump

- [ ] **K3** With J4 isolated from all external circuits, check continuity
      between J4 pins 1 and 2. Start from the starting state. Expect open
      with ignition off, closed after jig `ignition on`, open after
      `charger on`, and still open after `charger off` until ignition is
      cycled. K3 uses normally closed contacts. Removing relay power can
      close this path. The jig's D7 feedback covers K1 only.
- [ ] **PWM** With a scope on PC14 relative to controller ground, check
      for 20 kHz and 50% duty cycle after boot. Record measured values.

## Shutdown

Send on the **jig** even if a check fails.

```text
ignition off
reverse off
speed 0
power off
```

- [ ] DUT power off and bench disconnected.

## Run log

| ID | Pass / fail / skipped | Observation or measurement | Follow-up |
| --- | --- | --- | --- |
| | | | |
| | | | |
