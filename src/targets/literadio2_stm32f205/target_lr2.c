/* LiteRadio 2 Crossfire/Bluetooth wiring from dexmas/opentx, 656808c. */

#include "target_literadio2_stm32f205.h"
#include "crsf_bus_lr2.h"
#include "stm32f2xx.h"
#include <string.h>

#define LR2_UART_RX_SIZE 512U
#define LR2_BT_TX_SIZE   1024U
#define LR2_RESET_MAGIC  0x4C523244UL
#define LR2_CLOCK_WAIT   2000000U

uint32_t SystemCoreClock = LR2_CLOCK_HZ;
static volatile uint32_t g_ms;
static volatile uint32_t g_boot_magic __attribute__((section(".noinit")));
static uint8_t g_reset_reason;
static bool g_reset_pending, g_reset_dfu, g_rf_powered;
static uint32_t g_reset_at;
static ltx_core_t *g_core;
static uint32_t g_background_ms;
static bool g_background_active;
static lr2_crsf_bus_t g_bus;
static uint8_t g_rf_tx[64];
static volatile uint8_t g_rf_tx_len, g_rf_tx_pos;
static uint8_t g_rf_rx[LR2_UART_RX_SIZE];
static volatile uint16_t g_rf_rx_head, g_rf_rx_tail;
static uint8_t g_bt_tx[LR2_BT_TX_SIZE];
static volatile uint16_t g_bt_head, g_bt_tail;
static volatile uint16_t g_adc[5];
static uint32_t g_baud = 400000U;

static const ltx_hardware_t k_lr2_hardware = {
    .board_id = { 'L', 'R', '2', ' ' },
    .features = LTX_HW_RGB | LTX_HW_BT_MIRROR | LTX_HW_ROM_DFU | LTX_HW_USB_VCP_DEFAULT,
    .switch_mask = 0x0F,
    .two_pos_mask = 0x09,
    .three_pos_mask = 0x06,
    .feedback_flags = LTX_FEEDBACK_HAPTIC | LTX_FEEDBACK_RGB_STATUS,
    .crsf_baud = 400000,
    .battery_empty_mv = 6800,
    .battery_full_mv = 8400,
    .battery_warning_mv = 7000,
};

uint32_t lr2_millis(void)
{
    return g_ms;
}
uint32_t lr2_micros(void)
{
    return TIM2->CNT;
}

void SysTick_Handler(void)
{
    g_ms++;
}

void lr2_delay_us(uint32_t us)
{
    uint32_t start = lr2_micros();
    while (lr2_micros() - start < us) {}
}

static void gpio_config(GPIO_TypeDef *port, uint16_t pins, GPIOMode_TypeDef mode, GPIOPuPd_TypeDef pull)
{
    GPIO_InitTypeDef gpio;
    GPIO_StructInit(&gpio);
    gpio.GPIO_Pin = pins;
    gpio.GPIO_Mode = mode;
    gpio.GPIO_PuPd = pull;
    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(port, &gpio);
}

static void lr2_power_hold(bool on)
{
    if (on)
        GPIO_SetBits(GPIOD, GPIO_Pin_0);
    else
        GPIO_ResetBits(GPIOD, GPIO_Pin_0);
}

static void lr2_rgb(uint8_t r, uint8_t g, uint8_t b)
{
    GPIO_WriteBit(GPIOC, GPIO_Pin_5, r ? Bit_SET : Bit_RESET);
    GPIO_WriteBit(GPIOC, GPIO_Pin_4, g ? Bit_SET : Bit_RESET);
    GPIO_WriteBit(GPIOB, GPIO_Pin_1, b ? Bit_SET : Bit_RESET);
}

static void clock_init(void)
{
    RCC_DeInit();
    RCC_HSEConfig(RCC_HSE_ON);
    uint32_t wait = LR2_CLOCK_WAIT;
    while (!RCC_GetFlagStatus(RCC_FLAG_HSERDY) && --wait) {}
    if (!wait)
        for (;;) {}
    /* Five flash wait states are safe at 120 MHz across the supported supply range. */
    FLASH->ACR = FLASH_ACR_ICEN | FLASH_ACR_DCEN | FLASH_ACR_PRFTEN | 5U;
    RCC_HCLKConfig(RCC_SYSCLK_Div1);
    RCC_PCLK1Config(RCC_HCLK_Div4);
    RCC_PCLK2Config(RCC_HCLK_Div2);
    RCC_PLLConfig(RCC_PLLSource_HSE, 12, 240, 2, 5);
    RCC_PLLCmd(ENABLE);
    wait = LR2_CLOCK_WAIT;
    while (!RCC_GetFlagStatus(RCC_FLAG_PLLRDY) && --wait) {}
    if (!wait)
        for (;;) {}
    RCC_SYSCLKConfig(RCC_SYSCLKSource_PLLCLK);
    wait = LR2_CLOCK_WAIT;
    while (RCC_GetSYSCLKSource() != 0x08U && --wait) {}
    if (!wait)
        for (;;) {}
    SystemCoreClock = LR2_CLOCK_HZ;
}

