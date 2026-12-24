#pragma once
#include <stdint.h>
typedef enum { HAL_OK, HAL_ERROR, HAL_BUSY } HAL_StatusTypeDef;
typedef struct { uint32_t IDR, ODR; } GPIO_TypeDef;
extern GPIO_TypeDef fake_ports[4];
#define GPIOA (&fake_ports[0])
#define GPIOB (&fake_ports[1])
#define GPIOC (&fake_ports[2])
#define GPIOD (&fake_ports[3])
#define GPIO_PIN_0 1U
#define GPIO_PIN_4 (1U << 4)
#define GPIO_PIN_6 (1U << 6)
#define GPIO_PIN_12 (1U << 12)
#define GPIO_PIN_15 (1U << 15)
#define GPIO_PIN_RESET 0
#define GPIO_PIN_SET 1
uint32_t HAL_GetTick(void);
void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint32_t mask, int state);
