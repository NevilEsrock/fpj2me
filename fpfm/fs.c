#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fs.h"

#ifdef FP_PHONE
#include "microfat.h"
#include "fatfile.h"
extern int fat_mkdir(const char *name);

typedef struct { fs_ent *v; int n, cap, err; } lst_t;
static int lst_cb(void *cbdata, fat_entry_t *p, const char *name) {
	lst_t *l = cbdata;
	fs_ent *e;
	if (name[0] == '.' && (!name[1] || (name[1] == '.' && !name[2]))) return 0;
	if (l->n >= 3000) return 1; /* damaged folders can hold endless garbage entries */
	if (l->n >= l->cap) {
		int nc = l->cap ? l->cap * 2 : 64;
		fs_ent *nv = realloc(l->v, nc * sizeof(fs_ent));
		if (!nv) { l->err = 1; return 1; }
		l->v = nv; l->cap = nc;
	}
	e = &l->v[l->n++];
	strncpy(e->name, name, sizeof(e->name) - 1); e->name[sizeof(e->name) - 1] = 0;
	e->dir = (p->entry.attr & FAT_ATTR_DIR) != 0;
	e->size = e->dir ? 0 : p->entry.size;
	return 0;
}
int fs_list(const char *dir, fs_ent **out, int *n) {
	fatdata_t *fd = &fatdata_glob;
	lst_t l; unsigned clust;
	l.v = NULL; l.n = l.cap = l.err = 0;
	clust = fat_dir_clust(fd, dir);
	if (!clust) return -1;
	fat_enum_name(fd, clust, lst_cb, &l);
	if (l.err) { free(l.v); return -1; }
	*out = l.v; *n = l.n;
	return 0;
}
int fs_isdir(const char *path) {
	fat_entry_t *p;
	if (!path[1]) return 1;
	p = fat_find_path(&fatdata_glob, path);
	return p && (p->entry.attr & FAT_ATTR_DIR);
}
int fs_exists(const char *path) {
	if (!path[1]) return 1;
	return fat_find_path(&fatdata_glob, path) != NULL;
}
void fs_sync(void) { fat_flush_buf1(&fatdata_glob); fat_flush_buf2(&fatdata_glob); }
int fs_readonly(const char *path) {
	fat_entry_t *p;
	if (!path[1]) return 0;
	p = fat_find_path(&fatdata_glob, path);
	return p && (p->entry.attr & 1);
}
/* Remove a folder even if it is not empty or damaged: only its own entry and its own cluster chain are freed. */
int fs_remove_force(const char *path) {
	fatdata_t *fd = &fatdata_glob;
	fat_entry_t *p = fat_find_path(fd, path);
	if (!p) return -1;
	fat_delete_entry(fd, p);
	fs_sync();
	return 0;
}
int fs_remove(const char *path) {
	fatdata_t *fd = &fatdata_glob;
	fat_entry_t *p = fat_find_path(fd, path);
	if (!p) return -1;
	if (p->entry.attr & FAT_ATTR_DIR) {
		unsigned c = fat_entry_clust(p);
		if (c && fat_rmdir_check(fd, c)) return -2; /* not empty */
		p = fat_find_path(fd, path);
		if (!p) return -1;
	}
	fat_delete_entry(fd, p);
	fs_sync();
	return 0;
}
int fs_move(const char *src, const char *dstdir, const char *newname) {
	unsigned dc = fat_dir_clust(&fatdata_glob, dstdir);
	if (!dc) return -1;
	return fat_move_entry(&fatdata_glob, src, dc, newname);
}
int fs_mkdir(const char *path) {
	int r = fat_mkdir(path);
	fs_sync();
	return r ? 0 : -1;
}
#else
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <strings.h>
int fs_list(const char *dir, fs_ent **out, int *n) {
	DIR *d = opendir(dir); struct dirent *de; fs_ent *v = NULL; int c = 0, cap = 0;
	if (!d) return -1;
	while ((de = readdir(d))) {
		char full[1024]; struct stat st; fs_ent *e;
		if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..")) continue;
		snprintf(full, sizeof full, "%s/%s", dir, de->d_name);
		if (stat(full, &st)) continue;
		if (c >= cap) { cap = cap ? cap * 2 : 64; v = realloc(v, cap * sizeof(fs_ent)); }
		e = &v[c++];
		snprintf(e->name, sizeof e->name, "%s", de->d_name);
		e->dir = S_ISDIR(st.st_mode); e->size = e->dir ? 0 : st.st_size;
	}
	closedir(d); *out = v; *n = c; return 0;
}
int fs_isdir(const char *p) { struct stat st; return !stat(p, &st) && S_ISDIR(st.st_mode); }
int fs_exists(const char *p) { struct stat st; return !stat(p, &st); }
int fs_remove(const char *p) { return remove(p); }
int fs_remove_force(const char *p) { return remove(p); }
int fs_move(const char *s, const char *dd, const char *n) { char d[1024]; snprintf(d, sizeof d, "%s%s%s", dd, dd[1] ? "/" : "", n); return rename(s, d); }
int fs_mkdir(const char *p) { return mkdir(p, 0755); }
void fs_sync(void) {}
int fs_readonly(const char *p) { return access(p, W_OK) != 0; }
#endif

