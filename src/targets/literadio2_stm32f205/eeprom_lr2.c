/* Two EEPROM records; publish the new record only after its data is verified. */

#include "eeprom_lr2.h"
#include <string.h>

#define LR2_EEPROM_MAGIC 0x3258544CUL

static uint32_t get_u32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void put_u32(uint8_t *p, uint32_t value)
{
    for (int i = 0; i < 4; i++) p[i] = (uint8_t)(value >> (i * 8));
}

static uint32_t crc_update(uint32_t crc, const uint8_t *data, uint16_t len)
{
    while (len--) {
        crc ^= *data++;
        for (int bit = 0; bit < 8; bit++) crc = (crc >> 1) ^ (0xEDB88320UL & (0U - (crc & 1U)));
    }
    return crc;
}

bool lr2_eeprom_load(lr2_eeprom_t *store, void *data, uint16_t len)
{
    if (!data || !len || len > LR2_EEPROM_SLOT_SIZE - LR2_EEPROM_HEADER_SIZE) return false;
    uint8_t headers[2][LR2_EEPROM_HEADER_SIZE];
    bool valid[2];
    store->active_slot = 0xFF;
    store->generation = 0;
    for (int i = 0; i < 2; i++) {
        valid[i] = store->read((uint16_t)(i * LR2_EEPROM_SLOT_SIZE), headers[i], sizeof(headers[i])) &&
                   get_u32(headers[i]) == LR2_EEPROM_MAGIC && get_u32(headers[i] + 8) == len;
    }
    uint8_t first = valid[1] && (!valid[0] || (int32_t)(get_u32(headers[1] + 4) - get_u32(headers[0] + 4)) > 0) ? 1 : 0;
    for (int n = 0; n < 2; n++) {
        uint8_t slot = first ^ (uint8_t)n;
        if (!valid[slot]) continue;
        if (store->read(slot * LR2_EEPROM_SLOT_SIZE + LR2_EEPROM_HEADER_SIZE, data, len) &&
            ~crc_update(0xFFFFFFFFU, data, len) == get_u32(headers[slot] + 12)) {
            store->active_slot = slot;
            store->generation = get_u32(headers[slot] + 4);
            return true;
        }
    }
    return false;
}

bool lr2_eeprom_save(lr2_eeprom_t *store, const void *data, uint16_t len)
{
    if (!data || !len || len > LR2_EEPROM_SLOT_SIZE - LR2_EEPROM_HEADER_SIZE) return false;
    uint8_t slot = store->active_slot < 2U ? store->active_slot ^ 1U : 0;
    uint16_t base = slot * LR2_EEPROM_SLOT_SIZE;
    uint8_t header[LR2_EEPROM_HEADER_SIZE] = { 0 };
    if (!store->write(base, header, 4)) return false;
    if (!store->write(base + LR2_EEPROM_HEADER_SIZE, data, len)) return false;
    uint32_t crc = 0xFFFFFFFFU;
    uint8_t chunk[64];
    for (uint16_t offset = 0; offset < len;) {
        uint16_t n = (uint16_t)(len - offset);
        if (n > sizeof(chunk)) n = sizeof(chunk);
        if (!store->read(base + LR2_EEPROM_HEADER_SIZE + offset, chunk, n)) return false;
        crc = crc_update(crc, chunk, n);
        offset += n;
    }
    uint32_t expected = ~crc_update(0xFFFFFFFFU, data, len);
    if (~crc != expected) return false;
    put_u32(header, LR2_EEPROM_MAGIC);
    put_u32(header + 4, store->generation + 1U);
    put_u32(header + 8, len);
    put_u32(header + 12, expected);
    if (!store->write(base + 4, header + 4, 12) || !store->write(base, header, 4)) return false;
    store->active_slot = slot;
    store->generation++;
    return true;
}
