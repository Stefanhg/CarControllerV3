#include "eeprom_storage.h"
#include "display.h"
#include "display_bus.h"
#include "drive.h"
#include "speedometer.h"
#include <assert.h>
#include <string.h>

_Alignas(8) uint8_t _cc_eeprom[4096];
static uint8_t panel[256];
static bool online, unlocked, protected;
static unsigned programs, erases, fail_program, writes, first, tick;
static unsigned odo, trip;
static bool have_odo, have_trip;
static char output[16000];
static I2C_HandleTypeDef bus;

void Drive_Process(bool allowed) { (void)allowed; }
bool Speedometer_AllowsDirectionChange(void) { return false; }
void Speedometer_Process(void) {}
uint32_t HAL_GetTick(void) { return tick++; }
void Display_LoadCounters(bool o, uint32_t a, bool t, uint16_t b)
{
    have_odo = o; odo = a; have_trip = t; trip = b;
}
I2C_HandleTypeDef *Display_Bus(void) { return &bus; }
HAL_StatusTypeDef HAL_FLASH_Unlock(void) { unlocked = true; return HAL_OK; }
HAL_StatusTypeDef HAL_FLASH_Lock(void) { unlocked = false; return HAL_OK; }
HAL_StatusTypeDef HAL_FLASHEx_Erase(FLASH_EraseInitTypeDef *e, uint32_t *err)
{
    assert(unlocked && e->Page >= 126 && e->Page <= 127 && e->NbPages == 1);
    assert(e->TypeErase == FLASH_TYPEERASE_PAGES);
    memset(_cc_eeprom + (e->Page - 126) * 2048, 255, 2048);
    ++erases;
    *err = 0;
    return HAL_OK;
}
HAL_StatusTypeDef HAL_FLASH_Program(unsigned type, uintptr_t addr, uint64_t data)
{
    assert(unlocked && type == FLASH_TYPEPROGRAM_DOUBLEWORD && addr % 8 == 0);
    assert(addr - (uintptr_t)_cc_eeprom <= 4088);
    if (++programs == fail_program)
        return HAL_ERROR;
    uint64_t old;
    memcpy(&old, (void *)addr, 8);
    assert(old == UINT64_MAX);
    memcpy((void *)addr, &data, 8);
    return HAL_OK;
}
HAL_StatusTypeDef HAL_I2C_Mem_Read(I2C_HandleTypeDef *b, unsigned device, unsigned addr,
                                   unsigned mode, uint8_t *p, unsigned n, unsigned timeout)
{
    assert(b == &bus && device == 0xa2 && mode == 1 && addr + n <= 256 && timeout);
    if (!online) return HAL_ERROR;
    memcpy(p, panel + addr, n);
    return HAL_OK;
}
HAL_StatusTypeDef HAL_I2C_Mem_Write(I2C_HandleTypeDef *b, unsigned device, unsigned addr,
                                    unsigned mode, uint8_t *p, unsigned n, unsigned timeout)
{
    assert(b == &bus && device == 0xa2 && mode == 1 && addr < 256 && n == 1 && timeout);
    if (!writes++) first = addr;
    if (!protected) panel[addr] = *p;
    return HAL_OK;
}
HAL_StatusTypeDef HAL_I2C_IsDeviceReady(I2C_HandleTypeDef *b, unsigned device, unsigned tries, unsigned timeout)
{
    assert(b == &bus && device == 0xa2 && tries && timeout);
    return HAL_OK;
}
static void send(const char *s)
{
    assert(strlen(output) + strlen(s) < sizeof output);
    strcat(output, s);
}
static void check(const char *cmd, const char *expected)
{
    char line[96];
    strcpy(line, cmd);
    output[0] = 0;
    EEPROM_Command(line, send);
    assert(strstr(output, expected) && !unlocked);
}
int main(void)
{
    memset(_cc_eeprom, 255, sizeof _cc_eeprom);
    memset(panel, 255, sizeof panel);
    EEPROM_Init();
    EEPROM_Process();
    check("sync status", "unavailable");
    online = true;
    tick += 2000;
    EEPROM_Process();
    check("sync status", "unsynced");
    assert(EEPROM_GetHealth() == EEPROM_UNSYNCED);
    check("sync from_cc", "ERR");
    assert(!writes && !programs);
    const uint8_t records[] = {0,1,0xe2,0x40,0xdd,0,42,214};
    memcpy(panel, records, 8);
    memcpy(panel+128, records, 8);
    panel[4] = 0; // Only the high odometer record is good.
    tick += 2000;
    EEPROM_Process();
    assert(have_odo && odo == 123456 && have_trip && trip == 42 && !writes);
    check("sync status", "high-only");
    assert(EEPROM_GetHealth() == EEPROM_RECORD_ISSUE);
    check("read 0 5", "00,01,E2,40,00");
    check("write cc 100 01,02", "OK");
    check("write 20 AA,bb", "OK");
    check("write 0xA0 55", "OK");
    unsigned saved = programs;
    check("write 20 AA,BB", "OK");
    check("write 20 AA,", "ERR");
    check("write 1FF AA,BB", "ERR");
    check("write display FF AA,BB", "ERR");
    check("read 1ff 2", "ERR");
    check("sync from_display extra", "ERR");
    assert(programs == saved && !writes);
    EEPROM_Init();
    EEPROM_Process();
    check("sync status", "0x20 cc=AA display=FF");
    assert(strstr(output, "differences=3"));
    check("sync cc", "ERR eeprom sync status|from_cc|from_display");
    check("sync display", "ERR eeprom sync status|from_cc|from_display");
    assert(!writes && programs == saved);
    protected = true;
    check("sync from_cc", "ERR");
    assert(first == 0xa0 && panel[0x20] == 255);
    protected = false;
    check("sync from_cc", "OK synced cc -> display");
    check("sync status", "differences=0");
    check("read display 20 2", "AA,BB");
    check("write display 20 12,34", "OK");
    check("read 20 2", "AA,BB");
    check("sync from_display", "OK synced display -> cc");
    check("read 20 2", "12,34");
    check("read 100 2", "01,02");
    fail_program = programs + 2;
    check("write 20 C0", "ERR");
    EEPROM_Init();
    check("read 20 2", "12,34");
    for (uint8_t v = 1; v <= 12; ++v)
    {
        assert(EEPROM_Write(256, &v, 1));
        EEPROM_Init();
        uint8_t copy;
        assert(EEPROM_Read(256, &copy, 1) && copy == v);
    }
    assert(erases >= 3);
    memset(panel, 0, 5);
    check("sync from_display", "OK synced display -> cc");
    check("sync status", "conflict");
    assert(!have_odo);
    memset(_cc_eeprom, 0, sizeof _cc_eeprom);
    EEPROM_Init();
    EEPROM_Process();
    check("sync status", "cc=corrupt");
    assert(EEPROM_GetHealth() == EEPROM_CORRUPT);
    check("sync from_cc", "ERR");
    check("sync from_display", "OK synced display -> cc");
    memcpy(panel, records, 8);
    memset(panel + 8, 0, 13);
    memcpy(panel + 128, panel, 21);
    check("sync from_display", "OK");
    assert(EEPROM_GetHealth() == EEPROM_VALID);
}
