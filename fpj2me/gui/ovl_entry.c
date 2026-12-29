/* Entry table of the GUI overlay (fpjvm_gui.bin): the linker script puts it first in the image, main.c's loader calls through it. */
#include <stdint.h>
#include <stddef.h>
extern const char *gui_run(void);
extern int gui_keeps(void);
extern const char *gui_suspended(const char *jar);
extern void gui_arena_set(void *p, size_t n);
struct gui_ovl_api { uint32_t magic; const char *(*run)(void); int (*keeps)(void); const char *(*suspended)(const char *); void (*arena_set)(void *, size_t); };
__attribute__((section(".ovl_entry"), used)) const struct gui_ovl_api gui_ovl_api = { 0x4f475046u /* "FPGO" */, gui_run, gui_keeps, gui_suspended, gui_arena_set };

/* Division helpers: the main program has fast hand-written ones (asmcode.s), the compiler library's are much slower. The overlay's calls land on these
   stubs, which jump to the main program's routines through an address word (ovl_* are aliases defined in ovl_load.c; the word is relocated by the loader). */
__asm__(
".section .text.ovl_div,\"ax\",%progbits\n.arm\n.p2align 2\n"
".macro OVL_DIV name, target\n.global \\name\n.type \\name, %function\n\\name:\n\tldr pc, [pc, #-4]\n\t.word \\target\n.endm\n"
"OVL_DIV __aeabi_uidiv, ovl_uidiv\nOVL_DIV __aeabi_uidivmod, ovl_uidivmod\nOVL_DIV __aeabi_idiv, ovl_idiv\nOVL_DIV __aeabi_idivmod, ovl_idivmod\n"
".text\n");
