#include "status.h"
#include "display.h"
#include "drive.h"
#include "eeprom.h"
#include "pinout.h"
#include "speedometer.h"
#include <stdio.h>
#include <string.h>

typedef void (*Output)(const char *);

typedef struct {
    GPIO_TypeDef *port;
    char letter;
    uint32_t levels;
    uint32_t outputs;
} Port;

typedef struct {
    bool ignition, interlock, standby, requested_reverse;
    bool reverse, cutoff, can_change, window_ready;
    bool relay_mismatch, buzzer_enabled;
    DisplayHealth display;
    EEPROMHealth storage;
} Snapshot;

static const char *direction(bool reverse)
{
    return reverse ? "REVERSE" : "FORWARD";
}

static void diagnosis(Output send, const Snapshot *s)
{
    char line[144];
    bool blocked = !s->ignition || s->interlock || s->standby;
    bool different = s->requested_reverse != s->reverse;
    bool inconsistent = s->relay_mismatch || s->cutoff != blocked ||
                        (blocked && s->reverse) || (!blocked && different && s->can_change);
    const char *state = direction(s->reverse);
    if (inconsistent)
        state = "UNKNOWN";
    else if (s->interlock)
        state = "CHARGER INTERLOCK";
    else if (!s->ignition)
        state = "IGNITION OFF";
    else if (s->standby)
        state = "RESTART REQUIRED";
    else if (different)
        state = "DIRECTION HELD";
    snprintf(line, sizeof line, "State: %s    Drive: %s\r\n", state,
             blocked ? "BLOCKED" : inconsistent ? "UNKNOWN" : "NO KNOWN SOFTWARE BLOCK");
    send(line);
    snprintf(line, sizeof line, "Ignition: %s    Charger permission: %s    Standby: %s\r\n",
             s->ignition ? "ON" : "OFF", s->interlock ? "ABSENT" : "PRESENT",
             s->standby ? "YES" : "NO");
    send(line);
    snprintf(line, sizeof line, "Requested: %s    K1 pin: %s    K3 cutoff pin: %s\r\n",
             direction(s->requested_reverse), direction(s->reverse), s->cutoff ? "ON" : "OFF");
    send(line);
    if (s->interlock)
        send("[BLOCK] PB15 HIGH: charger connected or permission signal lost. Check charger and JP4-7.\r\n");
    if (!s->ignition)
        send("[BLOCK] PB12 HIGH: ignition off. If the key is on, check the ignition input.\r\n");
    if (s->standby && !s->interlock && s->ignition)
        send("[BLOCK] Restart latch: switch ignition OFF with charger permission present, then ON.\r\n");
    if (!blocked && different && !s->can_change)
        send(s->window_ready ?
             "[HOLD] Speed pulses inhibit the direction change. Check PA3 if stationary.\r\n" :
             "[HOLD] Collecting the first speed window (about 1.14 s).\r\n");
    if (inconsistent)
        send("[FAULT] Relay pins disagree with drive logic. Repeat status and check PD4/PD6 before use.\r\n");
    send("+72 V: UNKNOWN (no direct measurement)    Charging current: UNKNOWN\r\n");
    if (!blocked && !inconsistent)
        send("[UNKNOWN] If unable to move, check traction supply, K3 contacts and motor controller.\r\n");
    send("Relay pins do not confirm contact position or motor operation.\r\n");
}

