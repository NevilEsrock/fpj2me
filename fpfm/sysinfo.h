#ifndef SYSINFO_H
#define SYSINFO_H
#include <stddef.h>
/* multi-line text: CPU load/clock, RAM, uptime ... (lines separated by '\n') */
void sysinfo_text(char *buf, size_t n);
#endif
