# STM32C092 firmware

This PlatformIO project targets the STM32C092 on the Nucleo-C092RC board
definition in `boards/nucleo_c092rc.json`.

See the repository's [project documentation](../docs/README.md) for the testing
approach, known PCB issues, and firmware-reference notes.

See the [manual bench checklist](MANUAL_TESTS.md) for reverse buzzer, display,
relay contact and charge-pump checks.

## Troubleshooting a car that will not drive

Connect to the **controller UART at 115200 baud**. Send `status` with the
symptom present, before cycling the key. Save the complete reply. Use
`faults` for the shorter explanation without the I/O table. Both commands
are read-only snapshots. They do not clear faults or record a history.

For example, after unplugging a charger with the ignition still on, the
first part of a report may look like this:

```text
State: RESTART REQUIRED    Drive: BLOCKED
Ignition: ON    Charger permission: PRESENT    Standby: YES
Requested: FORWARD    K1 pin: FORWARD    K3 cutoff pin: ON
[BLOCK] Restart latch: switch ignition OFF with charger permission present, then ON.
+72 V: UNKNOWN (no direct measurement)    Charging current: UNKNOWN
```

| Report | How to interpret it |
| --- | --- |
| `[BLOCK]` | A known software interlock is preventing drive. Check every listed reason. PB12 HIGH means ignition off. PB15 HIGH means drive permission is absent, including an unplugged or failed permission wire. |
| `[HOLD]` | A direction request is waiting for the initial speed window or for speed pulses to fall. K1 may still be in the previous direction. |
| `[FAULT]` | A monitored discrepancy or failed operation. Relay output disagreements, failed panel transfers, unusable flash and failed ADC conversions are reported separately. |
| `[WARN]` | A reading or record needs inspection. An abnormal 12 V sense input or unmatched EEPROM records do not by themselves establish a drive block. |
| `UNKNOWN` | Missing evidence or an unexplained combination. Save the I/O table. Do not treat unknown inputs as zero or infer that the vehicle is safe to drive. |

`NO KNOWN SOFTWARE BLOCK` means the current interlocks allow the motor
controller circuit. The CC has no contact feedback and cannot confirm motor
operation. A missing +72 V supply can prevent driving but the current CC
has no direct traction voltage measurement. PB5 is a switched pedal signal.
PA4 measures a separate 12 V sense line at J4 pin 11. The estimate assumes
R92 = 100 kOhm, R96 = 10 kOhm and a 3.3 V reference. Verify those values
against the board revision. Charger permission does not measure charging
current. Neither a low speed count nor a relay pin proves the car is stopped.

The table reports actual digital levels and ADC counts. Active-low inputs
can read LOW when asserted. Output levels are pin readbacks. PWM is listed
as configured because a scope is needed to verify its waveform. The display
error mask is decoded in the instrument panel section. CC record checks
use the loaded snapshot. Run `eeprom sync status` for a fresh comparison
with the display EEPROM.

### Required when adding a state, fault or I/O

**Include the diagnostic in the STM32 firmware in the same change.** A
bench script or README entry alone will not help a technician using only
the controller console.

1. Capture the symptom, board and firmware revision, key and charger state,
   full `status` output and what changed before the fault. Reproduce on the
   isolated bench where possible.
2. Expose measured evidence from the owning module. Register new I/O in
   `src/pinout.c` so it appears in the table. Include port support, polarity,
   units and invalid or unavailable readings. Keep an unmeasured condition
   `UNKNOWN` until there is an independent way to distinguish it.
3. Extend the snapshot and shared diagnosis in `src/status.c` for both
   commands. Give the observed reason, drive impact and a practical next
   check. Preserve simultaneous blockers. Keep drive decisions in the
   drive logic. A diagnostic report must never authorize motion.
4. Add normal, affected and recovery cases to `tests/status/test_status.c`
   and, for jig-accessible states, `tests/test_status_bench.py`. Add physical
   observations to [MANUAL_TESTS.md](MANUAL_TESTS.md). Update this table.

Run the host diagnosis checks and then the isolated hardware checks:

