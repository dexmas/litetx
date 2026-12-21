# LiteRadio 2 STM32F205, Crossfire and Bluetooth

Experimental target for the modified transmitter in [dexmas/opentx, branch literadio2-crsf-bt](https://github.com/dexmas/opentx/tree/literadio2-crsf-bt), reference commit `656808cc7d436dee4046b7bbd81a3da9b12edc4e`. It is derived from that branch's `PCBX7` configuration, not the unrelated `../literadio` directory. The branch selects STM32F205xE, a 12 MHz crystal, 512 KiB flash and 128 KiB RAM. The product name alone does not identify this hardware; do not use this image for an STM32F103 LiteRadio 2 SE.

Bench checks on the modified transmitter have confirmed startup, USB VCP/configurator access, Crossfire parameter discovery, vibration, RGB feedback and software entry into STM32 ROM DFU. Battery calibration, corrected switch positions, inverter timing and power behaviour still need bench verification before flight validation.

## Build and flash layout

Run `mingw32-make -j8 literadio2` on Windows, or `make -j8 literadio2` on Linux. Outputs are in `build/literadio2/` with the name `litetx_literadio2`.

The application starts at **0x08008000**. The first 32 KiB, containing the existing OpenTX flash bootloader, are excluded from the linker region and output image. The first three vector words meet the fork bootloader's application checks (SRAM stack pointer, flash Reset and NMI vectors). The binary contains only the application; when writing it with STM32CubeProgrammer, explicitly select **0x08008000**. The HEX file carries its address. Do not use full-chip erase or write the binary to the flash base. Back up the full MCU flash and external EEPROM before the first installation. OpenTX settings are not converted to LiteTX settings.

Preserving the flash bootloader keeps the installed startup code and avoids coupling an application port to a new bootloader. The reference fork's `boot.cpp` jumps to the application unconditionally, before its USB recovery loop. However, the inspected transmitter has an older **OpenTX x7 2.2.4** bootloader (`58a02f37`, dated 2019-11-25), which enters its USB disk mode when **System is held while connecting USB**. Its installed main firmware identifies itself as OpenTX x7 2.3.14 (`04950899`). The bootloader actually installed on the transmitter determines the recovery method.

### OpenTX USB disk installation

1. Hold System while connecting USB. Confirm that `FIRMWARE.TXT` says `OpenTX Bootloader`, and that the disk exposes `FIRMWARE.BIN` (524288 bytes) and `EEPROM.BIN` (32768 bytes).
2. Copy all three files to a local backup directory and retain them for rollback. The first LiteTX startup creates its own EEPROM settings, replacing part of the OpenTX settings layout.
3. Build the application, then package it with the bootloader from this transmitter's full flash backup:

   ```sh
   python tools/pack_literadio2.py --backup path/to/backup/FIRMWARE.BIN --application build/literadio2/litetx_literadio2.bin --output build/literadio2/opentx-usb/FIRMWARE.BIN
   ```

4. Overwrite the existing `FIRMWARE.BIN` on the OpenTX USB disk with this packaged file. Wait for copying to finish, safely eject the disk, and disconnect USB. Do not format the disk or replace `EEPROM.BIN` during installation.
5. Start the radio normally and verify the hardware on the bench. To return to OpenTX, enter the same USB bootloader mode and restore the original `FIRMWARE.BIN` and `EEPROM.BIN` before restarting.

The package is exactly 512 KiB: the original 32 KiB bootloader, the new application at offset 0x8000, and unused space filled with 0xFF. The OpenTX USB writer maps the file to the full flash address range and protects the first 32 KiB. The application-only `.bin` has no prefix and must not be copied directly over the disk's `FIRMWARE.BIN`. The `.hex` is for a programmer, not this virtual disk. Pack again after rebuilding the application, using the original backup from the same radio.

### Programmer installation

USB `Enter STM32 DFU` uses the STM32 system ROM after a software reset and requires a working LiteTX application; the flash bootloader remains intact. This transition has been verified on the inspected transmitter. ROM USB DFU support depends on the STM32F2 silicon revision, so it must be checked on other boards. SWD is another programming and recovery route. The T8L flasher uses its factory loader protocol and cannot flash this target.

## Wiring

| Function | Pins and configuration |
| --- | --- |
| Power latch / button | PD0 high / PD1 active low |
| Crossfire | USART2 PD5 TX, PD6 RX, 400000 baud, 8N1 |
| Bidirectional inverter | PD4 low during TX, high during RX |
| Module power | PD8 high; verify this powers the installed module |
| Bluetooth telemetry | USART3 PB10 TX, PB11 RX, 57600 baud, 8N1; receive disabled |
| Right horizontal / vertical | ADC PA1 / PA0 inverted |
| Left vertical / horizontal | ADC PA2 / PA3 inverted |
| Battery | ADC PC0, fork PCBX7 conversion including its 200 mV offset |
| SA | PE14 active low, two positions; OpenTX X7 SF |
| SB | PE7 low-position contact, PE13 high-position contact, three positions; OpenTX X7 SA |
| SC | PE15 low-position contact, PA5 high-position contact, three positions; OpenTX X7 SB |
| SD | PD14 active low, two positions; OpenTX X7 SH |
| Programmable M / System | PC1 and PE3 both active low, the installed bootloader's horizontal-trim pair |
| RGB LED | PC5 red, PC4 green, PB1 blue, active high |
| Haptic motor | PB8, TIM10 channel 1, active-high 100 Hz PWM; notification strength sets duty cycle |
| EEPROM | I2C1 PB6 SCL, PB7 SDA, PB9 write protect low; 7-bit address 0x51, 400 kHz, 64-byte pages |
| USB | OTG FS PA11/PA12, VBUS PA9 |

The fork retains generic X7 switch names, which differ from the physical LiteRadio labels. Both models in the original EEPROM backup use input sources 89, 90, 93 and 94: X7 SA, SB, SF and SH in that build's source enumeration. LiteTX maps them to physical SB, SC, SA and SD respectively. Three-position contacts are active low, with both high in the middle. The earlier experimental build incorrectly used X7 SA/SB/SC/SD as physical SA/SB/SC/SD. No potentiometer, physical trims or charging-status input is advertised. Software trim settings remain available.

The installed bootloader identifies commit `58a02f37c9243764edda7e14e8eda86031c54230`. Its [open source entry check](https://github.com/opentx/opentx/blob/58a02f37c9243764edda7e14e8eda86031c54230/radio/src/targets/common/arm/stm32/bootloader/boot.cpp#L229) compares `readTrims()` with `BOOTLOADER_KEYS` (`0x42`). The [X7 pin definitions](https://github.com/opentx/opentx/blob/58a02f37c9243764edda7e14e8eda86031c54230/radio/src/targets/taranis/hal.h#L127) and [trim decoding](https://github.com/opentx/opentx/blob/58a02f37c9243764edda7e14e8eda86031c54230/radio/src/targets/taranis/keys_driver.cpp#L81) map these bits to PC1 and PE3 low. The saved binary independently confirms the same check at `0x08006066`, calling `readTrims` at `0x08004894`; holding System is observed to enter this loader. PD7/PD3 are generic X7 Menu/Page inputs and are not used as LiteTX M on this board.

LiteRadio 2 advertises `LTX_HW_USB_VCP_DEFAULT` (feature bit 0x80) and starts in VCP mode without a held service button. This avoids the OpenTX bootloader intercepting System before LiteTX starts. System held during the application power-on countdown selects HID instead; press it after beginning power-on, so the flash bootloader has already handed off. The T8L retains HID by default and M for VCP.

## Protocol and storage

CRSF frames are queued, with the latest RC frame replacing older pending RC frames. Management frames and RC frames alternate when both are pending. Transmission waits for the receive line to become idle, respects the RC period with a 3.2 ms minimum, and switches the inverter to RX only on USART transmission complete, after the last stop bit. The UART itself remains uninverted; inversion is handled by the installed circuit. Telemetry reception, module parameters and bind use CRSF. ELRS Wi-Fi, flashing passthrough and automatic module power-off on failed parameter discovery are disabled for this board.

Bluetooth mirrors complete incoming CRSF frames after CRC validation, without blocking RF processing. Entire frames may be dropped if Bluetooth cannot keep up. Bluetooth commands and AT configuration are not implemented, and no Bluetooth enable pin is driven.

Settings use two 8 KiB journal slots in the external EEPROM. Each contains a generation counter and CRC. A save writes and verifies the inactive payload, then commits its header last; loading falls back to the older valid slot. This protects the last valid LiteTX save against an interrupted write, but the first save overwrites part of the previous OpenTX EEPROM layout. A snapshot keeps a save coherent while input scanning and RF processing continue during EEPROM waits.

The shared core uses optional logical controls and board capabilities rather than STM32 pins. `MSP2_LTX_HARDWARE` (`0x4C15`) returns 14 bytes: version, feature flags, switch mask, two-position mask, three-position mask, feedback flags, empty/full battery millivolts (LE16), CRSF baud (LE32). Feedback flag bit 0 identifies haptic output; bit 1 indicates that the first three status LED bytes are actual red, green and blue on/off states. The formerly reserved feedback byte remains zero on older firmware. Board ID is `LR2 ` in standard board info. Missing capability commands fall back to the T8L profile in the configurator, preserving compatibility with older firmware.

The existing feedback scheduler retains notification durations and repeat counts. This target drives the motor instead of DAC audio, ignores tone frequency, and uses the stored volume value as motor duty cycle. RGB output prioritizes low-battery double flashes, startup warnings, lost-link magenta flashes and Finder over the selected battery/signal/model display. Model flashes have a pause even for model 10. Battery calibration uses the existing per-radio `vbat_scale_mv` multiplier (500..2000 per mille) and does not change the settings layout.

## Bench bring-up

1. Save the original flash and EEPROM, and check that the original recovery path works.
2. Flash only the application. Start with USB power and the RF module disconnected. Check USB HID and VCP, buttons, RGB, haptic pulses and power shutdown.
3. Check all stick directions, end points and switch states, then calibrate sticks and battery against a meter. The modified transmitter uses a 2S battery: the charge display spans 6.8–8.4 V and the default warning is 7.0 V. Existing saved alarm settings are retained; change a previously saved 3.5 V threshold to 7000 mV in the configurator.
4. Verify EEPROM save, reboot and interrupted-save recovery on the board.
5. With an oscilloscope or logic analyser, verify PD4 polarity, 400000 baud timing, the final stop bit before RX turnaround, module power and telemetry reception. Connect the Crossfire antenna before powering the module.
6. Check binding, module parameters, RC output, failsafe, Bluetooth telemetry, ROM DFU and recovery before considering flight tests.
