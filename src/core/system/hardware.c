/* Board capabilities and defaults shared by hardware and host targets. */

#include "../include/ltx_internal.h"

static const ltx_hardware_t k_t8l_hardware = {
    .board_id = { 'T', '8', 'L', ' ' },
    .features = LTX_HW_POT | LTX_HW_TRIMS | LTX_HW_ELRS | LTX_HW_PASSTHROUGH,
    .switch_mask = 0x1F,
    .two_pos_mask = 0x10,
    .three_pos_mask = 0x06,
    .crsf_baud = LTX_INT_CRSF_BAUD,
    .battery_empty_mv = LTX_VBAT_MV_0PCT,
    .battery_full_mv = LTX_VBAT_MV_100PCT,
    .battery_warning_mv = 6800,
};

const ltx_hardware_t *ltx_hardware(const ltx_core_t *core)
{
    return core->hal->hardware ? core->hal->hardware : &k_t8l_hardware;
}

bool ltx_has_feature(const ltx_core_t *core, uint8_t feature)
{
    return (ltx_hardware(core)->features & feature) != 0U;
}

void ltx_power_hold(ltx_core_t *core, bool enabled)
{
    if (core->hal->power_hold)
        core->hal->power_hold(enabled);
    else
        core->hal->gpio_write(LTX_PIN_PWR_HOLD, enabled);
}

void ltx_hardware_calib_defaults(ltx_core_t *core, int axis)
{
    ltx_calib_t *c = &core->store.global.calib[axis];
    ltx_calib_defaults(c, axis);
    if (core->hal->hardware) {
        c->min_adc = 0;
        c->mid_adc = 2048;
        c->max_adc = 4095;
    }
}

void ltx_hardware_model_defaults(ltx_core_t *core, ltx_model_t *model)
{
    if (!core->hal->hardware) return;
    const ltx_hardware_t *hw = ltx_hardware(core);
    for (int i = 0; i < LTX_NUM_SWITCHES; i++) {
        if (hw->two_pos_mask & (1U << i)) model->switch_cfg[i] = LTX_SW_CFG_2POS;
        if (hw->three_pos_mask & (1U << i)) model->switch_cfg[i] = LTX_SW_CFG_3POS;
        model->saved_sw_state[i] = (hw->three_pos_mask & (1U << i)) ? 1 : 0;
    }
    /* Keep the stored model layout while assigning the available controls to CH5..CH8. */
    for (int i = 4; i < LTX_MAX_MIXES; i++) {
        if (model->mixes[i].src == LTX_SRC_SE || model->mixes[i].src == LTX_SRC_IN5) {
            memset(&model->mixes[i], 0, sizeof(model->mixes[i]));
        } else if (model->mixes[i].dest_ch >= 5 && model->mixes[i].dest_ch <= 8) {
            model->mixes[i].dest_ch--;
        }
    }
    if (!ltx_has_feature(core, LTX_HW_POT)) memset(&model->inputs[4], 0, sizeof(model->inputs[4]));
}

void ltx_hardware_defaults(ltx_core_t *core)
{
    if (!core->hal->hardware) return;
    core->store.global.buzzer.low_vbat_mv = ltx_hardware(core)->battery_warning_mv;
    for (int i = 0; i < 5; i++) ltx_hardware_calib_defaults(core, i);
    for (int i = 0; i < LTX_MAX_MODELS; i++) ltx_hardware_model_defaults(core, &core->store.models[i]);
    ltx_storage_seal(&core->store);
}
