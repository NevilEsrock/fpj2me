/* Entry table of the GUI overlay (fpjvm_gui.bin): the linker script puts it first in the image, main.c's loader calls through it. */
#include <stdint.h>
#include <stddef.h>
extern const char *gui_run(void);
extern int gui_keeps(void);
extern const char *gui_suspended(const char *jar);
extern void gui_arena_set(void *p, size_t n);
struct gui_ovl_api { uint32_t magic; const char *(*run)(void); int (*keeps)(void); const char *(*suspended)(const char *); void (*arena_set)(void *, size_t); };
__attribute__((section(".ovl_entry"), used)) const struct gui_ovl_api gui_ovl_api = { 0x4f475046u /* "FPGO" */, gui_run, gui_keeps, gui_suspended, gui_arena_set };
