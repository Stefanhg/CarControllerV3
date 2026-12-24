#include "status.h"
#include "drive.h"
#include "pinout.h"
#include "speedometer.h"
#include "display.h"
#include "eeprom.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

GPIO_TypeDef fake_ports[4];
static bool ready, allowed, fail_adc, change_during_report;
static DisplayHealth panel = {.ready = true};
static EEPROMHealth store = EEPROM_VALID;
static uint16_t adc = 1354;
static char output[4096];

uint32_t HAL_GetTick(void) { return 1234; }
void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint32_t mask, int state)
{
    port->ODR = (port->ODR & ~mask) | (state ? mask : 0U);
    port->IDR = (port->IDR & ~mask) | (port->ODR & mask);
}
bool Speedometer_WindowReady(void) { return ready; }
bool Speedometer_AllowsDirectionChange(void) { return allowed; }
HAL_StatusTypeDef Speedometer_GetLatest(SpeedometerSample *sample)
{
    *sample = (SpeedometerSample){12, 100};
    return ready ? HAL_OK : HAL_BUSY;
}
DisplayHealth Display_GetHealth(void) { return panel; }
EEPROMHealth EEPROM_GetHealth(void) { return store; }
static const PinoutInfo pins[] = {
    {"IGNITION_ON_SIG", PINOUT_DIGITAL_INPUT, GPIOB, GPIO_PIN_12},
    {"RELAY_K3", PINOUT_DIGITAL_OUTPUT, GPIOD, GPIO_PIN_4},
    {"12V_SENSE_ADC", PINOUT_ANALOG_INPUT, GPIOA, GPIO_PIN_4},
    {"MCU_PWM_CHG_PMP", PINOUT_PWM_OUTPUT, GPIOC, 1U << 14},
};
size_t Pinout_Count(void) { return sizeof pins / sizeof pins[0]; }
const PinoutInfo *Pinout_GetInfo(size_t i) { return &pins[i]; }
PinoutStatus Pinout_GetMode(const char *name, PinoutMode *mode)
{
    *mode = !strcmp(name, "RELAY_K3") ? PINOUT_MODE_OUTPUT : PINOUT_MODE_INPUT;
    return PINOUT_OK;
}
PinoutStatus Pinout_ReadAnalog(const char *name, uint16_t *value)
{
    assert(!strcmp(name, "12V_SENSE_ADC"));
    *value = adc;
    return fail_adc ? PINOUT_HARDWARE_ERROR : PINOUT_OK;
}

static void send_line(const char *line)
{
    assert(strlen(output) + strlen(line) < sizeof output);
    strcat(output, line);
    if (change_during_report)
    {
        GPIOB->IDR |= GPIO_PIN_12;
        Drive_Process(allowed);
    }
}

static void report(uint32_t inputs, bool full)
{
    GPIOB->IDR = inputs;
    Drive_Process(allowed);
    output[0] = 0;
    Status_Print(send_line, full);
    assert(strstr(output, "+72 V: UNKNOWN"));
    assert((strstr(output, "--- I/O") != NULL) == full);
}

int main(void)
{
    report(0, false);
    assert(strstr(output, "RESTART REQUIRED"));
    report(GPIO_PIN_12, true);
    assert(strstr(output, "IGNITION OFF") && strstr(output, "Drive: BLOCKED"));
    assert(strstr(output, "Speed sensor: UNKNOWN"));
    assert(strstr(output, "ADC  1354 / 4095") && strstr(output, "approx 12.0 V"));
    adc = 0;
    report(GPIO_PIN_12, false);
    assert(strstr(output, "12 V sense at zero"));
    adc = 4095;
    report(GPIO_PIN_12, true);
    assert(strstr(output, "sense saturated") && strstr(output, "12 V sense: UNKNOWN"));
    adc = 1354;
    report(0, true);
    assert(strstr(output, "Collecting the first speed window"));
    ready = allowed = true;
    report(GPIO_PIN_4, true);
    assert(strstr(output, "State: FORWARD") && strstr(output, "12 pulses in 100 ms"));
    report(0, true);
    assert(strstr(output, "State: REVERSE") && strstr(output, "NO KNOWN SOFTWARE BLOCK"));
    allowed = false;
    report(GPIO_PIN_4, false);
    assert(strstr(output, "DIRECTION HELD") && strstr(output, "K1 pin: REVERSE"));
    report(GPIO_PIN_15 | GPIO_PIN_12, false);
    assert(strstr(output, "CHARGER INTERLOCK") && strstr(output, "[BLOCK] PB12"));
    report(0, false);
    assert(strstr(output, "Restart latch"));
    report(GPIO_PIN_12, true);
    panel.failed = 8;
    store = EEPROM_RECORD_ISSUE;
    fail_adc = true;
    change_during_report = true;
    report(GPIO_PIN_4, true);
    assert(strstr(output, "0x08") && strstr(output, "CC record copies"));
    assert(strstr(output, "12V_SENSE_ADC conversion failed"));
    assert(strstr(output, "IN   LOW") && strstr(output, "OUT  LOW"));
    assert(GPIOB->IDR & GPIO_PIN_12);
    change_during_report = false;
    GPIOD->IDR ^= GPIO_PIN_4;
    store = EEPROM_CORRUPT;
    output[0] = 0;
    Status_Print(send_line, false);
    assert(strstr(output, "State: UNKNOWN") && strstr(output, "[FAULT] Relay"));
    assert(strstr(output, "No valid CC flash snapshot"));
    puts("Status checks passed");
}
