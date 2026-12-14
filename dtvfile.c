/* DECtalk voice files (.dtv), see dtvfile.h. license:BSD-3-Clause, copyright-holders:akse0435 */
#include "dtvfile.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *const dtv_codes[DTV_PARAMS] = {
	"sx", "hs", "ap", "pr", "br", "lx", "sm", "ri", "nf", "la", "f4", "b4", "f5", "b5",
	"gv", "gh", "gf", "gn", "g1", "g2", "g3", "g4", "g5", "as", "qu", "bf", "hr", "sr",
};
const char *const dtv_bases[DTV_VOICES] = {"paul", "betty", "harry", "frank",  "dennis",
                                           "kit",  "ursula", "rita", "wendy", "val"};

static const char *const BAD_FILE = "That does not look like a DECtalk voice file.";
static const char *const BAD_BASE = "The file names a base voice this engine does not have.";
static const char *const NO_NAME = "The file does not name the voice.";
static const char *const NEWER = "The voice file needs a newer version of this program.";

static int same(const char *a, const char *b) {
	for (; *a && *b; a++, b++)
		if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
	return *a == *b;
}

int dtv_code(const char *code) {
	int k;
	for (k = 0; k < DTV_PARAMS; k++)
		if (same(code, dtv_codes[k])) return k;
	return -1;
}

int dtv_base(const char *id) {
	int k;
	for (k = 0; k < DTV_VOICES; k++)
		if (same(id, dtv_bases[k])) return k;
	return -1;
}

static void clear(dtv_voice *v) {
	int k;
	memset(v, 0, sizeof *v);
	for (k = 0; k < DTV_PARAMS; k++) v->value[k] = -1;
	v->ft = -1;
}

/* The name, trimmed and cut to fit. */
static void set_name(dtv_voice *v, const char *s, size_t n) {
	while (n && isspace((unsigned char)*s)) s++, n--;
	while (n && isspace((unsigned char)s[n - 1])) n--;
	if (n >= sizeof v->name) n = sizeof v->name - 1;
	/* Not in the middle of a UTF-8 character. */
	while (n && n < strlen(s) && ((unsigned char)s[n] & 0xC0) == 0x80) n--;
	memcpy(v->name, s, n);
	v->name[n] = 0;
}

/* A value within what any synthesizer could take. */
static int bounded(long v) { return v < 0 ? 0 : v > 100000 ? 100000 : (int)v; }

#ifdef DTV_READ_OLD_LINES
/* SAPI5DT's voice manager's files from before it wrote JSON. */

static int parse_lines(const char *text, size_t len, dtv_voice *v, const char **error) {
	int magic = 0;
	size_t i = 0;
	clear(v);
	while (i < len) {
		size_t e = i, eq, ks, ke, vs, ve;
		while (e < len && text[e] != '\n' && text[e] != '\r') e++;
		ks = i;
		while (ks < e && isspace((unsigned char)text[ks])) ks++;
		for (eq = ks; eq < e && text[eq] != '='; eq++) {
		}
		if (ks < e && text[ks] != ';' && text[ks] != '#' && eq < e) {
			char key[32], val[256];
			ke = eq;
			while (ke > ks && isspace((unsigned char)text[ke - 1])) ke--;
			vs = eq + 1;
			while (vs < e && isspace((unsigned char)text[vs])) vs++;
			ve = e;
			while (ve > vs && isspace((unsigned char)text[ve - 1])) ve--;
			if (ke - ks < sizeof key && ve - vs < sizeof val) {
				memcpy(key, text + ks, ke - ks);
				key[ke - ks] = 0;
				memcpy(val, text + vs, ve - vs);
				val[ve - vs] = 0;
				if (same(key, "DECtalkVoice")) magic = 1;
				else if (same(key, "Name")) set_name(v, val, strlen(val));
				else if (same(key, "Base")) {
					v->base = dtv_base(val);
					if (v->base < 0) {
						*error = BAD_BASE;
						return 0;
					}
				} else {
					int k = dtv_code(key);
					if (k >= 0 && *val) v->value[k] = bounded(atol(val));
				}
			}
		}
		i = e;
		while (i < len && (text[i] == '\n' || text[i] == '\r')) i++;
	}
	if (!magic) {
		*error = BAD_FILE;
		return 0;
	}
	if (!v->name[0]) {
		*error = NO_NAME;
		return 0;
	}
	return 1;
}
#endif

/* JSON reading. */

typedef struct {
	const char *p, *end;
	int bad;
} reader;

static void ws(reader *r) {
	while (r->p < r->end && isspace((unsigned char)*r->p)) r->p++;
}

static int eat(reader *r, char c) {
	ws(r);
	if (r->p < r->end && *r->p == c) {
		r->p++;
		return 1;
	}
	return 0;
}

