#!/usr/bin/env python3
"""Stage the M5 hand-written aquarium benchmark outside the firmware sources."""

import argparse
import os
import re
from pathlib import Path
import shutil
import subprocess

tools = Path(__file__).resolve().parent
project = tools.parents[1]


def copy_quickjs(upstream, target):
    target.mkdir(exist_ok=True)
    for header in upstream.glob("*.h"):
        shutil.copyfile(header, target / header.name)
    for name in ("quickjs", "cutils", "libregexp", "libunicode", "libbf"):
        shutil.copyfile(upstream / f"{name}.c", target / f"{name}.c")
    core = target / "quickjs.c"
    source = core.read_text().replace("#define CONFIG_ATOMICS", "/* Single-task M5 benchmark. */")
    source = source.replace(
        "return malloc_usable_size((void *)ptr);",
        "return ptr ? heap_caps_get_allocated_size((void *)ptr) : 0;",
    ).replace("res = -tm.tm_gmtoff / 60;", "res = 0;")
    core.write_text('#include <esp_heap_caps.h>\n#define CONFIG_VERSION "2024-01-13"\n' + source)


def copy_lua(upstream, target):
    target.mkdir(exist_ok=True)
    for file in (upstream / "src").iterdir():
        if file.suffix in {".c", ".h"} and file.name not in {"lua.c", "luac.c"}:
            shutil.copyfile(file, target / file.name)
    config = target / "luaconf.h"
    source = config.read_text().replace("#if defined(LLONG_MAX)", "#if defined(__LONG_LONG_MAX__)")
    source = source.replace("\t\tLLONG_MAX", "\t\t__LONG_LONG_MAX__")
    source = source.replace("\t\tLLONG_MIN", "\t\t(-__LONG_LONG_MAX__ - 1LL)")
    source = source.replace("\t\tULLONG_MAX", "\t\t(2ULL * __LONG_LONG_MAX__ + 1ULL)")
    config.write_text(source)


def embed_image(binary, header, name, prefix=""):
    data = binary.read_bytes()
    with header.open("w") as output:
        output.write(prefix + f"constexpr unsigned char {name}[] = {{\n")
        for offset in range(0, len(data), 16):
            line = ", ".join(f"0x{byte:02x}" for byte in data[offset:offset + 16])
            output.write(f"    {line},\n")
        output.write("};\n")


def build_guests(workspace, src, riscv_prefix):
    sources = [str(tools / name) for name in ("scene.cpp", "guest_scene.cpp")]
    common = ["-std=c++17", "-O3", "-fno-inline-functions", "-fno-exceptions", "-fno-rtti"]

    wasm = workspace / "scene.wasm"
    subprocess.run([
        "zig", "c++", "-target", "wasm32-wasi", "-mcpu=mvp", "-mexec-model=reactor",
        *common, "-Wl,--export=draw_scene,-z,stack-size=16384,--strip-all",
        *sources, "-o", str(wasm),
    ], check=True)
    embed_image(wasm, src / "wasm_scene.inc", "wasmScene")

    elf, binary = workspace / "scene-rv32im.elf", workspace / "scene-rv32im.bin"
    subprocess.run([
        riscv_prefix + "g++", "-march=rv32im", "-mabi=ilp32", *common,
        "-mno-relax", "-msmall-data-limit=0", "-ffunction-sections", "-fdata-sections",
        "-nostartfiles", "-nostdlib", f"-Wl,--gc-sections,--no-relax,-T,{tools / 'guest.ld'}",
        *sources, "-Wl,--start-group", "-lm", "-lc", "-lgcc", "-Wl,--end-group",
        "-o", str(elf),
    ], check=True)
    subprocess.run([riscv_prefix + "objcopy", "-O", "binary", str(elf), str(binary)], check=True)
    elf_info = subprocess.check_output([riscv_prefix + "readelf", "-h", "-l", str(elf)], text=True)
    entry = re.search(r"Entry point address:\s*(0x[\da-f]+)", elf_info)
    loads = re.findall(r"^\s*LOAD\s+0x[\da-f]+\s+(0x[\da-f]+)\s+(?:0x[\da-f]+\s+){2}(0x[\da-f]+)",
                       elf_info, re.M)
    if not entry or not loads or int(loads[0][0], 16) != 0x80000000:
        raise SystemExit("Unexpected RV32 guest ELF layout")
    end = max(int(address, 16) + int(size, 16) for address, size in loads)
    embed_image(binary, src / "rv32_scene.inc", "rv32Scene",
                f"constexpr uint32_t rv32Entry = {entry[1]};\n"
                f"constexpr uint32_t rv32MemoryEnd = {end:#x};\n")


