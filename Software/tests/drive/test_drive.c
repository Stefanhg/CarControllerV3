#include "drive.h"
#include "stm32c0xx_hal.h"
#include <assert.h>

GPIO_TypeDef port_b, port_d;

void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint32_t mask, int state)
{
    assert(port == GPIOD);
    port->IDR = (port->IDR & ~mask) | (state ? mask : 0U);
}

int main(void)
{
    // Boot with ignition and reverse asserted. Require a key-off sample.
    Drive_Process(true);
    assert(Drive_InStandby() && port_d.IDR == GPIO_PIN_4);
    port_b.IDR = GPIO_PIN_12;
    Drive_Process(true);
    assert(!Drive_InStandby());
    port_b.IDR = 0;
    Drive_Process(true);
    assert(port_d.IDR == GPIO_PIN_6);

    port_b.IDR = GPIO_PIN_15;
    assert(Drive_InStandby());
    Drive_Process(false);
    assert(port_d.IDR == GPIO_PIN_4);
    port_b.IDR |= GPIO_PIN_12;
    Drive_Process(true);
    assert(Drive_InStandby());
    port_b.IDR = 0;
    Drive_Process(true);
    assert(Drive_InStandby() && port_d.IDR == GPIO_PIN_4);
    port_b.IDR = GPIO_PIN_12;
    Drive_Process(true);
    port_b.IDR = 0;
    Drive_Process(false);
    assert(!Drive_InStandby() && !port_d.IDR);
    Drive_Process(true);
    assert(port_d.IDR == GPIO_PIN_6);
}
