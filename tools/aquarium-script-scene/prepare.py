#!/usr/bin/env python3
"""Stage the M5 hand-written aquarium benchmark outside the firmware sources."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import os
import re
import shlex
from pathlib import Path
import shutil
import subprocess

from quickjs_float32 import patch_float32

tools = Path(__file__).resolve().parent
project = tools.parents[1]


def copy_quickjs(upstream, target, desktop):
    target.mkdir(exist_ok=True)
    for header in upstream.glob("*.h"):
        shutil.copyfile(header, target / header.name)
    for name in ("quickjs", "cutils", "libregexp", "libunicode", "libbf"):
        shutil.copyfile(upstream / f"{name}.c", target / f"{name}.c")
    core = target / "quickjs.c"
    source = core.read_text().replace("#define CONFIG_ATOMICS", "/* Single-task M5 benchmark. */")
    version = '#define CONFIG_VERSION "2024-01-13"\n'
    if not desktop:
        source = source.replace(
            "return malloc_usable_size((void *)ptr);",
            "return ptr ? heap_caps_get_allocated_size((void *)ptr) : 0;",
        ).replace("res = -tm.tm_gmtoff / 60;", "res = 0;")
        version = '#include <esp_heap_caps.h>\n' + version
    core.write_text(version + source)


def copy_lua(upstream, target, desktop):
    target.mkdir(exist_ok=True)
    for file in (upstream / "src").iterdir():
        if file.suffix in {".c", ".h"} and file.name not in {"lua.c", "luac.c"}:
            shutil.copyfile(file, target / file.name)
    if desktop:
        return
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


def build_guests(workspace, src, riscv_prefix, full):
    guest = tools / "guest_scene.cpp"
    scene_sources = project / "lib/AquariumScene/src"
    sources = [str(tools / ("full_scene.cpp" if full else "scene.cpp")), str(guest)]
    if full:
        sources += ["-I", str(scene_sources), str(scene_sources / "aquarium_scene.cpp")]
    dimensions = ["-DAQUARIUM_FRAME_WIDTH=240", "-DAQUARIUM_FRAME_HEIGHT=135"]
    common = ["-std=c++17", "-O3", "-fno-inline-functions", "-fno-exceptions", "-fno-rtti"]

    wasm = workspace / "scene.wasm"
    subprocess.run([
        "zig", "c++", "-target", "wasm32-wasi", "-mcpu=mvp", "-mexec-model=reactor",
        *common, *dimensions, "-Wno-nullability-completeness",
        "-Wl,--export=draw_scene,-z,stack-size=16384,--strip-all",
        *sources, "-o", str(wasm),
    ], check=True)
    embed_image(wasm, src / "wasm_scene.inc", "wasmScene")

    elf, binary = workspace / "scene-rv32im.elf", workspace / "scene-rv32im.bin"
    subprocess.run([
        riscv_prefix + "g++", "-march=rv32im", "-mabi=ilp32", *common, *dimensions,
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


def stage(workspace, quickjs, lua, rv32, riscv_prefix, full, desktop, quickjs_only, quickjs_float32):
    if not (quickjs / "VERSION").exists() or (quickjs / "VERSION").read_text().strip() != "2024-01-13":
        raise SystemExit("Use the unpacked QuickJS 2024-01-13 source.")
    if '#define LUA_VERSION_RELEASE\t"8"' not in (lua / "src/lua.h").read_text():
        raise SystemExit("Use the unpacked Lua 5.4.8 source.")
    src = workspace / "src"
    src.mkdir(parents=True, exist_ok=True)
    for name in ("m5_benchmark.cpp", "scene.cpp", "scene.h"):
        shutil.copyfile(tools / name, src / name)
    if full:
        shutil.copyfile(tools / "full_scene.cpp", src / "scene.cpp")
        scene_sources = project / "lib/AquariumScene/src"
        for name in ("aquarium_scene.cpp", "aquarium_scene.h"):
            shutil.copyfile(scene_sources / name, src / name)
    else:
        for name in ("aquarium_scene.cpp", "aquarium_scene.h"):
            (src / name).unlink(missing_ok=True)
    copy_quickjs(quickjs, src / "quickjs", desktop)
    if quickjs_float32:
        patch_float32(src / "quickjs")
    copy_lua(lua, src / "lua", desktop)
    copy_wasm3(src)
    shutil.copyfile(rv32, src / "mini-rv32ima.h")
    build_guests(workspace, src, riscv_prefix, full)
    with (src / "script_sources.inc").open("w") as header:
        for kind, name in (("javascript", "scene.js"), ("lua", "scene.lua")):
            script = (tools / ("full_" + name if full else name)).read_text()
            if ')SCENE"' in script:
                raise SystemExit(f"{name} contains the embedding delimiter")
            header.write(f'constexpr char {kind}Scene[] = R"SCENE({script})SCENE";\n')
    if desktop:
        return

    environment = "M5STICK_PLUS2_SCRIPT_SCENE_FLOAT32" if quickjs_float32 else "M5STICK_PLUS2_SCRIPT_SCENE"
    flags = ""
    if quickjs_only or quickjs_float32:
        flags += "    -DAQUARIUM_QUICKJS_ONLY\n"
    if quickjs_float32:
        flags += "    -DAQUARIUM_QUICKJS_FLOAT32\n"
    config = workspace / "platformio.ini"
    config.write_text((project / "platformio.ini").read_text() + f"\n[env:{environment}]" + """