static void put_utf8(char *out, size_t size, size_t *n, unsigned c) {
	char b[4];
	size_t k, m;
	if (c < 0x80) b[0] = (char)c, m = 1;
	else if (c < 0x800) b[0] = (char)(0xC0 | (c >> 6)), b[1] = (char)(0x80 | (c & 0x3F)), m = 2;
	else if (c < 0x10000)
		b[0] = (char)(0xE0 | (c >> 12)), b[1] = (char)(0x80 | ((c >> 6) & 0x3F)), b[2] = (char)(0x80 | (c & 0x3F)), m = 3;
	else
		b[0] = (char)(0xF0 | (c >> 18)), b[1] = (char)(0x80 | ((c >> 12) & 0x3F)),
		b[2] = (char)(0x80 | ((c >> 6) & 0x3F)), b[3] = (char)(0x80 | (c & 0x3F)), m = 4;
	if (*n + m >= size) return;
	for (k = 0; k < m; k++) out[(*n)++] = b[k];
}

static unsigned hex4(reader *r) {
	unsigned c = 0;
	int k;
	if (r->end - r->p < 4) {
		r->bad = 1;
		return 0;
	}
	for (k = 0; k < 4; k++) {
		char h = *r->p++;
		c <<= 4;
		if (h >= '0' && h <= '9') c |= (unsigned)(h - '0');
		else if (h >= 'a' && h <= 'f') c |= (unsigned)(h - 'a' + 10);
		else if (h >= 'A' && h <= 'F') c |= (unsigned)(h - 'A' + 10);
		else r->bad = 1;
	}
	return c;
}

/* A string as UTF-8, cut short if it does not fit. */
static int string(reader *r, char *out, size_t size) {
	size_t n = 0;
	if (!eat(r, '"')) return 0;
	while (r->p < r->end && *r->p != '"') {
		unsigned char c = (unsigned char)*r->p++;
		if (c != '\\') {
			if (n + 1 < size) out[n++] = (char)c;
			continue;
		}
		if (r->p >= r->end) break;
		c = (unsigned char)*r->p++;
		switch (c) {
		case 'b': c = '\b'; break;
		case 'f': c = '\f'; break;
		case 'n': c = '\n'; break;
		case 'r': c = '\r'; break;
		case 't': c = '\t'; break;
		case 'u': {
			unsigned u = hex4(r);
			if (u >= 0xD800 && u < 0xDC00 && r->end - r->p >= 6 && r->p[0] == '\\' && r->p[1] == 'u') {
				unsigned lo;
				r->p += 2;
				lo = hex4(r);
				if (lo >= 0xDC00 && lo < 0xE000) u = 0x10000 + ((u - 0xD800) << 10) + (lo - 0xDC00);
			}
			put_utf8(out, size, &n, u);
			continue;
		}
		default: break; /* " \ / */
		}
		if (n + 1 < size) out[n++] = (char)c;
	}
	if (size) out[n < size ? n : size - 1] = 0;
	if (r->p >= r->end) {
		r->bad = 1;
		return 0;
	}
	r->p++;
	return 1;
}

static int number(reader *r, long *out) {
	char *e;
	double d;
	ws(r);
	d = strtod(r->p, &e);
	if (e == r->p || e > r->end) return 0;
	r->p = e;
	*out = d > 1e6 ? 1000000 : d < -1e6 ? -1000000 : (long)d;
	return 1;
}

/* Skips any value. */
static void skip(reader *r, int depth) {
	char buf[8];
	long n;
	ws(r);
	if (r->p >= r->end || depth > 20) {
		r->bad = 1;
		return;
	}
	if (*r->p == '"') {
		string(r, buf, sizeof buf);
	} else if (*r->p == '{' || *r->p == '[') {
		char close = *r->p == '{' ? '}' : ']';
		int object = *r->p == '{';
		r->p++;
		if (eat(r, close)) return;
		do {
			if (object) {
				string(r, buf, sizeof buf);
				if (!eat(r, ':')) r->bad = 1;
			}
			skip(r, depth + 1);
		} while (!r->bad && eat(r, ','));
		if (!eat(r, close)) r->bad = 1;
	} else if (!number(r, &n)) {
		while (r->p < r->end && ((*r->p | 0x20) >= 'a' && (*r->p | 0x20) <= 'z')) r->p++; /* true, false, null */
	}
}

