#include "charge_pump.h"

#include <assert.h>

static uint32_t pclk;
static uint32_t apb_divider;
static uint32_t arr;
static uint32_t pulse;
static unsigned started;
static unsigned gpio_configured;
static int fail_config;

void HAL_RCC_GetClockConfig(RCC_ClkInitTypeDef *clocks, uint32_t *latency)
{
    clocks->APB1CLKDivider = apb_divider;
    *latency = 0U;
}

uint32_t HAL_RCC_GetPCLK1Freq(void)
{
    return pclk;
}

HAL_StatusTypeDef HAL_TIM_PWM_Init(TIM_HandleTypeDef *timer)
{
    assert(timer->Instance == TIM17);
    assert(timer->Init.Prescaler == 0U);
    arr = timer->Init.Period;
    return HAL_OK;
}

HAL_StatusTypeDef HAL_TIM_PWM_ConfigChannel(TIM_HandleTypeDef *timer,
                                            TIM_OC_InitTypeDef *output,
                                            uint32_t channel)
{
    (void)timer;
    assert(channel == TIM_CHANNEL_1);
    pulse = output->Pulse;
    return fail_config ? HAL_ERROR : HAL_OK;
}

HAL_StatusTypeDef HAL_TIM_PWM_Start(TIM_HandleTypeDef *timer, uint32_t channel)
{
    (void)timer;
    assert(channel == TIM_CHANNEL_1);
    ++started;
    return HAL_OK;
}

void HAL_GPIO_Init(void *port, GPIO_InitTypeDef *gpio)
{
    assert(port == GPIOC);
    assert(gpio->Pin == GPIO_PIN_14);
    assert(gpio->Alternate == GPIO_AF10_TIM17);
    assert(started == 1U);
    ++gpio_configured;
}

static void check_clock(uint32_t pclk_hz, uint32_t divider, uint32_t timer_hz)
{
    pclk = pclk_hz;
    apb_divider = divider;
    started = 0U;
    gpio_configured = 0U;
    assert(ChargePump_Init() == HAL_OK);
    assert(timer_hz / (arr + 1U) == 20000U);
    assert(timer_hz % (arr + 1U) == 0U);
    assert(pulse * 2U == arr + 1U);
    assert(started == 1U && gpio_configured == 1U);
}

int main(void)
{
    check_clock(12000000U, RCC_APB1_DIV1, 12000000U);
    check_clock(48000000U, RCC_APB1_DIV1, 48000000U);
    check_clock(6000000U, 1U, 12000000U);

    pclk = 12001000U;
    apb_divider = RCC_APB1_DIV1;
    started = 0U;
    gpio_configured = 0U;
    assert(ChargePump_Init() == HAL_ERROR);
    assert(started == 0U && gpio_configured == 0U);

    pclk = 12000000U;
    fail_config = 1;
    assert(ChargePump_Init() == HAL_ERROR);
    assert(started == 0U && gpio_configured == 0U);
    return 0;
}
