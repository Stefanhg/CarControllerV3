# Kewet / Buddy CarController firmware reverse-engineering reference

Independent static analysis of the Kewet Citi-Jet 5 firmware, version 3.05, as a reference for developing a compatible replacement computer for the Buddy Citi-Jet 6.

## Target image

| Field | Value |
|---|---|
| Filename | `EJ5_305.bin` |
| Source | [kewet.de – CarController firmware archive](https://www.kewet.de/technik2/kewet-car-controller/) |
| Size | 32,768 bytes (32 KiB) |
| SHA-256 | `dd1e9b351d49512d25699fc14a5dc9dbaa5a626822ce7d5852a0aa93021b87e2` |
| Instruction set | MCS-51 / 8051 |
| Target MCU | Philips 80C552 (consistent with documented hardware and peripheral registers) |
| Crystal | 11.0592 MHz (reported confirmed by project owner) |
| Address convention | Hexadecimal offsets in the supplied raw image, mapped at code address 0x0000 |

The original binary is deliberately not included in these notes. Obtain it from the source above; confirm permissions before redistributing firmware or third-party documentation. No firmware or EEPROM was modified during this analysis.

Consolidated reference, 2026-12-24. Includes the original speed, EEPROM and firmware-map notes, plus the later ignition, reverse, and driving scheduler analysis and relay protection findings.

## Contents

- [Scope and evidence](#scope-and-evidence)
- [Speed sensor and speedometer](#speed-sensor-pulse-counter-and-speedometer)
- [EEPROM and odometer storage](#eeprom-and-odometer-storage)
- [Ignition and digital inputs](#ignition-digital-inputs-and-connector-mapping)
- [State 2 driving scheduler](#state-2-driving-scheduler)
- [Reverse direction control](#reverse--direction-control-logic)
- [Relay outputs and battery protection](#relay-outputs-and-battery-protection)
- [Firmware map](#firmware-map-and-investigation-notes)
- [Sources and contribution guidance](#sources-and-contribution-guidance)

## Scope and evidence

- **Verified**: instruction bytes, operands, addresses, arithmetic or control flow examined in the supplied binary.
- **Inferred**: interpretation supported by code and/or hardware documentation, but not demonstrated on a live controller.
- **Unresolved**: uncertain behavior, conflicting interpretations or required hardware validation.

The addresses are image-specific. The later Buddy Citi-Jet 6 is related to the Citi-Jet 5 but may use a different firmware, motor, gear ratio, display board or calibration. Do not treat this document as a factory service specification or assume compatibility without checking actual hardware. The firmware analysis used a small Python decoder and manual tracing rather than complete decompilation or emulation.

**Owner-confirmed compatibility history:** An original Citi-Jet 5 CarController previously worked in the owner's Citi-Jet 6. This is relevant practical compatibility evidence. The exact version of that previously used controller was not specified. It supports the choice of reference implementation, but does not constitute a test of the replacement implementation.

**Current limitations:** no live EEPROM dump or pulse-generator trace supplied; exact physical speed calibration and some I/O assignments remain unresolved; the full traction protection / relay logic is not completely reconstructed. All labels are analyst labels, not original symbols. The binary contains readable service-report text, but no original source comments or symbols for reverse or ignition were located.

## Speed sensor, pulse counter and speedometer

Target: `EJ5_305.bin` (see target image and scope above).

### Hardware context

The [older CarController pinout](https://kewet.de/technik2/kewet-car-controller/anschluesse/index.htm) lists JP1-4 as +8 V to the speed sensor, JP1-5 as its signal and JP1-6 as its ground. A [Buddy M9 owner](https://elbilforum.no/index.php?topic=61876.0) reported a three-wire Hall sensor mounted at the motor end and approximately 5 V square-wave signaling. These sources relate to different model revisions: verify supply and output levels on the actual board; supply voltage does not determine signal voltage. The type of output driver and presence of input conditioning are unknown.

### 1. Verified timer initialization

```asm
56D9  75 89 26    MOV TMOD,#26h
56DC  75 8D FD    MOV TH1,#0FDh
56DF  75 8B FD    MOV TL1,#0FDh
56E2  75 98 40    MOV SCON,#40h
56E5  D2 99       SETB TI
56E7  75 88 50    MOV TCON,#50h
56EA  75 EA 81    MOV TM2CON,#81h
```

- Timer 0: external clock input on P3.4/T0, mode 2 (8-bit autoreload), counting falling edges on conventional MCS-51 hardware. TR0 is enabled; the observed code does not configure a nonzero TH0 reload.
- Timer 1: mode 2 internal clock, TH1 = 0xFD; TR1 enabled. This is consistent with the documented 9600-baud serial interface and 11.0592 MHz clock, assuming SMOD = 0.
- Timer 2: internal clock source fosc/12, prescaler /1, 16-bit overflow selected. ET2 enabled by the routine at 0x56D3.
- Timer 2 overflow vector at 0x0073 jumps to 0x56F3:

```asm
56F3  85 FF 49    MOV 49h,T3
56F6  C2 CF       CLR TM2IR.7
56F8  32          RETI
```

The foreground loop at 0x16C3 polls RAM 0x49, calls 0x2A3E when nonzero, and then clears it. Timer 2's hardware overflow interval is:

    T = 65536 * 12 / 11059200
      = 0.071111111 s

The effective speed-sampling cadence is inferred, not measured: this single-byte event flag is not an interrupt counter, and missed/coalesced foreground events are possible.

### 2. External pulse counter and rolling filter

```asm
506F  AC 8A       MOV R4,TL0
5071  22          RET
```

0x2AB5 calls this routine, reads the previous TL0 value from indirect RAM 0x88, calculates a wrapping 8-bit difference and calls 0x384B. It saves the filtered result in RAM 0x86–0x87 (high byte first), then stores the newest TL0 value at 0x88.

The routine at 0x384B maintains a sum and circular buffer initialized at 0x38A8. The observed bounds are RAM 0x91 through 0xA0 (16 bytes), with a rolling-sum word at 0xA1–0xA2 and pointer state at 0x8B–0x90.

Equivalent interpretation (not original source):

```c
uint8_t delta = (uint8_t)(current_tl0 - last_tl0);
last_tl0 = current_tl0;

sum -= samples[index];
samples[index] = delta;
sum += delta;
index = (index + 1) & 15;

uint16_t processed = sum >> 3;
```

This corresponds to approximately twice the average per-sample count at steady speed, rather than a conventional /16 average. Verify ROM behavior with a simulator before making this a hard specification. More than 255 pulses between reads may lose wrap information.

### 3. Verified display scaling

The code beginning at 0x2CB9 loads the processed count, converts it to floating point, multiplies by a constant and converts the result to an integer.

```asm
2CC4  12 0A 39    LCALL 0A39h
2CC7  7B 3E       MOV R3,#3Eh
2CC9  78 44       MOV R0,#44h
2CCB  7A 6D       MOV R2,#6Dh
2CCD  79 FA       MOV R1,#FAh
2CCF  12 06 38    LCALL 0638h
2CD2  12 09 EC    LCALL 09ECh
```

The IEEE-754 value `0x3E6DFA44` is approximately 0.2324000001. The display index is limited to 50 at 0x2CD9 and passed to the LED-bar routine at 0x2708. The latter increments the index and uses bitmask patterns from table 0x14A1 via routine 0x50A3. The same multiplier occurs at 0x2E52 and 0x2ED6.

Inferred steady-state relationship, assuming one counter read each Timer 2 overflow and 2 km/h per LED:

    processed ≈ 2 * f_Hz * T
    index ≈ trunc(processed * 0.2324)
    speed_kmh ≈ 2 * index

The 2 km/h display scale is documented in the [2008 Buddy owner's manual](https://www.uldalen.no/Elbil/Buddy_Brukerveil_og_servicehefte_0408.pdf); applicability to this older firmware/display combination requires validation. Quantization, initial LED and moving-average transients are ignored in the continuous estimate.

### 4. Distance accumulation and unresolved factor of two

A routine around 0x2BEC–0x2C4C selects one of two thresholds:

| Threshold | Decimal | Inferred mode |
|---|---:|---|
| 0x1546 | 5,446 | metric |
| 0x223C | 8,764 | imperial |

The ratio 8764/5446 ≈ 1.609254, consistent with the mile/km conversion. The branch at 0x2BEF tests bit 0 of indirect RAM 0x61. When the accumulator is greater than the selected threshold, the routine increments the total (0x69–0x6C) and trip counter (0x67–0x68), then subtracts the threshold. 0x2CF8 adds the processed count into the accumulator at 0x89–0x8A. At 0x2CEE–0x2CF3 the total is divided by ten before display.

Important: the initial interpreted speed-display and odometer scales differ by a factor of two. Later scheduler analysis found that the processed count is integrated on default odd slots, while the filter is updated every tick. This potentially resolves the discrepancy; the estimates below record the earlier competing interpretations, not a confirmed physical calibration. See the State 2 section. If the total advances once per 0.1 km and the processed count integrates to twice raw pulses, 5,446 processed counts per 0.1 km imply about 27,230 raw counts/km. Under the display assumptions above the prediction is ~54,459 raw counts/km. Neither is confirmed as the real sensor calibration; do not install either as a known factory value.

| Speed (km/h) | Display-derived estimate (Hz) | Distance-derived estimate (Hz) |
|---:|---:|---:|
| 10 | 151.3 | 75.6 |
| 20 | 302.5 | 151.3 |
| 40 | 605.1 | 302.6 |
| 50 | 756.4 | 378.2 |
| 60 | 907.6 | 453.8 |
| 80 | 1210.2 | 605.1 |

Multiply Hz by 60 for pulses/minute. Recheck effective sampling interval, units, filter semantics and display scale using live measurements. The table contains estimates only, not a sensor datasheet.

### 5. Converting between pulses and vehicle speed

For a sensor driven by the motor shaft, with N pulses per motor revolution, tyre rolling circumference C in metres and reduction G motor turns per wheel turn:

    motor_rpm = speed_kmh * 1000 * G / (60 * C)
    frequency_Hz = motor_rpm * N / 60
    pulses_per_km = N * G * 1000 / C

Published Citi-Jet 5 gearing is 10.62:1; the 2008 Buddy manual lists 7:1. The models are not interchangeable. Use actual measured rolling circumference rather than tyre nominal diameter for final calibration.

### 6. Bench validation plan

1. Confirm controller model, firmware, crystal, connector pinout, logic level, output topology and ground reference.
2. With traction hardware disabled and isolated, use a correctly interfaced signal source to apply a known pulse frequency.
3. Record MCU T0 edge frequency, instrument speed, trip change and test duration; allow the rolling filter to settle.
4. Calculate raw pulses per kilometre from known frequency and observed distance, and independently from the speed reading.
5. Check the relationship at several frequencies and both unit settings if available.
6. Measure sensor pulses per motor revolution directly (or use an independently measured motor RPM) to establish actual PPR.
7. Do not use the unverified calibration on the road.

Record test conditions and evidence status; retain original firmware and EEPROM backups.

## EEPROM and odometer storage

Target: `EJ5_305.bin` (see target image and scope above). This is a reconstruction from firmware; the actual Buddy Citi-Jet 6 display EEPROM has not been read or tested as part of this investigation.

### 1. I²C addressing

The EEPROM read/write helper routines OR a device selector with 0xA0 (see 0x54A9 and 0x54BF). Their callers use selectors 0x00 and 0x02.

| Device (inferred physical role) | 7-bit I²C address | Write address byte | Read address byte |
|---|---|---|---|
| Controller EEPROM | 0x50 | 0xA0 | 0xA1 |
| Display EEPROM | 0x51 | 0xA2 | 0xA3 |

Use the 7-bit address for APIs such as Arduino Wire. The physical mapping is inferred from startup, mirroring and the controller-to-display transfer flow; verify against a bus scan and board wiring.

The firmware sends one 8-bit EEPROM memory address, followed by a sequential record read or write. The I²C ISR sets the read bit and uses a repeated START for reads. The device model, capacity, page size and write timing are not established solely by this code; check the chip marking/datasheet before writing.

### 2. Confirmed record structure and inferred map

| Field | Low copy offset | High copy offset | Length | Interpretation |
|---|---|---|---:|---|
| Total odometer | 0x00 | 0x80 | 5 | 32-bit counter + checksum |
| Trip counter | 0x05 | 0x85 | 3 | 16-bit counter + checksum |
| Other accumulated counter | 0x08 | 0x88 | 5 | 32-bit data + checksum; semantics unresolved |
| Other accumulated counter | 0x10 | 0x90 | 5 | 32-bit data + checksum; semantics unresolved |

The mileage and trip records are shown to be loaded/saved on both devices in the dual-EEPROM configuration. Other offsets exist and are intentionally not exhaustively mapped here.

A total-odometer record is:

| Relative address | Value |
|---|---|
| +0 | Bits 31–24 (MSB) |
| +1 | Bits 23–16 |
| +2 | Bits 15–8 |
| +3 | Bits 7–0 (LSB) |
| +4 | Additive two's-complement checksum |

The data are big endian, not BCD and not encrypted. The record's five-byte sum modulo 256 is zero.

    checksum = (-sum(data_bytes)) & 0xFF

The total counter is divided by ten for display at 0x2CEE before 0x261E, so the intended resolution is one tenth of the configured distance unit. In metric mode this means 100 metres per increment. The unit-mode branch remains to be validated on the actual Buddy, so confirm the unit before interpreting or migrating the value.

Example (synthetic test data only): 12,345.6 km => 123456 => 0x0001E240 => record `00 01 E2 40 DD`. The data byte sum is 0x123 and 0xDD makes the five-byte sum zero modulo 256.

### 3. Portable record helpers

For offline decoding, validation and preserving a verified existing counter in a compatible replacement computer:

```cpp
#include <stdint.h>

bool decodeMileage(const uint8_t data[5], uint32_t &count)
{
    uint8_t sum = 0;
    for (int i = 0; i < 5; ++i)
        sum = (uint8_t)(sum + data[i]);
    if (sum != 0)
        return false;

    count = ((uint32_t)data[0] << 24) |
            ((uint32_t)data[1] << 16) |
            ((uint32_t)data[2] << 8)  |
             (uint32_t)data[3];
    return true;
}

void encodeMileage(uint32_t count, uint8_t data[5])
{
    data[0] = (uint8_t)(count >> 24);
    data[1] = (uint8_t)(count >> 16);
    data[2] = (uint8_t)(count >> 8);
    data[3] = (uint8_t)count;
    data[4] = (uint8_t)(0u - (data[0] + data[1] +
                              data[2] + data[3]));
}
```

Offline test vectors:

| Raw counter | Record bytes | Valid |
|---:|---|---|
| 0 | 00 00 00 00 00 | yes (checksum only; not proof of actual mileage) |
| 1 | 00 00 00 01 FF | yes |
| 123456 | 00 01 E2 40 DD | yes |
| 123457 | 00 01 E2 41 DC | yes |
| 123456 (corrupted checksum) | 00 01 E2 40 DC | no |

The same two's-complement checksum logic applies to the two data bytes of a 16-bit record. A matching checksum is not proof of authenticity, and it cannot detect every possible corruption.

### 4. Direct firmware evidence

At 0x5200 the firmware reads a five-byte record, reconstructs the first four bytes using 8-bit left shifts and OR operations, computes a negated byte sum, and compares it against the received checksum at 0x526B–0x526E. A nonzero return (R4 = 1) denotes a valid checksum; R4 = 0 denotes failure.

The 32-bit record write routine at 0x5285 splits the saved word into bytes, fills the I²C output buffer and sets a fifth byte:

```asm
52D0  08          INC R0
52D1  26          ADD A,@R0
52D2  08          INC R0
52D3  26          ADD A,@R0
52D4  08          INC R0
52D5  26          ADD A,@R0
52D6  F4          CPL A
52D7  04          INC A
52D8  08          INC R0
52D9  F6          MOV @R0,A
```

CPL A + INC A is an 8-bit two's-complement negation. The firmware then writes the record, rereads it with 0x5200 and compares the returned value and checksum success with its intended data. It retries on a failure or mismatch (0x52E3–0x5323).

### 5. Redundancy, startup and compatibility

The normal save routines write and verify the high-offset copy before the low-offset copy:

- Controller: 0x35B2 loads total from RAM 0x69, copies it to scratch at 0x41 and calls 0x5285 for selector 0, offsets 0x80 then 0x00.
- Display: 0x3637 loads the same RAM total and calls 0x5285 at offsets 0x80 then 0x00 with a device selector determined earlier by model configuration.
- Trip: 0x3595 and 0x3616 are analogous 16-bit paths at 0x85 and 0x05.
- Normal load: 0x2094 chooses device selector 0 or 2 based on model flag 0xA3, then at 0x20EE–0x20FE reads offset 0x80 and stores it in RAM 0x69–0x6C. 0x20D8–0x20ED similarly loads the trip record from 0x85.
- Repair logic: the 0x1A2E routine compares read success of the two offset copies and can regenerate a failed duplicate from a valid record. Its observed startup caller at 0x16D7 passes selector 0. Do not assume both devices or every conflict case are repaired automatically.
- Transfer logic: 0x2346 contains an explicit controller-to-display copy path, consistent with the published [display replacement procedure](https://kewet.de/technik2/kewet-car-controller/anschluesse/index.htm).

No sequence number or timestamp was identified in the five-byte odometer record. If two valid records disagree, inspect the original records and verified actual mileage rather than blindly overwriting one. Normal firmware loading prefers the high-offset copy; this is not a general rule for determining correct mileage after external repair.

For a replacement computer, read both records and both EEPROMs if present, check their checksums, preserve a backup, compare with the instrument's actual reading and retain the verified existing total. During subsequent genuine distance accumulation, use the matching record layout and verify writes. Use the actual chip's documented write cycle, ACK polling, page boundaries and endurance. Do not clear unknown fields.

### 6. Read-only validation plan

1. Identify the display EEPROM marking and I²C voltage. Ensure the original bus master cannot contend with the replacement or test interface.
2. Capture and preserve a full EEPROM dump (256 bytes if the chip supports that capacity) before making any change. Repeat the read and compare the bytes.
3. Inspect offsets 0x00–0x07 and 0x80–0x87; decode the total and trip from both copies.
4. Compare the decoded values with the actual odometer and trip display, including metric/imperial mode.
5. Capture another dump after a known increment of genuine distance and compare changed bytes.
6. If needed, compare an isolated controller EEPROM dump and I²C bus trace to verify physical addresses, save order and update cadence.

Do not attempt in-vehicle writes until the data format, hardware interface and preservation of existing mileage are verified.

## Ignition, digital inputs and connector mapping

### Connector-level documentation

The following is a paraphrased subset of the [Kewet CarController connector documentation](https://www.kewet.de/technik2/kewet-car-controller/anschluesse/index.htm), not a newly measured Buddy pinout.

| Connector | Function |
|---|---|
| JP1-1 / JP1-3 | Controller 8 V supply / return |
| JP1-4 / JP1-5 / JP1-6 | Speed sensor supply / signal / ground |
| JP1-11 | Accelerator switch feedback |
| JP2-12 | Start circuit supply |
| JP3-4 / JP3-5 | Current limitation output pair |
| JP3-8 / JP3-9 | DC/DC converter enable pair (documented differential 5 V enable) |
| JP3-10 / JP3-11 / JP3-12 | K1 direction relay common / reverse NO / forward NC |
| JP4-1 / JP4-2 | Motor controller relay common / output |
| JP4-3 / JP4-5 | Cutoff relay common / normally closed contact |
| JP4-6 | Direction request, reverse asserted at 12 V |
| JP4-7 | Charger interlock, 12 V denotes driving permitted |
| JP4-9 | Ignition request, on asserted at 12 V |
| JP5-1 / JP5-7 / JP5-8 | ECO potentiometer wiper / reference / ground |

These are connector-level signals, not safe direct MCU logic voltages. Confirm the electrical interface and signal conditioning on the replacement hardware.

### MCU input and output candidates

| Signal | MCU input | Stored value | Evidence |
|---|---|---|---|
| Direction request | P3.2 | RAM 0x60 bit 2 | strong firmware inference; low requests reverse if the output mapping is correct |
| Accelerator switch | P3.3 | RAM 0x60 bit 3 | inferred; low appears to be the released/permissive state |
| Speed sensor | P3.4/T0 | TL0 (hardware counter) | verified counter configuration |
| Ignition request | P3.5 | RAM 0x60 bit 5 | strong firmware inference; low enters driving, high leaves driving |
| Charger-related input | P3.6 | RAM 0x60 bit 6 | preliminary; tested during standby transition along with an analog/battery-related value |
| Trip reset | P3.7 | separately read at 0x572A | strong inference; high clears trip and its partial-distance accumulator |
| Shift register digital input | P4.3 | RAM 0x61 | verified serial read at 0x574A |
| Direction relay state | external shift register | RAM 0x62 bit 0 | strong inference from direction-change logic; physical output not traced |
| Motor permission-related output | external shift register | RAM 0x62 bit 2 | inferred from direction logic, capacity override and standby clearing; physical output not traced |

The ignition input appears internally active-low. The public connector pinout says it is active-high on the 12 V side. Do not equate connector voltage with GPIO polarity without tracing the input circuitry.

At 0x5744:

```asm
5744  MOV A,P3
5746  ORL A,#13h
5748  MOV R4,A
5749  RET
```

The foreground dispatcher at 0x2A3E calls this helper at 0x2A41 and stores its result in RAM 0x60. It then reads 8 serial input bits at 0x574A into RAM 0x61. Bits 6–7 of RAM 0x61 are used to select the model flag RAM 0xA3 at startup (0x1653–0x1663).

The output routine 0x575D serializes three bytes (RAM 0x62, 0x63, 0x64), one bit from each per clock on P4.0, using P4.7 / P4.5 / P4.6 respectively. P4.1 is pulsed after transmission; P4.2 is used for the input latch in 0x574A. Specific output wiring and active polarity require board trace.

### Operating-state machine

The lower two bits of RAM 0x65 are the operating-state selector. The foreground dispatch (0x2A4F–0x2A6D) selects:

| State | Routine | Analyst interpretation |
|---|---|---|
| 0 | 0x309E | Standby / parked |
| 1 | 0x32E0 | Charging |
| 2 | 0x2AB5 | Driving |
| 3 | 0x2A6B | Self-loop (unexpected state, not a normal mode) |

```mermaid
flowchart TD
    A[State 0 - standby] --> B{Transition checks at 0x300B}
    B -->|Charge-entry conditions| C[State 1 - charging]
    B -->|Driving-entry conditions| D[State 2 - driving]
    B -->|Neither| A
    C -->|Charge-exit condition| A
    D -->|Ignition-off check| A
```

The charging and driving names are inferred from the associated routines. The actual tests are:

- While state 0, the code checks a signed 16-bit value at RAM 0x73–0x74 against -60 (less than) and P3.6 high before checking the ignition-like bit P3.5. If the first two conditions hold, it sets state 1, scheduler slot 2, the state-entry flag and reloads persistent data.
- Otherwise, if RAM 0x60 bit 5 is clear, the code enters state 2 (0x3038–0x305B). It sets slot 4 and state-entry flag 0x65 bit 7, resets the speed filter at 0x38A8, validates EEPROM at 0x16D7 and reloads persistent values at 0x16E0. At 0x304C, entry restores cutoff output 0x62.3 if the empty-battery latch at 0x65.5 remains set.
- In state 1, the exit test compares the signed 16-bit value against -15 (greater than, at 0x3060–0x307C); exact engineering units are not yet established.
- In state 2, RAM 0x60 bit 5 becoming set triggers the exit path at 0x3081. The firmware clears the state bits, sets the entry flag for standby and scheduler slot 5, and invokes 0x4798 and 0x472A (battery-related interpretation).
- On standby initialization at 0x3165, it clears output byte 0x62 bits 3, 6, 2 and passes zero to 0x5072, an output-related routine. The output-to-relay wiring and independent hardware ignition cutoff are not established.

The ignition is a logical input to the original always-powered controller, not simply its MCU power supply. [Kewet's functional description](https://www.kewet.de/technik2/kewet-car-controller/funktionsweise/index.htm) reports that the 12 V DC/DC output shuts down around 12 hours after ignition off, while the 8 V controller supply remains available; it also reports a K4 battery protection timeout of 48 hours and conditional charging reminders / misuse tracking. These timings are documentation evidence, not yet fully traced timer outputs in this firmware. [Service-report instructions](https://www.kewet.de/technik2/kewet-car-controller/mehr-infos/index.htm) describe serial reporting with the ignition off.

## State 2 driving scheduler

### Flowchart

```mermaid
flowchart TD
    A[Enter state 2 via 0x3038] --> B[Initialize slot 4 and state-entry flag]
    B --> C[Reset speed filter]
    C --> D[Validate and load EEPROM]
    D --> E[Periodic foreground dispatch]
    E --> F[Read P3 and serial input byte]
    F --> G[Sample TL0 and filter wrapped count delta]
    G --> H[Common battery and current processing]
    H --> I[Check trip reset and read display mode]
    I --> J{RAM 0x5E scheduler slot}
    J -->|Odd| K[Direction and display processing; accumulate pulses]
    J -->|2 or 10| L[Persist counters]
    J -->|4 or 6| M[Capacity processing or display]
    J -->|8| N[Update total and trip distance]
    J -->|12| O[Check operating state transition]
    J -->|16| Cutoff[Empty-battery warning and cutoff]
    Cutoff --> Q
    J -->|14| P[Additional battery or protection processing]
    K --> Q[Common tail 0x2D0A]
    L --> Q
    M --> Q
    N --> Q
    O --> Q
    P --> Q
    Q --> R[Transmit outputs via 0x575D]
    R --> S{Special output flag 0x64 bit 7?}
    S -->|Yes| T[Special watchdog-related path]
    S -->|No| U[Advance slot 1 through 16]
    U --> V{Next operating state}
    V -->|2| E
    V -->|0| W[Standby dispatcher]
```

This diagram models the observed software flow, not a deployment-ready traction-control state machine. Battery-related routine names and physical output assignments remain inferred. A normal state change still executes the common tail and output transfer before the next dispatch; the special 0x64.7 path is not a normal scheduler iteration.

### Scheduler details

RAM 0x5E is a task counter, not a separate durable operating state. The normal advancement at 0x2AA9 increments it and wraps values at 17 to 1. This yields a nominal 16 × 71.111 ms = 1.137778 s cycle if the foreground services every timer event. Entry may initialize the scheduler to a particular slot rather than 1.

The sparse switch table starts at 0x2B79 and is decoded by the helper at 0x0C46 (16-bit destination + 8-bit case value, ending with a zero destination and default target).

| Slot | Target | Observed behavior |
|---:|---|---|
| 1, 3, 5, 7, 9, 11, 13, 15 | 0x2C74 | Calls 0x37B7, 0x2865, 0x29CE, direction routine 0x2EF9; signed reserve override of output bit 0x62.2; display or distance accumulation |
| 2, 10 | 0x2B95 / 0x2C4F | Calls 0x3566 for scheduled persistent saves, using secondary scheduler 0x5F |
| 4 | 0x2B9B | Clamp capacity-like byte 0x71, calls 0x49C4 and 0x4B0F, writes external address 0xC600 and model-dependent output |
| 6 | 0x2BD9 | Clear state-entry flag and update capacity indication via 0x27FD |
| 8 | 0x2BEC | Check accumulated distance threshold and increment total/trip if crossed |
| 12 | 0x2C55 | Call operating-state transition routine 0x300B |
| 14 | 0x2C5B | Capacity-related display handling and call 0x419A |
| 16 | 0x2C6E | Call 0x42CF for empty-battery warning and cutoff |

The common state-2 prefix begins at 0x2AB5, samples the hardware pulse counter, updates RAM 0x86–0x87 with the filtered result and stores TL0 snapshot at RAM 0x88. It then performs common calculations, calls 0x3697 and 0x4317, polls the trip reset via 0x572A and constructs a display-mode selector from RAM 0x61 into RAM 0x2A.

Every task rejoins the common tail at 0x2D0A. This tail includes model-dependent output calculations and display paths. The caller transmits shift-register outputs at 0x2A6D, and advances the task slot unless the special watchdog-related path is selected.

Nominal timing: direction logic on default odd slots every two ticks (~142.2 ms); the ignition-off software check in slot 12 once per full cycle (~1.138 s). These are not verified reaction-time guarantees. Independent interlocks and hardware ignition cutoff may operate faster. Preserve protections and bench-test replacement output latency; do not rely on the scheduler or a missing speed pulse alone to establish that traction is safe.

**Important distinction:** once per tick the firmware updates the rolling pulse filter, but integrates the processed pulse count on default slots, not on all 16 slots. This is relevant to the earlier factor-of-two issue: interpreting integration as every tick would overcount by an additional factor of two. It is a promising explanation for the conflicting raw pulses/km estimates: at steady speed, the filter produces about twice the average raw count per tick, but accumulating on half the ticks gives approximately one integrated count per raw edge. Under the existing metric distance-unit assumptions, 5,446 counts per 0.1 km then predicts about 54,460 raw edges/km (matching the display-derived ~54,459 estimate), or approximately 15.13 Hz per km/h. This replaces the earlier assumption that 27,230 raw counts/km was equally supported by the scheduler. Do not mark the physical calibration resolved until the display scale, model-dependent behavior and actual cadence are validated.

## Reverse / direction-control logic

### Verified code and branch threshold

The routine 0x2EF9 constructs a case index from actual sampled bits:

```c
// Behavioral reconstruction of the raw input index.
// Bits and threshold are from the binary; physical names are inferred.
index = ((ram60 >> 3) & 1)
      | (((ram60 >> 2) & 1) << 1)
      | (((ram62 & 1) == 0) ? 4 : 0);
```

At 0x2F19, a multi-byte comparison is equivalent to an unsigned processed pulse count greater than 5:

```asm
2F19  SETB C
2F1A  MOV R0,#87h
2F1C  MOV A,@R0
2F1D  SUBB A,#05h
2F1F  DEC R0
2F20  MOV A,@R0
2F21  SUBB A,#00h
2F23  JNC 2F28
2F25  LJMP 2FA2
```

The code uses processed pulse count, not km/h, when deciding which table to use. It never writes direction state bit 0x62.0 in the above-5 table. At <=5, only index 2 clears that bit and index 4 sets it.

### Exact raw-bit truth table

Table destinations were extracted directly from 0x2F2E and 0x2FA8 using the dense-switch helper format at 0x0C10. B0 is output RAM 0x62 bit 0 (inferred reverse relay); B2 is RAM 0x62 bit 2 (inferred motor enable-related flag). A dash denotes no change to that bit *within the selected case*. Later code can override output flags.

| Index | P3.3 | P3.2 | Initial B0 | S <= 5 target | Low-count action | S > 5 target | Higher-count action |
|---:|---:|---:|---:|---|---|---|---|
| 0 | 0 | 0 | 1 | 0x2FBC | no change | 0x2F42 | B2=1 |
| 1 | 1 | 0 | 1 | 0x2FBE | B2=1 | 0x2F4A | B2=1 |
| 2 | 0 | 1 | 1 | 0x2FC6 | B0=0, B2=1 | 0x2F52 | B2=0 |
| 3 | 1 | 1 | 1 | 0x2FD2 | B2=0 | 0x2F5A | B2=0 |
| 4 | 0 | 0 | 0 | 0x2FDA | B0=1, B2=1 | 0x2F62 | B2=0 |
| 5 | 1 | 0 | 0 | 0x2FE6 | B2=0 | 0x2F6A | B2=0 |
| 6 | 0 | 1 | 0 | 0x2FEE | no change | 0x2F72 | B2=1 |
| 7 | 1 | 1 | 0 | 0x2FF0 | B2=1 | 0x2F7A | B2=1 if S < 200; B2=0 if S > 225; otherwise unchanged |

S = unsigned processed speed in indirect RAM 0x86–0x87. The last case contains hysteresis (200/225 raw processed counts), not a verified road-speed limit. At 0x2FF8 the common direction tail may zero an additional output if model flag !=3 and output bit 0x62.3 is set. At 0x2C80–0x2C99 a signed remaining-capacity value below −143335 clears B2. These are reasons not to interpret the table as the full motor-permission policy.

```mermaid
stateDiagram-v2
    state "B0=0 - Forward candidate" as F
    state "B0=1 - Reverse candidate" as R
    F --> R: S <= 5, P3.2=0, P3.3=0
    R --> F: S <= 5, P3.2=1, P3.3=0
```

The diagram depicts the direction output bit transitions, not vehicle movement. When above threshold, or when the other input does not permit the change, direction state is retained within this routine. Low S is not proof of standstill (pulse loss or counter ambiguity can produce a misleading low value). The physical accelerator and direction input polarity assignments are inferences from the observed truth table and documented connector semantics, not electrically measured.

### Guidance for the next implementation agent

The project owner reports having operated the Citi-Jet 6 successfully with an original Citi-Jet 5 CarController. That is practical compatibility evidence for the original controller in this specific vehicle, not proof that this exact binary/version or a newly written replacement is electrically identical.

- Use the supplied firmware and its exact raw-domain behavior as the software reference. The unresolved km/h scaling is not a blocker for implementing an offline behavioral model and testing the state transitions in raw pulse units.
- Do not silently substitute an invented road-speed threshold for the observed processed count threshold.
- Keep the raw-bit truth table separate from physical pin naming and traction authorization. Preserve the charger interlock, independent ignition cutoff/protections, and fault behavior rather than reconstructing traction enable from the partial table alone.
- Verify the original and replacement behavior on an isolated bench: signal polarities, timer cadence, startup/shutdown, charger interlock, direction changes at low and high pulse counts, missing/invalid pulses, output feedback and fault handling. Do not energize traction from an unverified software clone.
- Preserve existing EEPROM counters and actual vehicle mileage.

## Relay outputs and battery protection

The 2026-12-24 analysis supplied for EJ5_305.bin identifies five bits in the first output byte transmitted by 0x575D. The following thresholds and addresses come from that analysis. Connector assignments are inferred from the wiring diagram and firmware behavior. Shift-register outputs, driver polarity and actual contact operation still need board tracing.

| RAM 0x62 | Mask | Likely function | Candidate contacts |
|---|---|---|---|
| B0 | 0x01 | Direction, clear for forward and set for reverse | JP3-10/11/12 |
| B2 | 0x04 | Motor controller enable | JP4-1/2 |
| B3 | 0x08 | Empty-battery cutoff | JP4-3/5 |
| B4 | 0x10 | 12 V battery protection | JP5-4/6 |
| B6 | 0x40 | Audible warning | Unknown |

B1, B5 and B7 remain unassigned. Set and clear describe RAM values throughout this section.

### Direction and motor enable

MCU initialization defaults B0 to forward. Ignition off preserves B0. At 0x2EF9 a direction change requires processed count S ≤ 5 and a released accelerator under the inferred input mapping. A blocked change preserves B0 and clears B2. See the [raw truth table](#exact-raw-bit-truth-table) for all input combinations.

Only the higher-count forward case with the accelerator pressed (index 7 at 0x2F7A) applies this hysteresis.

| Processed count S | B2 action in this branch |
|---|---|
| Below 200 | Set |
| 200 through 225 inclusive | Keep previous value |
| Above 225 | Clear |

Using the estimated display scale of 0.4648 km/h per count gives boundaries near 93 and 105 km/h. The supplied analysis cites a schematic description of shutdown near 100 km/h or on reserve exhaustion. Road-speed calibration remains unresolved.

After direction processing, 0x2C80 clears B2 if signed remaining capacity falls below −143335 in internal units. This reserve threshold is separate from the zero-capacity warning and delayed B3 cutoff.

### Empty-battery warning and cutoff

At 0x42CF, remaining capacity at or below zero starts a warning. Each warning iteration increments the timer. At the reported 11.0592 MHz clock, 60 iterations × 1.137778 s ≈ **68.27 s** nominally.

```mermaid
flowchart TD
    A["Remaining capacity ≤ 0"] --> B["Display 0% and set B6"]
    B --> C["Increment warning timer"]
    C --> D{"60 iterations reached?"}
    D -->|No| E{"Capacity above zero on next check?"}
    E -->|Yes| F["Clear B6 and reset timer"]
    E -->|No| C
    D -->|Yes| G["Set B3 and clear B6"]
    G --> H["Set RAM 0x65.5 and send zero to 0x5072"]
```

**Cycling the ignition can restore the cutoff.** Standby clears the B3 output while the latch remains in RAM. Driving entry tests the latch at 0x304C. Charging clears the latch at 0x451B. Retention across complete power loss is unconfirmed.

```mermaid
stateDiagram-v2
    state "Driving, cutoff latched and B3 set" as Cut
    state "Standby, cutoff latched and B3 clear" as Park
    state "Charging, latch clear" as Charge
    Cut --> Park: Ignition off
    Park --> Cut: Driving entry with latch set
    Park --> Charge: Charging entry
```

### Standby and 12 V protection

At ignition off, standby initialization (0x3165) clears B2 and B3, sends zero to 0x5072 and leaves B0 and B4 unchanged. It resets B6 and may activate it again below 80% traction battery state of charge (SOC). The controller remains powered to monitor voltage and run the parking timer.

B4 is initialized at 0x16B7. Standby (0x3128) and charging (0x3354) use the same auxiliary voltage measurement that the service report at 0x3E86 prints under `12 volt battery`, supporting the channel identification and scaling.

| Auxiliary voltage | B4 action during voltage check |
|---|---|
| Below 10.00 V | Clear |
| 10.00 through 11.00 V inclusive | Keep previous value |
| Above 11.00 V | Set |

At standby entry, 0x318B–0x31BE selects the timeout using **traction battery SOC**. Durations assume the same 1.137778 s scheduler period as the warning timer.

| SOC at entry | Timer constant | Iterations | Nominal hours |
|---|---|---:|---:|
| Below 21% | 0x00000C65 | 3,173 | 1.003 |
| 21–40% | 0x000094C1 | 38,081 | 12.035 |
| 41% or higher | 0x00025305 | 152,325 | 48.142 |

On expiry, the countdown at 0x31EB clears B4 and sets RAM 0x64 bit 7. The hardware effect of that shutdown-related bit remains unresolved.

## Supplementary address map (new control findings)

| Address | Suggested label |
|---|---|
| 0x0C10 | Dense jump table dispatcher |
| 0x0C46 | Sparse jump table dispatcher |
| 0x16B7 | Initialize B4 |
| 0x2A41 | Sample P3 inputs into RAM 0x60 |
| 0x2AA9 | Advance cyclic scheduler |
| 0x2B79 | State-2 sparse task jump table |
| 0x2C55 | State-2 operating-mode check |
| 0x2C74 | State-2 default task |
| 0x2C80 | Signed reserve override of B2 |
| 0x2D0A | Common state-2 output tail |
| 0x2EF9 | Direction-control raw-bit logic |
| 0x2F19 | Direction speed threshold comparison |
| 0x2F2E | Above-threshold dense direction table |
| 0x2F7A | Forward overspeed hysteresis |
| 0x2FA8 | Low-count dense direction table |
| 0x2FC6 / 0x2FDA | Clear / set direction bit |
| 0x300B | Operating-state transition routine |
| 0x3038 | Driving entry check |
| 0x304C | Restore latched cutoff |
| 0x3081 | Driving exit check |
| 0x309E | State-0 dispatcher |
| 0x3128 | Standby auxiliary voltage check |
| 0x3165 | Standby-entry initialization |
| 0x318B / 0x31EB | Select and count down parking timeout |
| 0x32E0 | State-1 dispatcher |
| 0x3354 | Charging auxiliary voltage check |
| 0x3566 | Persistence scheduler |
| 0x3697 / 0x4317 | Common state-2 processing (semantics partial) |
| 0x42CF | Empty-battery warning and cutoff |
| 0x451B | Clear cutoff latch on charging entry |
| 0x472A / 0x4798 | End-of-driving processing (battery-related inference) |
| 0x5072 | Additional output control |
| 0x572A | Read P3.7 input |
| 0x5744 | Read P3 with selected bits forced high |
| 0x575D | Serialize output bytes |

| RAM address | Supplementary meaning |
|---|---|
| 0x2A | Display-mode selector |
| 0x5E | Cyclic foreground slot |
| 0x5F | Secondary save scheduler |
| 0x60 | P3 input snapshot with bits 0, 1, 4 forced high |
| 0x62–0x64 | Serial output bytes |
| 0x64 bit 7 | Parking timeout shutdown indication |
| 0x65 bits 0–1 | Operating state |
| 0x65 bit 5 | Empty-battery cutoff latch |
| 0x65 bit 7 | State-entry marker |
| 0x71 | Capacity-like display byte |
| 0x73–0x74 | Signed measurement used in state transitions (units unverified) |

## Firmware map and investigation notes

Target: `EJ5_305.bin`, 32 KiB, SHA-256 in the target image section above. Addresses are raw file offsets under a 0x0000 code mapping. Names below are proposed analyst labels, not original symbols.

### 1. Suggested disassembly setup

- Architecture: 8051 / MCS-51, Philips 80C552 peripheral definitions.
- Format: raw binary, base address 0x0000.
- Use the [80C552 datasheet](https://www.keil.com/dd/docs/datashts/philips/8xc5x2_ov.pdf) for special-function registers and interrupt vectors.
- The image contains executable code from about 0x0100; the bytes at 0x0000 are `00 01 00` and decode as NOP followed by an AJMP to 0x0000. Actual reset/bootstrap behavior is unresolved. Do not assume the image has a conventional reset vector.
- Confirm instruction boundaries and distinguish data tables from code. The firmware includes jump tables, which can mislead a linear sweep. The current notes were based on manual inspection of a custom decoder's output, not a full control-flow reconstruction.

### 2. Interrupt vectors

| Vector | Observed bytes | Meaning |
|---|---|---|
| 0x002B | 02 55 2C | I²C interrupt / LJMP 0x552C |
| 0x0073 | 02 56 F3 | Timer 2 overflow / LJMP 0x56F3 |

Other interrupt vector slots appear padded with 0xFF near the start of the supplied image. Do not assume all vectors are implemented.

### 3. Code addresses

| Address | Suggested name | Evidence |
|---|---|---|
| 0x0100 | startup_candidate | Stack, RAM and initial program setup; reset entry unresolved |
| 0x16C3 | foreground_event_loop | Poll Timer 2 event byte; dispatch and clear |
| 0x16D7 | startup_eeprom_validation | Calls redundant-record repair routines |
| 0x1A2E | repair_eeprom_record_pairs | Tests record checksums and copies a surviving record |
| 0x2094 | load_persistent_counters | Select EEPROM, read stored values to RAM |
| 0x20EE | load_total_odometer | Read 0x80 and store result to 0x69 |
| 0x2346 | copy_controller_to_display | Explicit EEPROM transfer path |
| 0x2563 | render_trip_or_numeric | Formats and sends display data; decimal marker |
| 0x261E | render_total_numeric | Formats total reading and sends digits |
| 0x2708 | update_led_bar | Increment index, look up bitmasks, send display bytes |
| 0x2A3E | periodic_dispatch | Periodic foreground state dispatch |
| 0x2AB5 | sample_speed_counter | Read TL0 and compute wrapped delta |
| 0x2BEC | accumulate_distance | Update total/trip based on selected threshold |
| 0x2CB9 | compute_speed_bar | Convert filtered pulse reading to LED index |
| 0x2CE5 | update_odometer_display | Load total and divide by 10 |
| 0x2CF8 | integrate_processed_pulses | Add processed count to distance accumulator |
| 0x35B2 | save_total_controller | Save 32-bit counter to EEPROM 0x80 then 0x00 |
| 0x3637 | save_total_display | Save same counter to selected display EEPROM |
| 0x384B | rolling_pulse_filter | Update rolling sum and scale by right shift |
| 0x38A8 | reset_pulse_filter | Initialize buffer and filter pointer state |
| 0x506F | read_tl0 | MOV R4,TL0; RET |
| 0x50A3 | lookup_led_mask | Table lookup at 0x14A1 |
| 0x5200 | eeprom_read_u32_checksum | Read five bytes, decode and validate checksum |
| 0x5285 | eeprom_write_u32_verify | Encode, write, read back and retry |
| 0x5324 | eeprom_read_u16_checksum | Read three bytes, decode and validate |
| 0x5377 | eeprom_write_u16_verify | Encode, write, read back and retry |
| 0x548E | i2c_dispatch | Gate some display transactions by model flag |
| 0x54A9 | i2c_eeprom_read | Build address, pointer and length parameters |
| 0x54BF | i2c_eeprom_write | Build address and length parameters |
| 0x552C | i2c_isr | Status dispatch using jump table 0x565A |
| 0x55FA | i2c_init | Configure I²C peripheral and interrupt |
| 0x5607 | i2c_execute_retry | Start, wait, status/retry logic |
| 0x56D3 | enable_timer2_interrupt | SETB IEN1.7 |
| 0x56D9 | timer_init | Initialize three timers and serial peripheral |
| 0x56F3 | timer2_overflow_isr | Copy T3 to event byte, clear interrupt flag |
| 0x56F9 | watchdog_service_candidate | ORL PCON,#10h; MOV T3,#00h |
| 0x5700 | adc_read | Start conversion and reconstruct 10-bit result |
| 0x5736 | serial_tx_byte | Poll TI, clear TI, write SBUF |
| 0x574A | shift_register_read | Read eight bits from P4.3 |
| 0x575D | shift_register_write | Shift three output bytes via P4 |
| 0x58B8 | serial_non_i2c_read_candidate | Separate P1 bit-banged serial peripheral access |

Note: several rows identify low-level behavior directly; human-readable subsystem names and the purposes of unrelated counters are inferred.

### 4. Useful tables and compiler routines

| Address | Interpretation |
|---|---|
| 0x14A1 | LED bitmask lookup table |
| 0x565A | I²C ISR status dispatch table |
| 0x0380 | signed 32-bit division helper |
| 0x03E0 | 32-bit relational/equality helper |
| 0x0450 | 32-bit left shift helper |
| 0x04AE | 32-bit bitwise OR helper |
| 0x0638 | Floating-point multiply |
| 0x09EC | Float-to-integer conversion |
| 0x0A39 | Integer-to-float conversion |
| 0x0DE7 | Load 32-bit big-endian RAM value to R7:R6:R5:R4 |
| 0x0DAD | Store R7:R6:R5:R4 as big-endian RAM value |

### 5. RAM map (indirect addressing unless noted)

| RAM range | Proposed meaning |
|---|---|
| 0x3D–0x3E | Scratch 16-bit EEPROM value |
| 0x41–0x44 | Scratch 32-bit EEPROM value |
| 0x49 | Timer 2 foreground event flag (direct RAM) |
| 0x4A | I²C slave address byte |
| 0x4B–0x55 | I²C scratch / display data buffer; overlaps numeric formatting |
| 0x51 | EEPROM memory offset during I²C access |
| 0x57–0x5D | I²C transaction state, counters and pointers |
| 0x61 | Input byte; bit 0 selects a distance threshold |
| 0x65 | Operating state flags |
| 0x67–0x68 | Trip counter, big endian |
| 0x69–0x6C | Total distance counter, big endian |
| 0x79–0x7C | Other 32-bit accumulated counter |
| 0x81–0x84 | Other 32-bit accumulated counter |
| 0x86–0x87 | Processed pulse count, big endian |
| 0x88 | Previous TL0 snapshot |
| 0x89–0x8A | Distance accumulation word |
| 0x8B–0x90 | Rolling filter pointer state |
| 0x91–0xA0 | Circular pulse buffer |
| 0xA1–0xA2 | Running pulse sum |
| 0xA3 | Hardware/model configuration flag |

The 8051 uses separate upper indirect RAM and SFR spaces. For example, indirect RAM @R0 at 0x88 is **not** the direct-address TCON register at 0x88.

### 6. Open investigation tasks

- [ ] If available, obtain exact Buddy Citi-Jet 6 firmware and compare the speed, display and EEPROM routines. The owner previously used an original Citi-Jet 5 controller successfully.
- [ ] Trace B0/B2/B3/B4/B6 to the drivers and verify polarity. Check latch restoration, charging reset and parking expiry on isolated hardware.
- [ ] Establish reset/bootstrap behavior and validated instruction boundaries.
- [ ] Resolve the factor-of-two speed/odometer scaling ambiguity using a timed test.
- [ ] Confirm JP1 signal connection to MCU P3.4 and any input conditioning.
- [ ] Verify actual Hall sensor pulses per revolution and gearbox reduction.
- [ ] Capture a read-only display EEPROM dump and match it to known total/trip values.
- [ ] Confirm physical I²C chip addresses, page size, write cycle and endurance.
- [ ] Identify the remaining EEPROM counters and model-dependent behavior.
- [ ] Verify persistence cadence and behavior on power loss or conflicting records.
- [ ] Create an emulator or test harness with mocked timers and EEPROM to cross-check the reconstructions, including direction truth tables, state transitions and fault paths.

See the speed sensor and EEPROM sections above for the corresponding validation plans.

## Sources and contribution guidance

- [Kewet CarController architecture and firmware](https://www.kewet.de/technik2/kewet-car-controller/)
- [CarController connector pinout and jumpers](https://kewet.de/technik2/kewet-car-controller/anschluesse/index.htm)
- [Citi-Jet 5 technical specifications](https://www.kewet.de/historie/kewetmodelle/kewet-5/index.htm)
- [Citi-Jet 5 wiring diagrams](https://www.kewet.de/technik2/schaltplaene/kewet-5/index.htm)
- [Original 2008 Buddy manual](https://www.uldalen.no/Elbil/Buddy_Brukerveil_og_servicehefte_0408.pdf)
- [Philips 80C552 family reference](https://www.keil.com/dd/docs/datashts/philips/8xc5x2_ov.pdf)
- [Norwegian Buddy M9 speed-sensor discussion, posts 5–9](https://elbilforum.no/index.php?topic=61876.0)
- [Citi-Jet 6 restoration discussion](https://elektroauto-forum.de/beitrag/kewet-buddy-city-jet-6-restoration.470394/)
- [Kewet controller functional description](https://www.kewet.de/technik2/kewet-car-controller/funktionsweise/index.htm)
- [Kewet controller service report and further information](https://www.kewet.de/technik2/kewet-car-controller/mehr-infos/index.htm)

### Contribution guidance

When adding findings, record the firmware hash, code address, hardware revision, test conditions, and evidence status. Keep raw measurements separate from inferred constants. Preserve the vehicle's actual mileage, back up EEPROM contents before any writes and verify input signaling on isolated bench hardware before using a replacement controller in a vehicle.
