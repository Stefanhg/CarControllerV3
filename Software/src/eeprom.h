#ifndef EEPROM_H
#define EEPROM_H
#include <stdbool.h>
#include <stdint.h>

enum { EEPROM_SHARED = 256, EEPROM_SIZE = 512 };
typedef enum {
    EEPROM_UNSYNCED, EEPROM_CORRUPT, EEPROM_RECORD_ISSUE, EEPROM_VALID
} EEPROMHealth;
EEPROMHealth EEPROM_GetHealth(void);

void EEPROM_Init(void);
void EEPROM_Process(void);
bool EEPROM_Write(uint16_t address, const void *data, uint16_t size);
bool EEPROM_Read(uint16_t address, void *data, uint16_t size);
bool EEPROM_Sync_to_display(void);
bool EEPROM_Sync_to_main_board(void);
void EEPROM_Command(char *args, void (*send)(const char *));
#endif
