#ifndef CRSF_BUS_LR2_H
#define CRSF_BUS_LR2_H

#include <stdbool.h>
#include <stdint.h>

#define LR2_CRSF_FRAME_SIZE    64U
#define LR2_CRSF_QUEUE_SIZE    4U
#define LR2_CRSF_MIN_PERIOD_US 3200U
#define LR2_CRSF_RX_GAP_US     200U

typedef struct {
    uint8_t rc[LR2_CRSF_FRAME_SIZE];
    uint8_t commands[LR2_CRSF_QUEUE_SIZE][LR2_CRSF_FRAME_SIZE];
    uint8_t lengths[LR2_CRSF_QUEUE_SIZE];
    uint8_t rc_len;
    uint8_t head;
    uint8_t tail;
    uint8_t count;
    bool busy;
    bool started;
    bool command_last;
    bool rx_seen;
    uint32_t next_us;
    uint32_t last_rx_us;
} lr2_crsf_bus_t;

void lr2_crsf_bus_reset(lr2_crsf_bus_t *bus);
bool lr2_crsf_bus_enqueue(lr2_crsf_bus_t *bus, const uint8_t *frame, uint16_t len);
uint8_t lr2_crsf_bus_next(lr2_crsf_bus_t *bus, uint32_t now_us, uint32_t period_us, uint8_t out[64]);
void lr2_crsf_bus_sent(lr2_crsf_bus_t *bus);
void lr2_crsf_bus_received(lr2_crsf_bus_t *bus, uint32_t now_us);

#endif
