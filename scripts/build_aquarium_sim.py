from pathlib import Path
import subprocess

Import("env")


def build_simulator(target, source, env):
    project_dir = Path(env.subst("$PROJECT_DIR"))
    build_dir = Path(env.subst("$BUILD_DIR")) / "cmake"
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


env.AddCustomTarget(
    name="aquarium-sim",
    dependencies=None,
    actions=build_simulator,
    title="Aquarium Simulator",
    description="Build the host SDL2 aquarium simulator with CMake",
)