static void adc_init(void)
{
    gpio_config(GPIOA, GPIO_Pin_0 | GPIO_Pin_1 | GPIO_Pin_2 | GPIO_Pin_3, GPIO_Mode_AN, GPIO_PuPd_NOPULL);
    gpio_config(GPIOC, GPIO_Pin_0, GPIO_Mode_AN, GPIO_PuPd_NOPULL);
    DMA_InitTypeDef dma;
    DMA_StructInit(&dma);
    dma.DMA_Channel = DMA_Channel_0;
    dma.DMA_PeripheralBaseAddr = (uint32_t)&ADC1->DR;
    dma.DMA_Memory0BaseAddr = (uint32_t)g_adc;
    dma.DMA_DIR = DMA_DIR_PeripheralToMemory;
    dma.DMA_BufferSize = 5;
    dma.DMA_MemoryInc = DMA_MemoryInc_Enable;
    dma.DMA_PeripheralDataSize = DMA_PeripheralDataSize_HalfWord;
    dma.DMA_MemoryDataSize = DMA_MemoryDataSize_HalfWord;
    dma.DMA_Mode = DMA_Mode_Circular;
    dma.DMA_Priority = DMA_Priority_High;
    DMA_Init(DMA2_Stream0, &dma);
    DMA_Cmd(DMA2_Stream0, ENABLE);
    ADC_CommonInitTypeDef common;
    ADC_CommonStructInit(&common);
    common.ADC_Prescaler = ADC_Prescaler_Div4;
    ADC_CommonInit(&common);
    ADC_InitTypeDef adc;
    ADC_StructInit(&adc);
    adc.ADC_ScanConvMode = ENABLE;
    adc.ADC_ContinuousConvMode = ENABLE;
    adc.ADC_NbrOfConversion = 5;
    ADC_Init(ADC1, &adc);
    const uint8_t channels[5] = { ADC_Channel_0, ADC_Channel_1, ADC_Channel_2, ADC_Channel_3, ADC_Channel_10 };
    for (uint8_t i = 0; i < 5; i++) ADC_RegularChannelConfig(ADC1, channels[i], i + 1U, ADC_SampleTime_144Cycles);
    ADC_DMARequestAfterLastTransferCmd(ADC1, ENABLE);
    ADC_DMACmd(ADC1, ENABLE);
    ADC_Cmd(ADC1, ENABLE);
    ADC_SoftwareStartConv(ADC1);
}

static void adc_read(uint16_t out[LTX_ADC_COUNT])
{
    out[LTX_ADC_GIMBAL_RH] = g_adc[1] & 4095U;
    out[LTX_ADC_GIMBAL_RV] = 4095U - (g_adc[0] & 4095U);
    out[LTX_ADC_GIMBAL_LV] = g_adc[2] & 4095U;
    out[LTX_ADC_GIMBAL_LH] = 4095U - (g_adc[3] & 4095U);
    out[LTX_ADC_AUX_POT] = 2048;
    out[LTX_ADC_LADDER_A] = out[LTX_ADC_LADDER_B] = 4095;
    out[LTX_ADC_VBAT] = g_adc[4] & 4095U;
}

static uint16_t battery_mv(uint16_t raw)
{
    /* OpenTX PCBX7 conversion: anaIn() uses half of the 12-bit ADC range. */
    return (uint16_t)(((uint32_t)raw * 123U * 128U * 10U + 26214U) / 52428U + 200U);
}

static void read_controls(ltx_controls_t *in)
{
    memset(in, 0, sizeof(*in));
    in->power_down = !(GPIOD->IDR & GPIO_Pin_1);
    /* The installed bootloader tests this horizontal-trim pair for System. */
    in->menu_down = !(GPIOC->IDR & GPIO_Pin_1) && !(GPIOE->IDR & GPIO_Pin_3);
    lr2_decode_switches(GPIOA->IDR, GPIOD->IDR, GPIOE->IDR, in->switches);
}

static void buzzer_stop(void)
{
    TIM10->CCR1 = 0;
}

