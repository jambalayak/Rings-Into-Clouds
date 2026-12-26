#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
"""Build Felucca: the app, the update loader and an installable .fwsc package.

  tools/build.py [--release X.Y[-suffix]]

Outputs in build/: felucca.bin (app), loader/ota.bin (update loader),
felucca.fwsc (package). A release build (--release X.Y) writes felucca-X.Y.fwsc and a folder
release-X.Y/ with the package, the app, SHA256SUMS, the sample attribution and the licence files.
See BUILDING.md for the toolchain and the SDK.

The JieLi toolchain is Linux x86-64 only. JIELI_TOOLCHAIN points at it; on
macOS (or with JIELI_DOCKER=1) each tool runs in a linux/amd64 container.
"""
import argparse
import hashlib
import os
import platform
import re
import shutil
import struct
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

SRC = Path(__file__).resolve().parents[1]
FW = SRC / "firmware"
OUT = SRC / "build"
GEN = OUT / "gen"
LDR = OUT / "loader"
sys.path.insert(0, str(SRC / "tools"))
import fm1pkg_make  # noqa: E402
import lz4blk  # noqa: E402

APP_XIP = 0x02000120                # app.bin offset 0 in the XIP map; the SPL jumps here
APP_SLOT = fm1pkg_make.APP_SLOT
LOADER_LOAD = 0x01C0A800
LOADER_NAME = b"usb_hid_ota.bin"    # the file name the SPL looks for
DOCKER_IMAGE = os.environ.get("JIELI_DOCKER_IMAGE", "debian:bookworm-slim")
CFLAGS = ["-Os", "-ffunction-sections", "-fno-builtin", "-Wall", "-Wno-unused-function"]
LINE = re.compile(r"^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*\t(.*)$")

# SDK files of AC79NN_SDK_V1.2.1_2023-12-13 (the tested version)
SDK_SHA256 = {
    "uboot.boot": "4e3b4c220dc96641cb5a723f41e68ce41d5261ae9434bb33fbd7f2c59976ded4",
    "cfg_tool.bin": "276579954f076886a6a7694f65dc71c034a63a2c204b76749065c0ac7b010d1b",
    "cfg/eq_cfg_hw.bin": "41167491bffed4651750719c973d2758adeb9021a5670d02d6a53c85ed80ea7d",
}

PRODUCT = "FM-1_900"                # package identity; release builds are FM-1_9XY
VERSION = None                      # FELUCCA_VERSION for release builds (default: firmware/src/felucca.c)
# FELUCCA_CPU2 (firmware/src/felucca.c), unset or 1, the default (1.6.1): the second core is built in, its entry and
# stacks (firmware/bsp/chip/fm1_cpu1.S) linked and its waiting loop (.c1_text) checked; MENU > SYSTEM > 2ND CORE starts it
# (OFF by default: one core, as 1.6). FELUCCA_CPU2=0: none of it is built (1.6's one-core code and RAM)
CPU2 = os.environ.get("FELUCCA_CPU2") != "0"
RIC_LINK = os.environ.get("FELUCCA_RIC") == "1"
RIC_RUNTIME = os.environ.get("FELUCCA_RIC_RUNTIME") == "1"
# The combined RIC+runtime profile is the explicitly requested installable
# diagnostic candidate. RIC without runtime remains a memory-only link.
RIC_RUNTIME_PACKAGE = RIC_LINK and RIC_RUNTIME
RIC_RINGS_ONLY_LINK = os.environ.get("FELUCCA_RIC_RINGS_ONLY") == "1"
RINGS_BENCH_DIAG = os.environ.get("FELUCCA_RINGS_BENCH_DIAG") == "1"
REVERB_BENCH_DIAG = os.environ.get("FELUCCA_REVERB_BENCH_DIAG") == "1"
RINGS_BENCH_PACKED24 = os.environ.get("FELUCCA_RINGS_BENCH_PACKED24") == "1"


def toolchain():
    tc = os.environ.get("JIELI_TOOLCHAIN")
    if not tc or not (Path(tc) / "pi32v2" / "bin" / "clang").exists():
        raise SystemExit("JIELI_TOOLCHAIN must point at the JieLi Linux toolchain "
                         "(the directory with pi32v2/ and common/; see tools/get_toolchain.sh)")
    return Path(tc).resolve()


def use_docker():
    native = platform.system() == "Linux" and platform.machine() in ("x86_64", "AMD64")
    return os.environ.get("JIELI_DOCKER", "0" if native else "1") == "1"


