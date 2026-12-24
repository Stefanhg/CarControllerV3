#include "eeprom_storage.h"
#include "display.h"
#include "drive.h"
#include "speedometer.h"
#include <stdio.h>
#include <string.h>

static uint8_t cc[EEPROM_SIZE];
static int state;
static uint32_t last_attempt;

static bool valid(const uint8_t *p, unsigned n)
{
    uint8_t sum = 0;
    while (n--)
        sum += *p++;
    return sum == 0;
}

enum { INVALID, PRIMARY, BACKUP, MATCH, CONFLICT };
static int record(const uint8_t *p, unsigned n, uint32_t *value)
{
    const uint8_t *other = p + 0x80;
    bool a = valid(p, n), b = valid(other, n);
    *value = 0;
    if (!a && !b)
        return INVALID;
    if (a && b && memcmp(p, other, n))
        return CONFLICT;
    const uint8_t *source = a ? p : other;
    for (unsigned i = 0; i < n - 1; ++i)
        *value = (*value << 8) | source[i];
    return a ? (b ? MATCH : PRIMARY) : BACKUP;
}

static void load_counters(void)
{
    uint32_t odo, trip;
    int o = record(cc, 5, &odo);
    int t = record(cc + 5, 3, &trip);
    Display_LoadCounters(o != INVALID && o != CONFLICT, odo,
                         t != INVALID && t != CONFLICT, trip);
}

static bool commit(const uint8_t *image)
{
    if (!Store_Save(image))
        return false;
    bool counters_changed = state != STORE_VALID || memcmp(cc, image, 8) ||
                            memcmp(cc + 128, image + 128, 8);
    memcpy(cc, image, sizeof cc);
    state = STORE_VALID;
    if (counters_changed)
        load_counters();
    return true;
}

static bool blank(const uint8_t *image)
{
    for (unsigned i = 0; i < EEPROM_SHARED; ++i)
        if (image[i] != 0xff)
            return false;
    return true;
}

static bool import_panel(bool automatic)
{
    uint8_t image[EEPROM_SIZE];
    memcpy(image, cc, sizeof image);
    if (!Panel_Read(0, image, EEPROM_SHARED) || (automatic && blank(image)))
        return false;
    return commit(image);
}

void EEPROM_Init(void)
{
    memset(cc, 0xff, sizeof cc);
    state = Store_Load(cc);
    if (state == STORE_VALID)
        load_counters();
    last_attempt = HAL_GetTick() - 2000U;
}

void EEPROM_Process(void)
{
    if (state == STORE_EMPTY && HAL_GetTick() - last_attempt >= 2000U)
    {
        last_attempt = HAL_GetTick();
        import_panel(true);
    }
}

bool EEPROM_Read(uint16_t address, void *data, uint16_t size)
{
    if (!data || !size || state != STORE_VALID || address >= EEPROM_SIZE || size > EEPROM_SIZE - address)
        return false;
    memcpy(data, cc + address, size);
    return true;
}

bool EEPROM_Write(uint16_t address, const void *data, uint16_t size)
{
    if (!data || !size || state != STORE_VALID || address >= EEPROM_SIZE || size > EEPROM_SIZE - address)
        return false;
    uint8_t image[EEPROM_SIZE];
    memcpy(image, cc, sizeof image);
    memcpy(image + address, data, size);
    return commit(image);
}

bool EEPROM_Sync_to_main_board(void)
{
    return import_panel(false);
}

bool EEPROM_Sync_to_display(void)
{
    uint8_t panel[EEPROM_SHARED];
    if (state != STORE_VALID || !Panel_Read(0, panel, sizeof panel))
        return false;
    // Finish and verify the backup half before touching the primary.
    for (unsigned i = 0; i < sizeof panel; ++i)
    {
        unsigned addr = i ^ 0x80U;
        if (panel[addr] != cc[addr] && !Panel_WriteByte(addr, cc[addr]))
            return false;
    }
    return Panel_Read(0, panel, sizeof panel) && !memcmp(cc, panel, sizeof panel);
}

typedef void (*Output)(const char *);

static const unsigned offsets[] = {0, 5, 8, 16};

EEPROMHealth EEPROM_GetHealth(void)
{
    if (state == STORE_EMPTY)
        return EEPROM_UNSYNCED;
    if (state != STORE_VALID)
        return EEPROM_CORRUPT;
    for (unsigned i = 0; i < sizeof offsets / sizeof offsets[0]; ++i)
    {
        uint32_t value;
        if (record(cc + offsets[i], i == 1 ? 3 : 5, &value) != MATCH)
            return EEPROM_RECORD_ISSUE;
    }
    return EEPROM_VALID;
}

static void report_records(Output send, const char *name, const uint8_t *data)
{
    static const char *const labels[] = {"invalid", "low-only", "high-only", "match", "conflict"};
    for (unsigned i = 0; i < sizeof offsets / sizeof offsets[0]; ++i)
    {
        uint32_t value;
        int result = record(data + offsets[i], i == 1 ? 3 : 5, &value);
        char line[80];
        int n = snprintf(line, sizeof line, "%s 0x%02X %s", name, offsets[i], labels[result]);
        if (result != INVALID && result != CONFLICT)
            snprintf(line + n, sizeof line - n, " raw=%lu", (unsigned long)value);
        send(line);
        send("\r\n");
    }
}