```sh
cc -std=c11 -Wall -Wextra -Werror -I tests/status -I src \
  tests/status/test_status.c src/status.c src/drive.c -o /tmp/test-status
/tmp/test-status
.venv/bin/python -m pytest -v -s tests/test_status_bench.py
```

## Development build

The `firmware` environment is the only build and upload target. Application
sources are in `src/`; upload uses the board's ST-LINK interface. The PlatformIO
Upload button in VS Code builds and uploads this environment:

```sh
pio run -e firmware --target upload
```

## Charge-pump PWM

The firmware starts a 20 kHz, 50% duty-cycle PWM on PC14 (TIM17 channel 1)
after pin initialization. This drives the external charge-pump circuit and
starts automatically on boot. Verify the duty cycle and output voltage on an
isolated bench before connecting vehicle loads.

## Speed sensor

`SPEEDOMETER_SIG` (PA3) counts falling edges using an external interrupt.
PA3 is used as a digital input and is no longer available as `SPEEDOMETER_ADC`.
In the serial console (115200 baud), `speed` reports the latest pulse count
and sample duration without assuming a calibration:

```text
speed
speed=uncalibrated pulses=10 elapsed_ms=100
```

Once measured, supply the calibration in pulses per kilometre to also report
the speed. For example, with a hypothetical calibration of 10,000 pulses/km:

```text
speed 10000
speed=36.00 km/h pulses=10 elapsed_ms=100
```

These are averages over the most recent roughly 100 ms sample, not instantaneous
values. Sampling runs in the main loop, so blocking work can extend the sample.
Immediately after startup, the command reports an error until a sample is ready.
The calibration is not saved and must be provided with each command.

The existing HAL SysTick provides the millisecond time base. After startup,
call `Speedometer_Read()` from one foreground context, for example whenever
the display updates, to obtain the pulses and actual elapsed milliseconds
since the previous successful read. It returns `HAL_BUSY` if no millisecond
has elapsed and does not consume the sample in that case. Counter and tick
rollover are handled provided fewer than 2^32 pulses and milliseconds elapse
between reads.

Pass the sample and a measured pulses-per-kilometre calibration to
`Speedometer_ToKmh()`; it returns `HAL_ERROR` for zero calibration or invalid
arguments. For example:

```c
SpeedometerSample sample;
float speed_kmh;
if (Speedometer_Read(&sample) == HAL_OK &&
    Speedometer_ToKmh(&sample, measured_pulses_per_km, &speed_kmh) == HAL_OK)
{
    /* Update the display with speed_kmh. */
}
```

The calibration is not yet known: the competing estimates in the
[reverse-engineering notes](../Documentation/reverse_engineering/speed-sensor.md)
are not verified factory values. Calibrate using a known distance and pulse
count before relying on the result: pulses per kilometre equals the counted
pulses divided by distance travelled in kilometres. A 100 ms count is an
interval average and may fluctuate at low speeds. EXTI counts in software, so
sufficiently fast edges or long interrupt masking can lose pulses; validate
the expected range.
Verify signal voltage, conditioning, and edge behavior on an isolated bench.
Do not drive PA3 with 5 V while the MCU is unpowered.
Do not use the unverified speed reading for driving.

## Speedometer test jig

The [Uno R3 sketch](utils/software_test_jig_sw/test_jig_software/test_jig_software.ino)
generates a square wave on pin 3 using Arduino functions. Connect the jig and
controller grounds, and verify that the board's input conditioning accepts the
Uno's 5 V signal before connecting it. Keep vehicle traction hardware isolated.

Open the jig's serial monitor at 115200 baud and send `speed 50` to simulate
50 km/h. `speed` reports the current setting and target frequency;
`speed 0` stops the signal. Integer settings from 0 to 1000 are accepted.
Use `power on` and `power off` to control the DUT power relay.
The output starts stopped. For frequencies of 31 Hz and higher the sketch uses
`tone()`; lower frequencies use `micros()` and `digitalWrite()` because the
Uno's `tone()` cannot generate them. Serial activity can temporarily delay
low-frequency pulses.

