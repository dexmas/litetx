#!/usr/bin/env python3
"""Build a full-flash LiteRadio 2 image for the OpenTX USB FIRMWARE.BIN drive."""

import argparse
import hashlib
import struct
from pathlib import Path

FLASH_BASE = 0x08000000
FLASH_SIZE = 512 * 1024
APP_OFFSET = 32 * 1024
RAM_BASE = 0x20000000
RAM_END = RAM_BASE + 128 * 1024


def check_vectors(data, address, label):
    if len(data) < 12:
        raise ValueError(f"{label}: missing vector table")
    stack, reset, nmi = struct.unpack_from("<III", data)
    if not RAM_BASE < stack <= RAM_END or stack & 7:
        raise ValueError(f"{label}: invalid stack pointer")
    for vector in (reset, nmi):
        if not vector & 1 or not address <= (vector & ~1) < address + len(data):
            raise ValueError(f"{label}: vector outside the expected flash region")


def package_image(backup, application):
    if len(backup) != FLASH_SIZE:
        raise ValueError("backup must be a complete 512 KiB FIRMWARE.BIN")
    if not 12 <= len(application) <= FLASH_SIZE - APP_OFFSET:
        raise ValueError("application must fit after the 32 KiB bootloader")
    check_vectors(backup[:APP_OFFSET], FLASH_BASE, "bootloader")
    if b"BOOT" not in backup[:1024]:
        raise ValueError("backup does not contain the OpenTX bootloader marker")
    check_vectors(backup[APP_OFFSET:], FLASH_BASE + APP_OFFSET, "old application")
    check_vectors(application, FLASH_BASE + APP_OFFSET, "new application")
    image = bytearray(b"\xff" * FLASH_SIZE)
    image[:APP_OFFSET] = backup[:APP_OFFSET]
    image[APP_OFFSET:APP_OFFSET + len(application)] = application
    return bytes(image)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--backup", required=True, type=Path, help="full FIRMWARE.BIN copied from this radio")
    parser.add_argument("--application", required=True, type=Path, help="application-only litetx_literadio2.bin")
    parser.add_argument("--output", required=True, type=Path, help="local output file; do not select the radio drive")
    args = parser.parse_args()
    try:
        if args.output.resolve() in (args.backup.resolve(), args.application.resolve()):
            raise ValueError("output must not overwrite an input file")
        image = package_image(args.backup.read_bytes(), args.application.read_bytes())
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_bytes(image)
    except (OSError, ValueError) as error:
        parser.error(str(error))
    print(f"Created {args.output} ({len(image)} bytes); original bootloader preserved")
    print(f"SHA256 {hashlib.sha256(image).hexdigest()}")


if __name__ == "__main__":
    main()
