#include "eeprom.h"
#include "stm32c0xx_hal.h"

#include "charge_pump.h"
#include "command_interface.h"
#include "drive.h"
#include "display.h"
#include "pinout.h"
#include "speedometer.h"

static void error_handler(void)
{
    __disable_irq();
    while (1)
    {
    }
}

int main(void)
{
    HAL_Init();

    if (Pinout_Init() != PINOUT_OK ||
        ChargePump_Init() != HAL_OK ||
        CommandInterface_Init() != HAL_OK)
    {
        error_handler();
    }

    Speedometer_Init();
    Display_Init();
    EEPROM_Init();

    while (1)
    {
        Speedometer_Process();
        Drive_Process(Speedometer_AllowsDirectionChange());
        CommandInterface_Process();
        Display_Process((GPIOB->IDR & GPIO_PIN_12) == 0U); // Active-low ignition
        EEPROM_Process();
    }
}
