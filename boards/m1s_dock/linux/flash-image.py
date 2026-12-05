#!/usr/bin/env python3
"""Flash an M1s Dock Linux image over UART and reset the BL808."""

import argparse
from configparser import ConfigParser
from pathlib import Path
import struct
import tempfile

import bflb_iot_tool
from bflb_iot_tool.libs.bflb_eflash_loader import BflbEflashLoader
from bflb_iot_tool.libs.bflb_utils import eflash_loader_parser_init


def image_parts(image, part):
    base = 0xD2000
    kernel = 0x20000
    rootfs = 0x480000
    if (len(image) != 0x800000 - base or image[:4] != bytes.fromhex("d00dfeed")
            or image[kernel:kernel + 4] != bytes.fromhex("04224d18")
            or image[rootfs:rootfs + 4] != b"hsqs"):
        raise ValueError("Expected a packed M1s Dock Linux image")

    dtb_size = struct.unpack_from(">I", image, 4)[0]
    kernel_size = struct.unpack_from("<I", image, kernel - 4)[0]
    rootfs_size = struct.unpack_from("<Q", image, rootfs + 40)[0]
    if not (40 <= dtb_size <= 0x10000 and 4 < kernel_size <= rootfs - kernel
            and 96 <= rootfs_size <= 0x280000):
        raise ValueError("Invalid partition size in M1s Dock Linux image")

    def sectors(offset, size):
        return image[offset:offset + ((size + 4095) & ~4095)]

    if part == "dtb":
        return [(base, sectors(0, dtb_size))]
    parts = []
    if part in ("all", "rootfs"):
        parts.append((base + rootfs, sectors(rootfs, rootfs_size)))
    if part in ("all", "kernel"):
        parts.append((base, sectors(0, kernel + kernel_size)))
    return parts


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path)
    parser.add_argument("port", help="BL808 UART download port")
    parser.add_argument("--part", choices=("all", "kernel", "rootfs", "dtb"), default="all")
    args = parser.parse_args()
    try:
        parts = image_parts(args.image.read_bytes(), args.part)
    except (OSError, ValueError) as error:
        parser.error(str(error))

    loader_dir = Path(bflb_iot_tool.__file__).parent / "chips/bl808/eflash_loader"
    cfg = ConfigParser()
    with (loader_dir / "eflash_loader_cfg.conf").open() as stream:
        cfg.read_file(stream)
    cfg["LOAD_CFG"].update(device=args.port, speed_uart_load="230400", erase="1",
                           verify="0", tx_size="1032", cpu_reset_after_load="true")
    cfg["EFUSE_CFG"]["burn_en"] = "false"
    with tempfile.TemporaryDirectory() as directory:
        files = []
        for address, data in parts:
            path = Path(directory) / f"{address:x}.bin"
            path.write_bytes(data)
            files.append(str(path))
        cfg["FLASH_CFG"].update(file=" ".join(files), decompress_write="false",
                                address=" ".join(f"{address:x}" for address, _ in parts))
        config_path = Path(directory) / "flash.ini"
        with config_path.open("w") as stream:
            cfg.write(stream)
        options = eflash_loader_parser_init().parse_args(
            ["--chipname=bl808", "--write", "--flash", "-p", args.port])
        ok = BflbEflashLoader("bl808", "bl808").efuse_flash_loader(
            options, str(config_path), str(loader_dir / "eflash_loader_auto.bin"))
        return 0 if ok is True else 1


if __name__ == "__main__":
    raise SystemExit(main())
