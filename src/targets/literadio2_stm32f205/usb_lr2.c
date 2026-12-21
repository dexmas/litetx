/* STM32 OTG FS device interface: CDC configuration or HID simulator. */

#include "target_literadio2_stm32f205.h"
#include "stm32f2xx.h"
#include "usb_dcd.h"
#include "usb_dcd_int.h"
#include "usbd_core.h"
#include "usbd_ioreq.h"
#include "usbd_req.h"
#include <string.h>

#define LR2_USB_RX_SIZE 1024U
#define LR2_USB_TX_SIZE 4096U
#define LR2_USB_PACKET  64U

static USB_OTG_CORE_HANDLE g_usb;
static ltx_usb_mode_t g_mode;
static volatile bool g_configured, g_tx_busy, g_rx_armed, g_tx_zlp, g_hid_busy;
static uint8_t g_rx[LR2_USB_RX_SIZE], g_tx[LR2_USB_TX_SIZE];
static volatile uint16_t g_rx_head, g_rx_tail, g_tx_head, g_tx_tail;
static uint8_t g_out_packet[64], g_in_packet[64], g_hid_report[17];
static uint8_t g_line_coding[7] = { 0x00, 0xC2, 0x01, 0x00, 0, 0, 8 };
static uint8_t g_string[128], g_protocol = 1, g_idle, g_alt;
static uint8_t g_interface_status[2];

static uint8_t k_cdc_device[] = { 18, 1, 0, 2, 2, 0, 0, 64, 0xF5, 0x19, 0x40, 0x57, 0, 2, 1, 2, 3, 1 };
static uint8_t k_hid_device[] = { 18, 1, 0, 2, 0, 0, 0, 64, 0xEB, 0x03, 0x00, 0x62, 0, 2, 1, 2, 3, 1 };
static const uint8_t k_cdc_config[] = {
    9, 2,    67, 0,    2, 1, 0,    0xC0, 50, 9,    4,    0,  0, 1, 2, 2, 1,    0, 5,  0x24, 0,    0x10, 1,
    5, 0x24, 1,  0,    1, 4, 0x24, 2,    2,  5,    0x24, 6,  0, 1, 7, 5, 0x82, 3, 8,  0,    0xFF, 9,    4,
    1, 0,    2,  0x0A, 0, 0, 0,    7,    5,  0x01, 2,    64, 0, 0, 7, 5, 0x81, 2, 64, 0,    0,
};
static const uint8_t k_hid_config[] = {
    9, 2, 34,   0,    1, 1, 0, 0xC0, 50, 9, 4, 0, 0,    1, 3,  0, 0,
    0, 9, 0x21, 0x11, 1, 0, 1, 0x22, 56, 0, 7, 5, 0x81, 3, 17, 0, 2,
};
static const uint8_t k_hid_descriptor[] = {
    0x05, 0x01, 0x09, 0x05, 0xA1, 0x01, 0xA1, 0x00, 0x05, 0x09, 0x19, 0x01, 0x29, 0x08, 0x15, 0x00, 0x25, 0x01, 0x95,
    0x08, 0x75, 0x01, 0x81, 0x02, 0x05, 0x01, 0x09, 0x30, 0x09, 0x31, 0x09, 0x32, 0x09, 0x33, 0x09, 0x34, 0x09, 0x35,
    0x09, 0x36, 0x09, 0x37, 0x16, 0xDC, 0x03, 0x26, 0xDC, 0x07, 0x75, 0x10, 0x95, 0x08, 0x81, 0x02, 0xC0, 0xC0,
};
static uint8_t k_language[] = { 4, 3, 9, 4 };

static uint8_t *string_descriptor(const char *text, uint16_t *length)
{
    uint16_t n = (uint16_t)strlen(text);
    if (n > 63U) n = 63;
    *length = 2U + 2U * n;
    g_string[0] = (uint8_t)*length;
    g_string[1] = 3;
    for (uint16_t i = 0; i < n; i++) {
        g_string[2U + 2U * i] = (uint8_t)text[i];
        g_string[3U + 2U * i] = 0;
    }
    return g_string;
}

static uint8_t *device_descriptor(uint8_t speed, uint16_t *len)
{
    (void)speed;
    *len = 18;
    return g_mode == LTX_USB_MODE_VCP ? k_cdc_device : k_hid_device;
}

