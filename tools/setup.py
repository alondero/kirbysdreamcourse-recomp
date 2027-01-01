"""Build the guarded native game on Linux or Windows; keep derived code local."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tomllib


ROOT = Path(__file__).resolve().parents[1]
FRAMEWORK_REV = "147b55e252dcb3e7680a99c7c2f50e7183891844"
ROM_SHA256 = "0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b"
# Ordinary builds share this guarded profile in application order. Experimental
# combinations continue to use prepare_native_experiment.ps1.
PATCHES = (
    "apu-handoff", "simple-bus-timing", "refresh-clock-experiment",
    "launcher-with-rom", "widescreen-tile-provider", "scenery-provider",
    "extra-object-provider", "camera-input", "apu-rate-experiment", "preanchor-experiment",
    "beam-apu-clock-experiment", "beam-apu-fraction-experiment", "hdma-prime-experiment",
    "spc-timer-phase-experiment", "refresh-park-experiment", "refresh-position-experiment",
    "soft-reset-vram-experiment", "savestate-script-probe", "beam-state-experiment",
    "state-preflight-experiment", "refresh-zero-epoch-experiment", "zero-dma-experiment",
    "absolute-preanchor-experiment", "raster-state-experiment", "field-timing-experiment",
    "rdnmi-beam-experiment", "instruction-boundaries-experiment", "entry-hook-tierdown",
    "inventory-symbols",
    "incremental-brr-experiment", "shared-noise-experiment", "nmi-entry-experiment", "nmi-trigger-experiment",
    "refresh-short-experiment", "live-wram-experiment", "hdma-count-experiment",
    "beam-hdma-experiment", "hdma-interrupt-experiment", "late-nmi-experiment",
    "irq-entry-experiment", "emu-stack-experiment", "cpu-io-openbus-experiment",
    "nested-nmi-experiment", "wai-wake-experiment", "ppu-latch-phase-experiment",
    "hvbjoy-phase-experiment", "reset-phase-experiment", "wai-cycle-experiment",
    "ppu2-openbus-experiment", "apu-guest-read-experiment", "raster-live-restore-experiment",
    "manual-joypad-strobe-experiment", "autojoy-phase-experiment", "spc-indexed-write-state-experiment",
    "hud-presentation", "hd-tiles", "hd-tile-context", "hd-present", "hd-tile-perf", "hd-composition",
    "presentation-budget", "hd-hitches", "hd-rgba", "bridge-diagnostic-cache", "transition-pacing",
    "hd-perf-opt", "hd-gpu-compose", "regional-roms", "aot-trace",
    "rewind-hotkey-close", "launcher-integration", "netplay-ready-modset", "netplay-signin-retry",
    "netplay-ice-hub-diag", "hdma-hle-boundary", "recovered-entry", "hdma-slot-continue",
    "hd-rgba-clear", "transition-audio", "game-input", "camera-moves", "gpu-shaders",
    "voice-mix", "auto-opengl", "window-layer", "netplay-match-setup", "restart-request",
    "hd-span-record",
)
NETPLAY_SUBMODULES = {
    "lib/recomp-net": "8c76fb643339144a3a84d5ba8f5defe6250dcd26",
    "lib/retcomm-rbengine": "2a03e73693acee0fb78076ea058642c931bef12e",
}
STATE_OPTIONS = (
    "STATE", "RASTER_STATE", "FIELD_STATE", "DSP_STATE", "BEAM_HDMA_STATE",
    "LATE_NMI_STATE", "PPU2_BUS_STATE", "AUTOJOY_STATE", "SPC_D4_STATE",
)


def run(*args, **kwargs):
    subprocess.run([str(arg) for arg in args], check=True, **kwargs)


def git_output(directory, *args):
    return subprocess.check_output(
        ["git", "-C", str(directory), *args], text=True).strip()


def prepare_framework(name, *, android=False, apu_boundary_sync=False):
    local = ROOT / "local"
    local.mkdir(exist_ok=True)
    pristine = local / "snesrecomp"
    framework = local / f"{name}-framework"
    if framework.exists() and not framework.is_dir():
        raise ValueError(f"{framework} exists but is not a directory")
    if not pristine.exists():
        run("git", "clone", "-c", "core.autocrlf=false", "--no-checkout",
            "https://github.com/RetroPortingToolKit/snesrecomp.git", pristine)
        run("git", "-C", pristine, "checkout", "--detach", FRAMEWORK_REV)
    if git_output(pristine, "rev-parse", "HEAD") != FRAMEWORK_REV:
        raise ValueError("local/snesrecomp is not at the pinned revision")
    if git_output(pristine, "status", "--porcelain"):
        raise ValueError("local/snesrecomp has local changes; use a clean pinned checkout")
    if framework.exists():
        if not (framework / ".git").exists():
            raise ValueError(f"{framework} is not a Git checkout")
        local_root = local.resolve()
        resolved_framework = framework.resolve()
        framework_root = Path(git_output(framework, "rev-parse", "--show-toplevel")).resolve()
        if (not resolved_framework.is_relative_to(local_root) or
                framework_root != resolved_framework):
            raise ValueError(f"{framework} is not an independent framework checkout")
        if git_output(framework, "rev-parse", "HEAD") != FRAMEWORK_REV:
            raise ValueError(f"{framework} is not at the pinned revision")
        # This clone is a generated build input. Reset its prior patch stack so
        # every rebuild applies the current complete stack from the same pin.
        run("git", "-C", framework, "reset", "--hard", FRAMEWORK_REV)
        run("git", "-C", framework, "clean", "-fdx")
    else:
        run("git", "clone", "-c", "core.autocrlf=false", "--no-hardlinks", "--no-checkout", pristine, framework)
        run("git", "-C", framework, "checkout", "--detach", FRAMEWORK_REV)
    for submodule, pin in NETPLAY_SUBMODULES.items():
        run("git", "-c", "core.autocrlf=false", "-C", framework, "submodule", "update", "--init", "--recursive", "--force",
            submodule)
        status = git_output(framework, "submodule", "status", submodule)
        revision = status.split()[0].lstrip("+-U") if status.split() else ""
        if revision != pin:
            raise ValueError(f"{submodule} is not at the pinned revision")
    patches = list(PATCHES)
    if android:
        patches.extend(("android-window", "android-launcher", "android-netplay", "android-mods"))
    if apu_boundary_sync:
        patches.append("apu-boundary-sync")
    for patch_name in patches:
        patch = ROOT / "patches" / f"snesrecomp-{patch_name}.patch"
        run("git", "-C", framework, "apply", "--check", patch)
        run("git", "-C", framework, "apply", patch)
    return framework


def promote_reset_symbols(symbols: str) -> str:
    pattern = re.compile(
        r'\[\[func\]\]\s*\nname\s*=\s*"I_RESET"\n.*?(?=\n\[\[func\]\]|\Z)',
        re.DOTALL,
    )
    matches = list(pattern.finditer(symbols))
    if len(matches) != 1:
        raise ValueError("Expected one disabled I_RESET symbol")
    match = matches[0]
    block = match.group(0)
    block, emit_count = re.subn(r"(\nemit\s*=\s*)false", r"\g<1>true", block, count=1)
    if emit_count != 1:
        raise ValueError("Expected one disabled I_RESET symbol")
    block, _inventory_count = re.subn(r"(\ninventory\s*=\s*)true", r"\g<1>false", block, count=1)
    return symbols[:match.start()] + block + symbols[match.end():]


def address_symbols(symbols: str) -> str:
    """The table with functions named by address: the generator defines a function for each name,
    and the C in src/ has those names already. A row that cannot be renamed is an error here,
    because its name would only fail much later, in the linker."""
    head, *blocks = re.split(r"^(?=\[\[func\]\])", symbols, flags=re.MULTILINE)
    renamed, expected = [head], []
    for block in blocks:
        row = tomllib.loads(block)["func"][0]
        name = row["name"]
        if not name.startswith("I_"):
            name = f"KdcFn_{row['bank']:02X}{int(row['addr'], 16):04X}"
            block, count = re.subn(r'^(\s*name\s*=\s*)(["\'])\w+\2', rf'\g<1>"{name}"', block,
                                   flags=re.MULTILINE)
            if count != 1:
                raise ValueError(f"Cannot name the symbol {row['name']} after its address")
        expected.append(name)
        renamed.append(block)
    result = "".join(renamed)
    if [row["name"] for row in tomllib.loads(result).get("func", [])] != expected \
            or len(expected) != len(tomllib.loads(symbols).get("func", [])):
        raise ValueError("Cannot name every symbol after its address")
    return result


def _real_cmake_binary(path: Path) -> Path:
    if path.parent.name.lower() == "scripts":
        real = path.parent.parent / "Lib" / "site-packages" / "cmake" / "data" / "bin" / "cmake.exe"
        if real.is_file():
            return real
    return path


def _cmake_supports_mingw(path: Path) -> bool:
    try:
        result = subprocess.run(
            [str(path), "-E", "capabilities"],
            text=True,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            timeout=10,
            check=False,
        )
    except (OSError, subprocess.TimeoutExpired):
        return False
    if result.returncode != 0:
        return False
    try:
        capabilities = json.loads(result.stdout)
    except json.JSONDecodeError:
        return False
    return any(generator.get("name") == "MinGW Makefiles" for generator in capabilities.get("generators", []))


def _native_cmake_candidates() -> list[Path]:
    candidates: list[Path] = []
    seen: set[str] = set()

    def add(path: Path) -> None:
        path = _real_cmake_binary(path)
        key = str(path).lower()
        if path.is_file() and key not in seen:
            seen.add(key)
            candidates.append(path)

    for directory in os.environ.get("PATH", "").split(os.pathsep):
        if directory:
            add(Path(directory) / "cmake.exe")
    for directory in (
        os.environ.get("ProgramFiles"),
        os.environ.get("ProgramFiles(x86)"),
    ):
        if directory:
            add(Path(directory) / "CMake" / "bin" / "cmake.exe")
    local_app_data = os.environ.get("LOCALAPPDATA")
    if local_app_data:
        add(Path(local_app_data) / "Programs" / "CMake" / "bin" / "cmake.exe")
        add(Path(local_app_data) / "Microsoft" / "WinGet" / "Links" / "cmake.exe")
    return candidates


def find_native_cmake(requested: str = "cmake") -> str:
    if sys.platform != "win32":
        found = shutil.which(requested)
        if not found:
            raise ValueError("Missing build tool: cmake")
        return found
    if requested != "cmake":
        path = _real_cmake_binary(Path(requested).resolve())
        if not path.is_file():
            raise ValueError(f"CMake not found: {requested}")
        if not _cmake_supports_mingw(path):
            raise ValueError(f"The CMake at {path} is not a native Windows build")
        return str(path)
    rejected: list[Path] = []
    for candidate in _native_cmake_candidates():
        if _cmake_supports_mingw(candidate):
            return str(candidate)
        rejected.append(candidate)
    detail = f" Rejected: {', '.join(str(path) for path in rejected)}." if rejected else ""
    raise ValueError(f"No native Windows CMake was found.{detail}")


def generate(args, project, framework, config):
    """Translate the verified ROM into the project's private generated source."""
    rom = Path(args.rom).resolve(strict=True)
    for bank_cfg in (ROOT / "recomp").glob("bank*.cfg"):
        shutil.copy2(bank_cfg, config)
    symbols = args.symbols.read_text(encoding="utf-8-sig")
    symbols = address_symbols(promote_reset_symbols(symbols))
    (config / "symbols.toml").write_text(symbols, encoding="utf-8")
    env = dict(os.environ, SNESRECOMP_EMIT_SIMPLE_BUS_TIMING="1", SNESRECOMP_EMIT_AOT_DENY_GATE="1")
    env["SNESRECOMP_EMIT_AOT_TRACE"] = "1" if args.trace_aot else ""
    run(sys.executable, framework / "snesrecomp_cli.py", "generate", "--rom", rom,
        "--project-root", project, "--cfg-dir", "recomp", "--out-dir", "generated",
        "--funcs-h", "recomp/funcs.h", "--expected-crc32", "df8153d9",
        "--expected-sha256", ROM_SHA256, env=env)
    run(sys.executable, "-m", "tools.scene_lifter", "--rom", rom, "--out",
        project / "generated/scenes", cwd=ROOT)


