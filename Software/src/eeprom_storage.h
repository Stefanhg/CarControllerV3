#ifndef EEPROM_STORAGE_H
#define EEPROM_STORAGE_H
#include "eeprom.h"

enum { STORE_EMPTY, STORE_VALID, STORE_CORRUPT };
int Store_Load(uint8_t *image);
bool Store_Save(const uint8_t *image);
bool Panel_Read(unsigned addr, uint8_t *data, unsigned size);
bool Panel_WriteByte(unsigned addr, uint8_t data);
#endif
