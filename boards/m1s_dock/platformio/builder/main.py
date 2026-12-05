from pathlib import Path
import subprocess
import sys

from SCons.Script import Default, DefaultEnvironment

env = DefaultEnvironment()
project = Path(env.subst("$PROJECT_DIR"))


def build_firmware(target, source, env):
    return subprocess.call([sys.executable, str(project / "boards/m1s_dock/build.py")])


def show_otg_instructions(target, source, env):
    print("M1s Dock uses OTG. Copy .pio/m1s/build/d0fw.bin to its virtual USB disk.")
    return 1


build = env.Alias("buildprog", None, env.VerboseAction(build_firmware, "Building M1s Dock firmware"))
env.AlwaysBuild(build)
Default(build)

upload = env.Alias("upload", None, show_otg_instructions)
env.AlwaysBuild(upload)