extends = env:M5STICK_PLUS2
build_flags =
    ${env:M5STICK_PLUS2.build_flags}
    -DBOARD_HAS_PSRAM
""" + flags)
    return environment


def run_desktop(workspace):
    src, build = workspace / "src", workspace / "objects"
    build.mkdir(exist_ok=True)
    cc, cxx = os.environ.get("CC", "cc"), os.environ.get("CXX", "c++")
    c_sources = sorted(src.glob("*/*.c"))

    def compile_c(source):
        output = build / f"{source.parent.name}-{source.stem}.o"
        subprocess.run([cc, "-std=gnu11", "-O3", "-D_GNU_SOURCE", "-c", str(source), "-o", str(output)], check=True)
        return str(output)

    with ThreadPoolExecutor(max_workers=min(os.cpu_count() or 1, 8)) as executor:
        objects = list(executor.map(compile_c, c_sources))
    sdl = shlex.split(subprocess.check_output(["sdl2-config", "--cflags", "--libs"], text=True))
    binary = workspace / "aquarium-benchmark"
    subprocess.run([
        cxx, "-std=c++17", "-O3", "-ffp-contract=off", "-DAQUARIUM_DESKTOP_BENCHMARK",
        "-DAQUARIUM_FRAME_WIDTH=240", "-DAQUARIUM_FRAME_HEIGHT=135",
        *(str(source) for source in sorted(src.glob("*.cpp"))), *objects, *sdl, "-o", str(binary),
    ], check=True)
    subprocess.run([str(binary)], check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("workspace", type=Path, help="dedicated staging directory")
    parser.add_argument("--quickjs", required=True, type=Path, help="unpacked QuickJS 2024-01-13")
    parser.add_argument("--lua", required=True, type=Path, help="unpacked Lua 5.4.8")
    parser.add_argument("--rv32", required=True, type=Path, help="pinned mini-rv32ima.h")
    parser.add_argument("--riscv-prefix", default="riscv32-esp-elf-", help="RV32 compiler command prefix")
    parser.add_argument("--desktop", action="store_true", help="build and run the SDL2 desktop benchmark")
    parser.add_argument("--quickjs-only", action="store_true", help="run only the native and QuickJS paths on M5")
    parser.add_argument("--quickjs-float32", action="store_true",
                        help="run the M5 QuickJS experiment with single-precision Number arithmetic")
    parser.add_argument("--simple", action="store_true", help="build the buffer microbenchmark scene")
    parser.add_argument("--upload-port", help="upload after building")
    args = parser.parse_args()
    workspace = args.workspace.resolve()
    if args.desktop and args.upload_port:
        parser.error("--upload-port requires the M5 firmware build")
    if args.desktop and (args.quickjs_only or args.quickjs_float32):
        parser.error("the QuickJS experiment switches require a 32-bit M5 firmware build")
    environment = stage(workspace, args.quickjs, args.lua, args.rv32, args.riscv_prefix, not args.simple,
                        args.desktop, args.quickjs_only, args.quickjs_float32)
    if args.desktop:
        run_desktop(workspace)
        return
    env = dict(os.environ, PLATFORMIO_SRC_DIR=str(workspace / "src"), PLATFORMIO_BUILD_DIR=str(workspace / "build"))
    command = ["pio", "run", "-c", str(workspace / "platformio.ini"), "-e", environment]
    if args.upload_port:
        command += ["-t", "upload", "--upload-port", args.upload_port]
    subprocess.run(command, cwd=project, env=env, check=True)


if __name__ == "__main__":
    main()
