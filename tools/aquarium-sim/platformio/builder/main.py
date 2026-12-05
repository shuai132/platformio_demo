from pathlib import Path
import subprocess
import sys

from SCons.Script import Default, DefaultEnvironment

env = DefaultEnvironment()
project_dir = Path(env.subst("$PROJECT_DIR"))
build_dir = Path(env.subst("$BUILD_DIR")) / "cmake"


def build_simulator(target, source, env):
    try:
        configure = subprocess.call([
            "cmake", "-S", str(project_dir / "tools/aquarium-sim"),
            "-B", str(build_dir), "-DCMAKE_BUILD_TYPE=Release",
        ])
        if configure:
            return configure
        return subprocess.call(["cmake", "--build", str(build_dir), "--config", "Release"])
    except FileNotFoundError:
        print("CMake is required to build the aquarium simulator.")
        return 1


def run_simulator(target, source, env):
    name = "aquarium-sim.exe" if sys.platform == "win32" else "aquarium-sim"
    for directory in (build_dir / "Release", build_dir):
        executable = directory / name
        if executable.is_file():
            return subprocess.call([str(executable)])
    print("The aquarium simulator executable was not found.")
    return 1


simulator = env.AddCustomTarget(
    name="aquarium-sim",
    dependencies=None,
    actions=build_simulator,
    title="Aquarium Simulator",
    description="Build the host SDL2 aquarium simulator with CMake",
)
Default(env.Alias("buildprog", simulator))
run = env.AddCustomTarget(
    name="exec",
    dependencies=simulator,
    actions=run_simulator,
    title="Run Simulator",
    description="Build and launch the host SDL2 aquarium simulator",
)
env.Alias("upload", run)
