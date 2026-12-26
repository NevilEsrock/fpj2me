NAME = fpjvm

APP_SRCS = hooks
VM_SRCS = jz_asm jzprobe jz main mem loader interp thread natives res fpmath lcdui jpeg m3g fontdata gui/gdraw gui/gui_ui gui/guiutil gui/gui gui/fsx
APP_OBJS1 = $(APP_SRCS:%=$(OBJDIR)/app/%.o)
APP_OBJS2 = $(VM_SRCS:%=$(OBJDIR)/app/%.o)

include ../buildinc.make

APP_CFLAGS += -std=gnu11 -O2 -DFP_PHONE
APP_CFLAGS += -I$(SYSDIR)

# The interpreter and drawing loops are much faster in ARM mode than in Thumb on ARM926.
HOT = interp mem lcdui jpeg thread natives m3g
$(HOT:%=$(OBJDIR)/app/%.o): APP_CFLAGS += -marm -O3
