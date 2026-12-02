# Building

Needs `clang`, `lld`, `llvm-objcopy`, `make`, a host `cc` (for the relocation packer) and, for the runtime jar, a JDK (8 or newer).

```
make -C pack_reloc                 # once: host tool used by the two-stage builds
```

## fpj2me (J2ME VM)

```
cd fpj2me
make TWO_STAGE=1 LIBC_SDIO=3 OBJDIR=obj_sd CC="clang --target=armv5te-none-eabi" OBJCOPY=llvm-objcopy \
     EXTRA_CFLAGS="-isystem ../toolchain -DFPJVM_HOOKS" LD_EXTRA="../toolchain/libbuiltins.a -Wl,-pie"
```

Result: `fpjvm.bin`. The USB-boot variant uses `TWO_STAGE=0 OBJDIR=obj_usb` and leaves out `LIBC_SDIO` and `-Wl,-pie`.
The binary and its settings file keep the historical names `fpjvm.bin` and `fpbin/fpjvm.cfg`.

Runtime jar (`fpjvm_rt.jar`, put next to `fpjvm.bin`): compile everything in `fpj2me/rt` with `javac -source 8 -target 8` against itself (`-bootclasspath` pointing at the output directory) and zip the classes.

Tests on a PC: see `fpj2me/tests/run_tests.sh`.

## fpfm (file manager)

```
cd fpfm && ./build.sh      # result: fpfm.bin
```

## Installing

Copy the `.bin` files to `fpbin/` on the SD card together with the `fpmenu` launcher files (`fpmenu/`, see the FPDoom documentation in this README's upstream: https://github.com/ilyakurdyukov/fpdoom) and `fpmenu/config.txt`. USB loading uses `libc_server`.

## How the SD card boot works, and what is fixed at build time

1. **Power-on.** A small boot stage (`sdboot/`, built per chip with `CHIP=N`) has been written into free space in the phone's flash. If one of the sdboot keys is held at power-on, it reads the FAT32 SD card and runs `fpbin/fpmain.bin`. (Holding the USB-boot key instead gives the USB loader, `libc_server`.)
2. **Launcher.** `fpmain.bin` is normally `fpmenu`. It reads `fpbin/config.txt`: the first line holds the common arguments (`--bright`, `--charge`, ...), the rest is the menu. When you pick an entry it copies a small file-reading routine into on-chip RAM and uses it to load the chosen `.bin` from the SD card into RAM, then jumps to it with the entry's arguments.
3. **Application (fpj2me, fpfm, ...).** From here the launcher is out of the picture. The application brings its own copy of the platform code (`fpdoom/`): it reads the chip ID, initialises the hardware, finds the LCD by reading its ID and looking it up in `fpdoom/lcd_config.h`, and drives the keypad, SD card and USB itself. Applications for the SD card must be built with `LIBC_SDIO=3`.

What this means:

- **Passed in at run time:** the launcher's command-line arguments and the RAM layout.
- **Inside each application binary, fixed when it is built:** the chip and LCD detection code, the table of known LCD panels, the keypad handling and all drivers. Supporting a new phone's LCD means adding it to `lcd_config.h` and rebuilding the applications. Updating the launcher alone does not add it.
- The boot stage in flash (`sdboot`) is separate: it is built per chip type and installed once with the `fphelper` tool from [spreadtrum_flash](https://github.com/ilyakurdyukov/spreadtrum_flash) (see `sdboot/README.md`).
