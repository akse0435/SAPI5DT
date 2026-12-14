/* DECtalk voice files (.dtv): the JSON of masonasons' voice manager (DECTalkNVDA). */
/* The same file in every program that reads or writes them; values are not clamped. */
/* With DTV_READ_OLD_LINES, SAPI5DT's older "DECtalkVoice=1" files are read too. */
/* license:BSD-3-Clause, copyright-holders:akse0435 */
#ifndef DTVFILE_H
#define DTVFILE_H

#include <stddef.h>

#define DTV_PARAMS 28
#define DTV_VOICES 10

#ifdef __cplusplus
extern "C" {
#endif

/* Parameter codes in the order of value[], and base voices in the order of base. */
extern const char *const dtv_codes[DTV_PARAMS];
extern const char *const dtv_bases[DTV_VOICES];

/* Index of a parameter or base voice, or -1; any case. */
int dtv_code(const char *code);
int dtv_base(const char *id);

typedef struct {
	char name[256];         /* UTF-8 */
	int  base;
	int  value[DTV_PARAMS]; /* -1 if not given */
	int  ft;                /* spectral tilt, -1 if not given */
} dtv_voice;

/* 1 if read; else 0, with *error saying why. */
int dtv_parse(const char *text, size_t len, dtv_voice *v, const char **error);

/* Writes the JSON, leaving out values of -1. ft is used when v->ft is -1. */
/* Returns the length, as snprintf does. */
size_t dtv_write(const dtv_voice *v, int ft, char *out, size_t size);

#ifdef __cplusplus
}
#endif

#endif
