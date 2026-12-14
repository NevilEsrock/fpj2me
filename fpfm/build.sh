#!/bin/sh
# usage: ./build.sh [extra make args]
cd "$(dirname "$0")"
exec make -j8 OBJDIR=obj_sd CC="clang --target=arm-none-eabi" LIBC_SDIO=3 LD_EXTRA="-Wl,-pie" OBJCOPY=llvm-objcopy EXTRA_CFLAGS="-I$PWD/inc -I$PWD/../fpdoom/libc" "$@"