static int parse_json(const char *text, size_t len, dtv_voice *v, const char **error) {
	reader r;
	char key[64], val[256];
	int format = 0, named = 0;
	long version = 1;
	clear(v);
	r.p = text;
	r.end = text + len;
	r.bad = 0;
	if (!eat(&r, '{')) {
		*error = BAD_FILE;
		return 0;
	}
	if (!eat(&r, '}')) {
		do {
			if (!string(&r, key, sizeof key) || !eat(&r, ':')) {
				r.bad = 1;
				break;
			}
			ws(&r);
			if ((!strcmp(key, "format") || !strcmp(key, "name") || !strcmp(key, "base")) && r.p < r.end &&
			    *r.p == '"') {
				string(&r, val, sizeof val);
				if (!strcmp(key, "format")) format = !strcmp(val, "dectalk-voice");
				else if (!strcmp(key, "name")) {
					set_name(v, val, strlen(val));
					named = 1;
				} else {
					v->base = dtv_base(val);
					if (v->base < 0) {
						*error = BAD_BASE;
						return 0;
					}
				}
			} else if (!strcmp(key, "version") && r.p < r.end && *r.p != '"') {
				if (!number(&r, &version)) r.bad = 1;
			} else if (!strcmp(key, "params") && r.p < r.end && *r.p == '{') {
				r.p++;
				if (!eat(&r, '}')) {
					do {
						long n;
						if (!string(&r, key, sizeof key) || !eat(&r, ':')) {
							r.bad = 1;
							break;
						}
						ws(&r);
						if (r.p < r.end && *r.p != '"' && *r.p != '{' && *r.p != '[' && number(&r, &n)) {
							int k = dtv_code(key);
							if (k >= 0)
								v->value[k] = bounded(n);
							else if (strcmp(key, "ft") == 0)
								v->ft = bounded(n);
						} else
							skip(&r, 1);
					} while (!r.bad && eat(&r, ','));
					if (!eat(&r, '}')) r.bad = 1;
				}
			} else
				skip(&r, 0);
		} while (!r.bad && eat(&r, ','));
		if (!r.bad && !eat(&r, '}')) r.bad = 1;
	}
	if (r.bad || !format) {
		*error = BAD_FILE;
		return 0;
	}
	if (version > 1) {
		*error = NEWER;
		return 0;
	}
	if (!named || !v->name[0]) {
		*error = NO_NAME;
		return 0;
	}
	return 1;
}

int dtv_parse(const char *data, size_t len, dtv_voice *v, const char **error) {
	const char *e = 0;
	size_t i = 0;
	int ok;
	/* NUL-terminated, as numbers are read up to it. */
	char *text = (char *)malloc(len + 1);
	if (!error) error = &e;
	if (!text) {
		*error = BAD_FILE;
		clear(v);
		return 0;
	}
	memcpy(text, data, len);
	text[len] = 0;
	/* A byte order mark. */
	if (len >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF)
		i = 3;
	while (i < len && isspace((unsigned char)text[i])) i++;
#ifdef DTV_READ_OLD_LINES
	ok = i < len && text[i] == '{' ? parse_json(text + i, len - i, v, error) : parse_lines(text + i, len - i, v, error);
#else
	if (i < len && text[i] == '{') ok = parse_json(text + i, len - i, v, error);
	else {
		*error = BAD_FILE;
		clear(v);
		ok = 0;
	}
#endif
	if (!ok) clear(v);
	free(text);
	return ok;
}

/* JSON writing. */

typedef struct {
	char *out;
	size_t size, n;
} writer;

static void add(writer *w, const char *s) {
	for (; *s; s++, w->n++)
		if (w->n + 1 < w->size) w->out[w->n] = *s;
}

static void add_string(writer *w, const char *s) {
	add(w, "\"");
	for (; *s; s++) {
		unsigned char c = (unsigned char)*s;
		char esc[8];
		if (c == '"' || c == '\\') {
			esc[0] = '\\', esc[1] = (char)c, esc[2] = 0;
			add(w, esc);
		} else if (c < 0x20) {
			sprintf(esc, "\\u%04x", c);
			add(w, esc);
		} else {
			esc[0] = (char)c, esc[1] = 0;
			add(w, esc);
		}
	}
	add(w, "\"");
}

size_t dtv_write(const dtv_voice *v, int ft, char *out, size_t size) {
	/* Sorted, as the NVDA add-ons write them. */
	static const char *const sorted[] = {"ap", "as", "b4", "b5", "bf", "br", "f4", "f5", "ft", "g1",
	                                     "g2", "g3", "g4", "g5", "gf", "gh", "gn", "gv", "hr", "hs",
	                                     "la", "lx", "nf", "pr", "qu", "ri", "sm", "sr", "sx"};
	writer w;
	char num[48];
	size_t i;
	int first = 1;
	w.out = out;
	w.size = size;
	w.n = 0;
	add(&w, "{\n  \"base\": ");
	add_string(&w, dtv_bases[v->base >= 0 && v->base < DTV_VOICES ? v->base : 0]);
	add(&w, ",\n  \"format\": \"dectalk-voice\",\n  \"name\": ");
	add_string(&w, v->name);
	add(&w, ",\n  \"params\": {");
	for (i = 0; i < sizeof sorted / sizeof sorted[0]; i++) {
		int k = dtv_code(sorted[i]), val = k >= 0 ? v->value[k] : v->ft >= 0 ? v->ft : ft;
		if (val < 0) continue;
		sprintf(num, "%s\n    \"%s\": %d", first ? "" : ",", sorted[i], val);
		add(&w, num);
		first = 0;
	}
	add(&w, first ? "},\n  \"version\": 1\n}\n" : "\n  },\n  \"version\": 1\n}\n");
	if (size) out[w.n < size ? w.n : size - 1] = 0;
	return w.n;
}
