#include <stdio.h>
#include <stdint.h>
#include "plat.h"
#include "sysinfo.h"

void sysinfo_text(char *b, size_t n) {
	uint32_t tot, fr, big, cpu, ahb, raw, up = plat_ms() / 1000; int t = plat_get_timeout(), off = 0;
	plat_meminfo(&tot, &fr, &big);
	plat_cpu_clock(&cpu, &ahb, &raw);
	off += snprintf(b + off, n - off, "System stats\nCPU load   %d%% (peak %d%%)\n", plat_cpu_load(), plat_cpu_peak());
	off += snprintf(b + off, n - off, "CPU clock  %u MHz\nBus clock  %u MHz\nClock reg  0x%x\n", (unsigned)(cpu / 1000000), (unsigned)(ahb / 1000000), (unsigned)raw);
	off += snprintf(b + off, n - off, "RAM total  %u K\nRAM used   %u K\nRAM free   %u K\nLargest    %u K\n", (unsigned)(tot >> 10), (unsigned)((tot - fr) >> 10), (unsigned)(fr >> 10), (unsigned)(big >> 10));
	off += snprintf(b + off, n - off, "Uptime     %u:%02u:%02u\n", (unsigned)(up / 3600), (unsigned)(up / 60 % 60), (unsigned)(up % 60));
	if (t) snprintf(b + off, n - off, "Display timeout %d s", t); else snprintf(b + off, n - off, "Display off never");
}
