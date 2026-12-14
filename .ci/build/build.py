import os
import shlex
import subprocess
import sys

print(f"Building with {sys.executable}")

workspace = os.environ["WORKSPACE"]
build_dir = os.environ.get("BUILD_DIR", os.path.join(workspace, "build"))
install_dir = os.environ.get("INSTALL_DIR", os.path.join(workspace, "install"))

for directory in [build_dir, install_dir]:
    if not os.path.isdir(directory):
        os.makedirs(directory)

conda_prefix = os.environ.get("CONDA_PREFIX")
conda_options = (
    [
        f"-DCMAKE_PREFIX_PATH={conda_prefix}",
        f"-DICU_ROOT={conda_prefix}",
        *(["-DCMAKE_IGNORE_PREFIX_PATH=/usr"] if os.name != "nt" else []),
    ]
    if conda_prefix
    else []
)

cmake_options = shlex.split(os.environ.get("CMAKE_OPTIONS", ""))

subprocess.check_call(
    [
        "cmake",
        # NOTE: if Ninja is used as a builder, compiler chain defaults to gcc on
        # Windows
        *(["-G", "Ninja"] if os.name != "nt" else []),
        f"-DPython_EXECUTABLE={sys.executable}",
        f"-DCMAKE_INSTALL_PREFIX={install_dir}",
        *conda_options,
        *cmake_options,
        workspace,
    ],
    cwd=build_dir,
)

subprocess.check_call(
    [
        "cmake",
        "--build",
        ".",
        "--target",
        "install",
        "--config",
        "Release",
        "--parallel",
    ],
    cwd=build_dir,
)
