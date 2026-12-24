#include "drive.h"
#include "direction.h"
#include "stm32c0xx_hal.h"

static bool standby = true;
static bool buzzer_enabled = true;
static bool reverse;
static uint32_t reverse_start;

bool Drive_ReverseBuzzerEnabled(void)
{
    return buzzer_enabled;
}

void Drive_SetReverseBuzzer(bool enabled)
{
    if (enabled && !buzzer_enabled)
        reverse_start = HAL_GetTick();
    buzzer_enabled = enabled;
    if (!enabled)
        HAL_GPIO_WritePin(GPIOB, GPIO_PIN_0, GPIO_PIN_SET);
}

static void set_reverse(bool enabled)
{
    // J6 pin 9: active-low buzzer. Start each engagement audibly.
    bool beep = false;
    if (enabled && buzzer_enabled)
    {
        uint32_t now = HAL_GetTick();
        if (!reverse)
            reverse_start = now;
        beep = (now - reverse_start) % 1000U < 500U;
    }
    reverse = enabled;
    HAL_GPIO_WritePin(GPIOD, GPIO_PIN_6, enabled ? GPIO_PIN_SET : GPIO_PIN_RESET);
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_0, beep ? GPIO_PIN_RESET : GPIO_PIN_SET);
}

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
        // J4 uses REL3 COM and NC. Energize K3 to open the motor circuit.
        HAL_GPIO_WritePin(GPIOD, GPIO_PIN_4, GPIO_PIN_SET);
        set_reverse(false);
        return;
    }

    set_reverse(Direction_Next(ignition_off, (inputs & GPIO_PIN_4) != 0U,
                               can_change, reverse));
    HAL_GPIO_WritePin(GPIOD, GPIO_PIN_4, GPIO_PIN_RESET);
}
