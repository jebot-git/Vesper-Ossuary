"""Build and package the x64 Release client with the workspace's LLVM-MinGW toolchain."""
from pathlib import Path
from subprocess import run
from sys import executable
from tempfile import TemporaryDirectory
from zipfile import ZIP_DEFLATED, ZipFile

ROOT = Path(__file__).resolve().parents[2]
IRON = ROOT.parent / "Iron-Soldier-XR/.deps"
BUILD = ROOT / "build/windows-x64"
RELEASES = ROOT / "build/releases"
NAME = "vesper-ossuary-windows-x86_64"


def main():
    run(["cmake", "-S", ROOT / "packaging/windows", "-B", BUILD,
         "-DCMAKE_BUILD_TYPE=Release", f"-DCMAKE_TOOLCHAIN_FILE={IRON}/windows-toolchain.cmake"], check=True)
    run(["cmake", "--build", BUILD, "--target", "dungeon_xr", "--parallel", "4"], check=True)
    RELEASES.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=RELEASES) as work:
        package(Path(work))
    print(RELEASES / f"{NAME}.zip")


def package(work):
    stage = work / NAME
    run(["cmake", "--install", BUILD, "--strip", "--prefix", stage], check=True)
    run([executable, ROOT / "tools/stage_runtime.py", stage], check=True)
    (stage / "Vesper Ossuary.cmd").write_bytes(
        b'@echo off\r\n"%~dp0dungeon_xr.exe" --root "%~dp0." %*\r\n')
    (stage / "README.txt").write_text(
        "Extract this folder and run Vesper Ossuary.cmd with your Windows OpenXR runtime active.\n"
        "The in-game menu saves to %LOCALAPPDATA%\\Vesper Ossuary\\descent.json.\n")
    archive = work / f"{NAME}.zip"
    with ZipFile(archive, "w", ZIP_DEFLATED) as bundle:
        for path in sorted(stage.rglob("*")):
            if path.is_file():
                bundle.write(path, Path(NAME) / path.relative_to(stage))
    archive.chmod(0o644)
    archive.replace(RELEASES / archive.name)


if __name__ == "__main__":
    main()
