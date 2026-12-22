# Modified LiteRadio 2

LiteTX includes an experimental build for the STM32F205 LiteRadio 2 with the Crossfire and Bluetooth modifications documented in [dexmas's OpenTX fork](https://github.com/dexmas/opentx/tree/literadio2-crsf-bt). Bench checks have confirmed startup, the configurator connection, Crossfire parameters, vibration, RGB feedback and entry into STM32 DFU. The corrected switch mapping still needs a bench check, and flight validation is pending. It is not a general build for every LiteRadio 2 SE; boards with a different processor require a different build.

## Installation

Build the `literadio2` target using the instructions in the project README. Its firmware file is `litetx_literadio2.hex`. Before installing it, save a full backup of the existing firmware and OpenTX settings, and verify that the existing recovery method works.

The inspected transmitter has an OpenTX 2.2.4 bootloader. Hold **System** while connecting USB to open its small USB disk. Check that `FIRMWARE.TXT` identifies **OpenTX Bootloader** and the disk contains `FIRMWARE.BIN` and `EEPROM.BIN`.

1. Copy all three files to a backup folder on your computer. Keep this backup: the first LiteTX startup replaces part of the OpenTX settings.
2. Prepare the full USB installation image from that backup and the new LiteTX build, using the [target packaging instructions](https://github.com/jersoncarin/litetx/blob/main/src/targets/literadio2_stm32f205/README.md#opentx-usb-disk-installation).
3. Copy the packaged **FIRMWARE.BIN** over the existing file of the same name on the transmitter's USB disk. Wait for copying to finish, safely eject it, and disconnect USB. Do not format the disk or replace the EEPROM file during installation.
4. Start the transmitter normally and check its controls on the bench. To return to OpenTX, enter the same USB mode and restore both original BIN files before restarting.

Use the packaged file specifically prepared for this USB disk. The ordinary LiteTX BIN and HEX files cannot be copied to it directly. Recreate the package after each new LiteTX build, keeping the original backup from the same transmitter.

STM32CubeProgrammer with the application-only HEX file is an alternative for boards with access to a programmer or compatible STM32 DFU mode. Keep the existing bootloader and avoid full-chip erase. The browser's **T8L Firmware Flasher** cannot flash this board. **Enter STM32 DFU** in System prepares the transmitter for STM32CubeProgrammer; it does not open the T8L flasher.

OpenTX models and calibration are not imported. LiteTX creates its own settings in the transmitter's memory. Keep the OpenTX backup if you want to return to it.

## Controls and first setup

The target provides four sticks axes and four switches. SA and SD are treated as two-position switches; SB and SC are three-position switches. Default switch channels are CH5 SA, CH6 SB, CH7 SC and CH8 SD. There is no potentiometer or fifth switch. Physical trim buttons are not used; trim values can still be set in the configurator.

The switch mapping has been corrected since the first experimental builds. After updating, check each physical switch against its name on the Channels page. In **Switches → Physical Switches**, select **3-POS** for SB and SC to retain their centre positions. Saved models and channel assignments are kept, so a custom model may use different channels from the defaults. Check any mixes and switch conditions that relied on the earlier mapping.

The physical **System** button acts as LiteTX's programmable **M** button once LiteTX is running. Start the radio normally, without holding System, for the USB connection to the configurator. Open the configurator in Chrome or Edge, click **Connect**, and select the transmitter's COM port. Check the Channels page before enabling RF.

Holding System at initial power-up opens the existing OpenTX bootloader. To select USB joystick mode instead, begin switching on with Power alone, then press and hold System during the power-on countdown until startup completes. This allows the bootloader to launch LiteTX before the alternate USB mode is selected.

Calibrate all four stick axes and check their directions and full travel. Check every switch position. This modified transmitter uses a two-cell (2S) battery. The charge display spans 6.8–8.4 V, with a default warning below 7.0 V. Use **System → Sticks & Calibration → Battery Calibration** to enter a multimeter reading in volts, click **Apply Calibration**, then **Save changes**. Keep the radio in the same power and RF state while measuring. The correction belongs to this individual transmitter and is kept in its settings.

Firmware updates keep saved alarm settings. If you used the earlier experimental build with a 3.5 V warning, change **Low Battery** to **7000 mV** in Warning Alarm after updating.

## Vibration and the RGB indicator

This radio uses a vibration motor for notifications. **System → Vibration** enables or mutes it and adjusts strength. Existing button notifications, alarms, calibration feedback and Finder use vibration pulses. Special Functions offer **Vibrate**, and the button action is called **Mute Vibration**. The header shows the reason for the last vibration.

The single RGB light in the button replaces the T8L's LED bar. Its live colour is also shown in the configurator header. Select the normal display under **Switches → Buttons & LEDs → RGB Indicator**:

| State | Light |
| --- | --- |
| Battery level | Red below 25%, yellow at 25–49%, green at 50–74%, cyan at 75–100% |
| Signal strength | Red, yellow, green and cyan as the level rises |
| RF off in Signal Strength mode | Steady blue |
| Waiting for a receiver in Signal Strength mode | Blinking yellow |
| Active Model mode | Blue flashes matching the model number, followed by a pause |
| Calibration | Blinking yellow |
| Startup warning | Blinking red |
| Low battery | Two short red flashes, repeated |
| An established receiver link is lost | Blinking magenta |
| Finder | Green pulses |

Warnings override the selected normal display. Vibration alarms remain available independently of the selected light mode. The power button follows the shared LiteTX button settings.

## Crossfire and Bluetooth

Crossfire uses the installed inverter and the connections from the custom OpenTX fork. The configurator reads CRSF module parameters and telemetry. Binding is sent as a CRSF command. ELRS Wi-Fi and ELRS flashing passthrough are hidden on this board. The finder uses received link quality; its usefulness depends on the receiver and available telemetry.

Bluetooth sends received CRSF telemetry at 57600 baud to the installed Bluetooth module. It mirrors valid telemetry frames only. It does not accept control commands or configure Bluetooth pairing. Frames can be skipped when Bluetooth cannot keep up.

## Before flight

First check USB, power, vibration, the RGB light, sticks and switches without the RF module connected. Then verify saving and rebooting. Connect the Crossfire antenna before powering the module, and check binding, telemetry, channel directions, RF shutdown and receiver failsafe on the bench. The board's power and inverter timing still need further hardware validation.

The other guides describe the shared mixer and settings. Their T8L-specific flashing, charging display, LED bar and ELRS instructions apply to the T8L. Use this page for the modified LiteRadio's differences.
