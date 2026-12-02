# Credits

fpj2me stands on other people's work. Thank you.

- **[FPDoom](https://github.com/ilyakurdyukov/fpdoom) by Ilya Kurdyukov** – the platform this runs on: the SC6531E start-up code, hardware drivers (LCD, keypad, SD card, USB), build system, and much of the code structure that fpj2me inherits. Public domain.
- **[spreadtrum_flash](https://github.com/ilyakurdyukov/spreadtrum_flash) / spd_dump by Ilya Kurdyukov** – tooling used to load and test builds on the phone (`libc_server`).
- **JSR-184 (Mobile 3D Graphics API for J2ME)** – the specification, and the javadoc mirror at [nikita36078/J2ME_Docs](https://github.com/nikita36078/J2ME_Docs), used as the API reference for the M3G implementation.
- **[J2ME Loader](https://github.com/nikita36078/J2ME-Loader)** – observed as a behaviour reference for how MIDlets are expected to run.
- **zlib's `puff.c` by Mark Adler** – the model for the small inflate decoder in the runtime library.
- **DejaVu fonts / Bitstream Vera** – glyph bitmaps in `fontdata.c` are generated from DejaVu Sans Condensed; see [LICENSE-fonts.txt](fpj2me/LICENSE-fonts.txt).
- **ARM** – documentation of the ARM926EJ-S and Jazelle hardware.

If you contributed or inspired something here and are missing, please open an issue.
- **LLVM compiler-rt** – `toolchain/libbuiltins.a` (soft-float and division helpers for ARMv5); Apache-2.0 with LLVM exceptions, see `toolchain/LICENSE-llvm-compiler-rt.txt`.
