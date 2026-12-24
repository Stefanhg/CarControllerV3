#include "stm32c0xx_hal.h"

void SysTick_Handler(void)
{
    HAL_IncTick();
}

void EXTI2_3_IRQHandler(void)
{
    HAL_GPIO_EXTI_IRQHandler(GPIO_PIN_3);
}
