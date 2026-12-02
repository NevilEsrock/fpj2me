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
