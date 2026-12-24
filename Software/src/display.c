#include "display.h"
#include "display_bus.h"
#include "speedometer.h"
#include <stdio.h>
#include <string.h>

enum { LOWER, UPPER, TRIP, ODO, BATTERY, COUNT };
static const uint8_t address[COUNT] = {0x38, 0x3b, 0x39, 0x3a, 0x3a};
static const uint8_t segments[] = {63, 6, 91, 79, 102, 109, 125, 7, 127, 111};
static I2C_HandleTypeDef bus;
static uint8_t digits[COUNT][4];
static uint8_t dirty, initialized, prepared, failed;
static bool visible;
static uint8_t speed, battery, eco = 1, units = 10, fill = 3;
static uint32_t calibration;
static bool ready;

static void put(unsigned id, uint8_t a, uint8_t b, uint8_t c, uint8_t d)
{
    uint8_t data[] = {a, b, c, d};
    if (memcmp(data, digits[id], 4) != 0)
    {
        memcpy(digits[id], data, 4);
        prepared &= ~(1U << id);
        if (visible)
            dirty |= 1U << id;
    }
}

static void show_speed(unsigned value)
{
    speed = value;
    uint64_t bits = 1ULL << (value / 2);
    if (fill & 1U)
        bits |= bits - 1;
    // Digit registers 2 and 3 are swapped on both bar drivers.
    put(LOWER, bits, bits >> 16, bits >> 8, bits >> 24);
    put(UPPER, bits >> 32, bits >> 48, bits >> 40, 0);
}

static void show_battery(void)
{
    uint32_t bits = battery == 100 ? 0xffffU : 1U << (battery * 16U / 100U);
    if (fill & 2U)
        bits |= bits - 1;
    put(BATTERY, units < 10 ? segments[units] : 0, bits >> 8, bits, 1U << eco);
}

static void number(unsigned id, unsigned value)
{
    if (id == ODO)
    {
        units = value % 10;
        value /= 10;
        show_battery();
    }
    put(id, segments[value / 1000], segments[value / 100 % 10],
        segments[value / 10 % 10], segments[value % 10]);
}

#define SELECTORS (GPIO_PIN_1 | GPIO_PIN_2)
#define ALL ((1U << COUNT) - 1U)

void Display_Init(void)
{
    __HAL_RCC_I2C1_CLK_ENABLE();
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = GPIO_PIN_8 | GPIO_PIN_9;
    gpio.Mode = GPIO_MODE_AF_OD;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF6_I2C1;
    HAL_GPIO_Init(GPIOB, &gpio);
    bus.Instance = I2C1;
    // Reset PCLK1 = 12 MHz. Prescaler 2, SCL low/high 34/30 ticks.
    bus.Init.Timing = 0x10321D21U;
    bus.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
    ready = HAL_I2C_Init(&bus) == HAL_OK;
    dirty = ALL;
}

// Service only one short transfer per loop so a missing panel cannot
// trap the controller in a display initialization or refresh loop.
void Display_Process(bool ignition_on)
{
    static unsigned next, active = COUNT;
    static uint32_t selected_at, retry_at, sampled_at;
    uint32_t now = HAL_GetTick();
    if (!ready)
        return;
    bool changed = visible != ignition_on;
    if (changed)
    {
        visible = ignition_on;
        initialized = prepared = 0;
        dirty = ALL;
    }
    if (visible && calibration && (changed || now - sampled_at >= 100U))
    {
        SpeedometerSample sample;
        float kmh;
        sampled_at = now;
        if (Speedometer_GetLatest(&sample) == HAL_OK &&
            Speedometer_ToKmh(&sample, calibration, &kmh) == HAL_OK)
            show_speed(kmh >= 100 ? 100 : (unsigned)(kmh + 0.5f));
    }
    if (failed && now - retry_at >= 1000U)
    {
        dirty |= failed;
        retry_at = now;
    }
    if (active == COUNT)
    {
        if (!dirty)
            return;
        while (!(dirty & (1U << next)))
            next = (next + 1) % COUNT;
        active = next;
        next = (next + 1) % COUNT;
        if (active == ODO || active == BATTERY)
            HAL_GPIO_WritePin(GPIOB, active == ODO ? GPIO_PIN_2 : GPIO_PIN_1, GPIO_PIN_RESET);
        selected_at = now;
        return;
    }
    // At least one full millisecond for the diode network (sketch needs 100 us).
    if (now - selected_at < 2)
        return;

    unsigned mask = 1U << active;
    // C1 and C2 enable the two digit groups. Load fresh data before
    // unblanking so the previous frame never flashes on wake.
    bool control = !visible || (prepared & mask);
    uint8_t packet[5] = {0, visible ? 0x77 : 0x71};
    if (!control)
    {
        packet[0] = 1;
        memcpy(packet + 1, digits[active], 4);
    }
    HAL_StatusTypeDef result = HAL_I2C_Master_Transmit(&bus, address[active] << 1,
                                                       packet, control ? 2 : 5, 3);
    if (result == HAL_OK && !control && !(initialized & mask))
    {
        prepared |= mask;
        return;
    }
    prepared &= ~mask;
    if (result != HAL_OK)
    {
        failed |= mask;
        initialized &= ~mask;
    }
    else
    {
        initialized |= mask;
        failed &= ~mask;
    }
    dirty &= ~mask;
    HAL_GPIO_WritePin(GPIOB, SELECTORS, GPIO_PIN_SET);
    active = COUNT;
}

