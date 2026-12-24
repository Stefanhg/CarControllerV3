#include "drive.h"
#include "stm32c0xx_hal.h"
#include <assert.h>

GPIO_TypeDef port_b, port_d;
static bool buzzer;
static uint32_t tick = UINT32_MAX - 250U;

uint32_t HAL_GetTick(void) { return tick; }

void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint32_t mask, int state)
{
    if (port == GPIOB)
    {
        assert(mask == GPIO_PIN_0);
        buzzer = state == GPIO_PIN_RESET; // PB0 LOW sounds the buzzer.
        return;
    }
    assert(port == GPIOD);
    port->IDR = (port->IDR & ~mask) | (state ? mask : 0U);
}

int main(void)
{
    // Boot with ignition and reverse asserted. Require a key-off sample.
    Drive_Process(true);
    assert(Drive_InStandby() && port_d.IDR == GPIO_PIN_4 && !buzzer);
    port_b.IDR = GPIO_PIN_12;
    Drive_Process(true);
    assert(!Drive_InStandby());
    port_b.IDR = 0;
    Drive_Process(true);
    assert(port_d.IDR == GPIO_PIN_6 && buzzer);
    port_b.IDR = GPIO_PIN_4; // Request forward while speed holds reverse.
    tick += 499; // Cross the HAL tick rollover.
    Drive_Process(false);
    assert(buzzer);
    tick++;
    Drive_Process(false);
    assert(!buzzer && port_d.IDR == GPIO_PIN_6);
    tick += 499;
    Drive_Process(false);
    assert(!buzzer);
    tick++;
    Drive_Process(false);
    assert(buzzer);

    port_b.IDR = GPIO_PIN_15;
    assert(Drive_InStandby());
    Drive_Process(false);
    assert(port_d.IDR == GPIO_PIN_4 && !buzzer);
    port_b.IDR |= GPIO_PIN_12;
    Drive_Process(true);
    assert(Drive_InStandby());
    port_b.IDR = 0;
    Drive_Process(true);
    assert(Drive_InStandby() && port_d.IDR == GPIO_PIN_4 && !buzzer);
    port_b.IDR = GPIO_PIN_12;
    Drive_Process(true);
    port_b.IDR = 0;
    Drive_Process(false);
    assert(!Drive_InStandby() && !port_d.IDR && !buzzer);
    Drive_Process(true);
    assert(port_d.IDR == GPIO_PIN_6 && buzzer);
    tick += 600;
    Drive_Process(true);
    assert(!buzzer);
    port_b.IDR = GPIO_PIN_4;
    Drive_Process(true);
    assert(!buzzer && !port_d.IDR);
    port_b.IDR = 0;
    Drive_Process(true);
    assert(buzzer); // Re-engagement starts a fresh beep.
    assert(Drive_ReverseBuzzerEnabled());
    Drive_SetReverseBuzzer(false);
    assert(!Drive_ReverseBuzzerEnabled() && !buzzer);
    tick += 1000;
    Drive_Process(true);
    assert(!buzzer && port_d.IDR == GPIO_PIN_6);
    tick += 600;
    Drive_SetReverseBuzzer(true);
    Drive_Process(true);
    assert(buzzer && port_d.IDR == GPIO_PIN_6);
    port_b.IDR = GPIO_PIN_12;
    Drive_Process(false);
    assert(!buzzer && port_d.IDR == GPIO_PIN_4);
}