static void buzzer_tone(uint16_t frequency, uint8_t volume)
{
    (void)frequency;
    if (volume > 100U) volume = 100;
    TIM10->CCR1 = volume;
}

static void haptic_init(void)
{
    /* PB8 drives the motor switch; TIM10 supplies 100 Hz PWM as in the fork. */
    GPIO_ResetBits(GPIOB, GPIO_Pin_8);
    gpio_config(GPIOB, GPIO_Pin_8, GPIO_Mode_AF, GPIO_PuPd_NOPULL);
    GPIO_PinAFConfig(GPIOB, GPIO_PinSource8, GPIO_AF_TIM10);
    TIM10->PSC = LR2_CLOCK_HZ / 10000U - 1U;
    TIM10->ARR = 99;
    TIM10->CCR1 = 0;
    TIM10->CCMR1 = TIM_CCMR1_OC1M_1 | TIM_CCMR1_OC1M_2;
    TIM10->CCER = TIM_CCER_CC1E;
    TIM10->EGR = TIM_EGR_UG;
    TIM10->CR1 = TIM_CR1_CEN;
}

static void uart_config(USART_TypeDef *uart, uint32_t baud)
{
    USART_InitTypeDef config;
    USART_StructInit(&config);
    config.USART_BaudRate = baud;
    USART_Init(uart, &config);
    USART_Cmd(uart, ENABLE);
}

static void rf_baud(uint32_t baud)
{
    if (baud != 400000U) return;
    g_baud = baud;
    if (g_rf_powered) uart_config(USART2, g_baud);
}

static void rf_power(bool on)
{
    NVIC_DisableIRQ(USART2_IRQn);
    USART_Cmd(USART2, DISABLE);
    USART2->CR1 = 0;
    lr2_crsf_bus_reset(&g_bus);
    g_rf_rx_head = g_rf_rx_tail = 0;
    g_rf_powered = on;
    GPIO_SetBits(GPIOD, GPIO_Pin_4);
    GPIO_WriteBit(GPIOD, GPIO_Pin_8, on ? Bit_SET : Bit_RESET);
    gpio_config(GPIOD, GPIO_Pin_5 | GPIO_Pin_6, on ? GPIO_Mode_AF : GPIO_Mode_AN, GPIO_PuPd_NOPULL);
    if (on) {
        GPIO_PinAFConfig(GPIOD, GPIO_PinSource5, GPIO_AF_USART2);
        GPIO_PinAFConfig(GPIOD, GPIO_PinSource6, GPIO_AF_USART2);
        uart_config(USART2, g_baud);
        USART_ITConfig(USART2, USART_IT_RXNE, ENABLE);
        NVIC_SetPriority(USART2_IRQn, 4);
        NVIC_EnableIRQ(USART2_IRQn);
    }
}

static void rf_send(const uint8_t *data, uint16_t len)
{
    if (g_rf_powered) lr2_crsf_bus_enqueue(&g_bus, data, len);
}

static uint16_t rf_recv(uint8_t *out, uint16_t size)
{
    uint16_t n = 0;
    while (n < size && g_rf_rx_tail != g_rf_rx_head) {
        out[n++] = g_rf_rx[g_rf_rx_tail];
        g_rf_rx_tail = (g_rf_rx_tail + 1U) % LR2_UART_RX_SIZE;
    }
    return n;
}

void USART2_IRQHandler(void)
{
    uint32_t status = USART2->SR;
    if (status & (USART_SR_RXNE | USART_SR_ORE | USART_SR_FE | USART_SR_NE)) {
        uint8_t b = (uint8_t)USART2->DR;
        lr2_crsf_bus_received(&g_bus, lr2_micros());
        if ((status & (USART_SR_FE | USART_SR_NE)) == 0U) {
            uint16_t next = (g_rf_rx_head + 1U) % LR2_UART_RX_SIZE;
            if (next != g_rf_rx_tail) {
                g_rf_rx[g_rf_rx_head] = b;
                g_rf_rx_head = next;
            }
        }
    }
    if ((status & USART_SR_TXE) && (USART2->CR1 & USART_CR1_TXEIE)) {
        if (g_rf_tx_pos < g_rf_tx_len)
            USART2->DR = g_rf_tx[g_rf_tx_pos++];
        else {
            USART2->CR1 &= ~USART_CR1_TXEIE;
            USART2->CR1 |= USART_CR1_TCIE;
        }
    }
    if ((status & USART_SR_TC) && (USART2->CR1 & USART_CR1_TCIE) && g_rf_tx_pos == g_rf_tx_len) {
        USART2->CR1 &= ~USART_CR1_TCIE;
        GPIO_SetBits(GPIOD, GPIO_Pin_4);
        (void)USART2->SR;
        (void)USART2->DR;
        USART2->CR1 |= USART_CR1_RE;
        lr2_crsf_bus_sent(&g_bus);
    }
}

