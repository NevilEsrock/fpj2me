/* The file helpers of the file manager (fpfm/fs.c) are reused for the GUI: folders, delete, mkdir on the phone's FAT.
   The USB-boot build has no FAT access of its own, so the GUI sees an empty card there. */
#if defined(LIBC_SDIO) && LIBC_SDIO >= 3
#include "../../fpfm/fs.c"
#else
#include <stdlib.h>
#include "../../fpfm/fs.h"
int (*fs_progress)(uint32_t, uint32_t);
int fs_list(const char *d, fs_ent **o, int *n) { (void)d; *o = NULL; *n = 0; return -1; }
int fs_isdir(const char *p) { (void)p; return 0; }
int fs_exists(const char *p) { (void)p; return 0; }
int fs_readonly(const char *p) { (void)p; return 0; }
int fs_remove(const char *p) { (void)p; return -1; }
int fs_remove_force(const char *p) { (void)p; return -1; }
int fs_mkdir(const char *p) { (void)p; return -1; }
int fs_copyfile(const char *a, const char *b) { (void)a; (void)b; return -1; }
int fs_short_name(const char *d, const char *n, char *o) { (void)d; (void)n; (void)o; return -1; }
int fs_move(const char *a, const char *b, const char *c) { (void)a; (void)b; (void)c; return -1; }
void fs_sync(void) {}
#endif