static void service(void)
{
    Speedometer_Process();
    Drive_Process(Speedometer_AllowsDirectionChange());
}

static void status(Output send)
{
    uint8_t panel[EEPROM_SHARED];
    if (state == STORE_VALID)
        report_records(send, "cc", cc);
    else
        send(state == STORE_EMPTY ? "cc=unsynced\r\n" : "cc=corrupt\r\n");
    if (!Panel_Read(0, panel, sizeof panel))
    {
        send("ERR display unavailable\r\n");
        return;
    }
    if (blank(panel))
        send("display=erased\r\n");
    report_records(send, "display", panel);
    if (state != STORE_VALID)
        return;
    char line[64];
    unsigned count = 0;
    for (unsigned i = 0; i < sizeof panel; ++i)
        if (cc[i] != panel[i])
        {
            service();
            snprintf(line, sizeof line, "0x%02X cc=%02X display=%02X\r\n", i, cc[i], panel[i]);
            send(line);
            ++count;
        }
    snprintf(line, sizeof line, "sync=%s differences=%u\r\n", count ? "different" : "equal", count);
    send(line);
}

static bool parse(const char *s, unsigned base, unsigned max, unsigned *out)
{
    if (!s)
        return false;
    if (base == 16 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X'))
        s += 2;
    if (!*s)
        return false;
    unsigned value = 0;
    while (*s)
    {
        char c = *s++;
        unsigned digit;
        if (c >= '0' && c <= '9') digit = c - '0';
        else if (c >= 'a' && c <= 'f') digit = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') digit = c - 'A' + 10;
        else return false;
        value = value * base + digit;
        if (digit >= base || value > max)
            return false;
    }
    *out = value;
    return true;
}

static bool raw(Output send, bool write, bool panel, const char *addr, char *arg)
{
    unsigned start, size = 1;
    unsigned limit = panel ? EEPROM_SHARED : EEPROM_SIZE;
    uint8_t data[EEPROM_SIZE];
    if (!parse(addr, 16, limit - 1, &start))
        return false;
    if (write)
    {
        size = 0;
        while (arg)
        {
            char *comma = strchr(arg, ',');
            if (comma)
                *comma++ = 0;
            unsigned v;
            if (size >= limit - start || !parse(arg, 16, 255, &v))
                return false;
            data[size++] = v;
            arg = comma;
        }
        if (!size)
            return false;
        bool ok;
        if (panel)
        {
            uint8_t before[EEPROM_SHARED];
            ok = Panel_Read(start, before, size);
            for (unsigned i = 0; ok && i < size; ++i)
                if (before[i] != data[i])
                    ok = Panel_WriteByte(start + i, data[i]);
        }
        else
            ok = EEPROM_Write(start, data, size);
        send(ok ? "OK\r\n" : "ERR write failed or unsynced; check sync status\r\n");
        return true;
    }
    if (arg && (!parse(arg, 10, limit - start, &size) || !size))
        return false;
    if (!(panel ? Panel_Read(start, data, size) : EEPROM_Read(start, data, size)))
    {
        send("ERR read failed or unsynced\r\n");
        return true;
    }
    for (unsigned i = 0; i < size; i += 16)
    {
        service();
        char line[64];
        int len = snprintf(line, sizeof line, "0x%03X ", start + i);
        for (unsigned j = i; j < size && j < i + 16; ++j)
            len += snprintf(line + len, sizeof line - len, "%s%02X", j == i ? "" : ",", data[j]);
        send(line);
        send("\r\n");
    }
    return true;
}

void EEPROM_Command(char *args, Output send)
{
    char *save = NULL;
    char *op = strtok_r(args ? args : "", " \t", &save);
    char *target = strtok_r(NULL, " \t", &save);
    if (op && target)
    {
        bool panel = !strcmp(target, "display");
        bool local = !strcmp(target, "cc");
        char *addr = strtok_r(NULL, " \t", &save);
        if (!strcmp(op, "sync") && !addr)
        {
            if (!strcmp(target, "status"))
            {
                status(send);
                return;
            }
            bool from_display = !strcmp(target, "from_display");
            if (from_display || !strcmp(target, "from_cc"))
            {
                bool ok = from_display ? EEPROM_Sync_to_main_board() : EEPROM_Sync_to_display();
                if (ok)
                    send(from_display ? "OK synced display -> cc\r\n" : "OK synced cc -> display\r\n");
                else
                    send("ERR sync incomplete; check sync status\r\n");
                return;
            }
        }
        bool write = !strcmp(op, "write");
        if (write || !strcmp(op, "read"))
        {
            char *param = (panel || local) ? strtok_r(NULL, " \t", &save) : addr;
            if (!strtok_r(NULL, " \t", &save) && raw(send, write, panel,
                    (panel || local) ? addr : target, param))
                return;
        }
    }
    send("ERR eeprom sync status|from_cc|from_display or read|write [cc|display] <hex addr> [count|AA,BB]\r\n");
}
