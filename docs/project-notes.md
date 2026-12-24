# Project notes

## Project goal and evidence

This is a hobby replacement-controller project. The software reference is the
reverse-engineered Citi-Jet 5 `EJ5_305.bin`, version 3.05. The owner reports
that an original Citi-Jet 5 CarController previously operated successfully in
their Citi-Jet 6. That is practical compatibility history for the original
controller; it does not by itself verify the replacement firmware.

Use the evidence labels in the
[reverse-engineering reference](../Documentation/reverse_engineering/kewet-firmware-reference.md):

- **Verified** means instruction bytes, operands, arithmetic, or control flow
  were examined in that binary.
- **Inferred** means a behavior or physical mapping is a reasoned
  interpretation, not a measured board fact.
- **Unresolved** means more analysis or bench evidence is needed.

Keep uncertain physical names separate from raw firmware bits. Do not convert
processed pulse thresholds to km/h or change the reference thresholds without
discussing that change first.

## Current firmware scope

- Target: STM32C092 on the repository's Nucleo-C092RC PlatformIO board
  definition. The `firmware` environment is the only configured environment.
- PA3 is configured as a falling-edge interrupt input and is exposed as
  `SPEEDOMETER_SIG`. The existing speedometer uses a 32-bit interrupt counter,
  a foreground sample, and a caller-supplied pulses/km conversion.
- The command console is 115200 baud, 8-N-1. It supports pin inspection,
  speedometer reads, generic writes, and configurable pin modes.
- The charge-pump output is configured for a 20 kHz, nominal 50% PWM on PC14.
- The original 8051 filter, state-2 scheduler, raw direction truth table, and
  relay-output mapping are described in the reference document. Do not infer
  that the presence of a candidate MCU pin in the pinout means its electrical
  mapping has been confirmed.

## Candidate physical signal mappings

These are current firmware declarations, not proof of connector-level
electrical behavior:

| Firmware name | MCU pin | Current direction | Note |
|---|---|---|---|
| `SPEEDOMETER_SIG` | PA3 | Input | Falling-edge EXTI counter |
| `REV_SIG` | PB4 | Input | Physical polarity/mapping requires board verification |
| `ACCELERATOR_SWITCH_SIG` | PB5 | Input | Candidate mapping |
| `IGNITION_ON_SIG` | PB12 | Input | Candidate mapping |
| `CHARGER_STOP_SIG` | PB15 | Input | Candidate mapping |
| `RELAY_K1` | PD6 | Output | Forward/reverse candidate; output stage and polarity need verification |

The firmware reference's P3.x and RAM bits belong to the original controller;
they are not automatically the same as these STM32 pins.

## Speed calibration

The test jig uses a fixed, hypothetical 10,000 pulses/km value to synthesize
frequency and to interpret DUT readings. The actual vehicle sensor's pulses/km
is unresolved. Reverse-engineering estimates are documented with their
assumptions in the firmware reference and must not be treated as measured
calibration.

## Related documentation

- [Testing approach](testing-approach.md)
- [Known PCB issues](known-pcb-issues.md)
- [Reverse-engineered firmware reference](../Documentation/reverse_engineering/kewet-firmware-reference.md)
- [Software build and speedometer README](../Software/README.md)
