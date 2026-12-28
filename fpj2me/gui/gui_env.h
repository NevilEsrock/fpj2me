/* What the GUI needs from the program around it (the phone front-end in main.c, or the PC preview in host.c). */
#ifndef GUI_ENV_H
#define GUI_ENV_H
#include <stdint.h>
#include <stddef.h>
uint16_t *genv_fb(int *w, int *h);               /* the LCD buffer */
void genv_present(void);                         /* show it (returns when the LCD has the picture) */
int genv_event(int *key, int *down);             /* next key event, 1 if there was one */
uint32_t genv_ms(void);
void genv_sleep(int ms);
const char *genv_data_dir(void);                 /* where the game data folders are, with a trailing '/' */
const char *genv_cfg_path(void);                 /* fpjvm.cfg */
void genv_folder_of(const char *jar, char *dir, size_t dn, char *folder);   /* data folder of a jar */
void genv_full_path(const char *jar, char *out, size_t n);
int genv_stats(char lines[][48], int max);        /* lines for the System Stats page */
int genv_can_alloc(size_t n);                    /* 1 if n bytes can be taken without running the heap dry */
const char *gui_run(void);                       /* the GUI: returns the jar to run, or NULL to quit */
#endif

int gui_keeps(void);                       /* the GUI stays in RAM while a game runs (gui_keep) */
const char *gui_suspended(const char *jar); /* the GUI over a suspended game: NULL = resume, else the jar to start */
