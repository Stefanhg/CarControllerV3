#include "eeprom_storage.h"
#include "display_bus.h"
#include "drive.h"
#include "speedometer.h"

#define DEVICE (0x51U << 1)

// Shared foreground bus. Keep processing the interlock during long copies.
static void service(void)
{
    Speedometer_Process();
    Drive_Process(Speedometer_AllowsDirectionChange());
}

bool Panel_Read(unsigned addr, uint8_t *data, unsigned size)
{
    I2C_HandleTypeDef *bus = Display_Bus();
    if (!bus || addr >= EEPROM_SHARED || size > EEPROM_SHARED - addr)
        return false;
    while (size)
    {
        unsigned n = size > 16 ? 16 : size;
        service();
        if (HAL_I2C_Mem_Read(bus, DEVICE, addr, I2C_MEMADD_SIZE_8BIT, data, n, 6) != HAL_OK)
            return false;
        size -= n;
        addr += n;
        data += n;
    }
    return true;
}

bool Panel_WriteByte(unsigned addr, uint8_t data)
{
    I2C_HandleTypeDef *bus = Display_Bus();
    if (!bus || addr >= EEPROM_SHARED)
        return false;
    // Byte writes work across all page sizes. ACK poll and verify after each.
    for (unsigned attempt = 0; attempt < 2; ++attempt)
    {
        service();
        if (HAL_I2C_Mem_Write(bus, DEVICE, addr, I2C_MEMADD_SIZE_8BIT, &data, 1, 5) != HAL_OK)
            continue;
        uint32_t start = HAL_GetTick();
        do
        {
            service();
            if (HAL_I2C_IsDeviceReady(bus, DEVICE, 1, 3) == HAL_OK)
            {
                uint8_t actual;
                if (Panel_Read(addr, &actual, 1) && actual == data)
                    return true;
                break;
            }
        } while (HAL_GetTick() - start < 15);
    }
    return false;
}
