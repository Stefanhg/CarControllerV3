#ifndef STATUS_H
#define STATUS_H

#include <stdbool.h>

// Both console views use the same diagnosis and the same snapshot.
void Status_Print(void (*send)(const char *), bool include_io);

#endif
