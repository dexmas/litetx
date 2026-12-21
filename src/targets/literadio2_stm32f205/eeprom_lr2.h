#ifndef EEPROM_LR2_H
#define EEPROM_LR2_H

#include <stdbool.h>
#include <stdint.h>

#define LR2_EEPROM_SLOT_SIZE   8192U
#define LR2_EEPROM_HEADER_SIZE 16U

typedef struct {
    bool (*read)(uint16_t address, uint8_t *data, uint16_t len);
    bool (*write)(uint16_t address, const uint8_t *data, uint16_t len);
    uint32_t generation;
    uint8_t active_slot;
} lr2_eeprom_t;

bool lr2_eeprom_load(lr2_eeprom_t *store, void *data, uint16_t len);
bool lr2_eeprom_save(lr2_eeprom_t *store, const void *data, uint16_t len);

#endif
