#include "target_literadio2_stm32f205.h"
#include "eeprom_lr2.h"
#include "stm32f2xx.h"
#include <string.h>

#define LR2_EEPROM_ADDRESS 0xA2U
#define LR2_I2C_TIMEOUT_US 5000U

static bool g_i2c_ready;
static uint8_t g_snapshot[sizeof(ltx_storage_t)];
static bool eeprom_read(uint16_t address, uint8_t *data, uint16_t len);
static bool eeprom_write(uint16_t address, const uint8_t *data, uint16_t len);
static lr2_eeprom_t g_store = { .read = eeprom_read, .write = eeprom_write, .active_slot = 0xFF };

static void i2c_init(void)
{
    GPIO_InitTypeDef gpio;
    GPIO_StructInit(&gpio);
    gpio.GPIO_Pin = GPIO_Pin_6 | GPIO_Pin_7;
    gpio.GPIO_Mode = GPIO_Mode_AF;
    gpio.GPIO_OType = GPIO_OType_OD;
    gpio.GPIO_PuPd = GPIO_PuPd_UP;
    GPIO_Init(GPIOB, &gpio);
    GPIO_PinAFConfig(GPIOB, GPIO_PinSource6, GPIO_AF_I2C1);
    GPIO_PinAFConfig(GPIOB, GPIO_PinSource7, GPIO_AF_I2C1);
    gpio.GPIO_Pin = GPIO_Pin_9;
    gpio.GPIO_Mode = GPIO_Mode_OUT;
    gpio.GPIO_OType = GPIO_OType_PP;
    GPIO_Init(GPIOB, &gpio);
    GPIO_ResetBits(GPIOB, GPIO_Pin_9);
    I2C_DeInit(I2C1);
    I2C_InitTypeDef i2c;
    I2C_StructInit(&i2c);
    i2c.I2C_ClockSpeed = 400000;
    I2C_Init(I2C1, &i2c);
    I2C_Cmd(I2C1, ENABLE);
    g_i2c_ready = true;
}

static bool wait_sr1(uint32_t mask)
{
    uint32_t start = lr2_micros();
    while ((I2C1->SR1 & mask) != mask) {
        if ((I2C1->SR1 & (I2C_SR1_BERR | I2C_SR1_ARLO | I2C_SR1_AF | I2C_SR1_OVR)) ||
            lr2_micros() - start >= LR2_I2C_TIMEOUT_US)
            return false;
        lr2_idle();
    }
    return true;
}

static void clear_addr(void)
{
    (void)I2C1->SR1;
    (void)I2C1->SR2;
}

static bool start_write(uint16_t address)
{
    uint32_t start = lr2_micros();
    while (I2C1->SR2 & I2C_SR2_BUSY) {
        if (lr2_micros() - start >= LR2_I2C_TIMEOUT_US) return false;
        lr2_idle();
    }
    I2C_GenerateSTART(I2C1, ENABLE);
    if (!wait_sr1(I2C_SR1_SB)) return false;
    I2C_Send7bitAddress(I2C1, LR2_EEPROM_ADDRESS, I2C_Direction_Transmitter);
    if (!wait_sr1(I2C_SR1_ADDR)) return false;
    clear_addr();
    I2C_SendData(I2C1, (uint8_t)(address >> 8));
    if (!wait_sr1(I2C_SR1_TXE)) return false;
    I2C_SendData(I2C1, (uint8_t)address);
    return wait_sr1(I2C_SR1_BTF);
}

static bool i2c_fail(void)
{
    I2C_GenerateSTOP(I2C1, ENABLE);
    i2c_init();
    return false;
}

