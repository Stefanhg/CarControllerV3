#ifndef DISPLAY_H
#define DISPLAY_H
#include <stdbool.h>
#include <stdint.h>
void Display_LoadCounters(bool have_odo, uint32_t odo, bool have_trip, uint16_t trip);

typedef struct {
    bool ready;
    uint8_t pending, failed;
} DisplayHealth;
DisplayHealth Display_GetHealth(void);

void Display_Init(void);
void Display_Process(bool ignition_on);
// Returns NULL for commands outside the display interface.
const char *Display_Command(const char *command, const char *arguments);

#endif
