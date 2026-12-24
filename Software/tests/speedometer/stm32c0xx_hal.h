#ifndef TEST_STM32C0XX_HAL_H
#define TEST_STM32C0XX_HAL_H

#include <stdint.h>

typedef enum { HAL_OK, HAL_ERROR, HAL_BUSY } HAL_StatusTypeDef;
typedef struct { uint32_t Pin, Mode, Pull, Speed, Alternate; } GPIO_InitTypeDef;

#define GPIOA ((void *)1)
#define GPIO_PIN_3 (1U << 3)
#define GPIO_PIN_12 (1U << 12)
#define GPIO_MODE_IT_FALLING 1U
#define GPIO_NOPULL 0U
#define GPIO_SPEED_FREQ_LOW 0U
#define EXTI2_3_IRQn 6
#define __HAL_RCC_GPIOA_CLK_ENABLE() test_gpio_clock_enable()
#define __HAL_GPIO_EXTI_CLEAR_FALLING_IT(pin) test_clear_falling(pin)

void test_gpio_clock_enable(void);
void test_clear_falling(uint16_t pin);
void HAL_GPIO_Init(void *port, GPIO_InitTypeDef *gpio);
void HAL_NVIC_SetPriority(int irq, uint32_t priority, uint32_t subpriority);
void HAL_NVIC_EnableIRQ(int irq);
uint32_t HAL_GetTick(void);
void HAL_IncTick(void);
void HAL_GPIO_EXTI_IRQHandler(uint16_t pin);
void HAL_GPIO_EXTI_Falling_Callback(uint16_t pin);
uint32_t __get_PRIMASK(void);
void __disable_irq(void);
void __enable_irq(void);

#endif