static void telemetry_mirror(const uint8_t *data, uint16_t len)
{
    uint16_t room = (g_bt_tail + LR2_BT_TX_SIZE - g_bt_head - 1U) % LR2_BT_TX_SIZE;
    if (len > room) return; /* Drop a whole frame when Bluetooth cannot keep up. */
    for (uint16_t i = 0; i < len; i++) {
        g_bt_tx[g_bt_head] = data[i];
        g_bt_head = (g_bt_head + 1U) % LR2_BT_TX_SIZE;
    }
    USART_ITConfig(USART3, USART_IT_TXE, ENABLE);
}

void USART3_IRQHandler(void)
{
    if (USART_GetITStatus(USART3, USART_IT_TXE)) {
        if (g_bt_tail != g_bt_head) {
            USART3->DR = g_bt_tx[g_bt_tail];
            g_bt_tail = (g_bt_tail + 1U) % LR2_BT_TX_SIZE;
        } else
            USART_ITConfig(USART3, USART_IT_TXE, DISABLE);
    }
    if (USART3->SR & (USART_SR_RXNE | USART_SR_ORE)) (void)USART3->DR;
}

static uint8_t reset_reason(void)
{
    return g_reset_reason;
}

static void system_reset(bool dfu)
{
    g_reset_dfu = dfu;
    g_reset_at = g_ms + 50U;
    g_reset_pending = true;
}

static void init(void)
{
    uint32_t reset_flags = RCC->CSR;
    g_reset_reason = (reset_flags & RCC_CSR_WDGRSTF)   ? LTX_RESET_IWDG
                     : (reset_flags & RCC_CSR_SFTRSTF) ? LTX_RESET_SOFT
                                                       : LTX_RESET_POR;
    RCC_ClearFlag();
    clock_init();
    RCC_AHB1PeriphClockCmd(RCC_AHB1Periph_GPIOA | RCC_AHB1Periph_GPIOB | RCC_AHB1Periph_GPIOC | RCC_AHB1Periph_GPIOD |
                               RCC_AHB1Periph_GPIOE | RCC_AHB1Periph_DMA2,
                           ENABLE);
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM2 | RCC_APB1Periph_USART2 | RCC_APB1Periph_USART3 | RCC_APB1Periph_I2C1,
                           ENABLE);
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_ADC1 | RCC_APB2Periph_SYSCFG | RCC_APB2Periph_TIM10, ENABLE);
    gpio_config(GPIOD, GPIO_Pin_0 | GPIO_Pin_4 | GPIO_Pin_8, GPIO_Mode_OUT, GPIO_PuPd_NOPULL);
    GPIO_SetBits(GPIOD, GPIO_Pin_4);
    GPIO_ResetBits(GPIOD, GPIO_Pin_8);
    gpio_config(GPIOD, GPIO_Pin_1 | LR2_SWITCH_GPIOD_PINS, GPIO_Mode_IN, GPIO_PuPd_UP);
    gpio_config(GPIOE, GPIO_Pin_3 | LR2_SWITCH_GPIOE_PINS, GPIO_Mode_IN, GPIO_PuPd_UP);
    gpio_config(GPIOA, LR2_SWITCH_GPIOA_PINS, GPIO_Mode_IN, GPIO_PuPd_UP);
    gpio_config(GPIOC, GPIO_Pin_1, GPIO_Mode_IN, GPIO_PuPd_UP);
    gpio_config(GPIOC, GPIO_Pin_4 | GPIO_Pin_5, GPIO_Mode_OUT, GPIO_PuPd_NOPULL);
    gpio_config(GPIOB, GPIO_Pin_1, GPIO_Mode_OUT, GPIO_PuPd_NOPULL);
    lr2_rgb(0, 0, 0);
    haptic_init();
    TIM2->PSC = 59;
    TIM2->ARR = 0xFFFFFFFFU;
    TIM2->EGR = TIM_EGR_UG;
    TIM2->CR1 = TIM_CR1_CEN;
    SysTick_Config(LR2_CLOCK_HZ / 1000U);
    NVIC_SetPriority(SysTick_IRQn, 3);
    gpio_config(GPIOB, GPIO_Pin_10 | GPIO_Pin_11, GPIO_Mode_AF, GPIO_PuPd_UP);
    GPIO_PinAFConfig(GPIOB, GPIO_PinSource10, GPIO_AF_USART3);
    GPIO_PinAFConfig(GPIOB, GPIO_PinSource11, GPIO_AF_USART3);
    uart_config(USART3, 57600);
    USART3->CR1 &= ~USART_CR1_RE;
    NVIC_SetPriority(USART3_IRQn, 8);
    NVIC_EnableIRQ(USART3_IRQn);
    adc_init();
    IWDG_WriteAccessCmd(IWDG_WriteAccess_Enable);
    IWDG_SetPrescaler(IWDG_Prescaler_64);
    IWDG_SetReload(1250);
    IWDG_ReloadCounter();
    IWDG_Enable();
    __enable_irq();
}