static uint8_t *language_descriptor(uint8_t speed, uint16_t *len)
{
    (void)speed;
    *len = sizeof(k_language);
    return k_language;
}

static uint8_t *manufacturer_descriptor(uint8_t speed, uint16_t *len)
{
    (void)speed;
    return string_descriptor("LiteTX", len);
}

static uint8_t *product_descriptor(uint8_t speed, uint16_t *len)
{
    (void)speed;
    return string_descriptor(g_mode == LTX_USB_MODE_VCP ? "LiteTX LiteRadio 2 VCP" : "LiteTX LiteRadio 2 Joystick",
                             len);
}

static uint8_t *serial_descriptor(uint8_t speed, uint16_t *len)
{
    (void)speed;
    const uint8_t *uid = (const uint8_t *)0x1FFF7A10UL;
    static const char digits[] = "0123456789ABCDEF";
    char serial[25];
    for (unsigned i = 0; i < 12; i++) {
        serial[2 * i] = digits[uid[i] >> 4];
        serial[2 * i + 1] = digits[uid[i] & 15U];
    }
    serial[24] = 0;
    return string_descriptor(serial, len);
}

static const uint8_t *config_descriptor(uint8_t speed, uint16_t *len)
{
    (void)speed;
    *len = g_mode == LTX_USB_MODE_VCP ? sizeof(k_cdc_config) : sizeof(k_hid_config);
    return g_mode == LTX_USB_MODE_VCP ? k_cdc_config : k_hid_config;
}

static uint16_t rx_room(void)
{
    return (g_rx_tail + LR2_USB_RX_SIZE - g_rx_head - 1U) % LR2_USB_RX_SIZE;
}

static void tx_kick(void)
{
    if (!g_configured || g_mode != LTX_USB_MODE_VCP || g_tx_busy) return;
    uint16_t count = 0;
    while (count < 64U && g_tx_tail != g_tx_head) {
        g_in_packet[count++] = g_tx[g_tx_tail];
        g_tx_tail = (g_tx_tail + 1U) % LR2_USB_TX_SIZE;
    }
    if (!count && !g_tx_zlp) return;
    g_tx_zlp = count == 64U;
    g_tx_busy = true;
    DCD_EP_Tx(&g_usb, 0x81, g_in_packet, count);
}

static void clear_state(void)
{
    g_configured = g_tx_busy = g_rx_armed = g_tx_zlp = g_hid_busy = false;
    g_rx_head = g_rx_tail = g_tx_head = g_tx_tail = 0;
}

static uint8_t class_init(void *device, uint8_t cfg)
{
    (void)cfg;
    clear_state();
    if (g_mode == LTX_USB_MODE_VCP) {
        DCD_EP_Open(device, 0x81, 64, USB_OTG_EP_BULK);
        DCD_EP_Open(device, 0x01, 64, USB_OTG_EP_BULK);
        DCD_EP_Open(device, 0x82, 8, USB_OTG_EP_INT);
        DCD_EP_PrepareRx(device, 0x01, g_out_packet, 64);
        g_rx_armed = true;
    } else {
        DCD_EP_Open(device, 0x81, 17, USB_OTG_EP_INT);
    }
    g_configured = true;
    return USBD_OK;
}

static uint8_t class_deinit(void *device, uint8_t cfg)
{
    (void)cfg;
    DCD_EP_Close(device, 0x81);
    if (g_mode == LTX_USB_MODE_VCP) {
        DCD_EP_Close(device, 0x01);
        DCD_EP_Close(device, 0x82);
    }
    clear_state();
    return USBD_OK;
}

