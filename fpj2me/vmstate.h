/* Everything a module defines at file scope (variables that are written to, not the tables that are const) goes into two named
   sections, "vmdata" (initialised) and "vmbss" (zero). The linker script gives them start/end symbols, so main.c can take a copy of
   the initial values before the first game and put them back after it: that is how the VM is reset for a second game in the same run
   (return to the GUI). Hardware and platform state (main.c, jz.c, the libc) is not in these sections and is left alone. */
#pragma clang section bss="vmbss" data="vmdata"