The jig uses a **hypothetical** 10,000 pulses/km bench calibration, not a
verified vehicle calibration. On the controller's separate serial console,
send `speed 10000` to interpret the generated pulses using the same value.
Readings average over a sample interval and can vary because pulses are
discrete and `tone()` uses an integer frequency.

To run only the speedometer hardware test, connect the jig and controller as above,
upload both programs, and run from this directory:

```sh
TEST_JIG_SERIAL=/dev/ttyUSB0 .venv/bin/python -m pytest -q tests/test_speed.py::test_speedometer
```

The controller fixture uses `/dev/ttyUSB1`. The test powers the DUT, sets
several jig speeds, checks the controller's measured speed, then stops the
jig output and switches DUT power off.
The tolerance accounts for pulse quantization in the controller's 100 ms sample.

## Reverse relay bench test

Use an isolated bench with traction disconnected. Verify the input conditioning
for both Uno outputs and confirm that the open contact reads LOW before testing.

| Uno | Connection | Jig serial command | Python Jig method |
| --- | --- | --- | --- |
| D5 | Ignition input to PB12 | `ignition on`, `ignition off` | `set_ignition(True)` |
| D6 | Reverse request to PB4 | `reverse on`, `reverse off` | `set_reverse(True)` |
| D7 | K1 NO contact, COM at 5 V, external pull-down to ground on D7 | `relay` | `read_relay()` |
| D3 | Speed input to PA3 | `speed 50` | `set_speed(50)` |

D5 and D6 are independent so the jig can test ignition loss with reverse
still requested. Power off clears both outputs and stops the pulse generator.
D7 reports the physical contact. On the controller, `read RELAY_K1` reports
PD6. Console writes to K1 are blocked.

The jig commands are active-high. Optocouplers U16 and U11 invert them.
The controller console reports raw levels, so idle reads PB12=1 and PB4=1.
K1 starts LOW. Ignition off (PB12 HIGH) forces K1 LOW on the next foreground
update. With ignition on (PB12 LOW), K1 follows the reverse request
(PB4 LOW means reverse) after a full speed window when the
processed count is at most 5. Above 5 it holds its previous state in either
direction. A pending request takes effect when the count falls again.