def tc(tool, *args, allow_memory_overflow=False):
    """run a toolchain binary (pi32v2/bin/..., common/bin/...) with cwd SRC; paths relative to SRC"""
    rel = [str(Path(a).resolve().relative_to(SRC)) if isinstance(a, Path) else a for a in args]
    if tool == "cc":                # the toolchain's cc wrapper needs python3; call clang directly
        tool, rel = "pi32v2/bin/clang", ["-target", "pi32v2", *rel]
    if use_docker():
        cmd = ["docker", "run", "--rm", "--platform", "linux/amd64", "-v", f"{SRC}:/work",
               "-v", f"{toolchain()}:/opt/jieli:ro", "-w", "/work", DOCKER_IMAGE, f"/opt/jieli/{tool}", *rel]
    else:
        cmd = [str(toolchain() / tool), *rel]
    r = subprocess.run(cmd, cwd=SRC, capture_output=True, text=True)
    if r.returncode:
        output = r.stdout + r.stderr
        memory_only = allow_memory_overflow and re.search(
            r"""region ['"][^'"]+['"] overflowed by [0-9]+ bytes""", output, re.I
        ) and not re.search(r"undefined reference|cannot find|unrecognized option|file format not recognized", output, re.I)
        if not memory_only:
            sys.stderr.write(output)
            raise SystemExit(f"build: {tool} failed")
        print("RIC LINK DIAGNOSTIC: target linker reported SRAM region overflow; preserving map for exact accounting.")
        if r.stdout.strip():
            print(r.stdout, end="")
    if r.stderr.strip():
        sys.stderr.write(r.stderr)
    return r.stdout


def tc_all(*cmds):
    with ThreadPoolExecutor(len(cmds)) as ex:
        return list(ex.map(lambda c: tc(*c), cmds))


