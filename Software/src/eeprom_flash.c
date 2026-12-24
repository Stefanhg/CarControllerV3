#include "eeprom_storage.h"
#include "stm32c0xx_hal.h"
#include <string.h>

// The sync format identifies a 256-byte panel mirror and 256 local bytes.
// The final doubleword is programmed last. A torn slot is never reused.
#define FORMAT 0x43430100U
typedef struct {
    uint32_t format, generation;
    uint8_t image[EEPROM_SIZE];
    uint32_t crc, committed;
} Slot;
#define COMMITTED 0x43434f4bU
_Static_assert(sizeof(Slot) == 528 && FLASH_PAGE_SIZE == 2048, "Unexpected flash layout");
extern const uint8_t _cc_eeprom[];
static const Slot *latest;

static uint32_t checksum(const Slot *slot)
{
    const uint8_t *bytes = (const uint8_t *)slot;
    uint32_t crc = 0xffffffffU;
    for (unsigned i = 0; i < sizeof(Slot) - 8; ++i)
    {
        crc ^= bytes[i];
        for (unsigned j = 0; j < 8; ++j)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320U : 0U);
    }
    return ~crc;
}

static const Slot *slot_at(unsigned page, unsigned index)
{
    return (const Slot *)(_cc_eeprom + page * FLASH_PAGE_SIZE + index * sizeof(Slot));
}

static bool erased(const Slot *slot)
{
    const uint8_t *p = (const uint8_t *)slot;
    for (unsigned i = 0; i < sizeof(Slot); ++i)
        if (p[i] != 0xff)
            return false;
    return true;
}

int Store_Load(uint8_t *image)
{
    latest = NULL;
    bool empty = true;
    for (unsigned page = 0; page < 2; ++page)
        for (unsigned i = 0; i < FLASH_PAGE_SIZE / sizeof(Slot); ++i)
        {
            const Slot *s = slot_at(page, i);
            if (erased(s))
                continue;
            empty = false;
            if (s->committed == COMMITTED && s->format == FORMAT && checksum(s) == s->crc &&
                (!latest || (int32_t)(s->generation - latest->generation) > 0))
                latest = s;
        }
    if (!latest)
        return empty ? STORE_EMPTY : STORE_CORRUPT;
    memcpy(image, latest->image, EEPROM_SIZE);
    return STORE_VALID;
}

bool Store_Save(const uint8_t *image)
{
    if (latest && !memcmp(latest->image, image, EEPROM_SIZE))
        return true;
    Slot data = { .format = FORMAT, .generation = latest ? latest->generation + 1U : 1U,
                  .committed = COMMITTED };
    memcpy(data.image, image, EEPROM_SIZE);
    data.crc = checksum(&data);
    unsigned page = latest && (uintptr_t)latest >= (uintptr_t)slot_at(1, 0);
    unsigned index = 0;
    while (index < FLASH_PAGE_SIZE / sizeof(Slot) && !erased(slot_at(page, index)))
        ++index;
    if (HAL_FLASH_Unlock() != HAL_OK)
        return false;
    bool ok = true;
    if (index == FLASH_PAGE_SIZE / sizeof(Slot))
    {
        page ^= 1U;
        index = 0;
        const Slot *first = slot_at(page, 0);
        FLASH_EraseInitTypeDef erase = {
            .TypeErase = FLASH_TYPEERASE_PAGES,
            .Page = ((uintptr_t)first - FLASH_BASE) / FLASH_PAGE_SIZE, .NbPages = 1
        };
        uint32_t error;
        ok = HAL_FLASHEx_Erase(&erase, &error) == HAL_OK;
    }
    const Slot *dest = slot_at(page, index);
    for (unsigned offset = 0; ok && offset < sizeof data; offset += 8)
    {
        uint64_t word;
        memcpy(&word, (const uint8_t *)&data + offset, 8);
        if (word != UINT64_MAX)
            ok = HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, (uintptr_t)dest + offset, word) == HAL_OK;
    }
    HAL_FLASH_Lock();
    if (!ok || memcmp(dest, &data, sizeof data))
        return false;
    latest = dest;
    return true;
}