static bool parse(const char *s, unsigned limit, unsigned *out)
{
    unsigned v = 0;
    if (!s || !*s)
        return false;
    while (*s)
    {
        if (*s < '0' || *s > '9')
            return false;
        v = v * 10 + (*s++ - '0');
        if (v > limit)
            return false;
    }
    *out = v;
    return true;
}

const char *Display_Command(const char *cmd, const char *args)
{
    static char reply[120];
    const char *invalid = "ERR display command or range\r\n";
    unsigned v;
    if (!strcmp(cmd, "display"))
    {
        if (!args || !*args)
        {
            snprintf(reply, sizeof reply, "display=%s pending=0x%02x failed=0x%02x fill=%u pulses/km=%lu ignition=%s\r\n",
                     ready ? "ready" : "init-error", (unsigned)dirty, (unsigned)failed,
                     (unsigned)fill, (unsigned long)calibration, visible ? "on" : "off");
            return reply;
        }
        if (!strcmp(args, "demo"))
        {
            calibration = 0;
            fill = 3;
            battery = 75;
            eco = 1;
            show_speed(50);
            number(ODO, 12345);
            number(TRIP, 6789);
        }
        else if (!strncmp(args, "live ", 5) && parse(args + 5, 10000000, &v) && v)
        {
            calibration = v;
            show_speed(0);
        }
        else if (!strcmp(args, "refresh"))
        {
            initialized = prepared = 0;
            dirty = ALL;
        }
        else
            return invalid;
    }
    else if (!strchr("SETBOCxX", cmd[0]))
        return NULL;
    else if (args && *args)
        return invalid;
    else if (!strcmp(cmd, "x") || !strcmp(cmd, "X"))
    {
        calibration = 0;
        uint8_t on = *cmd == 'x' ? 0xff : 0;
        for (unsigned i = 0; i < COUNT; ++i)
            put(i, on, on, on, on);
        put(UPPER, on, on & 7, on, 0);
        put(BATTERY, on, on, on, on & 7);
    }
    else if (!strcmp(cmd, "C0,2"))
    {
        snprintf(reply, sizeof reply, "fill=%u\r\n", (unsigned)fill);
        return reply;
    }
    else if (!strncmp(cmd, "C2,", 3) && parse(cmd + 3, 3, &v))
    {
        fill = v;
        show_speed(speed);
        show_battery();
    }
    else if (parse(cmd + 1, 99999, &v))
    {
        if (*cmd == 'S' && v <= 100) { calibration = 0; show_speed(v); }
        else if (*cmd == 'B' && v <= 100) { battery = v; show_battery(); }
        else if (*cmd == 'E' && v <= 2) { eco = v; show_battery(); }
        else if (*cmd == 'O') number(ODO, v);
        else if (*cmd == 'T' && v <= 9999) number(TRIP, v);
        else return invalid;
    }
    else
        return invalid;
    return ready ? "OK\r\n" : "ERR display init\r\n";
}

I2C_HandleTypeDef *Display_Bus(void)
{
    return ready ? &bus : NULL;
}

void Display_LoadCounters(bool have_odo, uint32_t odo, bool have_trip, uint16_t trip)
{
    // Do not invent a battery level or drive mode when loading mileage.
    uint8_t saved[4];
    memcpy(saved, digits[BATTERY], sizeof saved);
    if (have_odo)
        number(ODO, (odo / 10U) % 100000U);
    else
    {
        units = 10; // Blank also on subsequent battery/mode updates.
        put(ODO, 0, 0, 0, 0);
    }
    put(BATTERY, have_odo ? segments[units] : 0, saved[1], saved[2], saved[3]);
    if (have_trip)
        number(TRIP, trip % 10000U);
    else
        put(TRIP, 0, 0, 0, 0);
}

DisplayHealth Display_GetHealth(void)
{
    return (DisplayHealth){ready, dirty, failed};
}