def generate():
    """generated headers (UI fonts, icons, keycaps, palettes, tables, samples)"""
    GEN.mkdir(parents=True, exist_ok=True)
    for old in ("felucca_font.h", "felucca_icons.h"):     # headers of the bitmap font and icon atlas
        (GEN / old).unlink(missing_ok=True)
    tools = SRC / "tools"
    cmds = [[tools / "gen_aa_font.py", GEN / "ui_fonts.h", "--preset", "inter-tight"],
            [tools / "gen_aa_icons.py", GEN / "ui_icons.h"],
            [tools / "gen_aa_keycaps.py", GEN / "ui_keycaps.h"],
            [tools / "gen_ui_palettes.py", GEN / "ui_palettes.h"],
            [tools / "gen_tables.py", GEN / "felucca_tables.h"],
            [tools / "gen_fm6_patches.py", GEN / "felucca_fm6.h"],
            [tools / "gen_samples.py", GEN / "felucca_samples.h"],
            [tools / "gen_adpcm.py", GEN / "felucca_adpcm.h"]]
    procs = [subprocess.Popen([sys.executable, *map(str, c)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                              text=True) for c in cmds]
    failed = []
    for c, p in zip(cmds, procs):
        sys.stdout.write(p.communicate()[0])
        if p.returncode:
            failed.append(c[0].name)
    if failed:
        raise SystemExit(f"build: {', '.join(failed)} failed")


# ---- update loader

def crc16(d, c=0):
    for b in d:
        c ^= b << 8
        for _ in range(8):
            c = ((c << 1) ^ 0x1021) if c & 0x8000 else c << 1
        c &= 0xFFFF
    return c


def ldr_head(dcrc, a, b, attr, name):
    body = struct.pack("<HIIBBH16s", dcrc, a, b, attr, 0, 0, name)
    return struct.pack("<H", crc16(body)) + body


def ldr_wrap(image):
    """ota.bin = outer JLFS head (32 B) + inner head (32 B, load address) +
    blocks [clen u32][dlen u32][LZ4 block], dlen 4096 except the last"""
    blocks = bytearray()
    for i in range(0, len(image), 4096):
        raw = image[i:i + 4096]
        c = lz4blk.compress(raw)
        if len(c) > 4096 or lz4blk.decompress(c) != raw:
            raise SystemExit(f"loader: block {i // 4096} does not compress below 4096 B")
        blocks += struct.pack("<II", len(c), len(raw)) + c
    inner = ldr_head(crc16(image), len(image), LOADER_LOAD, 0, LOADER_NAME)
    body = inner + bytes(blocks)
    return ldr_head(crc16(body), 0x20, len(body), 0x41, LOADER_NAME) + body


# The hardware layer: firmware/hal (Felucca's own, while it moves) first, then felucca-bsp (the submodule
# firmware/bsp, MPL-2.0): its chip layer and the FM-1's board code. A file in hal/ wins over the BSP's.
HAL_DIRS = (FW / "hal", FW / "bsp" / "chip", FW / "bsp" / "boards" / "fm1")
HAL_INC = [f"-I{d.relative_to(SRC)}" for d in HAL_DIRS]


def hal_file(name):
    return next(d / name for d in HAL_DIRS if (d / name).exists())


def build_loader():
    LDR.mkdir(parents=True, exist_ok=True)
    src = FW / "loader"
    flags = [*CFLAGS, *HAL_INC, "-Ifirmware/src"]
    tc_all(("cc", "-c", src / "crt0_ldr.S", "-o", LDR / "crt0_ldr.o"),
           ("cc", *flags, "-c", src / "loader.c", "-o", LDR / "loader.o"))
    elf = LDR / "loader.elf"
    tc("pi32v2/bin/ld", "--gc-sections", "-e", "_start", "-T", src / "loader.ld",
       LDR / "crt0_ldr.o", LDR / "loader.o", "-o", elf)
    _, dis, hdr, syms = tc_all(("common/bin/objcopy", "-O", "binary", "-j", ".text", elf, LDR / "loader.bin"),
                               ("common/bin/objdump", "-d", elf),
                               ("common/bin/objdump", "-h", elf),
                               ("common/bin/objdump", "-t", elf))
    (LDR / "loader.dis").write_text(dis)
    for ln in hdr.splitlines():     # the loader rewrites the flash: nothing may run from XIP
        p = ln.split()
        if len(p) > 4 and p[1].startswith(".") and int(p[3], 16) >= 0x02000000 and int(p[2], 16):
            raise SystemExit(f"loader: section {p[1]} at {p[3]} is outside RAM")
    image = (LDR / "loader.bin").read_bytes()
    if not image or len(image) > 0x14000:
        raise SystemExit("loader: image empty or too big")
    ota = ldr_wrap(image)
    (LDR / "ota.bin").write_bytes(ota)
    bss = [int(ln.split()[0], 16) for ln in syms.splitlines() if ln.rstrip().endswith("_bss_end")]
    print(f"loader: image {len(image)} B at {LOADER_LOAD:#x}" + (f", bss end {bss[0]:#x}" if bss else ""))
    print(f"loader: ota.bin {len(ota)} B")
    return ota


# ---- app

def ld_regions():
    """firmware/app.ld's MEMORY regions: name -> (origin, length)"""
    regs = {}
    for m in re.finditer(r"^\s*(\w+)\s*\([rwx]+\)\s*:\s*ORIGIN\s*=\s*(\w+),\s*LENGTH\s*=\s*(\w+)",
                         (FW / "app.ld").read_text(), re.M):
        n = m.group(3)
        regs[m.group(1)] = (int(m.group(2), 0), int(n[:-1], 0) * 1024 if n.endswith("K") else int(n, 0))
    return regs


def ric_app_float_flags(env):
    """Opt-in application-only hardware float comparison for dry diagnostics."""
    mode = env.get("FELUCCA_RIC_C_FPU", "0")
    if mode not in ("0", "1"):
        raise SystemExit("FELUCCA_RIC_C_FPU must be 0 or 1")
    if mode == "0":
        return []
    required = ("FELUCCA_RIC", "FELUCCA_RIC_RUNTIME", "FELUCCA_RIC_PANEL_DIAG",
                "FELUCCA_RIC_PANEL_POLL_DIAG", "FELUCCA_RIC_PANEL_DRY_DIAG",
                "FELUCCA_RIC_AUDIO_POLL_DIAG", "FELUCCA_RIC_CLOUDS_DIAG_BYPASS")
    if any(env.get(flag) != "1" for flag in required):
        raise SystemExit("C FPU comparison requires the isolated dry Rings polling profile")
    return ["-mcpu=r3", "-mfprev1", "-ffp-contract=off"]


def build_app():
    code_opt = os.environ.get("FELUCCA_CODE_OPT", "-Os")
    if code_opt not in ("-Os", "-Oz"):
        raise SystemExit(f"unsupported code-size profile: {code_opt}")
    flags = [*(code_opt if f == "-Os" else f for f in CFLAGS), *HAL_INC, "-Ifirmware/src", "-Ibuild/gen"]
    float_flags = ric_app_float_flags(os.environ)
    flags.extend(float_flags)
    if float_flags:
        print("RIC C FPU comparison:", " ".join(float_flags))
    if os.environ.get("FELUCCA_STACK_USAGE_DIAG") == "1":
        flags.append("-Wframe-larger-than=0")
    for flag in ("FELUCCA_FLASH", "FELUCCA_OTA", "FELUCCA_OTA_DRYRUN", "FELUCCA_OTA_RAMONLY", "FELUCCA_CDC",
                 "FELUCCA_UART", "FELUCCA_UAC", "FELUCCA_UAC_TONE", "FELUCCA_UAC_48K", "FELUCCA_ICONS", "FELUCCA_SLICE", "FELUCCA_FM4",
                 "FELUCCA_CDC_DEFAULT", "FELUCCA_UAC_AS_FIRST", "FELUCCA_UAC_MIDI_LAST", "FELUCCA_CPU2", "FELUCCA_ADPCM", "FELUCCA_RIC", "FELUCCA_RIC_RUNTIME", "FELUCCA_RIC_RINGS_ONLY", "FELUCCA_MARBLES_TIMING_DIAG", "FELUCCA_RINGS_BENCH_DIAG", "FELUCCA_REVERB_BENCH_DIAG", "FELUCCA_RINGS_BENCH_PACKED24", "FELUCCA_STACK_WATERMARK_DIAG", "FELUCCA_RIC_CLOUDS_DIAG_BYPASS", "FELUCCA_RIC_PANEL_DIAG", "FELUCCA_RIC_PANEL_POLL_DIAG", "FELUCCA_RIC_PANEL_DRY_DIAG", "FELUCCA_RIC_TIMER5_PROBE_DIAG", "FELUCCA_RIC_AUDIO_POLL_DIAG", "FELUCCA_RIC_PERF_DAC_ONLY", "FELUCCA_RIC_PERF_LCD_OFF", "FELUCCA_RIC_PERF_SCAN_OFF", "FELUCCA_RIC_PERF_EXCITE", "FELUCCA_RIC_PERF_PROFILE_OFF", "FELUCCA_RIC_DMA_256"):
        v = os.environ.get(flag)    # unset: the default in firmware/src/felucca.c
        if flag == "FELUCCA_RIC" and RIC_RINGS_ONLY_LINK:
            continue  # the Rings-only link explicitly enables the shared C ABI anchor below
        if v in ("0", "1"):
            flags.append(f"-D{flag}={v}")
    if RIC_RINGS_ONLY_LINK:
        # The C boot anchor must retain the Rings-only ABI just as it does in
        # the combined diagnostic build; this does not construct or run DSP.
        flags.append("-DFELUCCA_RIC=1")
    v = os.environ.get("FELUCCA_USB_LAYOUT")   # firmware/src/usb.c: how the USB composite presents itself (#67), 0..3
    if v in ("0", "1", "2", "3"):
        flags.append(f"-DFELUCCA_USB_LAYOUT={v}")
    flags.append(f'-DFELUCCA_ID="{PRODUCT}"')
    if VERSION:
        flags.append(f'-DFELUCCA_VERSION="{VERSION}"')
    # felucca.c goes to LLVM IR without the optimizer, the main-loop functions (UI, stores, editor) are
    # marked minsize (tools/size_fns.py), then the IR is compiled at -Os. FELUCCA_SIZE=0: -Os everywhere
    size = os.environ.get("FELUCCA_SIZE") != "0"
    cmain = (("cc", *flags, "-S", "-emit-llvm", "-Xclang", "-disable-llvm-optzns", "-c",
              FW / "src" / "felucca.c", "-o", OUT / "felucca.ll") if size else
             ("cc", *flags, "-c", FW / "src" / "felucca.c", "-o", OUT / "felucca.o"))
    (OUT / "fm1_cpu1.o").unlink(missing_ok=True)
    tc_all(("cc", "-c", hal_file("crt0.S"), "-o", OUT / "crt0.o"),
           ("cc", "-c", hal_file("fm1_vec.S"), "-o", OUT / "fm1_vec.o"),
           ("cc", "-c", hal_file("fm1_isr.S"), "-o", OUT / "fm1_isr.o"),
           *([("cc", "-c", hal_file("fm1_cpu1.S"), "-o", OUT / "fm1_cpu1.o")] if CPU2 else []),
           cmain)
    if size:
        subprocess.run([sys.executable, SRC / "tools" / "size_fns.py", OUT / "felucca.ll", OUT / "felucca_size.ll"],
                       check=True)
        frame_flags = ["-Wframe-larger-than=0"] if os.environ.get("FELUCCA_STACK_USAGE_DIAG") == "1" else []
        tc("cc", *[f for f in flags if not f.startswith(("-I", "-D", "-W"))], *frame_flags, "-c",
           OUT / "felucca_size.ll", "-o", OUT / "felucca.o")
        if os.environ.get("FELUCCA_STACK_USAGE_DIAG") == "1":
            # The linked size-optimized LLVM IR does not retain all frontend
            # frame diagnostics. Compile the amalgamated C TU directly as a
            # separate, unlinked diagnostic object to measure ISR/mixer frames.
            tc("cc", *flags, "-c", FW / "src" / "felucca.c",
               "-o", OUT / "felucca_stack_diag.o")
    dsp_objects = []
    if RIC_LINK and RIC_RINGS_ONLY_LINK:
        raise SystemExit("FELUCCA_RIC and FELUCCA_RIC_RINGS_ONLY are mutually exclusive")
    if (RIC_LINK or RIC_RINGS_ONLY_LINK) and (RINGS_BENCH_DIAG or REVERB_BENCH_DIAG):
        raise SystemExit("Rings DSP link modes and standalone benchmark diagnostics are mutually exclusive")
    if RIC_LINK or RIC_RINGS_ONLY_LINK:
        dsp_env = os.environ.copy()
        if RIC_RINGS_ONLY_LINK:
            # Keep the nested target compile and application object in the
            # same strict Rings-only profile; Clouds is absent in this image.
            dsp_env["FELUCCA_RIC_RINGS_ONLY"] = "1"
            dsp_env["FELUCCA_CLOUDS"] = "0"
        subprocess.run([sys.executable, SRC / "tools" / "check_upstream_dsp_compile.py", "--link-objects"],
                       cwd=SRC, check=True, env=dsp_env)
        link_name = "rings-only-link" if RIC_RINGS_ONLY_LINK else "rings-clouds-link"
        object_list = OUT / link_name / "objects.txt"
        if not object_list.is_file():
            raise SystemExit(f"{link_name} object manifest was not produced")
        dsp_objects = [SRC / p for p in object_list.read_text().splitlines() if p.strip()]
        if not dsp_objects:
            raise SystemExit(f"{link_name} object manifest is empty")
    elif RINGS_BENCH_DIAG or REVERB_BENCH_DIAG:
        if RINGS_BENCH_DIAG:
            subprocess.run([sys.executable, SRC / "tools" / "rings_delay_test" / "pi32v2_packed24_compile.py",
                            "--link-objects"], cwd=SRC, check=True)
            variant = "packed24" if RINGS_BENCH_PACKED24 else "float"
            bench_root = OUT / f"rings-bench-{variant}"
            object_list = bench_root / "objects.txt"
            if not object_list.is_file():
                raise SystemExit("Isolated Rings benchmark object manifest is missing")
            rings_objects = [SRC / p for p in object_list.read_text().splitlines() if p.strip()]
            if not rings_objects:
                raise SystemExit("Isolated Rings benchmark target object list is empty")
            dsp_objects.extend(rings_objects)
        # The fixed-point reverb is independent of Rings DSP and is only
        # linked when its own diagnostic boot path is requested.
        if REVERB_BENCH_DIAG:
            reverb_bench_root = OUT / "rings-stereo-reverb-bench"
            reverb_bench_root.mkdir(parents=True, exist_ok=True)
            reverb_object = reverb_bench_root / "rings_stereo_reverb.o"
            runner_object = reverb_bench_root / "rings_stereo_reverb_benchmark.o"
            cflags = ["-Os", "-ffunction-sections", "-fdata-sections",
                      "-Ifirmware/src", "-Itests", "-Wall", "-Wextra"]
            tc("cc", *cflags, "-c", FW / "src" / "rings_stereo_reverb.c",
               "-o", reverb_object)
            tc("cc", *cflags, "-c", SRC / "tests" / "rings_stereo_reverb_benchmark.c",
               "-o", runner_object)
            dsp_objects.extend([reverb_object, runner_object])

    elf = OUT / "felucca.elf"
    link_libdir = ("/opt/jieli/pi32v2/lib/r3" if use_docker()
                    else str(toolchain() / "pi32v2" / "lib" / "r3"))
    dsp_libraries = (["--start-group", f"{link_libdir}/libm.a",
                      f"{link_libdir}/libcompiler_rt.a", "--end-group"] if (RIC_LINK or RIC_RINGS_ONLY_LINK or RINGS_BENCH_DIAG or REVERB_BENCH_DIAG) else [])
    link_args = ["-T", FW / "app.ld", "-Map", OUT / "felucca.map", OUT / "crt0.o", OUT / "fm1_vec.o", OUT / "fm1_isr.o",
                 *([OUT / "fm1_cpu1.o"] if CPU2 else []), OUT / "felucca.o", *dsp_objects, *dsp_libraries, "-o", elf]
    if RIC_LINK and not RIC_RUNTIME_PACKAGE:
        # Keep an ELF and map even when the deliberately full stock buffers exceed SRAM.
        # The opt-in runtime package must use a normal enforcing link.
        link_args.insert(0, "--noinhibit-exec")
    if os.environ.get("FELUCCA_LINK_GC") == "1":
        # Diagnostic-only comparison: discard unreferenced function/data sections.
        link_args.insert(0, "--gc-sections")
    tc("pi32v2/bin/ld", *link_args, allow_memory_overflow=RIC_LINK)
    if RIC_LINK and (OUT / "felucca.map").is_file():
        shutil.copy2(OUT / "felucca.map", OUT / "rings-clouds.felucca.map")
    if RIC_RINGS_ONLY_LINK and (OUT / "felucca.map").is_file():
        shutil.copy2(OUT / "felucca.map", OUT / "rings-only.felucca.map")
    for sect in ("text.bin", "data.bin", "ramtext.bin", "c1text.bin"):   # (c1text.bin: before the BSP, its own section)
        (OUT / sect).unlink(missing_ok=True)
    *_, syms, dis, rt, sections = tc_all(("common/bin/objcopy", "-O", "binary", "-j", ".text", elf, OUT / "text.bin"),
                               ("common/bin/objcopy", "-O", "binary", "-j", ".data", elf, OUT / "data.bin"),
                               ("common/bin/objcopy", "-O", "binary", "-j", ".ram_text", elf, OUT / "ramtext.bin"),
                               ("common/bin/objdump", "-t", elf),
                               ("common/bin/objdump", "-d", elf),
                               ("common/bin/objdump", "-d", "-j", ".ram_text", elf),
                               ("common/bin/objdump", "-h", elf))
    (OUT / "felucca.dis").write_text(dis)
    (OUT / "felucca.symbols.txt").write_text(syms)
    (OUT / "felucca.sections.txt").write_text(sections)
    if RIC_LINK:
        # Keep the exact diagnostic-link disassembly: the lean build later overwrites felucca.dis.
        shutil.copy2(OUT / "felucca.dis", OUT / "rings-clouds.felucca.dis")
        shutil.copy2(OUT / "felucca.symbols.txt", OUT / "rings-clouds.felucca.symbols.txt")
        shutil.copy2(OUT / "felucca.sections.txt", OUT / "rings-clouds.felucca.sections.txt")
    if RIC_RINGS_ONLY_LINK:
        shutil.copy2(OUT / "felucca.symbols.txt", OUT / "rings-only.felucca.symbols.txt")
        shutil.copy2(OUT / "felucca.sections.txt", OUT / "rings-only.felucca.sections.txt")

    def symv(name):
        return int(re.search(r"^([0-9a-f]+) .*\s" + name + r"$", syms, re.M).group(1), 16)
    img = bytearray((OUT / "text.bin").read_bytes())
    # .ram_text (with .c1_text in it) and .data follow .text at their load addresses; main copies them by words
    for sect, lname in (("ramtext.bin", "_rt_load"), ("data.bin", "_data_load")):
        load = symv(lname)
        if load % 4:
            raise SystemExit(f"{lname} {load:#x} is not word aligned")
        blob = (OUT / sect).read_bytes() if (OUT / sect).exists() else b""
        if blob:
            if load - APP_XIP < len(img):
                raise SystemExit(f"{lname} overlaps the image")
            img += b"\xff" * (load - APP_XIP - len(img))
            img += blob
    img += b"\xff" * (-len(img) % 4)
    (OUT / "felucca.bin").write_bytes(img)
    return bytes(img), syms, dis, rt


def symv_in(syms, name):
    m = re.search(r"^([0-9a-f]+) .*\s" + name + r"$", syms, re.M)
    return int(m.group(1), 16) if m else 0


def check(img, syms, dis, rt):
    errors, notes = [], []
    m = re.search(r"^([0-9a-f]+) .*\s_start$", syms, re.M)
    if not m or int(m.group(1), 16) != APP_XIP:
        errors.append(f"_start is not at {APP_XIP:#x}")
    if img[:4] != bytes.fromhex("04818000"):
        errors.append(f"image starts with {img[:4].hex()}, not the entry stub")
    # RAM code runs with the flash off: no calls into XIP. The second core's waiting loop (.c1_text, linked into
    # .ram_text between _c1_start and _c1_end: one PC-limit window) calls only its job, through the pointer core 0
    # handed it (a register: "call rN")
    rt_calls, c1_calls, c1_insns, rt_insns = [], [], 0, 0
    c1_lo = symv_in(syms, "_c1_start")
    c1_hi = symv_in(syms, "_c1_end")
    for ln in rt.splitlines():
        mm = LINE.match(ln)
        if not mm:
            continue
        if c1_lo <= int(mm.group(1), 16) < c1_hi:
            c1_insns += 1
            if re.search(r"\bcall\b", ln) and not re.search(r"\bcall\s+r\d+\b", ln):
                c1_calls.append(ln.strip())
        else:
            rt_insns += 1
            if re.search(r"\bcall\b", ln):
                rt_calls.append(ln.strip())
    if rt_calls:
        errors.append(f".ram_text contains calls: {rt_calls[:3]}")
    else:
        notes.append(f".ram_text: {rt_insns} insns, no calls")
    c1_syms = re.findall(r"\s(fm1_cpu1_(?!stop)\w+)$", syms, re.M)
    if not CPU2:                    # FELUCCA_CPU2=0: nothing of the second core (no stack, waiting loop, mailbox)
        if c1_insns or c1_syms:
            errors.append(f"FELUCCA_CPU2=0 build holds second-core code or data: {sorted(set(c1_syms))[:4]}")
        else:
            notes.append("one core: no second-core code, stack or mailbox")
    elif c1_calls:
        errors.append(f".c1_text calls other than its job: {c1_calls[:3]}")
    elif not c1_insns:
        errors.append(".c1_text: the second core's waiting loop is missing (firmware/bsp/chip/fm1_cpu1.h fm1_cpu1_main)")
    else:
        notes.append(f".c1_text: {c1_insns} insns, only its job called")
    for ln in dis.splitlines():     # nothing may call or load an address in the chip ROM
        mm = LINE.match(ln)
        if not mm:
            continue
        for v in re.findall(r"= (-?\d+) <|call -?\d+ <[^:>]*: ([0-9a-f]+) >", mm.group(3)):
            val = (int(v[0]) & 0xFFFFFFFF) if v[0] else int(v[1], 16) & 0xFFFFFFFF
            if 0xFFC00000 <= val < 0xFFD00000:
                errors.append(f"reference to ROM address {val:#010x}")
    if len(img) > APP_SLOT:
        if RIC_LINK and not RIC_RUNTIME_PACKAGE:  # this deliberately full link is memory-only, never packaged or flashed
            notes.append(f"diagnostic image {len(img)} B exceeds the app slot (expected for RIC_LINK memory audit)")
        else:
            errors.append(f"image {len(img)} B exceeds the app slot")

    def sym(name):
        mm = re.search(r"^([0-9a-f]+) .*\s" + name + r"$", syms, re.M)
        return int(mm.group(1), 16) if mm else 0
    region = ld_regions()
    ram_org, ram_len = region["RAM"]
    pool_len = region["POOL"][1]
    bss = sym("_bss_end") - ram_org
    pool = sym("_pool_end") - sym("_pool_start")
    ram_free = ram_len - bss
    pool_free = pool_len - pool
    notes.append(f"image {len(img)} B; RAM .data+.bss {bss} B of {ram_len}; free {ram_free} B; POOL {pool} B of {pool_len}; free {pool_free} B")
    if RIC_LINK:
        required = (
            "ric_dsp_link_anchor", "ric_dsp_construct", "ric_dsp_init",
            "ric_rings_part_storage", "ric_rings_strummer_storage", "ric_rings_strummer_process",
            "ric_clouds_processor_storage", "ric_clouds_large_buffer",
            "ric_clouds_small_buffer", "ric_rings_process", "ric_rings_process_events",
            "ric_clouds_process",
        )
        missing = [name for name in required if not symv_in(syms, name)]
        if missing:
            errors.append("Rings/Clouds C ABI link roots missing from final map: " + ", ".join(missing))
        else:
            def symbol_size(name):
                for line in syms.splitlines():
                    fields = line.split()
                    if len(fields) >= 5 and fields[-1] == name:
                        try:
                            return int(fields[-2], 16)
                        except ValueError:
                            pass
                return 0
            measured = {
                "Rings Part": symbol_size("ric_rings_part_storage"),
                "Rings Strummer": symbol_size("ric_rings_strummer_storage"),
                "Clouds processor": symbol_size("ric_clouds_processor_storage"),
                "Clouds large buffer": symbol_size("ric_clouds_large_buffer"),
                "Clouds small buffer": symbol_size("ric_clouds_small_buffer"),
            }
            notes.append("Rings/Clouds C ABI retained symbols: " + ", ".join(f"{k} {v} B" for k, v in measured.items()))
            # Five-model product overlay, measured with the same non-TEST
            # target flags as rings_clouds_abi.cc (not upstream six-model sizes).
            expected = {
                "Rings Part": 61804, "Rings Strummer": 1832, "Clouds processor": 8684,
                # Stereo Spectral/WSOLA-safe profile: two 51,904 B recording
                # channels plus the pinned 53,376 B workspace in the large buffer.
                "Clouds large buffer": 105280, "Clouds small buffer": 51904,
            }
            for name, size in expected.items():
                if measured[name] != size:
                    errors.append(f"{name} map size {measured[name]} B differs from target class/buffer size {size} B")
            if not (OUT / "rings-clouds.felucca.map").is_file():
                errors.append("Rings/Clouds diagnostic linker map was not preserved")
    if (OUT / "felucca.map").is_file():
        notes.append("linker map: build/felucca.map (symbol-level placement and section contributions)")
    if (OUT / "felucca.sections.txt").is_file():
        notes.append("section table: build/felucca.sections.txt")
    if region["RAM"][0] + ram_len != region["POOL"][0]:
        errors.append("app.ld: POOL does not start where RAM ends")
    if ram_len - bss < 4096:                      # keep >= 4 KiB of .bss spare (state the audio side touches)
        errors.append(f"RAM headroom {ram_len - bss} B < 4096 B")
    if pool_len - pool < 8192:                    # keep >= 8 KiB of the pool spare
        errors.append(f"pool headroom {pool_len - pool} B < 8192 B")
    return errors, notes


# Every hardware register access lives in hal/. In src/, engines/src/ and loader/ (comments stripped):
#  - no volatile pointer cast, except of a C object's address (`*(volatile T *)&x`: a read-once
#    of a RAM flag shared with an ISR, e.g. usb.c ota_wire_send);
#  - no literal in a register or reserved window (core SFRs 0x10000-0x13FFF, SFC 0x40000-0x43FFF,
#    GPIO/IOMAP 0x50000-0x51FFF, CPU 0x1EE0000-0x1EEFFFF, RAM top 0x01C7F000- (boot info,
#    mailbox, vectors), XIP 0x02000000-0x020FFFFF);
#  - no inline asm, except the empty compiler barrier RING_PUBLISH() (emits no instruction);
#  - no HAL register macro (a hal/ #define that is, or expands to, a volatile access).
# Linker symbols (_bss_start[], _rt_load[], ...) are plain C objects and pass.
MMIO_LIT = re.compile(r"\b0x0*(1[0-3][0-9a-f]{3}|4[0-3][0-9a-f]{3}|5[01][0-9a-f]{3}|1ee[0-9a-f]{4}|"
                      r"1c7f[0-9a-f]{3}|20[0-9a-f]{5})u?l?\b", re.I)
MMIO_CAST = re.compile(r"\(\s*(?:const\s+)?volatile\b[^()]*\*\s*\)(?!\s*&)")
MMIO_ASM = re.compile(r"\b(?:__asm__|asm)\b(?!\s+volatile\s*\(\s*\"\"\s*:::\s*\"memory\"\s*\))")


def mmio_check():
    def strip(s):
        s = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), s, flags=re.S)
        return re.sub(r"//[^\n]*", "", s)
    defs = {}
    for h in sorted(h for d in HAL_DIRS for h in d.glob("*.h")):
        for m in re.finditer(r"^#define\s+(\w+)(?:\([^)]*\))?\s+(.*)$", strip(h.read_text()), re.M):
            defs[m.group(1)] = m.group(2)
    regs = {n for n, b in defs.items() if re.search(r"\bvolatile\b", b)}
    while True:                                   # macros built on register macros (FM1_WR_LIMIT_H -> FM1_X2)
        more = {n for n, b in defs.items() if n not in regs and set(re.findall(r"\w+", b)) & regs}
        if not more:
            break
        regs |= more
    errors = []
    for f in sorted([*(FW / "src").glob("*.[ch]"), *(FW / "engines" / "src").glob("*.[ch]"),
                     *(FW / "loader").glob("*.c")]):
        for no, ln in enumerate(strip(f.read_text()).splitlines(), 1):
            where = f"{f.relative_to(FW)}:{no}"
            for rx, what in ((MMIO_LIT, "register/window address"), (MMIO_CAST, "volatile pointer cast"),
                             (MMIO_ASM, "inline asm")):
                m = rx.search(ln)
                if m:
                    errors.append(f"{where}: {what} outside hal/ ({m.group(0).strip()}); add a hal/ helper")
            used = set(re.findall(r"\b[A-Z_][A-Z0-9_]*\b", ln)) & regs
            if used:
                errors.append(f"{where}: HAL register macro {sorted(used)[0]} outside hal/; use a hal/ helper")
    return errors


