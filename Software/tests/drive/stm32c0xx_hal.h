#pragma once
#include <stdint.h>
typedef struct { uint32_t IDR; } GPIO_TypeDef;
extern GPIO_TypeDef port_b, port_d;
#define GPIOB (&port_b)
#define GPIOD (&port_d)
uint32_t HAL_GetTick(void);
#define GPIO_PIN_0 1U
#define GPIO_PIN_4 (1U << 4)
#define GPIO_PIN_6 (1U << 6)
#define GPIO_PIN_12 (1U << 12)
#define GPIO_PIN_15 (1U << 15)
#define GPIO_PIN_RESET 0
#define GPIO_PIN_SET 1
void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint32_t mask, int state);
