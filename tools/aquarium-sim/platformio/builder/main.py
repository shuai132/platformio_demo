from pathlib import Path
import subprocess

from SCons.Script import Default, DefaultEnvironment

env = DefaultEnvironment()
project_dir = Path(env.subst("$PROJECT_DIR"))
build_dir = Path(env.subst("$BUILD_DIR")) / "cmake"


def build(cmake_target):
    try:
        configure = subprocess.call([
            "cmake", "-S", str(project_dir / "tools/aquarium-sim"),
            "-B", str(build_dir), "-DCMAKE_BUILD_TYPE=Release",
        ])
        if configure:
            return configure
        return subprocess.call(["cmake", "--build", str(build_dir), "--config", "Release", "--target", cmake_target])
    except FileNotFoundError:
        print("CMake is required to build the aquarium simulator.")
        return 1


def build_simulator(target, source, env):
    return build("aquarium-sim")


def run_simulator(target, source, env):
    return build("run-aquarium-sim")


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
    dependencies=None,
    actions=run_simulator,
    title="Run Simulator",
    description="Build and launch the host SDL2 aquarium simulator",
)
env.Alias("upload", run)
