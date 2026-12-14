#!/bin/sh
cd "$(dirname "$0")"
SRC=$(cd lvgl/src && find libs/bin_decoder core display draw indev layouts misc tick themes/lv_theme.c themes/simple widgets font stdlib/builtin stdlib/clib stdlib/lv_mem.c osal/lv_os.c osal/lv_os_none.c lv_init.c -name '*.c' | grep -v -e '/dma2d/' -e '/nema_gfx/' -e '/nxp/' -e '/opengles/' -e '/renesas/' -e '/sdl/' -e '/vg_lite/' -e '/arm2d/' -e '/helium/' -e '/neon/' -e '/riscv_v/' -e 'draw/eve' -e 'draw/espressif' -e 'sw/lv_draw_sw_vector' -e 'draw/lv_draw_vector' -e 'draw/lv_draw_3d')
mkdir -p /tmp/fmhost
gcc -g -O0 -w -DLV_CONF_INCLUDE_SIMPLE -DLV_USE_TJPGD=1 $HOSTX -I. -Itjpgd -Ih264bsd -Ilvgl -Ilvgl/src fm.c fs.c cksum.c sysinfo.c audio.c media.c png.c h263.c tjpgd/tjpgd.c h264bsd/*.c host.c $(for f in $SRC; do echo lvgl/src/$f; done) -o /tmp/fmhost/fm
