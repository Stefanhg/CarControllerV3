#ifndef COMMAND_INTERFACE_H
#define COMMAND_INTERFACE_H

#include "stm32c0xx_hal.h"

HAL_StatusTypeDef CommandInterface_Init(void);
void CommandInterface_Process(void);

#endif
