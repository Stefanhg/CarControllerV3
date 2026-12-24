#pragma once
#include <stdint.h>
typedef enum { HAL_OK, HAL_ERROR } HAL_StatusTypeDef;
typedef struct { uint32_t TypeErase, Page, NbPages; } FLASH_EraseInitTypeDef;
typedef int I2C_HandleTypeDef;
#define FLASH_PAGE_SIZE 2048U
#define FLASH_BASE ((uintptr_t)_cc_eeprom - 126 * FLASH_PAGE_SIZE)
#define FLASH_TYPEERASE_PAGES 1
#define FLASH_TYPEPROGRAM_DOUBLEWORD 2
#define I2C_MEMADD_SIZE_8BIT 1
uint32_t HAL_GetTick(void);
HAL_StatusTypeDef HAL_FLASH_Unlock(void);
HAL_StatusTypeDef HAL_FLASH_Lock(void);
HAL_StatusTypeDef HAL_FLASHEx_Erase(FLASH_EraseInitTypeDef *, uint32_t *);
HAL_StatusTypeDef HAL_FLASH_Program(unsigned, uintptr_t, uint64_t);
HAL_StatusTypeDef HAL_I2C_IsDeviceReady(I2C_HandleTypeDef *, unsigned, unsigned, unsigned);
HAL_StatusTypeDef HAL_I2C_Mem_Read(I2C_HandleTypeDef *, unsigned, unsigned, unsigned, uint8_t *, unsigned, unsigned);
HAL_StatusTypeDef HAL_I2C_Mem_Write(I2C_HandleTypeDef *, unsigned, unsigned, unsigned, uint8_t *, unsigned, unsigned);