void Status_Print(Output send, bool include_io)
{
    // Capture before transmitting. The console services live drive logic between lines.
    uint32_t tick = HAL_GetTick();
    Port ports[] = {
        {GPIOA, 'A', GPIOA->IDR, GPIOA->ODR},
        {GPIOB, 'B', GPIOB->IDR, GPIOB->ODR},
        {GPIOC, 'C', GPIOC->IDR, GPIOC->ODR},
        {GPIOD, 'D', GPIOD->IDR, GPIOD->ODR},
    };
    uint32_t b = ports[1].levels, d = ports[3].levels;
    Snapshot s = {
        .ignition = !(b & GPIO_PIN_12), .interlock = b & GPIO_PIN_15,
        .standby = Drive_InStandby(), .requested_reverse = !(b & GPIO_PIN_4),
        .reverse = d & GPIO_PIN_6, .cutoff = d & GPIO_PIN_4,
        .relay_mismatch = (d ^ ports[3].outputs) & (GPIO_PIN_4 | GPIO_PIN_6),
        .window_ready = Speedometer_WindowReady(),
        .can_change = Speedometer_AllowsDirectionChange(),
        .buzzer_enabled = Drive_ReverseBuzzerEnabled(),
        .display = Display_GetHealth(), .storage = EEPROM_GetHealth(),
    };
    SpeedometerSample speed;
    bool sampled = Speedometer_GetLatest(&speed) == HAL_OK;
    size_t count = Pinout_Count();
    int analog[count];
    int sense = -1;
    for (size_t i = 0; i < count; ++i)
    {
        const PinoutInfo *pin = Pinout_GetInfo(i);
        if (pin->kind == PINOUT_ANALOG_INPUT)
        {
            uint16_t value;
            analog[i] = Pinout_ReadAnalog(pin->name, &value) == PINOUT_OK ? value : -1;
            if (!strcmp(pin->name, "12V_SENSE_ADC"))
                sense = analog[i];
        }
    }

    char line[128];
    snprintf(line, sizeof line, "\r\n=== CarController V3 | uptime %lu ms ===\r\n", (unsigned long)tick);
    send(line);
    diagnosis(send, &s);

    send("\r\n--- Peripheral faults and warnings ---\r\n");
    bool issue = false;
    if (sense == 0 || sense == 4095)
    {
        send(sense == 0 ?
             "[WARN] 12 V sense at zero. Check the supply and J4 pin 11 sense wiring.\r\n" :
             "[WARN] 12 V sense saturated. Check PA4 and the R92/R96 divider.\r\n");
        issue = true;
    }
    if (!s.display.ready || s.display.failed)
    {
        snprintf(line, sizeof line, "[FAULT] Display %s, error mask 0x%02X. Check panel power and I2C.\r\n",
                 s.display.ready ? "transfer failed" : "init failed", (unsigned)s.display.failed);
        send(line);
        issue = true;
    }
    if (s.storage != EEPROM_VALID)
    {
        switch (s.storage)
        {
        case EEPROM_UNSYNCED: send("[WARN] CC EEPROM not initialized. Check panel with eeprom sync status.\r\n"); break;
        case EEPROM_CORRUPT: send("[FAULT] No valid CC flash snapshot. Inspect eeprom sync status before recovery.\r\n"); break;
        case EEPROM_RECORD_ISSUE: send("[WARN] CC record copies invalid or different. Run eeprom sync status.\r\n"); break;
        default: send("[UNKNOWN] Unrecognized EEPROM state.\r\n"); break;
        }
        issue = true;
    }
    for (size_t i = 0; i < count; ++i)
    {
        const PinoutInfo *pin = Pinout_GetInfo(i);
        if (pin->kind == PINOUT_ANALOG_INPUT && analog[i] < 0)
        {
            snprintf(line, sizeof line, "[FAULT] %s conversion failed.\r\n", pin->name);
            send(line);
            issue = true;
        }
    }
    if (!issue)
        send("None detected in the monitored peripherals.\r\n");
    if (!include_io)
        return;

    send("\r\n--- Controller ---\r\n");
    snprintf(line, sizeof line, "Direction change: %s    Reverse buzzer: %s\r\n",
             !s.window_ready ? "WARMING UP" : s.can_change ? "ALLOWED BY SPEED" : "HELD BY SPEED",
             s.buzzer_enabled ? "ENABLED" : "MUTED");
    send(line);
    if (sense >= 0 && sense < 4095)
    {
        // R92/R96 = 100k/10k and nominal 3.3 V reference. Report tenths of a volt.
        unsigned tenths = ((unsigned)sense * 363U + 2047U) / 4095U;
        snprintf(line, sizeof line, "12 V sense: approx %u.%u V (PA4, nominal divider and reference)\r\n",
                 tenths / 10U, tenths % 10U);
        send(line);
    }
    else
        send("12 V sense: UNKNOWN\r\n");
    if (sampled)
    {
        snprintf(line, sizeof line, "Speed sensor: %lu pulses in %lu ms (uncalibrated)\r\n",
                 (unsigned long)speed.pulses, (unsigned long)speed.elapsed_ms);
        send(line);
    }
    else
        send("Speed sensor: UNKNOWN (waiting for sample)\r\n");
    snprintf(line, sizeof line, "Display: %s    Pending mask: 0x%02X    CC records: %s\r\n",
             s.ignition ? "ON requested" : "BLANK requested", (unsigned)s.display.pending,
             s.storage == EEPROM_VALID ? "matched" : "see warnings");
    send(line);

    send("\r\n--- I/O | digital pin levels and raw ADC counts ---\r\n");
    for (size_t i = 0; i < count; ++i)
    {
        const PinoutInfo *pin = Pinout_GetInfo(i);
        const Port *port = NULL;
        for (size_t j = 0; j < sizeof ports / sizeof ports[0]; ++j)
            if (ports[j].port == pin->port)
                port = &ports[j];
        if (!port || !pin->pin)
        {
            snprintf(line, sizeof line, "%-24s UNKNOWN port or pin\r\n", pin->name);
            send(line);
            continue;
        }
        unsigned bit = __builtin_ctz((unsigned)pin->pin);
        char value[48] = "UNKNOWN";
        PinoutMode mode;
        if (pin->kind == PINOUT_ANALOG_INPUT)
        {
            if (analog[i] >= 0)
                snprintf(value, sizeof value, "ADC  %d / 4095", analog[i]);
        }
        else if (pin->kind == PINOUT_PWM_OUTPUT)
            snprintf(value, sizeof value, "PWM  configured, waveform UNKNOWN");
        else if (Pinout_GetMode(pin->name, &mode) == PINOUT_OK)
            snprintf(value, sizeof value, "%s  %s", mode == PINOUT_MODE_OUTPUT ? "OUT" : "IN ",
                     port->levels & pin->pin ? "HIGH" : "LOW");
        snprintf(line, sizeof line, "P%c%-2u  %-24s %s\r\n", port->letter, bit, pin->name, value);
        send(line);
    }
}
