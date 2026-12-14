# fpj2me

A J2ME virtual machine, for Unisoc/Spreadtrum SC6531E feature phones
, made utilizing the [FPDoom](https://github.com/ilyakurdyukov/fpdoom) project.

## Contents

| Folder | What it is |
|---|---|
| `fpj2me/` | A J2ME VM which comes with Jazelle hardware assist for supported devices. |
| `fpfm/` | File manager with text editing, checksum verification, limited multimedia capabilities etc. |
| `fpdoom/` | Platform code from FPDoom project which provides the code for start-up, LCD, keypad, SD/USB methods, and many more |
| `toolchain/` | Headers and compiler runtime needed by the clang ARMv5 build |

## fpj2me features

- Jazelle assist: Detects the presence of jazelle hardware and utilizes them if present which results in running java bytecode in hardware resulting in improved performance.
- Bytecode interpreter in C, mark-and-sweep GC.
- CLDC 1.1 / MIDP 2.0 runtime in Java: collections, strings, `java.io`, record stores, threads, timers.
- LCDUI (Canvas, Graphics, Image, Font, Form, List, Alert, TextBox, GameCanvas) with keypad mapping.
- JSR-184 (M3G) with a fixed-point software rasterizer: perspective-correct textures, depth buffer, fog, blending, lighting, morphing, keyframe animation, `.m3g` loading.
- Optional swap functionality for assisting in low RAM scenarios.
- Various configurable options such as screen scaling and rotation, frame limiter, configurable midlet screen size (documented in the config file `fpbin/fpjvm.cfg`).

## How to run

The device must be supported in [FPDoom](https://github.com/ilyakurdyukov/fpdoom) platform. Running this is the same way how any binaries are loaded, by the usual USB or SD boot methods, as mentioned in FPDoom project. 
If you are new to this, it is recommended to go through the FPDoom project first. Supporting new devices, docs on supported phones and instructions about using the platform tools are documented there.

## Building

See [BUILDING.md](BUILDING.md).

## Differences from upstream FPDoom in the platform code

Changed FAT code's working mechanism (`microfat.c`, `fatfile.c`) to support normal file handling, long names creation, etc. 
Experimentation on LCD command read/write hooks, this may get removed later if found no effect (`syscode.c`, enabled with `-DFPJVM_HOOKS`).

## Note

- This project is built using claude, using the sonnet 5.5 model.
- Based on the test results on my device this SoC is capable of running J2ME games that demand low to medium compute power(in java phone terms) even with jazelle assist, the games with resolutions 240x320 and below is the recommended range and games with jar sizes close to 1MiB or more is usually heavy for this chip. Since there can be multiple device variants for same game, choose the one that works better, it's usually the low size ones. Although for testing, heavy games with 240x320 res was used and optimized the VM to somehow run them(gameplay was still choppy) so that less demanding games can work better.
- For floating point calculations soft-float is used in this software, this costs come extra cycles. Therefore heavy float games can run slower. The absence of FPU in these chips is a setback.
- The recommended RAM size is 8MiB. Not that this won't work on devices with 4MiB, just that the RAM consumption will vary and increase with larger games
- There is support for 3D games, it's under experimentation, please don't expect decent performance from most of the games and they can even be rendered broken.
- The swap feature should not be considered as replacement for RAM, access speeds were somewhere under 1MiB/s in my device, which is slow and can vary from device to device.

## Disclaimer

- **Though the softwares or code provided here worked without any issues during testing on my device, this should be considered experimental, there's no warranty or guarantee given about the correct or safe working on the device. Therefore you have been warned. Use it at your own risk**
- This has been tested on only one device that I have, a HMD 130 Music. So I can't straight away confirm the compatibility with other devices supported in the FPDoom platform, please check it out yourself.
- Extensive testing and code refinment(by ai) based on test results, device responses, log data, observations etc was done in order to make sure that things runs properly and efficiently, yet this may not come on par with a code developed by an experienced programmer.
- Although the use of jazelle hardware does assist in improving a game's performance, this doesn't mean every game will run fast, as many games mostly 3D ones use C language as well, jazelle will execute only the java bytecode. Plus the performance of the device is limited here.
- Currently this is a project as a by-product of experimentation which is under work therefore little or major changes can occur any time.

## Credits

fpj2me project is based on many other works which can be seen in [CREDITS.md](CREDITS.md)