void lr2_service(ltx_core_t *core)
{
    g_core = core;
    IWDG_ReloadCounter();
    if (g_rf_powered) {
        NVIC_DisableIRQ(USART2_IRQn);
        if (!(USART2->SR & USART_SR_RXNE)) {
            uint32_t period = core->rc_sched.period_us ? core->rc_sched.period_us : 4000U;
            uint8_t len = lr2_crsf_bus_next(&g_bus, lr2_micros(), period, g_rf_tx);
            if (len) {
                g_rf_tx_len = len;
                g_rf_tx_pos = 0;
                USART2->CR1 &= ~USART_CR1_RE;
                GPIO_ResetBits(GPIOD, GPIO_Pin_4);
                USART_ClearFlag(USART2, USART_FLAG_TC);
                USART2->CR1 |= USART_CR1_TXEIE;
            }
        }
        NVIC_EnableIRQ(USART2_IRQn);
    }
    lr2_usb_service();
    if (g_reset_pending && !core->storage_saving && (int32_t)(g_ms - g_reset_at) >= 0) {
        g_boot_magic = g_reset_dfu ? LR2_RESET_MAGIC : 0;
        NVIC_SystemReset();
    }
}

void lr2_idle(void)
{
    IWDG_ReloadCounter();
    if (g_core) {
        uint32_t now = g_ms;
        if (!g_background_active && now != g_background_ms) {
            uint32_t elapsed = now - g_background_ms;
            g_background_ms = now;
            g_background_active = true;
            ltx_core_background(g_core, elapsed > 20U ? 20U : (uint16_t)elapsed);
            g_background_active = false;
        }
        ltx_core_rc_service(g_core);
        lr2_service(g_core);
    }
}

void lr2_bootloader_check(void)
{
    if (g_boot_magic != LR2_RESET_MAGIC || !(RCC->CSR & RCC_CSR_SFTRSTF)) return;
    g_boot_magic = 0;
    /* The flash bootloader may have enabled its PLL before jumping to the application. */
    RCC_DeInit();
    RCC->APB2ENR |= RCC_APB2ENR_SYSCFGEN;
    SYSCFG->MEMRMP = 1;
    SCB->VTOR = 0x1FFF0000UL;
    __DSB();
    __ISB();
    __enable_irq();
    __asm volatile("ldr r0, =0x1FFF0000\nldr r1, [r0]\nmsr msp, r1\nldr r0, [r0, #4]\nbx r0" ::: "r0", "r1", "memory");
    __builtin_unreachable();
}

static const ltx_hal_t k_lr2_hal = {
    .target_name = "LiteRadio 2 Crossfire BT",
    .init = init,
    .millis = lr2_millis,
    .micros = lr2_micros,
    .reset_reason = reset_reason,
    .system_reset = system_reset,
    .adc_read_all = adc_read,
    .buzzer_tone = buzzer_tone,
    .buzzer_stop = buzzer_stop,
    .int_rf_set_power = rf_power,
    .int_rf_set_baud = rf_baud,
    .int_rf_send = rf_send,
    .int_rf_recv = rf_recv,
    .usb_set_mode = lr2_usb_set_mode,
    .usb_hid_send_report = lr2_usb_hid_send,
    .usb_vcp_send = lr2_usb_send,
    .usb_vcp_recv = lr2_usb_recv,
    .flash_load = lr2_storage_load,
    .flash_save = lr2_storage_save,
    .hardware = &k_lr2_hardware,
    .read_controls = read_controls,
    .power_hold = lr2_power_hold,
    .rgb_write = lr2_rgb,
    .battery_mv = battery_mv,
    .telemetry_mirror = telemetry_mirror,
};

const ltx_hal_t *ltx_target_literadio2_get_hal(void)
{
    return &k_lr2_hal;
}
