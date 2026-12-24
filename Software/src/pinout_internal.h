#ifndef PINOUT_INTERNAL_H
#define PINOUT_INTERNAL_H

#include "pinout.h"

typedef struct
{
    PinoutInfo info;
    uint32_t adc_channel;
    PinoutMode mode;
} PinEntry;

extern PinEntry pin_entries[];
extern const size_t pin_entries_count;

PinEntry *Pinout_Find(const char *name);
PinoutStatus Pinout_GpioInit(void);
PinoutStatus Pinout_AdcInit(void);

#endif