static uint8_t class_setup(void *device, USB_SETUP_REQ *req)
{
    uint8_t *data = NULL;
    uint16_t length = 0;
    if ((req->bmRequest & USB_REQ_TYPE_MASK) == USB_REQ_TYPE_CLASS) {
        if (g_mode == LTX_USB_MODE_VCP && req->wIndex == 0U) {
            if (req->bRequest == 0x20 && req->wLength == 7U) {
                USBD_CtlPrepareRx(device, g_line_coding, 7);
                return USBD_OK;
            }
            if (req->bRequest == 0x21 && req->wLength == 7U) {
                data = g_line_coding;
                length = 7;
            } else if (req->bRequest == 0x22 && req->wLength == 0U) {
                return USBD_OK;
            }
        } else if (g_mode == LTX_USB_MODE_HID && req->wIndex == 0U) {
            switch (req->bRequest) {
            case 1:
                data = g_hid_report;
                length = 17;
                break;
            case 2:
                data = &g_idle;
                length = 1;
                break;
            case 3:
                data = &g_protocol;
                length = 1;
                break;
            case 10: g_idle = (uint8_t)(req->wValue >> 8); return USBD_OK;
            case 11: g_protocol = (uint8_t)req->wValue; return USBD_OK;
            default: break;
            }
        }
    } else if ((req->bmRequest & USB_REQ_TYPE_MASK) == USB_REQ_TYPE_STANDARD) {
        if (req->bRequest == USB_REQ_GET_DESCRIPTOR && g_mode == LTX_USB_MODE_HID && req->wIndex == 0U) {
            if ((req->wValue >> 8) == 0x22U) {
                data = (uint8_t *)k_hid_descriptor;
                length = sizeof(k_hid_descriptor);
            } else if ((req->wValue >> 8) == 0x21U) {
                data = (uint8_t *)&k_hid_config[18];
                length = 9;
            }
        } else if (req->bRequest == USB_REQ_GET_STATUS) {
            data = g_interface_status;
            length = 2;
        } else if (req->bRequest == USB_REQ_GET_INTERFACE) {
            data = &g_alt;
            length = 1;
        } else if (req->bRequest == USB_REQ_SET_INTERFACE && req->wValue == 0U) {
            return USBD_OK;
        }
    }
    if (data) {
        if (length > req->wLength) length = req->wLength;
        USBD_CtlSendData(device, data, length);
        return USBD_OK;
    }
    USBD_CtlError(device, req);
    return USBD_FAIL;
}

static uint8_t data_in(void *device, uint8_t endpoint)
{
    (void)device;
    if (endpoint == 1U) {
        if (g_mode == LTX_USB_MODE_VCP) {
            g_tx_busy = false;
            tx_kick();
        } else
            g_hid_busy = false;
    }
    return USBD_OK;
}

static uint8_t data_out(void *device, uint8_t endpoint)
{
    USB_OTG_CORE_HANDLE *usb = device;
    if (endpoint == 1U && g_mode == LTX_USB_MODE_VCP) {
        uint16_t count = (uint16_t)usb->dev.out_ep[1].xfer_count;
        g_rx_armed = false;
        if (count <= rx_room() && count <= 64U) {
            for (uint16_t i = 0; i < count; i++) {
                g_rx[g_rx_head] = g_out_packet[i];
                g_rx_head = (g_rx_head + 1U) % LR2_USB_RX_SIZE;
            }
        }
        if (rx_room() >= 64U) {
            DCD_EP_PrepareRx(device, 0x01, g_out_packet, 64);
            g_rx_armed = true;
        }
    }
    return USBD_OK;
}

static void no_event(void)
{
}
static void reset_event(uint8_t speed)
{
    (void)speed;
    clear_state();
}
static void disconnect_event(void)
{
    clear_state();
}

static const USBD_DEVICE k_device = {
    device_descriptor, language_descriptor, manufacturer_descriptor, product_descriptor,
    serial_descriptor, product_descriptor,  product_descriptor,
};
static const USBD_Class_cb_TypeDef k_class = {
    .Init = class_init,
    .DeInit = class_deinit,
    .Setup = class_setup,
    .DataIn = data_in,
    .DataOut = data_out,
    .GetConfigDescriptor = config_descriptor,
};
static const USBD_Usr_cb_TypeDef k_user = {
    no_event, reset_event, no_event, no_event, no_event, no_event, disconnect_event,
};

void USB_OTG_BSP_Init(USB_OTG_CORE_HANDLE *device)
{
    (void)device;
    RCC_AHB1PeriphClockCmd(RCC_AHB1Periph_GPIOA, ENABLE);
    RCC_AHB2PeriphClockCmd(RCC_AHB2Periph_OTG_FS, ENABLE);
    USB_OTG_SelectCore(device, USB_OTG_FS_CORE_ID);
    GPIO_InitTypeDef gpio;
    GPIO_StructInit(&gpio);
    gpio.GPIO_Pin = GPIO_Pin_11 | GPIO_Pin_12;
    gpio.GPIO_Mode = GPIO_Mode_AF;
    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOA, &gpio);
    GPIO_PinAFConfig(GPIOA, GPIO_PinSource11, GPIO_AF_OTG_FS);
    GPIO_PinAFConfig(GPIOA, GPIO_PinSource12, GPIO_AF_OTG_FS);
    gpio.GPIO_Pin = GPIO_Pin_9;
    gpio.GPIO_Mode = GPIO_Mode_IN;
    GPIO_Init(GPIOA, &gpio);
}

