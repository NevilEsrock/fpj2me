# Credits

The concept of fpj2me was made possible thanks to many peoples' work. Especially I have to thank Ilya Kurdyukov for the works on spreadtrum/unisoc chips and creating the FPDoom platform, without which nothing like this would have been possible.

- **[FPDoom](https://github.com/ilyakurdyukov/fpdoom) by Ilya Kurdyukov** - the platform this project utilizes for the SC6531E start-up code, hardware drivers (LCD, keypad, SD card), the `libc_server` which enabled the detailed testing of builds, and much of the code structure that fpj2me inherits.
- **[spreadtrum_flash](https://github.com/ilyakurdyukov/spreadtrum_flash) / spd_dump by Ilya Kurdyukov** - tooling used to load and run builds(`libc_server`) on the phone.
- **[J2ME Loader](https://github.com/nikita36078/J2ME-Loader)** - Used as a visual reference on how MIDlets are expected to run which helped in fixing graphical errors. I've been using the app since many years, taking this opportunity to thank Nikita Shakarun for creating J2ME Loader.
- **JSR-184 (Mobile 3D Graphics API for J2ME)** - the specification, and the javadoc mirror at [nikita36078/J2ME_Docs](https://github.com/nikita36078/J2ME_Docs), used as the API reference for the M3G implementation.
- **zlib's [puff.c](https://github.com/madler/zlib/tree/develop/contrib/puff) by Mark Adler** - the model for the small inflate decoder in the runtime library.
- **DejaVu fonts / Bitstream Vera** - glyph bitmaps in `fontdata.c` are generated from DejaVu Sans Condensed; see [LICENSE-fonts.txt](fpj2me/LICENSE-fonts.txt).
- **[jzvm](https://github.com/neuschaefer/jzvm) by J. Neuschäfer** - This project along with arm docs was referred to understand how the jazelle mechanism could be tapped. 
- **ARM** - for [documentation](https://support.arm.com/documentation/ddi0100/i/) on the Jazelle hardware.
- **LLVM compiler-rt** - `toolchain/libbuiltins.a` (soft-float and division helpers for ARMv5); Apache-2.0 with LLVM exceptions, see `toolchain/LICENSE-llvm-compiler-rt.txt`.

The code creation here was done by ai based on the ideas that I gave it, the way it thinks and works is due to training on a lot of data which were the works of a lot of people, so I thank all the original thinkers.

