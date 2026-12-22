#include "ltx_internal.h"
#include "../src/targets/literadio2_stm32f205/crsf_bus_lr2.h"
#include "../src/targets/literadio2_stm32f205/eeprom_lr2.h"
#include "../src/targets/literadio2_stm32f205/target_literadio2_stm32f205.h"
#include <stdio.h>
#include <string.h>

#define CHECK(test)                                        \
    do {                                                   \
        if (test)                                          \
            pass++;                                        \
        else {                                             \
            fail++;                                        \
            printf("FAIL line %d: %s\n", __LINE__, #test); \
        }                                                  \
    } while (0)

static int pass, fail;
static uint32_t now_ms;
static ltx_core_t core;
static ltx_controls_t controls;
static uint16_t adc[LTX_ADC_COUNT];
static bool held, powered, change_during_save;
static unsigned mirrored;
static uint8_t eeprom[32768], original[32768];
static int write_budget;
static ltx_usb_mode_t usb_mode;
static uint8_t rgb_value[3], feedback_strength;
static bool feedback_active;

static const ltx_hardware_t hardware = {
    .board_id = { 'L', 'R', '2', ' ' },
    .features = LTX_HW_RGB | LTX_HW_BT_MIRROR | LTX_HW_USB_VCP_DEFAULT,
    .switch_mask = 15,
    .two_pos_mask = 9,
    .three_pos_mask = 6,
    .feedback_flags = LTX_FEEDBACK_HAPTIC | LTX_FEEDBACK_RGB_STATUS,
    .crsf_baud = 400000,
    .battery_empty_mv = 6800,
    .battery_full_mv = 8400,
    .battery_warning_mv = 7000,
};

static uint32_t millis(void)
{
    return now_ms;
}
static uint32_t micros(void)
{
    return now_ms * 1000U;
}
static void read_controls(ltx_controls_t *out)
{
    *out = controls;
}
static void hold(bool on)
{
    held = on;
}
static void rf_power(bool on)
{
    powered = on;
}
static void baud(uint32_t value)
{
    (void)value;
}
static void rgb(uint8_t r, uint8_t g, uint8_t b)
{
    rgb_value[0] = r;
    rgb_value[1] = g;
    rgb_value[2] = b;
}
static void tone(uint16_t f, uint8_t v)
{
    feedback_active = f != 0;
    feedback_strength = v;
}
static void stop(void)
{
    feedback_active = false;
}
static void reset(bool dfu)
{
    (void)dfu;
}
static void mode(ltx_usb_mode_t m)
{
    usb_mode = m;
}
static void hid(uint8_t b, const uint16_t ch[8])
{
    (void)b;
    (void)ch;
}
static void send(const uint8_t *data, uint16_t len)
{
    (void)data;
    (void)len;
}
static uint16_t receive(uint8_t *data, uint16_t len)
{
    (void)data;
    (void)len;
    return 0;
}
static void mirror(const uint8_t *data, uint16_t len)
{
    (void)data;
    mirrored += len;
}
static void read_adc(uint16_t out[LTX_ADC_COUNT])
{
    memcpy(out, adc, sizeof(adc));
}
static uint16_t battery(uint16_t raw)
{
    return (uint16_t)((uint32_t)raw * 5U / 2U);
}
static bool load(void *data, uint32_t len)
{
    (void)data;
    (void)len;
    return false;
}
static bool save(const void *data, uint32_t len)
{
    (void)data;
    (void)len;
    if (change_during_save) {
        core.store.global.buzzer.volume++;
        CHECK(!ltx_core_save_to_flash(&core));
    }
    return true;
}

static const ltx_hal_t hal = {
    .target_name = "LiteRadio 2 test",
    .millis = millis,
    .micros = micros,
    .system_reset = reset,
    .adc_read_all = read_adc,
    .buzzer_tone = tone,
    .buzzer_stop = stop,
    .int_rf_set_power = rf_power,
    .int_rf_set_baud = baud,
    .int_rf_send = send,
    .int_rf_recv = receive,
    .usb_set_mode = mode,
    .usb_hid_send_report = hid,
    .usb_vcp_send = send,
    .usb_vcp_recv = receive,
    .flash_load = load,
    .flash_save = save,
    .hardware = &hardware,
    .read_controls = read_controls,
    .power_hold = hold,
    .rgb_write = rgb,
    .battery_mv = battery,
    .telemetry_mirror = mirror,
};

static void profile_test(void)
{
    for (int i = 0; i < LTX_ADC_COUNT; i++) adc[i] = 2048;
    adc[LTX_ADC_VBAT] = 3040;
    ltx_core_init(&core, &hal);
    CHECK(!held && !powered);
    CHECK(core.store.global.buzzer.low_vbat_mv == 7000);
    CHECK(core.store.global.calib[0].mid_adc == 2048);
    CHECK(ltx_effective_sw_cfg(&core, 0, LTX_SW_CFG_TOGGLE_CLICK) == LTX_SW_CFG_2POS);
    CHECK(ltx_effective_sw_cfg(&core, 3, LTX_SW_CFG_TOGGLE_HOLD) == LTX_SW_CFG_2POS);
    CHECK(core.store.models[0].mixes[5].dest_ch == 4);
    CHECK(core.store.models[0].mixes[8].dest_ch == 7);
    CHECK(ltx_storage_validate(&core.store));
    ltx_adc_tick(&core, 1);
    CHECK(core.vbat_mv == 7600 && core.vbat_pct == 50);
    uint8_t filter_window = core.store.global.adc_filter.window_size;
    core.store.global.adc_filter.window_size = 1;
    adc[LTX_ADC_VBAT] = 3360;
    ltx_adc_tick(&core, 1);
    CHECK(core.vbat_mv == 8400 && core.vbat_pct == 100);
    adc[LTX_ADC_VBAT] = 2720;
    ltx_adc_tick(&core, 1);
    CHECK(core.vbat_mv == 6800 && core.vbat_pct == 0);
    adc[LTX_ADC_VBAT] = 2760;
    ltx_adc_tick(&core, 1);
    CHECK(core.vbat_mv == 6900);
    ltx_low_battery_tick(&core, 0);
    CHECK(!core.lowbat_active);
    ltx_low_battery_tick(&core, LTX_LOWBAT_CONFIRM_MS);
    CHECK(core.lowbat_active);
    adc[LTX_ADC_VBAT] = 3040;
    ltx_adc_tick(&core, 1);
    ltx_low_battery_tick(&core, LTX_LOWBAT_CONFIRM_MS + 1U);
    CHECK(core.vbat_mv == 7600 && core.vbat_pct == 50 && !core.lowbat_active);
    core.store.global.vbat_scale_mv = 775;
    ltx_adc_tick(&core, 1);
    CHECK(core.vbat_mv == 5890 && core.vbat_pct == 0);
    core.store.global.vbat_scale_mv = 1000;
    ltx_adc_tick(&core, 1);
    CHECK(core.vbat_mv == 7600 && core.vbat_pct == 50);
    core.store.global.adc_filter.window_size = filter_window;
    ltx_mixer_sources(&core, &core.store.models[0]);
    CHECK(core.sources[LTX_SRC_POT] == 0 && core.sources[LTX_SRC_SE] == 0);
    controls.menu_down = true;
    controls.switches[0] = 1;
    controls.switches[1] = 2;
    controls.switches[4] = 1;
    ltx_read_digital_inputs(&core, 0);
    CHECK(core.btn_m_down && core.sw_phys[0] == 1 && core.sw_phys[1] == 2 && core.sw_phys[4] == 0);
    core.power_state = LTX_PWR_RUNNING;
    core.usb_mode = LTX_USB_MODE_VCP;
    ltx_set_rf(&core, true);
    CHECK(powered && !core.elrs_tx_quiet_active);
    CHECK(!ltx_core_enter_passthrough(&core));
    CHECK(!ltx_elrs_command(&core, 1));
    for (int i = 0; i < 40; i++) {
        now_ms += 500;
        ltx_elrs_discovery_tick(&core, now_ms);
    }
    CHECK(core.elrs_lua.scan_state == LTX_ELRS_SCAN_FAILED);
    CHECK(powered && core.int_rf_active && !core.store.global.rf_off);
    uint8_t request[32], response[128];
    uint16_t n = ltx_msp2_build_frame('<', MSP2_LTX_HARDWARE, NULL, 0, request);
    uint16_t count = ltx_msp_process_bytes(&core, request, n, response, sizeof(response));
    CHECK(count == 23 && response[8] == 1 && response[9] == hardware.features && response[10] == 15);
    CHECK(response[13] == (LTX_FEEDBACK_HAPTIC | LTX_FEEDBACK_RGB_STATUS));
    CHECK(((uint16_t)response[14] | ((uint16_t)response[15] << 8)) == 6800);
    CHECK(((uint16_t)response[16] | ((uint16_t)response[17] << 8)) == 8400);
    n = ltx_msp2_build_frame('<', MSP_BOARD_INFO, NULL, 0, request);
    count = ltx_msp_process_bytes(&core, request, n, response, sizeof(response));
    CHECK(count == 24 && memcmp(response + 8, "LR2 ", 4) == 0);
    uint16_t channels[16] = { 0 };
    uint8_t frame[26];
    ltx_crsf_pack_channels(channels, frame);
    ltx_crsf_parse_frame(&core, frame, sizeof(frame));
    CHECK(mirrored == sizeof(frame));
    frame[25] ^= 1;
    ltx_crsf_parse_frame(&core, frame, sizeof(frame));
    CHECK(mirrored == sizeof(frame));
    change_during_save = true;
    CHECK(ltx_core_save_to_flash(&core));
    CHECK(core.ram_state_dirty && core.flash_crc != core.store.crc32 && !core.storage_saving);
    change_during_save = false;
    CHECK(ltx_core_save_to_flash(&core) && !core.ram_state_dirty);
}

static void switches_test(void)
{
    for (uint8_t sa = 0; sa < 2; sa++) {
        for (uint8_t sb = 0; sb < 3; sb++) {
            for (uint8_t sc = 0; sc < 3; sc++) {
                for (uint8_t sd = 0; sd < 2; sd++) {
                    uint16_t gpioa = 0xFFFF, gpiod = 0xFFFF, gpioe = 0xFFFF;
                    if (sa) gpioe &= ~(1U << 14);
                    if (sb == 0) gpioe &= ~(1U << 7);
                    if (sb == 2) gpioe &= ~(1U << 13);
                    if (sc == 0) gpioe &= ~(1U << 15);
                    if (sc == 2) gpioa &= ~(1U << 5);
                    if (sd) gpiod &= ~(1U << 14);
                    memset(&controls, 0, sizeof(controls));
                    lr2_decode_switches(gpioa, gpiod, gpioe, controls.switches);
                    ltx_core_init(&core, &hal);
                    core.power_state = LTX_PWR_RUNNING;
                    ltx_read_digital_inputs(&core, 0);
                    ltx_scan_switches(&core, &core.store.models[0], 0);
                    ltx_run_mixer(&core, 10);
                    const uint8_t expected[4] = { sa, sb, sc, sd };
                    const uint16_t pwm[3] = { 988, 1500, 2012 };
                    for (int i = 0; i < 4; i++) {
                        int16_t value =
                            (i == 1 || i == 2) ? (expected[i] - 1) * LTX_RESX : (expected[i] ? LTX_RESX : -LTX_RESX);
                        CHECK(core.sw_phys[i] == expected[i]);
                        CHECK(core.sw_state[i] == expected[i]);
                        CHECK(core.sources[LTX_SRC_SA + i] == value);
                        uint8_t position = (i == 1 || i == 2) ? expected[i] : (expected[i] ? 2 : 0);
                        CHECK(core.ch_pwm_us[4 + i] == pwm[position]);
                    }
                    CHECK(core.sw_phys[4] == 0);
                }
            }
        }
    }
}

static void feedback_test(void)
{
    ltx_core_init(&core, &hal);
    core.power_state = LTX_PWR_RUNNING;
    core.store.global.buzzer.volume = 73;
    now_ms = 0;
    ltx_core_beep(&core, 2000, 100);
    CHECK(feedback_active && feedback_strength == 73);
    ltx_buzzer_tick(&core, 99);
    CHECK(feedback_active);
    ltx_buzzer_tick(&core, 100);
    CHECK(!feedback_active);
    core.store.global.led_mode = LTX_LED_MODE_BATTERY;
    core.vbat_pct = 100;
    ltx_update_leds(&core);
    CHECK(rgb_value[0] == 0 && rgb_value[1] == 255 && rgb_value[2] == 255);
    CHECK(core.leds[0] == 0 && core.leds[1] == 1 && core.leds[2] == 1 && core.leds[3] == 0);
    core.lowbat_active = true;
    now_ms = 100;
    ltx_update_leds(&core);
    CHECK(rgb_value[0] == 255 && rgb_value[1] == 0 && rgb_value[2] == 0);
    now_ms = 250;
    ltx_update_leds(&core);
    CHECK(rgb_value[0] == 0 && rgb_value[1] == 0 && rgb_value[2] == 0);
    now_ms = 400;
    ltx_update_leds(&core);
    CHECK(rgb_value[0] == 255 && rgb_value[1] == 0 && rgb_value[2] == 0);
    core.lowbat_active = false;
    core.rf_lost_active = true;
    ltx_update_leds(&core);
    CHECK(rgb_value[0] == 255 && rgb_value[1] == 0 && rgb_value[2] == 255);
    core.rf_lost_active = false;
    core.store.global.led_mode = LTX_LED_MODE_MODEL;
    core.store.global.active_model_idx = 9;
    now_ms = 4000;
    ltx_update_leds(&core);
    CHECK(rgb_value[0] == 0 && rgb_value[1] == 0 && rgb_value[2] == 0);
    now_ms = 4800;
    ltx_update_leds(&core);
    CHECK(rgb_value[0] == 0 && rgb_value[1] == 0 && rgb_value[2] == 255);
    core.store.global.led_mode = LTX_LED_MODE_SIGNAL;
    core.int_rf_active = false;
    ltx_update_leds(&core);
    CHECK(rgb_value[2] == 255);
}

static void usb_boot_test(void)
{
    for (int alternate = 0; alternate < 2; alternate++) {
        ltx_core_init(&core, &hal);
        core.btn_pwr_down = true;
        core.btn_m_down = false;
        now_ms = 0;
        ltx_power_tick(&core, now_ms);
        CHECK(core.power_state == LTX_PWR_TURNING_ON && core.usb_mode == LTX_USB_MODE_VCP);
        core.btn_m_down = alternate != 0;
        now_ms = core.store.global.buttons.power_hold_ms;
        ltx_power_tick(&core, now_ms);
        CHECK(core.power_state == LTX_PWR_RUNNING);
        CHECK(core.usb_mode == (alternate ? LTX_USB_MODE_HID : LTX_USB_MODE_VCP));
        CHECK(usb_mode == core.usb_mode);
    }
}

static void bus_test(void)
{
    lr2_crsf_bus_t bus;
    uint8_t rc[26] = { 0xEE, 24, 0x16, 1 }, command[6] = { 0xEE, 4, 0x28 }, out[64];
    lr2_crsf_bus_reset(&bus);
    CHECK(lr2_crsf_bus_enqueue(&bus, rc, sizeof(rc)));
    rc[3] = 2;
    CHECK(lr2_crsf_bus_enqueue(&bus, rc, sizeof(rc)));
    CHECK(lr2_crsf_bus_enqueue(&bus, command, sizeof(command)));
    CHECK(lr2_crsf_bus_next(&bus, 0, 4000, out) == 6 && out[2] == 0x28);
    CHECK(lr2_crsf_bus_next(&bus, 10000, 4000, out) == 0);
    lr2_crsf_bus_sent(&bus);
    CHECK(lr2_crsf_bus_next(&bus, 3999, 4000, out) == 0);
    CHECK(lr2_crsf_bus_next(&bus, 4000, 4000, out) == 26 && out[3] == 2);
    lr2_crsf_bus_sent(&bus);
    CHECK(lr2_crsf_bus_enqueue(&bus, command, sizeof(command)));
    lr2_crsf_bus_received(&bus, 7999);
    CHECK(lr2_crsf_bus_next(&bus, 8000, 4000, out) == 0);
    CHECK(lr2_crsf_bus_next(&bus, 8199, 4000, out) == 6);
    lr2_crsf_bus_reset(&bus);
    for (int i = 0; i < 4; i++) CHECK(lr2_crsf_bus_enqueue(&bus, command, sizeof(command)));
    CHECK(!lr2_crsf_bus_enqueue(&bus, command, sizeof(command)));
    CHECK(!lr2_crsf_bus_enqueue(&bus, command, 3));
    lr2_crsf_bus_reset(&bus);
    CHECK(lr2_crsf_bus_enqueue(&bus, rc, sizeof(rc)));
    CHECK(lr2_crsf_bus_next(&bus, 0xFFFFFF00U, 4000, out) == 26);
    lr2_crsf_bus_sent(&bus);
    CHECK(lr2_crsf_bus_enqueue(&bus, rc, sizeof(rc)));
    CHECK(lr2_crsf_bus_next(&bus, 1000, 4000, out) == 0);
    CHECK(lr2_crsf_bus_next(&bus, 3744, 4000, out) == 26);
}

static bool ee_read(uint16_t address, uint8_t *data, uint16_t len)
{
    if ((uint32_t)address + len > sizeof(eeprom)) return false;
    memcpy(data, eeprom + address, len);
    return true;
}

static bool ee_write(uint16_t address, const uint8_t *data, uint16_t len)
{
    if ((uint32_t)address + len > sizeof(eeprom)) return false;
    for (uint16_t i = 0; i < len; i++) {
        if (write_budget == 0) return false;
        if (write_budget > 0) write_budget--;
        eeprom[address + i] = data[i];
    }
    return true;
}

static void eeprom_test(void)
{
    lr2_eeprom_t store = { .read = ee_read, .write = ee_write };
    uint8_t old[128], next[128], out[128];
    memset(eeprom, 0xFF, sizeof(eeprom));
    memset(old, 0x53, sizeof(old));
    memset(next, 0xA7, sizeof(next));
    write_budget = -1;
    CHECK(!lr2_eeprom_load(&store, out, sizeof(out)));
    CHECK(lr2_eeprom_save(&store, old, sizeof(old)));
    CHECK(lr2_eeprom_load(&store, out, sizeof(out)) && memcmp(out, old, sizeof(out)) == 0);
    memcpy(original, eeprom, sizeof(eeprom));
    for (int cut = 0; cut <= 148; cut++) {
        memcpy(eeprom, original, sizeof(eeprom));
        CHECK(lr2_eeprom_load(&store, out, sizeof(out)));
        write_budget = cut;
        bool saved = lr2_eeprom_save(&store, next, sizeof(next));
        CHECK(lr2_eeprom_load(&store, out, sizeof(out)));
        CHECK(memcmp(out, saved ? next : old, sizeof(out)) == 0);
    }
    write_budget = -1;
    memcpy(eeprom, original, sizeof(eeprom));
    CHECK(lr2_eeprom_load(&store, out, sizeof(out)));
    CHECK(lr2_eeprom_save(&store, next, sizeof(next)));
    eeprom[store.active_slot * LR2_EEPROM_SLOT_SIZE + LR2_EEPROM_HEADER_SIZE] ^= 1;
    CHECK(lr2_eeprom_load(&store, out, sizeof(out)) && memcmp(out, old, sizeof(out)) == 0);
}

int main(void)
{
    profile_test();
    switches_test();
    feedback_test();
    usb_boot_test();
    bus_test();
    eeprom_test();
    printf("RESULT: %d pass, %d fail\n", pass, fail);
    return fail ? 1 : 0;
}
