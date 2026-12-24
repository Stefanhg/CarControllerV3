#include "pinout_internal.h"

static ADC_HandleTypeDef adc;
static bool adc_ready;

PinoutStatus Pinout_AdcInit(void)
{
    __HAL_RCC_ADC_CLK_ENABLE();
    adc.Instance = ADC1;
    adc.Init.ClockPrescaler = ADC_CLOCK_SYNC_PCLK_DIV4;
    adc.Init.Resolution = ADC_RESOLUTION_12B;
    adc.Init.DataAlign = ADC_DATAALIGN_RIGHT;
    adc.Init.ScanConvMode = ADC_SCAN_SEQ_FIXED;
    adc.Init.EOCSelection = ADC_EOC_SINGLE_CONV;
    adc.Init.LowPowerAutoWait = DISABLE;
    adc.Init.LowPowerAutoPowerOff = DISABLE;
    adc.Init.ContinuousConvMode = DISABLE;
    adc.Init.NbrOfConversion = 1U;
    adc.Init.DiscontinuousConvMode = DISABLE;
    adc.Init.ExternalTrigConv = ADC_SOFTWARE_START;
    adc.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_NONE;
    adc.Init.DMAContinuousRequests = DISABLE;
    adc.Init.Overrun = ADC_OVR_DATA_PRESERVED;
    adc.Init.SamplingTimeCommon1 = ADC_SAMPLINGTIME_COMMON_1;
    adc.Init.SamplingTimeCommon2 = ADC_SAMPLINGTIME_COMMON_1;
    adc.Init.TriggerFrequencyMode = ADC_TRIGGER_FREQ_HIGH;

    if (HAL_ADC_Init(&adc) != HAL_OK ||
        HAL_ADCEx_Calibration_Start(&adc) != HAL_OK)
    {
        return PINOUT_HARDWARE_ERROR;
    }

    adc_ready = true;
    return PINOUT_OK;
}

PinoutStatus Pinout_ReadAnalog(const char *name, uint16_t *value)
{
    PinEntry *entry = Pinout_Find(name);
    if (entry == NULL)
    {
        return PINOUT_NOT_FOUND;
    }
    if (entry->info.kind != PINOUT_ANALOG_INPUT || value == NULL || !adc_ready)
    {
        return PINOUT_WRONG_MODE;
    }

    ADC_ChannelConfTypeDef channel = {0};
    channel.Channel = entry->adc_channel;
    channel.Rank = ADC_RANK_CHANNEL_NUMBER;
    channel.SamplingTime = ADC_SAMPLINGTIME_COMMON_1;
    if (HAL_ADC_ConfigChannel(&adc, &channel) != HAL_OK)
        return PINOUT_HARDWARE_ERROR;

    bool ok = HAL_ADC_Start(&adc) == HAL_OK &&
              HAL_ADC_PollForConversion(&adc, 10U) == HAL_OK;
    if (ok)
        *value = (uint16_t)HAL_ADC_GetValue(&adc);
    if (HAL_ADC_Stop(&adc) != HAL_OK)
        ok = false;

    // Fixed sequencing adds channels cumulatively. Leave no stale rank
    // for the next single-channel read, even after a timeout.
    channel.Rank = ADC_RANK_NONE;
    if (HAL_ADC_ConfigChannel(&adc, &channel) != HAL_OK)
        ok = false;
    return ok ? PINOUT_OK : PINOUT_HARDWARE_ERROR;
}