int (*fs_progress)(uint32_t done, uint32_t total);   /* called while copying; non-zero return cancels */
int fs_copyfile(const char *src, const char *dst) {
	FILE *a = fopen(src, "rb"), *b; unsigned char *buf; size_t n, bs = 65536; int err = 0; uint32_t done = 0, total = 0, last = 0;
	if (!a) return -1;
	fseek(a, 0, SEEK_END); total = (uint32_t)ftell(a); fseek(a, 0, SEEK_SET);
	buf = malloc(bs);
	if (!buf) { bs = 16384; buf = malloc(bs); }
	if (!buf) { fclose(a); return -1; }
	b = fopen(dst, "wb");
	if (!b) { free(buf); fclose(a); return -2; }
	while ((n = fread(buf, 1, bs, a)) > 0) {
		if (fwrite(buf, 1, n, b) != n) { err = 1; break; }
		done += (uint32_t)n;
		if (fs_progress && (done - last >= 131072 || done == total)) {
			last = done;
			if (fs_progress(done, total)) { err = 2; break; }
		}
	}
	fclose(b); fclose(a); free(buf);
	if (err == 2) fs_remove(dst);
	fs_sync();
	return err == 2 ? -4 : err ? -3 : 0;
}

/* Valid new name in `dir`: long names are supported by the platform FAT writer now.
   If `name` already exists in `dir`, a numbered variant (name_2.ext) is produced. out must hold 128 bytes. */
int fs_short_name(const char *dir, const char *name, char *out) {
	char path[512], base[112], ext[16]; const char *dot; size_t n = strlen(name), bl, i; int k;
	if (!n || n > 100) return -1;
	for (i = 0; i < n; i++) if ((unsigned char)name[i] < 32 || (unsigned char)name[i] > 126 || strchr("\\/:*?\"<>|", name[i])) return -1;
	if (name[0] == ' ' || name[n - 1] == ' ' || name[n - 1] == '.') return -1;
	snprintf(path, sizeof path, "%s%s%s", dir, dir[1] ? "/" : "", name);
	if (!fs_exists(path)) { snprintf(out, 128, "%s", name); return 0; }
	dot = strrchr(name, '.');
	if (dot && dot != name) { bl = (size_t)(dot - name); snprintf(ext, sizeof ext, "%s", dot); } else { bl = n; ext[0] = 0; }
	if (bl > 90) bl = 90;
	memcpy(base, name, bl); base[bl] = 0;
	for (k = 2; k < 1000; k++) {
		snprintf(out, 128, "%s_%d%s", base, k, ext);
		snprintf(path, sizeof path, "%s%s%s", dir, dir[1] ? "/" : "", out);
		if (!fs_exists(path)) return 0;
	}
	return -1;
}
