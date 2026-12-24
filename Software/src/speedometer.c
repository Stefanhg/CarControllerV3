#include "speedometer.h"

#include <stddef.h>

#define SPEEDOMETER_SAMPLE_INTERVAL_MS 100U

// Approximate the original 71.111 ms scheduler with the millisecond HAL clock.
#define DIRECTION_INTERVAL_MS 71U
#define DIRECTION_WINDOW 16U

static uint32_t direction_tick;
static uint32_t history[DIRECTION_WINDOW];
static unsigned oldest;
static unsigned samples;
static bool can_change;

static volatile uint32_t pulse_count;
static uint32_t previous_count;
static uint32_t previous_tick;
static uint32_t latest_count;
static uint32_t latest_tick;
static SpeedometerSample latest_sample;
static uint8_t latest_valid;

static void snapshot(uint32_t *count, uint32_t *tick)
{
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    *count = pulse_count;
    *tick = HAL_GetTick();
    if (primask == 0U)
    {
        __enable_irq();
    }
}

void Speedometer_Init(void)
{
    GPIO_InitTypeDef gpio = {0};

    __HAL_RCC_GPIOA_CLK_ENABLE();
    gpio.Pin = GPIO_PIN_3;
    gpio.Mode = GPIO_MODE_IT_FALLING;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOA, &gpio);

    __HAL_GPIO_EXTI_CLEAR_FALLING_IT(GPIO_PIN_3);
    pulse_count = 0U;
    previous_count = 0U;
    previous_tick = HAL_GetTick();
    latest_count = 0U;
    latest_tick = previous_tick;
    latest_valid = 0U;
    direction_tick = previous_tick;
    oldest = samples = 0U;
    can_change = false;
    HAL_NVIC_SetPriority(EXTI2_3_IRQn, 2U, 0U);
    HAL_NVIC_EnableIRQ(EXTI2_3_IRQn);
}

void HAL_GPIO_EXTI_Falling_Callback(uint16_t pin)
{
    if (pin == GPIO_PIN_3)
    {
        ++pulse_count;
    }
}

bool Speedometer_WindowReady(void)
{
    return samples == DIRECTION_WINDOW;
}

bool Speedometer_AllowsDirectionChange(void)
{
    return can_change;
}

void Speedometer_Process(void)
{
    if ((uint32_t)(HAL_GetTick() - direction_tick) >= DIRECTION_INTERVAL_MS)
    {
        uint32_t total;
        snapshot(&total, &direction_tick);
        // Subtract cumulative counts to get 16 intervals, including counter wrap.
        // Original processed count is the window sum divided by eight.
        uint32_t window = total - history[oldest];
        history[oldest] = total;
        oldest = (oldest + 1U) % DIRECTION_WINDOW;
        if (samples < DIRECTION_WINDOW)
        {
            ++samples;
            window = total; // Count from initialization during the first window.
        }
        can_change = samples == DIRECTION_WINDOW && (window >> 3) <= 5U;
    }

    if ((uint32_t)(HAL_GetTick() - latest_tick) < SPEEDOMETER_SAMPLE_INTERVAL_MS)
    {
        return;
    }

    uint32_t count;
    uint32_t tick;
    snapshot(&count, &tick);
    uint32_t elapsed_ms = tick - latest_tick;
    if (elapsed_ms >= SPEEDOMETER_SAMPLE_INTERVAL_MS)
    {
        latest_sample.pulses = count - latest_count;
        latest_sample.elapsed_ms = elapsed_ms;
        latest_count = count;
        latest_tick = tick;
        latest_valid = 1U;
    }
}

HAL_StatusTypeDef Speedometer_GetLatest(SpeedometerSample *sample)
{
    if (sample == NULL)
    {
        return HAL_ERROR;
    }
    if (!latest_valid)
    {
        return HAL_BUSY;
    }
    *sample = latest_sample;
    return HAL_OK;
}

HAL_StatusTypeDef Speedometer_Read(SpeedometerSample *sample)
{
    if (sample == NULL)
    {
        return HAL_ERROR;
    }

    uint32_t count;
    uint32_t tick;
    snapshot(&count, &tick);

    uint32_t elapsed_ms = tick - previous_tick;
    if (elapsed_ms == 0U)
    {
        return HAL_BUSY;
    }

    sample->pulses = count - previous_count;
    sample->elapsed_ms = elapsed_ms;
    previous_count = count;
    previous_tick = tick;
    return HAL_OK;
}

HAL_StatusTypeDef Speedometer_ToKmh(const SpeedometerSample *sample,
                                    uint32_t pulses_per_km, float *speed_kmh)
{
    if (sample == NULL || speed_kmh == NULL ||
        sample->elapsed_ms == 0U || pulses_per_km == 0U)
    {
        return HAL_ERROR;
    }

    *speed_kmh = ((float)sample->pulses * 3600000.0f) /
                 ((float)sample->elapsed_ms * (float)pulses_per_km);
    return HAL_OK;
}
