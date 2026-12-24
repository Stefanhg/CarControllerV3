#ifndef DIRECTION_H
#define DIRECTION_H

#include <stdbool.h>

static inline bool Direction_Next(bool pb12_high, bool pb4_high, bool can_change,
                                  bool current)
{
    // U16 and U11 pull their respective MCU inputs low when asserted.
    const bool ignition = !pb12_high;
    const bool reverse = !pb4_high;
    return ignition && (can_change ? reverse : current);
}

#endif
