# LiteTX build — make [t8l|literadio2|test|webui|format|format-check|clean] (V=1 verbose, -j8 parallel)

.DEFAULT_GOAL := t8l
.PHONY: all t8l literadio2 lr2 firmware test webui format format-check clean

CORE_DIR := src/core
TARGET ?= t8l
ifeq ($(TARGET),literadio2)
  TARGET_DIR := src/targets/literadio2_stm32f205
  SDK := $(TARGET_DIR)/sdk
  MCU := -mcpu=cortex-m3 -mthumb -mfloat-abi=soft
  TARGET_DEFS := -DSTM32F2 -DSTM32F2XX -DUSE_STDPERIPH_DRIVER -DHSE_VALUE=12000000U
  LINKER_SCRIPT := $(TARGET_DIR)/stm32f205_app.ld
  SDK_SRC := $(wildcard $(SDK)/std_periph/src/*.c) $(wildcard $(SDK)/usb_otg/src/*.c) $(wildcard $(SDK)/usb_device/src/*.c)
  SDK_INC := -I$(SDK)/usb_otg/inc -I$(SDK)/usb_device/inc
else ifeq ($(TARGET),t8l)
  TARGET_DIR := src/targets/t8l_n32g435
  SDK := $(TARGET_DIR)/sdk
  MCU := -mcpu=cortex-m4 -mthumb -mfloat-abi=hard -mfpu=fpv4-sp-d16
  TARGET_DEFS := -DN32G43X -DUSE_STDPERIPH_DRIVER
  LINKER_SCRIPT := $(TARGET_DIR)/n32g435_app.ld
  SDK_SRC := $(wildcard $(SDK)/std_periph/src/*.c) $(wildcard $(SDK)/usbfs/src/*.c)
  SDK_INC := -I$(SDK)/usbfs/inc
else
  $(error Unknown target $(TARGET))
endif
OUT := build/$(TARGET)
OBJ_DIR := build/obj/$(TARGET)/$(if $(filter Windows_NT,$(OS)),windows,posix)
IMAGE := $(OUT)/litetx_$(TARGET)
APP_SRC := $(wildcard $(CORE_DIR)/*/*.c) $(wildcard $(TARGET_DIR)/*.c)
APP_OBJ := $(addprefix $(OBJ_DIR)/,$(notdir $(APP_SRC:.c=.o)))
SDK_OBJ := $(addprefix $(OBJ_DIR)/,$(notdir $(SDK_SRC:.c=.o)))
ALL_OBJ := $(APP_OBJ) $(SDK_OBJ)

vpath %.c $(patsubst %/,%,$(sort $(dir $(APP_SRC) $(SDK_SRC))))

ifeq ($(OS),Windows_NT)
  SHELL      := cmd.exe
  XPACK      := $(wildcard tools/xpack-arm-none-eabi-gcc-*/bin/arm-none-eabi-gcc.exe)
  ARM_PREFIX ?= $(subst /,\,$(if $(XPACK),$(patsubst %gcc.exe,%,$(firstword $(XPACK))),arm-none-eabi-))
  mkdir       = if not exist "$(subst /,\,$1)" mkdir "$(subst /,\,$1)"
  rmdir       = if exist "$(subst /,\,$1)" rmdir /s /q "$(subst /,\,$1)"
  RUN_TESTS   = wsl bash tests/run.sh $(T)
else
  ARM_PREFIX ?= arm-none-eabi-
  mkdir       = mkdir -p $1
  rmdir       = rm -rf $1
  RUN_TESTS   = bash tests/run.sh $(T)
endif

Q       := $(if $(filter 1,$(V)),,@)
CC      := $(ARM_PREFIX)gcc
OBJCOPY := $(ARM_PREFIX)objcopy
INC := -I$(CORE_DIR)/include -I$(TARGET_DIR) -I$(SDK)/CMSIS/core -I$(SDK)/CMSIS/device -I$(SDK)/std_periph/inc $(SDK_INC)
COMMON := $(MCU) -Os -ffunction-sections -fdata-sections $(TARGET_DEFS) $(INC) -MMD -MP
CFLAGS := $(COMMON) -std=c99 -Wall -Wextra
comma := ,
LD_RWX_FLAG := $(if $(findstring no-warn-rwx-segments,$(shell $(ARM_PREFIX)ld --help)),-Wl$(comma)--no-warn-rwx-segments)
LDFLAGS := $(MCU) -T$(LINKER_SCRIPT) -Wl,--gc-sections -Wl,--print-memory-usage $(LD_RWX_FLAG) -Wl,-Map=$(IMAGE).map -nostartfiles --specs=nano.specs

all: t8l literadio2
t8l:
	$(Q)$(MAKE) TARGET=t8l firmware
literadio2 lr2:
	$(Q)$(MAKE) TARGET=literadio2 firmware
firmware: $(IMAGE).bin $(IMAGE).hex

$(IMAGE).elf: $(ALL_OBJ) $(LINKER_SCRIPT) | $(OUT)
	@echo LINK $@
	$(Q)$(CC) $(ALL_OBJ) $(LDFLAGS) -o $@

$(IMAGE).bin: $(IMAGE).elf
	$(Q)$(OBJCOPY) -O binary $< $@
	@echo Built $@

$(IMAGE).hex: $(IMAGE).elf
	$(Q)$(OBJCOPY) -O ihex $< $@

$(SDK_OBJ): CFLAGS := $(COMMON) -std=gnu99 -w
$(OBJ_DIR)/%.o: %.c | $(OBJ_DIR)
	@echo CC   $<
	$(Q)$(CC) $(CFLAGS) -c $< -o $@

$(OBJ_DIR) $(OUT):
	@$(call mkdir,$@)

test:         ; $(RUN_TESTS)
webui:        ; cd webui && npx tsc -b && npx vite build
format:       ; python tools/format.py
format-check: ; python tools/format.py --check

clean:
	@$(call rmdir,build/obj)
	@$(call rmdir,build/t8l)
	@$(call rmdir,build/literadio2)
	@$(call rmdir,build/tests)

-include $(ALL_OBJ:.o=.d)