def build(args):
    if not args.rom_free:
        with Path(args.rom).resolve(strict=True).open("rb") as stream:
            if hashlib.file_digest(stream, "sha256").hexdigest() != ROM_SHA256:
                raise ValueError("ROM SHA-256 mismatch. Use the supported headerless USA ROM.")
    if not re.fullmatch(r"[A-Za-z0-9._+-]+", args.version):
        raise ValueError("Unsupported build version")
    cmake = find_native_cmake(args.cmake)
    for command in ("git", "gcc", "g++", "ninja", *(() if args.rom_free else ("cargo",))):
        if not shutil.which(command):
            raise ValueError(f"Missing build tool: {command}")
    project = ROOT / "local" / args.name
    output = project.with_name(f"{args.name}-build")
    for directory in (project, output):
        if directory.exists() and not directory.is_dir():
            raise ValueError(f"{directory} exists but is not a directory")
    # The ROM-free build shares the framework that the ROM-free tests use.
    framework = prepare_framework("guarded" if args.rom_free else args.name,
                                  android=bool(args.android_ndk),
                                  apu_boundary_sync=args.apu_boundary_sync)
    project.mkdir(parents=True, exist_ok=True)
    config = project / "recomp"
    config.mkdir(parents=True, exist_ok=True)
    if not args.rom_free:
        generate(args, project, framework, config)
    ninja = shutil.which("ninja")
    if not ninja:
        raise ValueError("Ninja is required for the generated CMake build")
    options = [
        "-DCMAKE_BUILD_TYPE=Release", f"-DCMAKE_MAKE_PROGRAM={Path(ninja).resolve()}",
        f"-DKDC_BUILD_VERSION={args.version}",
        f"-DKDC_RELEASE_DEFAULTS={'ON' if args.release_defaults else 'OFF'}",
        f"-DSNESRECOMP_ROOT={framework}", f"-DKDC_GENERATED_DIR={project / 'generated'}",
        f"-DKDC_FUNCTIONS_DIR={config}",
        *[f"-DKDC_EXPERIMENTAL_{name}=ON" for name in STATE_OPTIONS],
    ]
    if args.rom_free:
        # No game source depends on ICE, and its archive download fails on restricted machines.
        options += ["-DSNESRECOMP_SETUP_HOST=ON", "-DKDC_NETPLAY_ICE=OFF"]
    if args.apu_boundary_sync:
        options.append("-DKDC_EXPERIMENTAL_APU_BOUNDARY_STATE=ON")
    if args.sdl_source:
        options.append(f"-DFETCHCONTENT_SOURCE_DIR_SDL3={Path(args.sdl_source).resolve(strict=True)}")
    if args.android_ndk:
        ndk = Path(args.android_ndk).resolve(strict=True)
        options += [
            f"-DCMAKE_TOOLCHAIN_FILE={ndk / 'build/cmake/android.toolchain.cmake'}",
            "-DANDROID_ABI=arm64-v8a", "-DANDROID_PLATFORM=android-28",
            "-DANDROID_STL=c++_static", "-DCMAKE_DISABLE_FIND_PACKAGE_SDL3=ON",
        ]
    elif sys.platform == "win32":
        # CMake otherwise inherits whichever POSIX-ish paths an MSYS shell put
        # in its cache, which cannot be executed by the native Windows tool.
        gcc = Path(shutil.which("gcc")).resolve()
        gxx = Path(shutil.which("g++")).resolve()
        bin_dir = gcc.parent
        options += [
            f"-DCMAKE_C_COMPILER={gcc.as_posix()}",
            f"-DCMAKE_CXX_COMPILER={gxx.as_posix()}",
            f"-DCMAKE_AR={(bin_dir / 'ar.exe').as_posix()}",
            f"-DCMAKE_RANLIB={(bin_dir / 'ranlib.exe').as_posix()}",
        ]
        windres = bin_dir / "windres.exe"
        if windres.is_file():
            options.append(f"-DCMAKE_RC_COMPILER={windres.as_posix()}")
    else:
        # SDL backends use host display/audio libraries; never bundle glibc/GL.
        options += ["-DSDL_SHARED=OFF", "-DSDL_STATIC=ON", "-DCMAKE_DISABLE_FIND_PACKAGE_SDL3=ON",
                    # Optional launcher chat emoji must not add machine-dependent
                    # FreeType/HarfBuzz dependencies to this game's package.
                    "-DCMAKE_DISABLE_FIND_PACKAGE_Freetype=ON"]
    run(cmake, "-S", ROOT, "-B", output, "-G", "Ninja", *options)
    run(cmake, "--build", output, "--parallel", str(args.jobs))
    executable = "KirbyDreamCourseRecomp.exe" if sys.platform == "win32" else "KirbyDreamCourseRecomp"
    if args.android_ndk:
        executable = "libmain.so"
    print(f"Built {output / executable}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--rom", default="Kirby's Dream Course (USA).sfc")
    parser.add_argument("--cmake", default="cmake")
    parser.add_argument("--sdl-source")
    parser.add_argument("--android-ndk", help="Cross-compile the shared game library for Android arm64")
    parser.add_argument("--android", action="store_true",
                        help="With --framework-only, include the Android patches; needs no NDK")
    parser.add_argument("--version", default="dev")
    parser.add_argument("--name", help="Build directory prefix (default: guarded, or romfree with --rom-free)")
    parser.add_argument("--jobs", type=int, default=8)
    parser.add_argument("--release-defaults", action="store_true")
    parser.add_argument("--apu-boundary-sync", action="store_true")
    parser.add_argument("--symbols", type=Path, default=ROOT / "recomp/symbols.toml",
                        help="Use a local candidate symbol map for an AOT experiment")
    parser.add_argument("--trace-aot", action="store_true",
                        help="Build an instrumented executable that logs each executed AOT instruction")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--framework-only", action="store_true",
                      help="Prepare the pinned, patched framework without a ROM or build tools")
    mode.add_argument("--rom-free", action="store_true",
                      help="Compile and link the whole host without a ROM; it opens the launcher but cannot play")
    args = parser.parse_args()
    if args.android and not args.framework_only:
        parser.error("--android requires --framework-only; use --android-ndk to build")
    args.name = args.name or ("romfree" if args.rom_free else "guarded")
    try:
        if not re.fullmatch(r"[A-Za-z0-9_-]+", args.name):
            raise ValueError("Unsupported build name")
        if args.framework_only:
            framework = prepare_framework(args.name, android=args.android or bool(args.android_ndk),
                                          apu_boundary_sync=args.apu_boundary_sync)
            print(f"Prepared {framework}")
        else:
            build(args)
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"error: {error}\n")


if __name__ == "__main__":
    main()
