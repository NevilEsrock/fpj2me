# fpj2me

A J2ME (CLDC/MIDP) virtual machine, and a file manager, for Unisoc/Spreadtrum SC6531E feature phones
(ARM926EJ-S, ~100 MHz, no FPU, 240x320 LCD, keypad), running on the [FPDoom](https://github.com/ilyakurdyukov/fpdoom) platform.

This repository is a fork of FPDoom by Ilya Kurdyukov, reduced to the platform code the two programs need. Public domain, see [LICENSE](LICENSE) and [CREDITS.md](CREDITS.md).

## Contents

| Folder | What it is |
|---|---|
| `fpj2me/` | The J2ME VM: interpreter with Jazelle hardware assist, garbage collector, LCDUI, JSR-184 (M3G) software 3D, Java runtime library (`rt/`), tests |
| `fpfm/` | File manager and media viewer built on LVGL. Contains third-party code; **its licences are in that folder** (`THIRD_PARTY_NOTICES.md`) |
| `fpdoom/` | Platform code from FPDoom: start-up, LCD/keypad/SD/USB drivers, FAT, libc subset |
| `fpmenu/`, `sdboot/`, `libc_server/`, `pack_reloc/`, `fptest/` | Launcher, SD boot stages, USB loader, relocation packer, hardware test, all from FPDoom |
| `toolchain/` | Headers and compiler runtime needed by the clang ARMv5 build |

## fpj2me features

- Bytecode interpreter in C with optional Jazelle assist; mark-and-sweep GC; optional swap file for picture data.
- CLDC 1.1 / MIDP 2.0 runtime in Java: collections, strings, `java.io`, record stores, threads, timers.
- LCDUI (Canvas, Graphics, Image, Font, Form, List, Alert, TextBox, GameCanvas) with keypad mapping.
- JSR-184 (M3G) with a fixed-point software rasterizer: perspective-correct textures, depth buffer, fog, blending, lighting, morphing, keyframe animation, `.m3g` loading.
- Screen scaling and rotation, frame limiter, configurable game screen size (`fpbin/fpjvm.cfg`, documented in the file).

Not implemented: SkinnedMesh, Micro3D and other vendor 3D APIs; the media and io packages are stand-ins (no sound output, no networking).
Compatibility notes live on the wiki.

## Building

See [BUILDING.md](BUILDING.md). Supported phones and the platform's general behaviour are documented upstream: https://github.com/ilyakurdyukov/fpdoom

## Differences from upstream FPDoom in the platform code

Added FAT rename/move and extra FAT handling (`microfat.c`, `fatfile.c`), and LCD command read/write hooks (`syscode.c`, enabled with `-DFPJVM_HOOKS`). Everything for other games and emulators was removed.