void USB_OTG_BSP_Deinit(USB_OTG_CORE_HANDLE *device)
{
    (void)device;
}
void USB_OTG_BSP_EnableInterrupt(USB_OTG_CORE_HANDLE *device)
{
    (void)device;
    NVIC_SetPriority(OTG_FS_IRQn, 10);
    NVIC_EnableIRQ(OTG_FS_IRQn);
}
void USB_OTG_BSP_DisableInterrupt(USB_OTG_CORE_HANDLE *device)
{
    (void)device;
    NVIC_DisableIRQ(OTG_FS_IRQn);
}
void USB_OTG_BSP_uDelay(const uint32_t us)
{
    lr2_delay_us(us);
}
void USB_OTG_BSP_mDelay(const uint32_t ms)
{
    lr2_delay_us(ms * 1000U);
}

void OTG_FS_IRQHandler(void)
{
    if (g_mode != LTX_USB_MODE_OFF) USBD_OTG_ISR_Handler(&g_usb);
}

void lr2_usb_set_mode(ltx_usb_mode_t mode)
{
    if (mode == g_mode) return;
    NVIC_DisableIRQ(OTG_FS_IRQn);
    if (g_mode != LTX_USB_MODE_OFF) {
        DCD_DevDisconnect(&g_usb);
        USBD_DeInit(&g_usb);
        USB_OTG_StopDevice(&g_usb);
        lr2_delay_us(20000);
    }
    clear_state();
    g_mode = mode;
    if (mode != LTX_USB_MODE_OFF) {
        memset(&g_usb, 0, sizeof(g_usb));
        USBD_Init(&g_usb, USB_OTG_FS_CORE_ID, &k_device, &k_class, &k_user);
    }
}

void lr2_usb_service(void)
{
    if (!g_configured || g_mode != LTX_USB_MODE_VCP) return;
    NVIC_DisableIRQ(OTG_FS_IRQn);
    if (!g_rx_armed && rx_room() >= 64U) {
        DCD_EP_PrepareRx(&g_usb, 0x01, g_out_packet, 64);
        g_rx_armed = true;
    }
    tx_kick();
    NVIC_EnableIRQ(OTG_FS_IRQn);
}

void lr2_usb_send(const uint8_t *data, uint16_t len)
{
    if (!g_configured || g_mode != LTX_USB_MODE_VCP || !data) return;
    uint32_t start = lr2_millis();
    for (uint16_t i = 0; i < len; i++) {
        uint16_t next = (g_tx_head + 1U) % LR2_USB_TX_SIZE;
        while (next == g_tx_tail && g_configured) {
            if (lr2_millis() - start >= 200U) return;
            lr2_idle();
        }
        if (!g_configured) return;
        g_tx[g_tx_head] = data[i];
        g_tx_head = next;
    }
    lr2_usb_service();
}

uint16_t lr2_usb_recv(uint8_t *data, uint16_t max_len)
{
    uint16_t n = 0;
    if (g_mode != LTX_USB_MODE_VCP) return 0;
    while (n < max_len && g_rx_tail != g_rx_head) {
        data[n++] = g_rx[g_rx_tail];
        g_rx_tail = (g_rx_tail + 1U) % LR2_USB_RX_SIZE;
    }
    return n;
}

void lr2_usb_hid_send(uint8_t buttons, const uint16_t channels[8])
{
    if (!g_configured || g_mode != LTX_USB_MODE_HID || g_hid_busy) return;
    NVIC_DisableIRQ(OTG_FS_IRQn);
    g_hid_report[0] = buttons;
    for (int i = 0; i < 8; i++) {
        g_hid_report[1 + i * 2] = (uint8_t)channels[i];
        g_hid_report[2 + i * 2] = (uint8_t)(channels[i] >> 8);
    }
    g_hid_busy = true;
    DCD_EP_Tx(&g_usb, 0x81, g_hid_report, sizeof(g_hid_report));
    NVIC_EnableIRQ(OTG_FS_IRQn);
}
