"""Build the D0 application using the Sipeed Makefile."""

import argparse
import os
import platform
from pathlib import Path
import subprocess
import sys

BOARD_DIR = Path(__file__).resolve().parent
PROJECT_DIR = BOARD_DIR.parents[1]
DEPS_DIR = PROJECT_DIR / ".pio/m1s"
IMAGE = "localhost/platformio-m1s-builder"


def build(build_dir, jobs):
    make_args = ["make", "-C", "boards/m1s_dock", f"-j{jobs}", "otg"]
    if platform.system() == "Linux" and platform.machine() in ("x86_64", "amd64"):
        environment = os.environ.copy()
        environment.setdefault("BL_SDK_PATH", str(DEPS_DIR / "M1s_BL808_SDK"))
        environment.setdefault(
            "CONFIG_TOOLPREFIX", str(DEPS_DIR / "toolchain/bin/riscv64-unknown-elf-")
        )
        command = make_args + [f"BUILD_DIR_BASE={build_dir}"]
    else:
        environment = None
        image = subprocess.run(["podman", "image", "exists", IMAGE], cwd=PROJECT_DIR)
        if image.returncode == 1:
            subprocess.run(
                ["podman", "build", "--platform", "linux/amd64", "--tag", IMAGE, str(BOARD_DIR)],
                cwd=PROJECT_DIR, check=True,
            )
        else:
            image.check_returncode()

        mounts = ["-v", f"{PROJECT_DIR}:/workspace"]
        if build_dir.is_relative_to(PROJECT_DIR):
            container_build_dir = "/workspace/" + build_dir.relative_to(PROJECT_DIR).as_posix()
        else:
            mounts += ["-v", f"{build_dir}:/output"]
            container_build_dir = "/output"

        command = [
            "podman", "run", "--rm", "--platform", "linux/amd64", *mounts,
            "-w", "/workspace",
            "-e", "BL_SDK_PATH=/workspace/.pio/m1s/M1s_BL808_SDK",
            "-e", "CONFIG_TOOLPREFIX=/workspace/.pio/m1s/toolchain/bin/riscv64-unknown-elf-",
            IMAGE, *make_args, f"BUILD_DIR_BASE={container_build_dir}",
        ]

    subprocess.run(command, cwd=PROJECT_DIR, env=environment, check=True)
    firmware = build_dir / "d0fw.bin"
    if not firmware.is_file():
        raise FileNotFoundError(f"The Makefile did not generate {firmware}")
    print(f"OTG firmware: {firmware}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, default=DEPS_DIR / "build")
    parser.add_argument("--jobs", type=int, default=4)
    args = parser.parse_args()
    if args.jobs < 1:
        parser.error("--jobs must be positive")
    build_dir = args.build_dir.resolve()
    try:
        build_dir.mkdir(parents=True, exist_ok=True)
        build(build_dir, args.jobs)
    except subprocess.CalledProcessError as error:
        return error.returncode or 1
    except OSError as error:
        print(f"M1s Dock build failed: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
