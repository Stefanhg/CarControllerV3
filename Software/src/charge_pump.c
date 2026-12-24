#include "charge_pump.h"

#define CHARGE_PUMP_FREQUENCY_HZ 20000U

static TIM_HandleTypeDef timer;

HAL_StatusTypeDef ChargePump_Init(void)
{
    RCC_ClkInitTypeDef clocks = {0};
    uint32_t flash_latency;
    HAL_RCC_GetClockConfig(&clocks, &flash_latency);

    uint32_t timer_clock = HAL_RCC_GetPCLK1Freq();
    if (clocks.APB1CLKDivider != RCC_APB1_DIV1)
    {
        timer_clock *= 2U;
    }

    uint32_t period = timer_clock / CHARGE_PUMP_FREQUENCY_HZ;
    if (timer_clock % CHARGE_PUMP_FREQUENCY_HZ != 0U ||
        period < 2U || period > 65536U || period % 2U != 0U)
    {
        return HAL_ERROR;
    }

    __HAL_RCC_TIM17_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();

    timer.Instance = TIM17;
    timer.Init.Prescaler = 0U;
    timer.Init.CounterMode = TIM_COUNTERMODE_UP;
    timer.Init.Period = period - 1U;
    timer.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    timer.Init.RepetitionCounter = 0U;
    timer.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
    if (HAL_TIM_PWM_Init(&timer) != HAL_OK)
    {
        return HAL_ERROR;
    }

    TIM_OC_InitTypeDef output = {0};
    output.OCMode = TIM_OCMODE_PWM1;
    output.Pulse = period / 2U;
    output.OCPolarity = TIM_OCPOLARITY_HIGH;
    output.OCFastMode = TIM_OCFAST_DISABLE;
    if (HAL_TIM_PWM_ConfigChannel(&timer, &output, TIM_CHANNEL_1) != HAL_OK ||
        HAL_TIM_PWM_Start(&timer, TIM_CHANNEL_1) != HAL_OK)
    {
        return HAL_ERROR;
    }

    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = GPIO_PIN_14;
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    gpio.Alternate = GPIO_AF10_TIM17;
    HAL_GPIO_Init(GPIOC, &gpio);
    return HAL_OK;
}