def main():
    global PRODUCT, VERSION
    ap = argparse.ArgumentParser()
    ap.add_argument("--release", metavar="X.Y", help="release build: identity FM-1_9XY, version string vX.Y")
    ap.add_argument("--sdk", type=Path, help="JieLi AC79 SDK checkout (default: $AC79_SDK)")
    a = ap.parse_args()
    name = "felucca.fwsc"
    if a.release:                   # one digit each: the identity has room for two (X.Y.Z and X.Y.Z.W keep X.Y's)
        m = re.fullmatch(r"(\d)\.(\d)(?:\.\d){0,2}(-[A-Za-z0-9]+)?", a.release)
        if not m:
            raise SystemExit(f"--release {a.release}: use X.Y, X.Y.Z, X.Y.Z.W or X.Y-suffix, one digit each")
        PRODUCT = "FM-1_9" + m[1] + m[2]
        VERSION = "v" + a.release.lower()      # e.g. v1.0, v1.1-rc1
        name = f"felucca-{a.release}.fwsc"
    if not (FW / "engines" / "src" / "felucca_engine.h").exists():
        raise SystemExit("firmware/engines is empty: the Felucca-Engines submodule "
                         "(git submodule update --init, or clone with --recurse-submodules)")
    if not (FW / "bsp" / "chip" / "fm1_cc.h").exists():
        raise SystemExit("firmware/bsp is empty: the felucca-bsp submodule "
                         "(git submodule update --init, or clone with --recurse-submodules)")
    if RIC_RUNTIME and not RIC_LINK:
        raise SystemExit("FELUCCA_RIC_RUNTIME=1 requires FELUCCA_RIC=1 so the Rings/Clouds DSP objects are linked")
    fm1pkg_make.SDK = a.sdk
    for rel, sha in SDK_SHA256.items():          # fail early without the SDK
        if hashlib.sha256(fm1pkg_make.sdk_file(rel)).hexdigest() != sha:
            print(f"warning: SDK {rel} differs from AC79NN_SDK_V1.2.1; the package will not match the reference")
    OUT.mkdir(parents=True, exist_ok=True)
    with ThreadPoolExecutor(2) as ex:
        gen, ldr = ex.submit(generate), ex.submit(build_loader)
        gen.result()
        ota = ldr.result()
    img, syms, dis, rt = build_app()
    errors, notes = check(img, syms, dis, rt)
    hal_err = mmio_check()
    errors += hal_err
    if not hal_err:
        notes.append("register access: hal/ only (src/, engines/src/, loader/ clean)")
    for n in notes:
        print("  ok   ", n)
    for e in errors:
        print("  FAIL ", e)
    if errors:
        raise SystemExit("build: checks failed")
    if (RIC_LINK and not RIC_RUNTIME_PACKAGE) or RIC_RINGS_ONLY_LINK:  # only memory-only profiles stop before packaging
        label = "RIC_LINK" if RIC_LINK else "RIC_RINGS_ONLY_LINK"
        print(f"{label} diagnostic complete; no firmware package written.")
        return 0
    pkg = fm1pkg_make.ufw(fm1pkg_make.flash_image(img, fm1pkg_make.KEY), ota, PRODUCT)
    (OUT / name).write_bytes(pkg)
    att = SRC / "assets" / "samples-cc0" / "ATTRIBUTION.txt"
    if att.exists():
        shutil.copy(att, OUT / "ATTRIBUTION.txt")
    print(f"app      {OUT / 'felucca.bin'}  {len(img)} B")
    print(f"loader   {LDR / 'ota.bin'}  {len(ota)} B")
    print(f"package  {OUT / name}  {len(pkg)} B, identity {PRODUCT}")
    if a.release:                   # what a release carries: the package, the app and every licence they need
        rel = OUT / f"release-{a.release}"
        shutil.rmtree(rel, ignore_errors=True)
        (rel / "LICENSES").mkdir(parents=True)
        app = f"felucca-{a.release}-app.bin"
        (rel / name).write_bytes(pkg)
        (rel / app).write_bytes(img)
        (rel / "SHA256SUMS").write_text("".join(f"{hashlib.sha256(b).hexdigest()}  {n}\n"
                                                for n, b in ((name, pkg), (app, bytes(img)))))
        for f in sorted((SRC / "LICENSES").glob("*.txt")):
            shutil.copy(f, rel / "LICENSES" / f.name)
        if not (rel / "LICENSES" / "MIT-Felucca-Engines.txt").exists():     # ANALOG LOFI TRIO WHEEL NOISE PHASE (engines/)
            raise SystemExit("release: LICENSES/MIT-Felucca-Engines.txt is missing")
        if not (rel / "LICENSES" / "MPL-2.0-felucca-bsp.txt").exists():     # the hardware layer (bsp/)
            raise SystemExit("release: LICENSES/MPL-2.0-felucca-bsp.txt is missing")
        shutil.copy(FW / "bsp" / "NOTICE", rel / "LICENSES" / "NOTICE-felucca-bsp.txt")   # its authors and origins
        for doc in ("LICENSE", "LICENSING.md"):
            shutil.copy(SRC / doc, rel / doc)
        if att.exists():
            shutil.copy(att, rel / "ATTRIBUTION.txt")
        print(f"release  {rel}/")
    return 0


if __name__ == "__main__":
    sys.exit(main())
