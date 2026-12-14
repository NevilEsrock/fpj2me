# fpj2me

A small J2ME (CLDC/MIDP) virtual machine for Unisoc/Spreadtrum SC6531E feature phones
(ARM926EJ-S, ~100 MHz, no FPU, 240x320 LCD), built on the [FPDoom](https://github.com/ilyakurdyukov/fpdoom) platform.
It runs unmodified `.jar` MIDlets from the phone's SD card.

Public domain ([Unlicense](../LICENSE)), like FPDoom. See [CREDITS.md](../CREDITS.md).

## What it has

- Bytecode interpreter written in C, with optional **Jazelle hardware assist** (the ARM926EJ-S core runs most integer bytecodes itself; the C interpreter handles the rest).
- Mark-and-sweep garbage collector with a size-binned allocator, optional swap file for picture data.
- CLDC 1.1 / MIDP 2.0 runtime library written in Java (`rt/`): collections, strings, `java.io`, record stores, threads, timers.
- LCDUI (Canvas, Graphics, Image, Font with built-in bitmap fonts, Form, List, Alert, TextBox, GameCanvas), key mapping for the phone keypad.
- **JSR-184 (M3G / Mobile 3D Graphics)** with a fixed-point software rasterizer: perspective-correct textures, depth buffer, fog, blending, lighting, morphing, keyframe animation, `.m3g` file loading.
- Nokia UI API pieces (`com.nokia.mid.ui`, `com.nokia.mid.sound` stand-ins) that many older games expect.
- Scaling/rotation of the game screen to the LCD, frame limiter, configurable screen size.
- A host (PC) build for testing, plus a Java test suite.

## Not implemented

SkinnedMesh, Mascot Capsule (Micro3D) and other vendor 3D APIs. The `javax.microedition.media` and `io` packages are API stand-ins: no sound output and no real networking.

## Layout

| Path | Contents |
|---|---|
| `*.c`, `*.h`, `jz_asm.s` | VM, loader, interpreter, GC, LCDUI, M3G rasterizer, Jazelle glue, phone entry point |
| `rt/` | Java runtime library sources (compiled into `fpjvm_rt.jar`) |
| `tests/` | Java test programs and `run_tests.sh` for the host build |
| `tools/genfont.py` | Generates `fontdata.c` from DejaVu Sans Condensed |
| `Makefile` | Phone build (uses the platform in `../fpdoom`) |

## Building

See [BUILDING.md](../BUILDING.md) in the repository root. The binary and settings file keep the names `fpjvm.bin` / `/fpbin/fpjvm.cfg`.

## Settings

On first start a commented `fpjvm.cfg` is written (`/fpbin/fpjvm.cfg` on the phone). Main keys: `lcd_resolution`, `midlet_resolution`, `scale`, `draw_direction`, `fps_limit`, `vsync`, `jazelle`, `swap`, `classpath`, `data_dir`. Every option is explained in the file itself.

## Host build and tests

`host_main.c` builds a PC executable (`gcc -O2 -I. *.c -lm -lpthread`, without the phone-only files `main.c`, `hooks.c`, `jz_asm.s`, `jzprobe.c`, using a stub for `jz.c`). Run `fpjvm -cp DIR -heap KB MainClass`. `tests/run_tests.sh` runs the test programs and compares their output.

## Compatibility notes

Kept on the wiki.
