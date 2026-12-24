#pragma once
#include <stdint.h>
typedef enum { HAL_OK, HAL_ERROR } HAL_StatusTypeDef;
typedef struct { uint32_t Pin, Mode, Pull, Speed, Alternate; } GPIO_InitTypeDef;
typedef struct {
    unsigned Instance;
    struct { unsigned Timing, AddressingMode; } Init;
} I2C_HandleTypeDef;
#define GPIOB 2
#define GPIO_PIN_1 2
#define GPIO_PIN_2 4
#define GPIO_PIN_8 256
#define GPIO_PIN_9 512
#define GPIO_MODE_AF_OD 1
#define GPIO_SPEED_FREQ_HIGH 2
#define GPIO_NOPULL 0
#define GPIO_AF6_I2C1 6
#define GPIO_PIN_RESET 0
#define GPIO_PIN_SET 1
#define I2C1 1
#define I2C_ADDRESSINGMODE_7BIT 1
#define __HAL_RCC_I2C1_CLK_ENABLE() ((void)0)
void HAL_GPIO_Init(unsigned port, GPIO_InitTypeDef *gpio);
void HAL_GPIO_WritePin(unsigned port, unsigned pins, int high);
HAL_StatusTypeDef HAL_I2C_Init(I2C_HandleTypeDef *bus);
HAL_StatusTypeDef HAL_I2C_Master_Transmit(I2C_HandleTypeDef *, unsigned, uint8_t *, unsigned, unsigned);
uint32_t HAL_GetTick(void);
