#ifndef TARGET_LITERADIO2_STM32F205_H
#define TARGET_LITERADIO2_STM32F205_H

#include "../../core/include/litetx_core.h"

#define LR2_APP_BASE          0x08008000UL
#define LR2_CLOCK_HZ          120000000UL
#define LR2_SW_SA             (1U << 14)
#define LR2_SW_SB_L           (1U << 7)
#define LR2_SW_SB_H           (1U << 13)
#define LR2_SW_SC_L           (1U << 15)
#define LR2_SW_SC_H           (1U << 5)
#define LR2_SW_SD             (1U << 14)
#define LR2_SWITCH_GPIOA_PINS LR2_SW_SC_H
#define LR2_SWITCH_GPIOD_PINS LR2_SW_SD
#define LR2_SWITCH_GPIOE_PINS (LR2_SW_SA | LR2_SW_SB_L | LR2_SW_SB_H | LR2_SW_SC_L)

const ltx_hal_t *ltx_target_literadio2_get_hal(void);
void lr2_service(ltx_core_t *core);
void lr2_idle(void);
uint32_t lr2_micros(void);
uint32_t lr2_millis(void);
void lr2_delay_us(uint32_t us);
void lr2_usb_set_mode(ltx_usb_mode_t mode);
void lr2_usb_hid_send(uint8_t buttons, const uint16_t channels[8]);
void lr2_usb_send(const uint8_t *data, uint16_t len);
uint16_t lr2_usb_recv(uint8_t *data, uint16_t max_len);
void lr2_usb_service(void);
bool lr2_storage_load(void *blob, uint32_t size);
bool lr2_storage_save(const void *blob, uint32_t size);

static inline void lr2_decode_switches(uint16_t gpioa, uint16_t gpiod, uint16_t gpioe,
                                       uint8_t switches[LTX_NUM_SWITCHES])
{
    /* Physical SA/SB/SC/SD correspond to OpenTX X7 SF/SA/SB/SH. */
    switches[0] = (gpioe & LR2_SW_SA) ? 0 : 1;
    switches[1] = !(gpioe & LR2_SW_SB_L) ? 0 : !(gpioe & LR2_SW_SB_H) ? 2 : 1;
    switches[2] = !(gpioe & LR2_SW_SC_L) ? 0 : !(gpioa & LR2_SW_SC_H) ? 2 : 1;
    switches[3] = (gpiod & LR2_SW_SD) ? 0 : 1;
    switches[4] = 0;
}

#endif
