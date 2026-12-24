#ifndef DRIVE_H
#define DRIVE_H

#include <stdbool.h>

void Drive_Process(bool can_change);
bool Drive_InStandby(void);
bool Drive_ReverseBuzzerEnabled(void);
void Drive_SetReverseBuzzer(bool enabled);

#endif
