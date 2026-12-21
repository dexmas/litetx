#include "target_literadio2_stm32f205.h"

static ltx_core_t g_lr2_core;

int main(void)
{
    const ltx_hal_t *hal = ltx_target_literadio2_get_hal();
    ltx_core_init(&g_lr2_core, hal);
    uint32_t last_ms = hal->millis();
    for (;;) {
        ltx_core_rc_service(&g_lr2_core);
        uint32_t now = hal->millis();
        uint32_t elapsed = now - last_ms;
        if (elapsed) {
            last_ms = now;
            ltx_core_tick(&g_lr2_core, elapsed > 1000U ? 1000U : (uint16_t)elapsed);
        }
        lr2_service(&g_lr2_core);
    }
}
