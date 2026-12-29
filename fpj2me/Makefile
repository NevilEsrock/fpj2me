NAME = fpjvm

APP_SRCS = hooks
VM_SRCS = jz_asm jzprobe jz main mem loader interp thread natives res fpmath lcdui jpeg m3g fontdata gui/gdraw gui/gui_ui gui/guiutil gui/gui gui/fsx
# OVL=1 (SD build): the GUI is a separate file, fpjvm_gui.bin, loaded only for -gui (see ovl_tool.py, ovl_load.c)
OVL ?= 0
ifeq ($(OVL),1)
VM_SRCS := $(filter-out gui/%,$(VM_SRCS)) ovl_load
endif
APP_OBJS1 = $(APP_SRCS:%=$(OBJDIR)/app/%.o)
APP_OBJS2 = $(VM_SRCS:%=$(OBJDIR)/app/%.o) $(if $(filter 1,$(OVL)),$(OBJDIR)/ovl_imports.o)

include ../buildinc.make

APP_CFLAGS += -std=gnu11 -O2 -DFP_PHONE
APP_CFLAGS += -I$(SYSDIR)

# The interpreter and drawing loops are much faster in ARM mode than in Thumb on ARM926.
HOT = interp mem lcdui jpeg thread natives m3g
$(HOT:%=$(OBJDIR)/app/%.o): APP_CFLAGS += -marm -O3

ifeq ($(OVL),1)
OVL_SRCS = gdraw gui_ui guiutil gui fsx ovl_entry
OVL_OBJS = $(OVL_SRCS:%=$(OBJDIR)/ovl/%.o)
OVL_BUILTINS ?= ../toolchain/libbuiltins.a
LLD ?= ld.lld
# the GUI is compiled without LTO and with long calls (every call goes through an address word, so the code can be placed anywhere)
OVL_CFLAGS = $(filter-out -flto,$(CFLAGS)) $(APP_CFLAGS) -fno-lto -mlong-calls
# drawing code in ARM mode, optimised for speed (the GUI is loaded into RAM only when used, so its size matters little)
$(OVL_SRCS:%=$(OBJDIR)/ovl/%.o): OVL_CFLAGS := $(filter-out -mthumb -Oz,$(OVL_CFLAGS)) -marm -O2
$(OBJDIR)/ovl/%.o: gui/%.c
	mkdir -p $(OBJDIR)/ovl
	$(CC) $(OVL_CFLAGS) -MMD -MP -MF $(@:.o=.d) $< -c -o $@
-include $(OVL_OBJS:.o=.d)
$(OBJDIR)/ovl_imports.c: $(OVL_OBJS) ovl_tool.py
	python3 ovl_tool.py imports $@ $(LLD) $(OVL_BUILTINS) $(OVL_OBJS)
$(OBJDIR)/ovl_imports.o: $(OBJDIR)/ovl_imports.c
	$(CC) $(filter-out -Oz -O2,$(CFLAGS)) -Os -fno-builtin -w $< -c -o $@
$(NAME)_gui.bin: $(OBJDIR)/$(NAME)_part2.elf $(OVL_OBJS) ovl.ld ovl_tool.py
	python3 ovl_tool.py link $< $@ $(LLD) ovl.ld $(OVL_BUILTINS) $(OVL_OBJS)
all: $(NAME)_gui.bin
endif
