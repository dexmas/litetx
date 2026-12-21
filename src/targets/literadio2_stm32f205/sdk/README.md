This subset comes from dexmas/opentx, branch literadio2-crsf-bt,
commit 656808cc7d436dee4046b7bbd81a3da9b12edc4e.

- STM32F2xx Standard Peripheral Library V1.1.0 and its CMSIS headers.
- STM32 USB Host/Device Library V2.2.0, device core and OTG FS driver only.

Original copyright and license notices are retained in each file. The USB library
includes changes made by OpenTX. No OpenTX application or bootloader is linked.
Relative include paths were flattened to match the SDK directories in this target.
The USB interrupt debug hook is disabled, and unused OpenTX board/debug and
descriptor-header dependencies were removed.
