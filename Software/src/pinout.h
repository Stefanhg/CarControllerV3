#ifndef PINOUT_H
#define PINOUT_H

#include "stm32c0xx_hal.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum
{
    PINOUT_DIGITAL_INPUT,
    PINOUT_DIGITAL_OUTPUT,
    PINOUT_CONFIGURABLE,
    PINOUT_ANALOG_INPUT,
    PINOUT_PWM_OUTPUT
} PinoutKind;

typedef enum
{
    PINOUT_OK,
    PINOUT_NOT_FOUND,
    PINOUT_WRONG_MODE,
    PINOUT_HARDWARE_ERROR
} PinoutStatus;

typedef enum
{
    PINOUT_MODE_INPUT,
    PINOUT_MODE_OUTPUT
} PinoutMode;

typedef struct
{
    const char *name;
    PinoutKind kind;
    GPIO_TypeDef *port;
    uint16_t pin;
} PinoutInfo;

PinoutStatus Pinout_Init(void);
size_t Pinout_Count(void);
const PinoutInfo *Pinout_GetInfo(size_t index);
PinoutStatus Pinout_GetMode(const char *name, PinoutMode *mode);
PinoutStatus Pinout_SetMode(const char *name, PinoutMode mode);
PinoutStatus Pinout_ReadDigital(const char *name, bool *value);
PinoutStatus Pinout_WriteDigital(const char *name, bool value);
PinoutStatus Pinout_ReadAnalog(const char *name, uint16_t *value);

#endif