This bench rule approximates the [original direction logic](../Documentation/reverse_engineering/kewet-firmware-reference.md#reverse--direction-control-logic).
It counts falling edges over 16 intervals of approximately 71 ms and divides
by eight with integer truncation. The hold starts at 48 pulses per window,
roughly 15 km/h with the jig calibration. The separate 100 ms console speed
sample and its calibration do not affect K1. A disconnected sensor can look
like standstill. This bench logic is unverified for vehicle use.

After flashing both programs, run the speed and relay tests together.

```sh
TEST_JIG_SERIAL=/dev/ttyUSB0 .venv/bin/python -m pytest -q tests/test_speed.py
```

## Charger standby

The connector drawing labels the JP4-7 signal as drive permission. The jig
drives the input side of U15. Check these raw levels on the isolated bench
before relying on the wiring.

| Jig command | Python | Uno D4 | MCU PB15 (CHARGER_STOP_SIG) |
| --- | --- | --- | --- |
| `charger on` | `jig.set_charger(True)` | LOW | HIGH, standby |
| `charger off` | `jig.set_charger(False)` | HIGH | LOW, permission present |

D4 starts LOW and returns LOW on jig power off. For manual reverse testing,
send `power on`, `ignition off`, then `charger off` before turning ignition on.
The MCU starts in standby and clears it only when it observes permission
and ignition off together. Plugging in drives PD4 HIGH to energize K3 and open its normally closed
J4 path, and drives K1 LOW on the next foreground update even during speed
hold. Ignition off also opens the K3 path. With standby cleared, ignition on
releases K3 and closes J4. Console writes to K1 and K3 are blocked.
Loss of relay power can close J4, including during reset. Speed measurements, UART and the charge
pump continue running.

The MCU command `read CHARGER_STOP_SIG` reports raw PB15. The command
`standby` reports the interlock including the ignition restart requirement.
After flashing both devices, run the isolated bench test with traction
disconnected.

```sh
.venv/bin/python -m pytest -s tests/test_speed.py::test_charger_standby
```

D7 monitors K1 only. Check K3 contact opening separately. The test reads
the K3 GPIO only. Keep the motor controller disconnected. This foreground
software check has no guaranteed response time or independent cutoff.

## SAA1064 instrument panel

With ignition off (PB12 HIGH), all five SAA1064s blank their LED outputs
using control byte 0x71. The drivers remain powered and EEPROM access stays
available. Commands update the cached frame while dark. Ignition on (PB12
LOW) reloads the digit registers before enabling both groups with 0x77.
The panel follows ignition independently of charger standby. The `display`
response includes the ignition state and any failed I2C transfers.

With ignition on, valid stored odometer and trip records appear. Use the
**controller UART at 115200 baud** and send one command per line.

```text
display demo
display
```

Look for a speed bar through 50, odometer 12345, trip 6789, battery 75%
and Normal mode. Allow about 100 ms before checking status. With the panel
connected, expect `display=ready pending=0x00 failed=0x00`. An `OK` reply
queues the change. Status reports I2C acknowledgments, not visible output.

| Command | Result |
| --- | --- |
| `x` then `X` on separate lines | Light all wired segments, then clear the panel |
| `S50` | Manual speed 0–100, one LED per 2 km/h |
| `display live 10000` | Follow PA3 using the supplied pulses/km (1–10000000). 10000 is only the jig calibration. |
| `O12345` | Five odometer digits, 0–99999 |
| `T6789` | Four trip digits, 0–9999 |
| `B75` | Battery 0–100%. The first LED lights even at zero. |
| `E1` | 0 Eco, 1 Normal, 2 Boost |
| `C2,3` | Fill mask 0 dots, 1 speed, 2 battery, 3 both |
| `C0,2` | Read fill mask |
| `display refresh` | Reinitialize all drivers and resend current contents after panel power cycling |

Manual speed, demo, lamp test and clear exit live speed mode. Live speed
uses the latest speedometer sample and clamps to 100. It does not change
the direction interlock. The last odometer digit shares the battery and mode
driver. Manual panel commands never write EEPROM. Distance accumulation
is not enabled.

I2C1 uses PB8 SCL and PB9 SDA (AF6, open drain, external pull-ups). The two
0x3A devices use active-low selectors. Both pins idle HIGH. If the battery
and odometer patterns appear exchanged, check the A/B mapping first.

| Status bit mask | Driver | 7-bit address | Selected pin |
| --- | --- | --- | --- |
| 0x01 | Lower speed | 0x38 | Neither |
| 0x02 | Upper speed | 0x3B | Neither |
| 0x04 | Trip | 0x39 | Neither |
| 0x08 | Odometer | 0x3A | A, PB2 |
| 0x10 | Battery, mode and units | 0x3A | B, PB1 |

Failed drivers are retried periodically. A failed mask of 0x1F means all
five transfers failed. Check panel power, common ground and bus pull-ups.
Run the host packet tests without a panel from this directory:

```sh
cc -std=c11 -Wall -Wextra -Werror -I tests/display -I src \
  tests/display/test_display.c src/display.c -o /tmp/test-display && /tmp/test-display
```

## EEPROM synchronization

Use the controller UART at 115200 baud. The first boot with an empty CC
store reads the 256-byte panel EEPROM at I2C1 address 0x51. A missing
device or an all-FF image leaves the CC unsynced and it retries every two
seconds. There are no automatic writes to the panel. Later boots load the
last valid CC snapshot, even with no panel attached. A corrupt CC store
with no usable snapshot requires an explicit import.

### Compare and back up first

Run these commands separately and save the responses before changing data.
Wait for the prompt after each command. A full transfer can take seconds.

```text
eeprom sync status
eeprom read display 00 256
eeprom read cc 00 512
```

Status reads the panel again, reports each record pair and lists every
differing byte in the shared area. For example, `0x20 cc=AA display=FF`
means that byte would become AA with the CC selected as source. Equal
images can still contain invalid records. No greater-mileage or timestamp
rule resolves disagreements.

| Command | Action |
| --- | --- |
| `eeprom sync from_cc` | Overwrite the panel from the CC, high half first. |
| `eeprom sync from_display` | Overwrite the CC shared area from the panel, including an erased panel if explicitly selected. |
| `eeprom read 20` | Read one CC byte at hexadecimal address 20. |
| `eeprom read display 0x80 5` | Read five bytes from the display. Counts are decimal. |
| `eeprom write 100 AA,BB,0C` | Write three CC-only bytes. The target defaults to cc. |
| `eeprom write display <addr> <AA,BB,...>` | Write panel bytes only. Use hexadecimal addresses and bytes, without spaces around commas. |

The old commands `eeprom sync cc` and `eeprom sync display` now return a usage error without writing. The name after **write** is the
destination. Raw writes never adjust checksums or replicas. The CC must
have an initial snapshot before a raw CC write. Keep each command under 96
characters. Sync copies the entire shared image, including unknown and
invalid bytes. Inspect both backups before choosing. Only changed panel
bytes are programmed, with ACK polling, readback and retry. A failed
transfer may have changed some bytes. Check status again before retrying.

### Storage layout and validation

- Shared offsets 0x00–0xFF preserve the original panel image. CC offsets
  0x100–0x1FF are reserved for local settings and survive panel imports.
  Snapshot metadata is outside both ranges. Format 0x43430100 identifies
  the current 0x100-byte synchronization span. A completed snapshot with
  matching format and CRC marks the controller initialized.
- The [legacy record map](../Documentation/reverse_engineering/kewet-firmware-reference.md)
  uses big-endian values and a final byte making the sum zero modulo 256.
  The second copy is 0x80 bytes above the first. Status checks 0x00
  (odometer), 0x05 (trip), 0x08 and 0x10 (other counters). A single good
  copy is usable. If both are invalid or two valid copies disagree, that
  field stays blank. Firmware leaves the underlying records untouched.
- The five odometer digits show the last five whole units after division
  by ten. Trip shows the last four raw digits. Verify units on the panel.
  No periodic legacy saves, automatic repairs or guessed settings are applied.
- The STM32C092RCT6 linker script reserves pages 126–127 starting at
  0x0803F000. Each page holds three snapshots. A generation, CRC32 and
  commit marker select the latest complete snapshot. Flash erases can
  stall the MCU. Perform service writes on a stationary isolated bench.
  A mass erase removes both pages, including CC-only settings.

Run `sh tests/eeprom/run.sh` for the simulated flash and I2C checks.

## Hardware bench suite

Use the isolated setup with the Uno, controller UART, panel, and D7 feedback
connected. Disconnect traction. Flash the matching controller and jig firmware
first. Each hardware case switches DUT power and attempts to turn it off on
exit. Keep serial monitors closed. From the Software directory run

```sh
TEST_JIG_SERIAL=/dev/ttyUSB0 DUT_SERIAL=/dev/ttyUSB1 \
  .venv/bin/python -m pytest -m hardware -v -rs
```

These are the default ports. Missing ports produce skips. Check the summary
for tests that actually ran. For EEPROM checks alone run

```sh
.venv/bin/python -m pytest tests/test_eeprom_bench.py -v -rs
```

- The default suite sends no EEPROM writes or sync copies. Normal firmware
  first-boot import can initialize an empty controller. The health test expects
  equal shared images and four matching, checksum-valid redundant pairs.
  The comparison test independently checks the reported differences even on
  mismatched devices. Neither test repairs the images.
- The panel test checks transfer acknowledgments and console responses.
  Verify the visible segments manually. D7 reads the K1 contact. K3 checks
  use GPIO readback only. The speed threshold case uses the jig calibration.
- The optional write test requires an already synchronized **spare panel**
  and a dedicated bench controller. It saves both images in the printed
  pytest temporary directory, changes shared bytes 0xFE–0xFF and local bytes
  0x1FE–0x1FF, power cycles, exercises both sync directions, then restores
  those bytes and compares both complete images. The shared bytes have
  unknown production meaning. Power loss or disconnection can prevent
  restoration. Keep separate backups. Pytest eventually deletes old temp
  directories.

```sh
.venv/bin/python -m pytest -m eeprom_write --eeprom-writes -v -s
```
