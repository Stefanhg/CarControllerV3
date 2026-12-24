#include "pinout_internal.h"

#include <ctype.h>

#define DIGITAL_INPUT(name_, port_, pin_) \
    {{name_, PINOUT_DIGITAL_INPUT, port_, pin_}, 0U, PINOUT_MODE_INPUT}
#define DIGITAL_OUTPUT(name_, port_, pin_) \
    {{name_, PINOUT_DIGITAL_OUTPUT, port_, pin_}, 0U, PINOUT_MODE_OUTPUT}
#define CONFIGURABLE(name_, port_, pin_) \
    {{name_, PINOUT_CONFIGURABLE, port_, pin_}, 0U, PINOUT_MODE_INPUT}
#define ANALOG_INPUT(name_, port_, pin_, channel_) \
    {{name_, PINOUT_ANALOG_INPUT, port_, pin_}, channel_, PINOUT_MODE_INPUT}
#define PWM_OUTPUT(name_, port_, pin_) \
    {{name_, PINOUT_PWM_OUTPUT, port_, pin_}, 0U, PINOUT_MODE_OUTPUT}

PinEntry pin_entries[] = {
    ANALOG_INPUT("LDR_SENSOR_ADC", GPIOA, GPIO_PIN_1, ADC_CHANNEL_1),
    ANALOG_INPUT("NTC_ADC", GPIOA, GPIO_PIN_2, ADC_CHANNEL_2),
    ANALOG_INPUT("12V_SENSE_ADC", GPIOA, GPIO_PIN_4, ADC_CHANNEL_4),

    CONFIGURABLE("IOPIN1", GPIOA, GPIO_PIN_5),
    CONFIGURABLE("IOPIN2", GPIOA, GPIO_PIN_6),
    CONFIGURABLE("IOPIN3", GPIOA, GPIO_PIN_7),
    CONFIGURABLE("IOPIN4", GPIOA, GPIO_PIN_8),
    CONFIGURABLE("IOPIN5", GPIOA, GPIO_PIN_9),

    DIGITAL_INPUT("SPEEDOMETER_SIG", GPIOA, GPIO_PIN_3),
    DIGITAL_INPUT("TRIP_BUTTON_SIG", GPIOB, GPIO_PIN_3),
    DIGITAL_INPUT("REV_SIG", GPIOB, GPIO_PIN_4),
    DIGITAL_INPUT("ACCELERATOR_SWITCH_SIG", GPIOB, GPIO_PIN_5),
    DIGITAL_INPUT("IGNITION_ON_SIG", GPIOB, GPIO_PIN_12),
    DIGITAL_INPUT("CHARGER_STOP_SIG", GPIOB, GPIO_PIN_15),

    DIGITAL_OUTPUT("BUZZER", GPIOB, GPIO_PIN_0),
    DIGITAL_OUTPUT("DCDC_EN", GPIOB, GPIO_PIN_13),
    DIGITAL_OUTPUT("CAN_STANDBY", GPIOB, GPIO_PIN_14),
    DIGITAL_OUTPUT("RELAY_K1", GPIOD, GPIO_PIN_6),
    DIGITAL_OUTPUT("RELAY_K2", GPIOD, GPIO_PIN_5),
    DIGITAL_OUTPUT("RELAY_K3", GPIOD, GPIO_PIN_4),
    DIGITAL_OUTPUT("RELAY_K4", GPIOD, GPIO_PIN_3),
    DIGITAL_OUTPUT("RELAY_K5", GPIOD, GPIO_PIN_2),

    CONFIGURABLE("GPIO1_ANA_MOD", GPIOC, GPIO_PIN_6),
    CONFIGURABLE("GPIO2_ANA_MOD", GPIOC, GPIO_PIN_7),
    CONFIGURABLE("GPIO3_ANA_MOD", GPIOC, GPIO_PIN_8),
    CONFIGURABLE("GPIO4_ANA_MOD", GPIOC, GPIO_PIN_9),
    CONFIGURABLE("GPIO5_ANA_MOD", GPIOC, GPIO_PIN_10),

    DIGITAL_OUTPUT("I2C_ADDR_SEL_2", GPIOB, GPIO_PIN_1),
    DIGITAL_OUTPUT("I2C_ADDR_SEL_1", GPIOB, GPIO_PIN_2),
    PWM_OUTPUT("MCU_PWM_CHG_PMP", GPIOC, GPIO_PIN_14),
};

const size_t pin_entries_count = sizeof(pin_entries) / sizeof(pin_entries[0]);

static bool name_matches(const char *left, const char *right)
{
    if (left == NULL || right == NULL)
    {
        return false;
    }

    while (*left != '\0' && *right != '\0')
    {
        if (toupper((unsigned char)*left) != toupper((unsigned char)*right))
        {
            return false;
        }
        ++left;
        ++right;
    }
    return *left == '\0' && *right == '\0';
}

PinEntry *Pinout_Find(const char *name)
{
    if (name == NULL)
    {
        return NULL;
    }

    for (size_t i = 0; i < pin_entries_count; ++i)
    {
        if (name_matches(name, pin_entries[i].info.name))
        {
            return &pin_entries[i];
        }
    }
    return NULL;
}

PinoutStatus Pinout_Init(void)
{
    PinoutStatus status = Pinout_GpioInit();
    if (status != PINOUT_OK)
    {
        return status;
    }

    return Pinout_AdcInit();
}

size_t Pinout_Count(void)
{
    return pin_entries_count;
}

const PinoutInfo *Pinout_GetInfo(size_t index)
{
    return (index < Pinout_Count()) ? &pin_entries[index].info : NULL;
}
