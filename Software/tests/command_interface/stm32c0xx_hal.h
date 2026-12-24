#ifndef TEST_COMMAND_STM32C0XX_HAL_H
#define TEST_COMMAND_STM32C0XX_HAL_H

#include "../speedometer/stm32c0xx_hal.h"

typedef struct { uint32_t unused; } GPIO_TypeDef;
typedef struct
{
    uint32_t BaudRate, WordLength, StopBits, Parity, Mode, HwFlowCtl;
    uint32_t OverSampling, OneBitSampling, ClockPrescaler;
} UART_InitTypeDef;
typedef struct { uint32_t AdvFeatureInit; } UART_AdvFeatureInitTypeDef;
typedef struct
{
    void *Instance;
    UART_InitTypeDef Init;
    UART_AdvFeatureInitTypeDef AdvancedInit;
} UART_HandleTypeDef;

#define GPIOB ((void *)2)
#define USART1 ((void *)3)
#define GPIO_PIN_6 (1U << 6)
#define GPIO_PIN_7 (1U << 7)
#define GPIO_MODE_AF_PP 2U
#define GPIO_PULLUP 1U
#define GPIO_AF0_USART1 0U
#define UART_WORDLENGTH_8B 0U
#define UART_STOPBITS_1 0U
#define UART_PARITY_NONE 0U
#define UART_MODE_TX_RX 0U
#define UART_HWCONTROL_NONE 0U
#define UART_OVERSAMPLING_16 0U
#define UART_ONE_BIT_SAMPLE_DISABLE 0U
#define UART_PRESCALER_DIV1 0U
#define UART_ADVFEATURE_NO_INIT 0U
#define UART_FLAG_ORE 1U
#define UART_FLAG_FE 2U
#define UART_FLAG_NE 4U
#define UART_CLEAR_OREF 1U
#define UART_CLEAR_FEF 2U
#define UART_CLEAR_NEF 4U
#define HAL_MAX_DELAY UINT32_MAX
#define __HAL_RCC_GPIOB_CLK_ENABLE() ((void)0)
#define __HAL_RCC_USART1_CLK_ENABLE() ((void)0)
#define __HAL_UART_GET_FLAG(uart, flag) 0U
#define __HAL_UART_CLEAR_FLAG(uart, flag) ((void)0)

HAL_StatusTypeDef HAL_UART_Init(UART_HandleTypeDef *uart);
HAL_StatusTypeDef HAL_UART_Transmit(UART_HandleTypeDef *uart, uint8_t *data,
                                    uint16_t size, uint32_t timeout);
HAL_StatusTypeDef HAL_UART_Receive(UART_HandleTypeDef *uart, uint8_t *data,
                                   uint16_t size, uint32_t timeout);

#endif
