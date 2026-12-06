"""Build the experimental M5 renderer into the PlatformIO build directory."""
from pathlib import Path
import shutil
import subprocess

Import("env")

project = Path(env.subst("$PROJECT_DIR"))
scene = project / "lib/AquariumScene/src"
tools_dir = project / "tools/aquarium-wasm"
module = tools_dir / "module.cpp"
build = Path(env.subst("$BUILD_DIR"))
build.mkdir(parents=True, exist_ok=True)
wasm = build / "aquarium.wasm"
header = build / "aquarium_wasm_module.h"
zig = shutil.which("zig")
if not zig:
    raise RuntimeError("Zig is required to build the M5 WASM renderer (tested with 0.16.0).")

defines = dict(item for item in env.ParseFlags(env.GetProjectOption("build_flags"))["CPPDEFINES"] if isinstance(item, (tuple, list)))
dimensions = {name: defines[name] for name in ("AQUARIUM_FRAME_WIDTH", "AQUARIUM_FRAME_HEIGHT")}
subprocess.run([
    zig, "c++", "-target", "wasm32-wasi", "-mcpu=mvp", "-std=c++17", "-O3",
    "-fno-inline-functions", "-fno-exceptions", "-fno-rtti", "-Wno-nullability-completeness", "-mexec-model=reactor",
    "-Wl,--export=draw", "-Wl,-z,stack-size=16384", "-Wl,--strip-all",
    *(f"-D{name}={value}" for name, value in dimensions.items()),
    "-I", str(scene), str(scene / "aquarium_scene.cpp"), str(module), "-o", str(wasm),
], check=True)
data = wasm.read_bytes()
lines = ["    " + ", ".join(f"0x{value:02x}" for value in data[offset:offset + 16]) + "," for offset in range(0, len(data), 16)]
contents = "static constexpr unsigned char aquariumWasmModule[] = {\n" + "\n".join(lines) + "\n};\n"
if not header.exists() or header.read_text() != contents:
    header.write_text(contents)
# The pinned Arduino port dispatches every opcode as a C tail call. The M5's
# Xtensa toolchain cannot eliminate those calls. Replace dispatch in this
# environment's private dependency copy.
def adapt_dispatch(file, original, replacement):
    contents = file.read_text()
    if replacement in contents:
        return
    if contents.count(original) != 1:
        raise RuntimeError(f"Unexpected wasm3 0.5.0 source in {file.name}")
    file.write_text(contents.replace(original, replacement))

wasm3_source = Path(env.subst("$PROJECT_LIBDEPS_DIR")) / env.subst("$PIOENV") / "Wasm3/src"
adapt_dispatch(
    wasm3_source / "m3_exec_defs.h",
    """#define nextOpImpl()                ((IM3Operation)(* _pc))(_pc + 1, d_m3OpArgs)
#define jumpOpImpl(PC)              ((IM3Operation)(*  PC))( PC + 1, d_m3OpArgs)

#define nextOpDirect()              return nextOpImpl()
#define jumpOpDirect(PC)            return jumpOpImpl((pc_t)(PC))""",
    """#include "wasm3_dispatch.h"

#define nextOpImpl()                aquariumRun(_pc, d_m3OpArgs)
#define nextOpDirect()              return aquariumContinue(_pc, d_m3OpArgs)
#define jumpOpDirect(PC)            return aquariumContinue((pc_t)(PC), d_m3OpArgs)""",
)
adapt_dispatch(
    wasm3_source / "m3_exec.h",
    """if (UNLIKELY(possible_trap)) return possible_trap;

    nextOpDirect();""",
    """if (UNLIKELY(possible_trap)) return possible_trap;

    return nextOpImpl();""",
)
env.Append(CPPPATH=[str(build), str(tools_dir)])
