NAME = fpfm

LVSRC := $(shell cd lvgl/src && find libs/bin_decoder core display draw indev layouts misc tick themes/lv_theme.c themes/simple widgets font stdlib osal lv_init.c -name '*.c' \
	| grep -v -e '/dma2d/' -e '/nema_gfx/' -e '/nxp/' -e '/opengles/' -e '/renesas/' -e '/sdl/' -e '/vg_lite/' \
	  -e '/arm2d/' -e '/helium/' -e '/neon/' -e '/riscv_v/' -e 'stdlib/micropython' -e 'stdlib/rtthread' -e 'stdlib/uefi' \
	  -e 'osal/lv_[a-np-z]' -e 'osal/lv_os_none' -e 'draw/eve' -e 'draw/espressif' -e 'draw/sw/lv_draw_sw_vector' \
	  -e 'draw/lv_draw_vector' -e 'draw/lv_draw_3d' | sed 's/\.c$$//')
LVSRC += osal/lv_os_none
LVSRC := $(sort $(LVSRC))

H264SRC := $(notdir $(wildcard h264bsd/*.c))
APP_SRCS = main fs fm cksum sysinfo audio media png h263 tjpgd/tjpgd $(H264SRC:%.c=h264bsd/%) $(LVSRC:%=lvgl/src/%)
APP_OBJS1 = $(OBJDIR)/app/hooks.o
APP_OBJS2 = $(APP_SRCS:%=$(OBJDIR)/app/%.o)

LIBC_SDIO = 3
include ../buildinc.make

APP_CFLAGS += -std=gnu11 -O2 -DFP_PHONE -DLV_USE_TJPGD=1 -DLV_CONF_INCLUDE_SIMPLE -I. -Itjpgd -Ih264bsd -Ilvgl -Ilvgl/src
APP_CFLAGS += -I$(SYSDIR) -Wno-unused-parameter
