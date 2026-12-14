#ifndef FS_H
#define FS_H
#include <stdint.h>
typedef struct { char name[120]; uint32_t size; unsigned char dir; } fs_ent;
/* all paths are absolute, '/' separated */
int fs_list(const char *dir, fs_ent **out, int *n);   /* malloc'd array, skips "." and ".." */
int fs_isdir(const char *path);
int fs_exists(const char *path);
int fs_readonly(const char *path);                     /* 1 if the read-only attribute is set */
int fs_remove(const char *path);                      /* file or empty folder */
int fs_remove_force(const char *path);               /* folder with damaged/unreadable content too */
int fs_mkdir(const char *path);
extern int (*fs_progress)(uint32_t done, uint32_t total);
int fs_copyfile(const char *src, const char *dst);   /* -4 = cancelled by fs_progress */
int fs_short_name(const char *dir, const char *name, char *out); /* make a valid unique 8.3 name */
int fs_move(const char *src, const char *dstdir, const char *newname8); /* no data copy */
void fs_sync(void);
#endif