static bool read_chunk(uint16_t address, uint8_t *data, uint16_t len)
{
    if (!start_write(address)) return i2c_fail();
    I2C1->CR1 &= ~I2C_CR1_POS;
    I2C_AcknowledgeConfig(I2C1, len > 1U ? ENABLE : DISABLE);
    if (len == 2U) I2C1->CR1 |= I2C_CR1_POS;
    I2C_GenerateSTART(I2C1, ENABLE);
    if (!wait_sr1(I2C_SR1_SB)) return i2c_fail();
    I2C_Send7bitAddress(I2C1, LR2_EEPROM_ADDRESS, I2C_Direction_Receiver);
    if (!wait_sr1(I2C_SR1_ADDR)) return i2c_fail();
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    if (len == 2U) I2C_AcknowledgeConfig(I2C1, DISABLE);
    clear_addr();
    if (len == 1U) I2C_GenerateSTOP(I2C1, ENABLE);
    if (!primask) __enable_irq();
    if (len == 1U) {
        if (!wait_sr1(I2C_SR1_RXNE)) return i2c_fail();
        *data = (uint8_t)I2C1->DR;
    } else {
        while (len > 3U) {
            if (!wait_sr1(I2C_SR1_RXNE)) return i2c_fail();
            *data++ = (uint8_t)I2C1->DR;
            len--;
        }
        if (!wait_sr1(I2C_SR1_BTF)) return i2c_fail();
        if (len == 3U) {
            I2C_AcknowledgeConfig(I2C1, DISABLE);
            *data++ = (uint8_t)I2C1->DR;
            if (!wait_sr1(I2C_SR1_BTF)) return i2c_fail();
        }
        primask = __get_PRIMASK();
        __disable_irq();
        I2C_GenerateSTOP(I2C1, ENABLE);
        *data++ = (uint8_t)I2C1->DR;
        *data = (uint8_t)I2C1->DR;
        if (!primask) __enable_irq();
    }
    I2C1->CR1 &= ~I2C_CR1_POS;
    I2C_AcknowledgeConfig(I2C1, ENABLE);
    return true;
}

static bool eeprom_read(uint16_t address, uint8_t *data, uint16_t len)
{
    while (len) {
        uint16_t count = len > 64U ? 64U : len;
        if (!read_chunk(address, data, count)) return false;
        address += count;
        data += count;
        len -= count;
        lr2_idle();
    }
    return true;
}

static bool wait_ready(void)
{
    uint32_t start = lr2_micros();
    while (lr2_micros() - start < 15000U) {
        if (I2C1->SR2 & I2C_SR2_BUSY) {
            lr2_idle();
            continue;
        }
        I2C_ClearFlag(I2C1, I2C_FLAG_AF);
        I2C_GenerateSTART(I2C1, ENABLE);
        if (!wait_sr1(I2C_SR1_SB)) return i2c_fail();
        I2C_Send7bitAddress(I2C1, LR2_EEPROM_ADDRESS, I2C_Direction_Transmitter);
        bool ready = wait_sr1(I2C_SR1_ADDR);
        if (ready) clear_addr();
        I2C_GenerateSTOP(I2C1, ENABLE);
        I2C_ClearFlag(I2C1, I2C_FLAG_AF);
        if (ready) return true;
        lr2_idle();
    }
    return i2c_fail();
}

static bool eeprom_write(uint16_t address, const uint8_t *data, uint16_t len)
{
    while (len) {
        uint16_t count = 64U - (address & 63U);
        if (count > len) count = len;
        if (!start_write(address)) return i2c_fail();
        for (uint16_t i = 0; i < count; i++) {
            if (!wait_sr1(I2C_SR1_TXE)) return i2c_fail();
            I2C_SendData(I2C1, data[i]);
        }
        if (!wait_sr1(I2C_SR1_BTF)) return i2c_fail();
        I2C_GenerateSTOP(I2C1, ENABLE);
        if (!wait_ready()) return false;
        address += count;
        data += count;
        len -= count;
        lr2_idle();
    }
    return true;
}

bool lr2_storage_load(void *blob, uint32_t size)
{
    if (size != sizeof(ltx_storage_t)) return false;
    if (!g_i2c_ready) i2c_init();
    return lr2_eeprom_load(&g_store, blob, (uint16_t)size);
}

bool lr2_storage_save(const void *blob, uint32_t size)
{
    if (size != sizeof(g_snapshot)) return false;
    if (!g_i2c_ready) i2c_init();
    memcpy(g_snapshot, blob, size);
    return lr2_eeprom_save(&g_store, g_snapshot, (uint16_t)size);
}
