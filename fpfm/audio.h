#ifndef AUDIO_H
#define AUDIO_H
#include <stdint.h>
typedef struct {
	char title[64], artist[48], album[48], year[8];
	char container[12], codec[20];
	uint32_t duration_ms;       /* 0 = unknown */
	uint32_t bitrate;           /* kbit/s, 0 = unknown */
	uint32_t rate;              /* Hz */
	int channels, bits;
	int estimated;              /* duration/bitrate are estimates */
	uint32_t cover_off, cover_len;   /* embedded JPEG picture inside the file (0 = none) */
	uint32_t file_size;
} ainfo_t;
/* 0 = recognised, -1 = unknown format, -2 = cannot open */
int audio_probe(const char *path, ainfo_t *a);
#endif
