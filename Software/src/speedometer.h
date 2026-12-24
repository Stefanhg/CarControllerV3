#ifndef SPEEDOMETER_H
#define SPEEDOMETER_H

#include "stm32c0xx_hal.h"
#include <stdint.h>
#include <stdbool.h>

typedef struct
{
    uint32_t pulses;
    uint32_t elapsed_ms;
} SpeedometerSample;

void Speedometer_Init(void);
void Speedometer_Process(void);
bool Speedometer_WindowReady(void);
bool Speedometer_AllowsDirectionChange(void);
HAL_StatusTypeDef Speedometer_GetLatest(SpeedometerSample *sample);
HAL_StatusTypeDef Speedometer_Read(SpeedometerSample *sample);
HAL_StatusTypeDef Speedometer_ToKmh(const SpeedometerSample *sample,
                                    uint32_t pulses_per_km, float *speed_kmh);

#endif
