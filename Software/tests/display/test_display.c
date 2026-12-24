#include "display.h"
#include "speedometer.h"
#include <assert.h>
#include <string.h>

static unsigned tick, selected, selected_at, controls, writes;
static bool missing, ignition;
static unsigned blanked, loaded;
static uint8_t frame[5][4];

uint32_t HAL_GetTick(void) { return tick; }
void HAL_GPIO_Init(unsigned port, GPIO_InitTypeDef *gpio)
{
    assert(port == GPIOB && gpio->Pin == (GPIO_PIN_8 | GPIO_PIN_9));
    assert(gpio->Alternate == 6 && gpio->Mode == GPIO_MODE_AF_OD);
}
void HAL_GPIO_WritePin(unsigned port, unsigned pins, int high)
{
    assert(port == GPIOB);
    if (!high)
        assert(!selected);
    selected = high ? 0 : pins;
    selected_at = tick;
}
HAL_StatusTypeDef HAL_I2C_Init(I2C_HandleTypeDef *bus)
{
    assert(bus->Instance == I2C1);
    return HAL_OK;
}
HAL_StatusTypeDef HAL_I2C_Master_Transmit(I2C_HandleTypeDef *bus, unsigned addr,
                                         uint8_t *data, unsigned len, unsigned timeout)
{
    assert(bus->Instance == I2C1 && timeout <= 3 && !(addr & 1));
    unsigned id;
    switch (addr >> 1)
    {
        case 0x38: id = 0; break;
        case 0x3b: id = 1; break;
        case 0x39: id = 2; break;
        case 0x3a:
            assert(tick - selected_at >= 2 && (selected == 2 || selected == 4));
            id = selected == GPIO_PIN_2 ? 3 : 4;
            break;
        default: assert(0);
    }
    if (id < 3)
        assert(!selected);
    if (missing && id == 3)
        return HAL_ERROR;
    if (data[0] == 0)
    {
        assert(len == 2 && data[1] == (ignition ? 0x77 : 0x71));
        if (ignition)
        {
            assert(loaded & (1U << id));
            controls |= 1U << id;
            blanked &= ~(1U << id);
        }
        else
        {
            blanked |= 1U << id;
            loaded &= ~(1U << id);
            controls &= ~(1U << id);
        }
    }
    else
    {
        assert(ignition && data[0] == 1 && len == 5);
        loaded |= 1U << id;
        memcpy(frame[id], data + 1, 4);
        ++writes;
    }
    return HAL_OK;
}
HAL_StatusTypeDef Speedometer_GetLatest(SpeedometerSample *sample)
{
    *sample = (SpeedometerSample){10, 100};
    return HAL_OK;
}
HAL_StatusTypeDef Speedometer_ToKmh(const SpeedometerSample *sample, uint32_t scale, float *kmh)
{
    assert(sample->pulses == 10 && scale == 10000);
    *kmh = 36;
    return HAL_OK;
}
static void run(unsigned ms)
{
    while (ms--)
    {
        ++tick;
        Display_Process(ignition);
    }
}
static void send(const char *cmd, const char *args)
{
    assert(!strcmp(Display_Command(cmd, args), "OK\r\n"));
    run(40);
    assert(!selected);
}
int main(void)
{
    Display_Init();
    run(40);
    assert(blanked == 31 && !controls && !writes);
    ignition = true;
    run(40);
    assert(controls == 31 && writes == 5);
    Display_LoadCounters(true, 123456, true, 6789);
    run(40);
    assert(!memcmp(frame[3], (uint8_t[]){6,91,79,102}, 4));
    assert(!memcmp(frame[4], (uint8_t[]){109,0,0,0}, 4));
    assert(!memcmp(frame[2], (uint8_t[]){125,7,127,111}, 4));
    Display_LoadCounters(false, 0, false, 0);
    send("B50", NULL);
    assert(frame[4][0] == 0 && frame[3][0] == 0 && frame[2][0] == 0);
    send("display", "demo");
    const uint8_t demo[][4] = {
        {255,255,255,3}, {0}, {125,7,127,111}, {6,91,79,102}, {109,31,255,2}
    };
    assert(!memcmp(frame, demo, sizeof frame));
    ignition = false;
    run(40);
    assert(blanked == 31 && !controls);
    unsigned before = writes;
    send("S100", NULL);
    assert(writes == before && blanked == 31);
    ignition = true;
    run(40);
    assert(controls == 31 && frame[1][1] == 7 && frame[4][0] == 109);
    send("C2,0", NULL);
    send("S100", NULL);
    assert(frame[1][1] == 4 && !frame[1][0]);
    send("B100", NULL);
    send("E2", NULL);
    assert(!memcmp(frame[4], (uint8_t[]){109,255,255,4}, 4));
    send("O99999", NULL);
    assert(frame[4][0] == 111 && frame[4][3] == 4);
    send("T0001", NULL);
    assert(frame[2][0] == 63 && frame[2][3] == 6);
    send("x", NULL);
    assert(frame[1][1] == 7 && frame[1][3] == 0 && frame[4][3] == 7);
    send("X", NULL);
    assert(!memcmp(frame, (uint8_t[5][4]){{0}}, sizeof frame));
    send("display", "live 10000");
    run(120);
    assert(frame[0][1] == 4);
    assert(strstr(Display_Command("S101", NULL), "ERR"));
    assert(strstr(Display_Command("C2,4", NULL), "ERR"));
    assert(strstr(Display_Command("display", "live 0"), "ERR"));
    missing = true;
    send("display", "refresh");
    assert(Display_GetHealth().ready && Display_GetHealth().failed == 8);
    assert(strstr(Display_Command("display", NULL), "failed=0x08"));
    missing = false;
    run(1100);
    assert(Display_GetHealth().failed == 0 && Display_GetHealth().pending == 0);
    assert(strstr(Display_Command("display", NULL), "failed=0x00"));
    missing = true;
    ignition = false;
    run(40);
    assert(blanked == (31 ^ 8) && controls == 8);
    missing = false;
    run(1100);
    assert(blanked == 31 && !controls);
    assert(strstr(Display_Command("display", NULL), "ignition=off"));
}
