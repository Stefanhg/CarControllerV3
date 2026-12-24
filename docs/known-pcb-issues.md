# Known PCB issues and discrepancies

This is a record of reported issues and their current evidence status, not a
claim that every board revision has the same fault. Re-check the physical PCB
and its matching KiCad revision before relying on any entry.

## Schematic and PCB are out of sync

- **Status:** Owner-reported discrepancy; the exact changed nets/components
  have not been enumerated in this note.
- **Impact:** The schematic cannot be treated as an authoritative description
  of the assembled board until reconciled with the PCB and continuity-tested.
- **Next step:** Identify the exact schematic and PCB revisions, compare the
  critical signal paths, then update one design source and record the
  verification evidence.

## Speedometer signal and divider

- **Signal path:** The owner confirmed that the speed pulse reaches the
  intended PCB input at the expected frequency. The firmware currently uses
  MCU PA3 as `SPEEDOMETER_SIG`; the earlier PA12 assumption was incorrect.
- **Divider:** An earlier PCB revision routed PA3 through a resistor divider.
  The owner later reported disconnecting that divider. Treat this as an
  owner-reported physical change, not proof that every PCB or KiCad file has
  been updated. Inspect the actual board before driving the input.
- **Electrical caution:** Confirm voltage levels and the unpowered-MCU
  condition before applying a signal. The software README specifically warns
  not to apply 5 V to PA3 while the MCU is unpowered.
- **Calibration:** A 50 km/h test-jig setting was reported to produce about
  50.40 km/h with the jig's hypothetical 10,000 pulses/km setting. This
  validates that test setup at that point; it does not establish pulses/km for
  the actual vehicle sensor.

## Test-jig direction/relay wiring

The owner described additional jig connections: Uno pin 5 for ignition output,
pin 6 for reverse output, and pin 7 for relay-contact feedback. The sketch
defines these pin numbers, but currently only the speed signal and DUT power
relay are actively initialized/used by its sketch logic. Direction/feedback
automation and commands are therefore not demonstrated by the current jig
software.

The sketch's comment describes pin 7 as connected to K1 NO, with relay common
at 5 V, and expects the relay to latch when reverse and ignition are asserted.
Verify the exact relay-contact and logic wiring on the actual jig before use.

## Tracking a resolution

For each item, append the board revision, date, action, and evidence (continuity
measurements, photos, scope capture, or a successful isolated bench test).
Update this list when an issue is physically fixed; retain the history rather
than silently changing a reported fault into a verified fact.
