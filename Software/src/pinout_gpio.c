#include "pinout_internal.h"

static bool buzzer_pin(const PinEntry *entry)
{
    return entry->info.port == GPIOB && entry->info.pin == GPIO_PIN_0;
}

static bool display_selector(const PinEntry *entry)
{
    return entry->info.port == GPIOB &&
           (entry->info.pin == GPIO_PIN_1 || entry->info.pin == GPIO_PIN_2);
}

static void configure_gpio(PinEntry *entry, uint32_t mode)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = entry->info.pin;
    gpio.Mode = mode;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(entry->info.port, &gpio);
}

PinoutStatus Pinout_GpioInit(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOD_CLK_ENABLE();

    for (size_t i = 0; i < pin_entries_count; ++i)
    {
        PinEntry *entry = &pin_entries[i];
        uint32_t mode = GPIO_MODE_INPUT;

        if (entry->info.kind == PINOUT_PWM_OUTPUT)
        {
            entry->mode = PINOUT_MODE_OUTPUT;
            continue;
        }

        if (entry->info.kind == PINOUT_ANALOG_INPUT)
        {
            mode = GPIO_MODE_ANALOG;
        }
        else if (entry->info.kind == PINOUT_DIGITAL_OUTPUT)
        {
            // Preload K3 cutoff and inactive levels before enabling output mode.
            bool cutoff = entry->info.port == GPIOD && entry->info.pin == GPIO_PIN_4;
            HAL_GPIO_WritePin(entry->info.port, entry->info.pin,
                              (cutoff || buzzer_pin(entry) || display_selector(entry)) ? GPIO_PIN_SET : GPIO_PIN_RESET);
            // J6-9 is the return for a 5 V buzzer. Release PB0 when idle
            // instead of driving it to 3.3 V. Keep the FT_a pin unpulled.
            mode = buzzer_pin(entry) ? GPIO_MODE_OUTPUT_OD : GPIO_MODE_OUTPUT_PP;
        }

        configure_gpio(entry, mode);
        entry->mode = (entry->info.kind == PINOUT_DIGITAL_OUTPUT)
                          ? PINOUT_MODE_OUTPUT
                          : PINOUT_MODE_INPUT;
    }

    return PINOUT_OK;
}

PinoutStatus Pinout_GetMode(const char *name, PinoutMode *mode)
{
    PinEntry *entry = Pinout_Find(name);
    if (entry == NULL)
    {
        return PINOUT_NOT_FOUND;
    }
    if (entry->info.kind == PINOUT_ANALOG_INPUT ||
        entry->info.kind == PINOUT_PWM_OUTPUT || mode == NULL)
    {
        return PINOUT_WRONG_MODE;
    }

    *mode = entry->mode;
    return PINOUT_OK;
}

PinoutStatus Pinout_SetMode(const char *name, PinoutMode mode)
{
    PinEntry *entry = Pinout_Find(name);
    if (entry == NULL)
    {
        return PINOUT_NOT_FOUND;
    }
    if (entry->info.kind != PINOUT_CONFIGURABLE ||
        (mode != PINOUT_MODE_INPUT && mode != PINOUT_MODE_OUTPUT))
    {
        return PINOUT_WRONG_MODE;
    }

    if (mode == PINOUT_MODE_OUTPUT)
    {
        HAL_GPIO_WritePin(entry->info.port, entry->info.pin, GPIO_PIN_RESET);
        configure_gpio(entry, GPIO_MODE_OUTPUT_PP);
    }
    else
    {
        configure_gpio(entry, GPIO_MODE_INPUT);
    }
    entry->mode = mode;
    return PINOUT_OK;
}

PinoutStatus Pinout_ReadDigital(const char *name, bool *value)
{
    PinEntry *entry = Pinout_Find(name);
    if (entry == NULL)
    {
        return PINOUT_NOT_FOUND;
    }
    if (entry->info.kind == PINOUT_ANALOG_INPUT ||
        entry->info.kind == PINOUT_PWM_OUTPUT || value == NULL)
    {
        return PINOUT_WRONG_MODE;
    }

    *value = HAL_GPIO_ReadPin(entry->info.port, entry->info.pin) == GPIO_PIN_SET;
    return PINOUT_OK;
}

PinoutStatus Pinout_WriteDigital(const char *name, bool value)
{
    PinEntry *entry = Pinout_Find(name);
    if (entry == NULL)
    {
        return PINOUT_NOT_FOUND;
    }
    if (display_selector(entry) || buzzer_pin(entry))
    {
        return PINOUT_WRONG_MODE;
    }
    // K1 and the normally closed K3 cutoff belong to the drive interlock.
    if (entry->info.port == GPIOD &&
        (entry->info.pin == GPIO_PIN_6 || entry->info.pin == GPIO_PIN_4))
    {
        return PINOUT_WRONG_MODE;
    }
    if ((entry->info.kind != PINOUT_DIGITAL_OUTPUT &&
         entry->info.kind != PINOUT_CONFIGURABLE) ||
        entry->mode != PINOUT_MODE_OUTPUT)
    {
        return PINOUT_WRONG_MODE;
    }

    HAL_GPIO_WritePin(entry->info.port, entry->info.pin,
                      value ? GPIO_PIN_SET : GPIO_PIN_RESET);
    return PINOUT_OK;
}