def copy_wasm3(src):
    tools_dir = tools.parent / "aquarium-wasm"
    prepared = project / ".pio/libdeps/M5STICK_PLUS2_WASM/Wasm3/src"
    if not prepared.is_dir() or '#include "wasm3_dispatch.h"' not in (prepared / "m3_exec_defs.h").read_text():
        raise SystemExit("Run pio run -e M5STICK_PLUS2_WASM to prepare the project's wasm3 dependency.")
    target = src / "wasm3"
    shutil.copytree(prepared, target, dirs_exist_ok=True)
    shutil.copyfile(tools_dir / "wasm3_dispatch.h", target / "wasm3_dispatch.h")


def stage(workspace, quickjs, lua, rv32, riscv_prefix):
    if not (quickjs / "VERSION").exists() or (quickjs / "VERSION").read_text().strip() != "2024-01-13":
        raise SystemExit("Use the unpacked QuickJS 2024-01-13 source.")
    if '#define LUA_VERSION_RELEASE\t"8"' not in (lua / "src/lua.h").read_text():
        raise SystemExit("Use the unpacked Lua 5.4.8 source.")
    src = workspace / "src"
    src.mkdir(parents=True, exist_ok=True)
    for name in ("m5_benchmark.cpp", "scene.cpp", "scene.h"):
        shutil.copyfile(tools / name, src / name)
    copy_quickjs(quickjs, src / "quickjs")
    copy_lua(lua, src / "lua")
    copy_wasm3(src)
    shutil.copyfile(rv32, src / "mini-rv32ima.h")
    build_guests(workspace, src, riscv_prefix)
    with (src / "script_sources.inc").open("w") as header:
        for kind, name in (("javascript", "scene.js"), ("lua", "scene.lua")):
            script = (tools / name).read_text()
            if ')SCENE"' in script:
                raise SystemExit(f"{name} contains the embedding delimiter")
            header.write(f'constexpr char {kind}Scene[] = R"SCENE({script})SCENE";\n')
    config = workspace / "platformio.ini"
    config.write_text((project / "platformio.ini").read_text() + """
[env:M5STICK_PLUS2_SCRIPT_SCENE]
extends = env:M5STICK_PLUS2
build_flags =
    ${env:M5STICK_PLUS2.build_flags}
    -DBOARD_HAS_PSRAM
""")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("workspace", type=Path, help="dedicated staging directory")
    parser.add_argument("--quickjs", required=True, type=Path, help="unpacked QuickJS 2024-01-13")
    parser.add_argument("--lua", required=True, type=Path, help="unpacked Lua 5.4.8")
    parser.add_argument("--rv32", required=True, type=Path, help="pinned mini-rv32ima.h")
    parser.add_argument("--riscv-prefix", default="riscv32-esp-elf-", help="RV32 compiler command prefix")
    parser.add_argument("--upload-port", help="upload after building")
    args = parser.parse_args()
    workspace = args.workspace.resolve()
    stage(workspace, args.quickjs, args.lua, args.rv32, args.riscv_prefix)
    env = dict(os.environ, PLATFORMIO_SRC_DIR=str(workspace / "src"), PLATFORMIO_BUILD_DIR=str(workspace / "build"))
    command = ["pio", "run", "-c", str(workspace / "platformio.ini"), "-e", "M5STICK_PLUS2_SCRIPT_SCENE"]
    if args.upload_port:
        command += ["-t", "upload", "--upload-port", args.upload_port]
    subprocess.run(command, cwd=project, env=env, check=True)


if __name__ == "__main__":
    main()
