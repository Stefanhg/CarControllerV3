#include "drive.h"
#include "direction.h"
#include "stm32c0xx_hal.h"

static bool standby = true;
static bool reverse;

bool Drive_InStandby(void)
{
    // Recheck the live interlock for console writes between foreground updates.
    return standby || (GPIOB->IDR & GPIO_PIN_15) != 0U;
}

void Drive_Process(bool can_change)
{
    uint32_t inputs = GPIOB->IDR;
    bool ignition_off = (inputs & GPIO_PIN_12) != 0U;
    // U15 pulls PB15 low only with drive permission present.
    // After charging, require ignition off before accepting a new request.
    standby = (inputs & GPIO_PIN_15) != 0U || (standby && !ignition_off);
    if (standby || ignition_off)
    {
        reverse = false;
        // J4 uses REL3 COM and NC. Energize K3 to open the motor circuit.
        HAL_GPIO_WritePin(GPIOD, GPIO_PIN_4, GPIO_PIN_SET);
        HAL_GPIO_WritePin(GPIOD, GPIO_PIN_6, GPIO_PIN_RESET);
        return;
    }

    reverse = Direction_Next(ignition_off, (inputs & GPIO_PIN_4) != 0U,
                             can_change, reverse);
    HAL_GPIO_WritePin(GPIOD, GPIO_PIN_6, reverse ? GPIO_PIN_SET : GPIO_PIN_RESET);
    HAL_GPIO_WritePin(GPIOD, GPIO_PIN_4, GPIO_PIN_RESET);
}
