/* A single CRSF frame per bus slot, with alternating RC and management traffic. */

#include "crsf_bus_lr2.h"
#include <string.h>

void lr2_crsf_bus_reset(lr2_crsf_bus_t *bus)
{
    memset(bus, 0, sizeof(*bus));
}

bool lr2_crsf_bus_enqueue(lr2_crsf_bus_t *bus, const uint8_t *frame, uint16_t len)
{
    if (!frame || len < 4U || len > LR2_CRSF_FRAME_SIZE || frame[1] + 2U != len) return false;
    if (frame[2] == 0x16) {
        memcpy(bus->rc, frame, len);
        bus->rc_len = (uint8_t)len;
        return true;
    }
    if (bus->count == LR2_CRSF_QUEUE_SIZE) return false;
    memcpy(bus->commands[bus->head], frame, len);
    bus->lengths[bus->head] = (uint8_t)len;
    bus->head = (uint8_t)((bus->head + 1U) % LR2_CRSF_QUEUE_SIZE);
    bus->count++;
    return true;
}

uint8_t lr2_crsf_bus_next(lr2_crsf_bus_t *bus, uint32_t now_us, uint32_t period_us, uint8_t out[64])
{
    if (bus->busy || (bus->started && (int32_t)(now_us - bus->next_us) < 0) ||
        (bus->rx_seen && now_us - bus->last_rx_us < LR2_CRSF_RX_GAP_US))
        return 0;
    uint8_t len;
    if (bus->count && (!bus->command_last || !bus->rc_len)) {
        len = bus->lengths[bus->tail];
        memcpy(out, bus->commands[bus->tail], len);
        bus->tail = (uint8_t)((bus->tail + 1U) % LR2_CRSF_QUEUE_SIZE);
        bus->count--;
        bus->command_last = true;
    } else if (bus->rc_len) {
        len = bus->rc_len;
        memcpy(out, bus->rc, len);
        bus->rc_len = 0;
        bus->command_last = false;
    } else {
        return 0;
    }
    if (period_us < LR2_CRSF_MIN_PERIOD_US) period_us = LR2_CRSF_MIN_PERIOD_US;
    if (period_us > 50000U) period_us = 50000U;
    bus->next_us = now_us + period_us;
    bus->started = true;
    bus->busy = true;
    return len;
}

void lr2_crsf_bus_sent(lr2_crsf_bus_t *bus)
{
    bus->busy = false;
}

void lr2_crsf_bus_received(lr2_crsf_bus_t *bus, uint32_t now_us)
{
    bus->last_rx_us = now_us;
    bus->rx_seen = true;
}
