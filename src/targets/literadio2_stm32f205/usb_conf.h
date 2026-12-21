#ifndef LR2_USB_CONF_H
#define LR2_USB_CONF_H

#include "stm32f2xx.h"

#define USE_USB_OTG_FS
#define USB_OTG_FS_CORE
#define USE_DEVICE_MODE
#define VBUS_SENSING_ENABLED
#define RX_FIFO_FS_SIZE  128
#define TX0_FIFO_FS_SIZE 64
#define TX1_FIFO_FS_SIZE 96
#define TX2_FIFO_FS_SIZE 16
#define TX3_FIFO_FS_SIZE 16
#define __ALIGN_BEGIN
#define __ALIGN_END __attribute__((aligned(4)))
#define __packed    __attribute__((packed))

#endif
