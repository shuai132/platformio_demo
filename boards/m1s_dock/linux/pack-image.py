#!/usr/bin/env python3
"""Add the LCD kernel and aquarium to the official M1s Dock Linux Demo payload."""

import argparse
from pathlib import Path
import shlex
import shutil
import struct
import subprocess
import tempfile


FLASH_ADDRESS = 0xD2000
DEMO_FLASH_END = 0x800000
DTB_LIMIT = 0x10000
KERNEL_OFFSET = 0x20000
ROOT_OFFSET = 0x480000
ROOT_PARTITION_SIZE = 0x280000
LZ4_MAGIC = bytes.fromhex("04224d18")
FDT_MAGIC = bytes.fromhex("d00dfeed")
PSEUDO_DATA = b"#\n# START OF DATA - DO NOT MODIFY\n#\n"


def squashfs_size(image, offset):
    if image[offset:offset + 4] != b"hsqs":
        raise ValueError("Expected a SquashFS root filesystem")
    size = struct.unpack_from("<Q", image, offset + 40)[0]
    if not 96 <= size <= len(image) - offset:
        raise ValueError("Invalid SquashFS size")
    return size


def pack_rootfs(demo_root, aquarium, workspace):
    original = workspace / "demo.squashfs"
    original.write_bytes(demo_root)
    inittab = subprocess.check_output(["unsquashfs", "-cat", str(original), "etc/inittab"])
    original_init = b"::sysinit:/etc/init.d/rcS\n"
    if inittab.count(original_init) != 1:
        raise ValueError("Expected the official Demo's BusyBox inittab")
    init_file = workspace / "inittab"
    init_file.write_bytes(inittab.replace(
        original_init, b"::sysinit:/aquarium-start sysinit\n::once:/aquarium-start\n",
    ))

    pseudo = workspace / "rootfs.pseudo"
    subprocess.run(["unsquashfs", "-pf", str(pseudo), str(original)], check=True)
    records, separator, payload = pseudo.read_bytes().partition(PSEUDO_DATA)
    entries = records.splitlines(keepends=True)
    if not separator or sum(entry.startswith(b"etc/inittab ") for entry in entries) != 1:
        raise ValueError("The Demo root filesystem must contain one etc/inittab")
    pseudo.write_bytes(b"".join(entry for entry in entries if not entry.startswith(b"etc/inittab "))
                       + separator + payload)

    additions = workspace / "additions"
    additions.mkdir()
    for source, name in ((aquarium, "aquarium"), (Path(__file__).with_name("boot.sh"), "aquarium-start")):
        dest = additions / name
        shutil.copyfile(source, dest)
        dest.chmod(0o755)

    root = workspace / "rootfs.squashfs"
    subprocess.run(
        ["mksquashfs", str(additions), str(root), "-noappend", "-comp", "gzip", "-all-root",
         "-pseudo-override", "-processors", "2", "-pf", str(pseudo),
         "-p", f"etc/inittab f 644 0 0 cat {shlex.quote(str(init_file))}"],
        check=True,
    )
    return root.read_bytes()


def pack(demo, dtb, kernel, aquarium):
    if (len(demo) != DEMO_FLASH_END - FLASH_ADDRESS
            or demo[:4] != FDT_MAGIC
            or demo[KERNEL_OFFSET:KERNEL_OFFSET + 4] != LZ4_MAGIC
            or demo[KERNEL_OFFSET - 8:KERNEL_OFFSET - 4] != struct.pack("<I", 0x50000000)):
        raise ValueError("Expected the official M1s Dock Demo payload at 0xD2000")
    if not dtb.startswith(FDT_MAGIC) or len(dtb) > DTB_LIMIT:
        raise ValueError("The device tree must be a DTB of at most 64 KiB")
    if not kernel.startswith(LZ4_MAGIC) or len(kernel) > ROOT_OFFSET - KERNEL_OFFSET:
        raise ValueError("The kernel must be an LZ4 frame that fits before the root filesystem")

    root_size = squashfs_size(demo, ROOT_OFFSET)
    with tempfile.TemporaryDirectory() as directory:
        root_image = pack_rootfs(demo[ROOT_OFFSET:ROOT_OFFSET + root_size], aquarium, Path(directory))
    if len(root_image) > ROOT_PARTITION_SIZE:
        raise ValueError("The root filesystem with the aquarium exceeds the Demo MTD partition")

    image = bytearray(demo)
    image[:DTB_LIMIT] = dtb.ljust(DTB_LIMIT, b"\xff")
    struct.pack_into("<I", image, KERNEL_OFFSET - 4, len(kernel))
    image[KERNEL_OFFSET:ROOT_OFFSET] = kernel.ljust(ROOT_OFFSET - KERNEL_OFFSET, b"\xff")
    image[ROOT_OFFSET:] = root_image.ljust(len(image) - ROOT_OFFSET, b"\xff")
    return image


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for argument in ("demo", "dtb", "kernel", "aquarium", "output"):
        parser.add_argument(argument, type=Path)
    args = parser.parse_args()
    try:
        image = pack(args.demo.read_bytes(), args.dtb.read_bytes(), args.kernel.read_bytes(), args.aquarium)
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"{error}\n")
    args.output.write_bytes(image)


if __name__ == "__main__":
    main()
