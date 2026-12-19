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
static const char *const NEWER = "The voice file needs a newer version of this program.";

static int same(const char *a, const char *b) {
	for (; *a && *b; a++, b++)
		if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
	return *a == *b;
}

static int space(char c) { return c == ' ' || (c >= '\t' && c <= '\r'); }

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
	while (n && space(*s)) s++, n--;
	while (n && space(s[n - 1])) n--;
	if (n >= sizeof v->name) n = sizeof v->name - 1;
	/* Not in the middle of a UTF-8 character. */
	while (n && n < strlen(s) && ((unsigned char)s[n] & 0xC0) == 0x80) n--;
	memmove(v->name, s, n);
	v->name[n] = 0;
}

/* A value within what any synthesizer could take. */
static int bounded(long v) { return v < 0 ? 0 : v > 100000 ? 100000 : (int)v; }

#ifdef DTV_READ_OLD_LINES
/* SAPI5DT's voice manager's files from before it wrote JSON. */

static const char *const BAD_BASE = "The file names a base voice this engine does not have.";
static const char *const NO_NAME = "The file does not name the voice.";

static int parse_lines(const char *text, size_t len, dtv_voice *v, const char **error) {
	int magic = 0;
	size_t i = 0;
	clear(v);
	while (i < len) {
		size_t e = i, eq, ks, ke, vs, ve;
		while (e < len && text[e] != '\n' && text[e] != '\r') e++;
		ks = i;
		while (ks < e && space(text[ks])) ks++;
		for (eq = ks; eq < e && text[eq] != '='; eq++) {
		}
		if (ks < e && text[ks] != ';' && text[ks] != '#' && eq < e) {
			char key[32], val[256];
			ke = eq;
			while (ke > ks && space(text[ke - 1])) ke--;
			vs = eq + 1;
			while (vs < e && space(text[vs])) vs++;
			ve = e;
			while (ve > vs && space(text[ve - 1])) ve--;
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
	while (r->p < r->end && (*r->p == ' ' || *r->p == '\t' || *r->p == '\n' || *r->p == '\r')) r->p++;
}

static int eat(reader *r, char c) {
	ws(r);
	if (r->p < r->end && *r->p == c) {
		r->p++;
		return 1;
	}
	return 0;
}

static int word(reader *r, const char *w) {
	size_t n = strlen(w);
	if ((size_t)(r->end - r->p) < n || memcmp(r->p, w, n)) return 0;
	r->p += n;
	return 1;
}

static int put_utf8(char *out, size_t size, size_t *n, unsigned c) {
	char b[4];
	size_t k, m;
	if (c < 0x80) b[0] = (char)c, m = 1;
	else if (c < 0x800) b[0] = (char)(0xC0 | (c >> 6)), b[1] = (char)(0x80 | (c & 0x3F)), m = 2;
	else if (c < 0x10000)
		b[0] = (char)(0xE0 | (c >> 12)), b[1] = (char)(0x80 | ((c >> 6) & 0x3F)), b[2] = (char)(0x80 | (c & 0x3F)), m = 3;
	else
		b[0] = (char)(0xF0 | (c >> 18)), b[1] = (char)(0x80 | ((c >> 12) & 0x3F)),
		b[2] = (char)(0x80 | ((c >> 6) & 0x3F)), b[3] = (char)(0x80 | (c & 0x3F)), m = 4;
	if (*n + m >= size) return 0;
	for (k = 0; k < m; k++) out[(*n)++] = b[k];
	return 1;
}

static unsigned get_utf8(reader *r) {
	unsigned c = (unsigned char)*r->p++, lo = 0x80, hi = 0xBF;
	int more;
	if (c < 0x80) return c;
	if (c >= 0xC2 && c <= 0xDF) more = 1, c &= 0x1F;
	else if (c >= 0xE0 && c <= 0xEF) {
		if (c == 0xE0) lo = 0xA0;
		if (c == 0xED) hi = 0x9F;
		more = 2, c &= 0x0F;
	} else if (c >= 0xF0 && c <= 0xF4) {
		if (c == 0xF0) lo = 0x90;
		if (c == 0xF4) hi = 0x8F;
		more = 3, c &= 0x07;
	} else
		return 0xFFFD;
	for (; more; more--) {
		unsigned b = r->p < r->end ? (unsigned char)*r->p : 0;
		if (b < lo || b > hi) return 0xFFFD;
		c = (c << 6) | (b & 0x3F);
		r->p++;
		lo = 0x80, hi = 0xBF;
	}
	return c;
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
	int room = 1;
	if (!eat(r, '"')) {
		r->bad = 1;
		return 0;
	}
	while (!r->bad && r->p < r->end && *r->p != '"') {
		unsigned c = get_utf8(r);
		if (c < 0x20) r->bad = 1;
		if (c == '\\' && r->p < r->end) {
			c = (unsigned char)*r->p++;
			switch (c) {
			case '"': case '\\': case '/': break;
			case 'b': c = '\b'; break;
			case 'f': c = '\f'; break;
			case 'n': c = '\n'; break;
			case 'r': c = '\r'; break;
			case 't': c = '\t'; break;
			case 'u':
				c = hex4(r);
				if (c >= 0xD800 && c < 0xDC00 && word(r, "\\u")) {
					unsigned lo = hex4(r);
					if (lo >= 0xDC00 && lo < 0xE000) c = 0x10000 + ((c - 0xD800) << 10) + (lo - 0xDC00);
					else r->p -= 6;
				}
				if (c >= 0xD800 && c < 0xE000) c = 0xFFFD;
				break;
			default: r->bad = 1;
			}
		}
		if (c && room) room = put_utf8(out, size, &n, c);
	}
	out[n] = 0;
	if (r->bad || r->p >= r->end) {
		r->bad = 1;
		return 0;
	}
	r->p++;
	return 1;
}

static int digits(reader *r) {
	const char *start = r->p;
	while (r->p < r->end && *r->p >= '0' && *r->p <= '9') r->p++;
	return r->p > start;
}

static long whole(double d) { return d > 1e6 ? 1000000 : d < -1e6 ? -1000000 : (long)d; }

static int text_number(const char *s, long *out) {
	const char *d;
	while (space(*s)) s++;
	d = *s == '-' || *s == '+' ? s + 1 : s;
	if (*d < '0' || *d > '9') return 0;
	while (*d >= '0' && *d <= '9') d++;
	while (space(*d)) d++;
	if (*d) return 0;
	*out = whole(strtod(s, 0));
	return 1;
}

static int value(reader *r, long *out, int depth) {
	char buf[64];
	long n;
	ws(r);
	if (r->p >= r->end || depth > 100) {
		r->bad = 1;
		return 0;
	}
	if (*r->p == '"') return string(r, buf, sizeof buf) && text_number(buf, out);
	if (*r->p == '{' || *r->p == '[') {
		int object = *r->p++ == '{';
		char close = object ? '}' : ']';
		if (eat(r, close)) return 0;
		do {
			if (object && (!string(r, buf, sizeof buf) || !eat(r, ':'))) r->bad = 1;
			if (!r->bad) value(r, &n, depth + 1);
		} while (!r->bad && eat(r, ','));
		if (!eat(r, close)) r->bad = 1;
		return 0;
	}
	if (word(r, "null") || word(r, "NaN") || word(r, "Infinity") || word(r, "-Infinity")) return 0;
	if (word(r, "true")) return *out = 1, 1;
	if (word(r, "false")) return *out = 0, 1;
	{
		const char *start = r->p, *p;
		double d;
		word(r, "-");
		if (!word(r, "0") && !digits(r)) {
			r->bad = 1;
			return 0;
		}
		p = r->p;
		if (word(r, ".") && !digits(r)) r->p = p;
		p = r->p;
		if (word(r, "e") || word(r, "E")) {
			if (!word(r, "+")) word(r, "-");
			if (!digits(r)) r->p = p;
		}
		d = strtod(start, 0);
		if (d - d != 0) return 0;
		*out = whole(d);
		return 1;
	}
}

static void params(reader *r, dtv_voice *v) {
	char key[64];
	int k;
	long n;
	for (k = 0; k < DTV_PARAMS; k++) v->value[k] = -1;
	v->ft = -1;
	ws(r);
	if (r->p >= r->end || *r->p != '{') {
		value(r, &n, 0);
		return;
	}
	r->p++;
	if (eat(r, '}')) return;
	do {
		int given;
		if (!string(r, key, sizeof key) || !eat(r, ':')) {
			r->bad = 1;
			return;
		}
		given = value(r, &n, 1);
		k = dtv_code(key);
		if (k >= 0 && !strcmp(key, dtv_codes[k])) v->value[k] = given ? bounded(n) : -1;
		else if (!strcmp(key, "ft")) v->ft = !given ? -1 : n > 100 ? 100 : bounded(n);
	} while (!r->bad && eat(r, ','));
	if (!eat(r, '}')) r->bad = 1;
}

static int parse_json(const char *text, size_t len, dtv_voice *v, const char **error) {
	reader r;
	char key[64], val[256];
	int format = 0;
	long version = 0, n;
	clear(v);
	r.p = text;
	r.end = text + len;
	r.bad = 0;
	if (!eat(&r, '{')) r.bad = 1;
	else if (!eat(&r, '}')) {
		do {
			if (!string(&r, key, sizeof key) || !eat(&r, ':')) {
				r.bad = 1;
				break;
			}
			ws(&r);
			if (!strcmp(key, "format") || !strcmp(key, "name") || !strcmp(key, "base")) {
				val[0] = 0;
				if (r.p < r.end && *r.p == '"') string(&r, val, sizeof val);
				else value(&r, &n, 0);
				if (*key == 'f') format = !strcmp(val, "dectalk-voice");
				else if (*key == 'n') set_name(v, val, strlen(val));
				else {
					int k = dtv_base(val);
					v->base = k >= 0 && !strcmp(val, dtv_bases[k]) ? k : 0;
				}
			} else if (!strcmp(key, "version")) {
				if (!value(&r, &version, 0)) version = 0;
			} else if (!strcmp(key, "params"))
				params(&r, v);
			else
				value(&r, &n, 0);
		} while (!r.bad && eat(&r, ','));
		if (!eat(&r, '}')) r.bad = 1;
	}
	ws(&r);
	if (r.bad || r.p < r.end || !format) {
		*error = BAD_FILE;
		return 0;
	}
	if (version > 1) {
		*error = NEWER;
		return 0;
	}
	if (!v->name[0]) strcpy(v->name, "Imported voice");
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
	while (i < len && space(text[i])) i++;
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
	static const char plain[] = "\"\\\b\f\n\r\t", letter[] = "\"\\bfnrt";
	reader r;
	r.p = s;
	r.end = s + strlen(s);
	add(w, "\"");
	while (r.p < r.end) {
		unsigned c = get_utf8(&r);
		const char *k = c < 0x80 ? strchr(plain, (int)c) : 0;
		char esc[16];
		if (k) sprintf(esc, "\\%c", letter[k - plain]);
		else if (c >= ' ' && c < 0x7F) sprintf(esc, "%c", (int)c);
		else if (c < 0x10000) sprintf(esc, "\\u%04x", c);
		else sprintf(esc, "\\u%04x\\u%04x", 0xD800 + ((c - 0x10000) >> 10), 0xDC00 + ((c - 0x10000) & 0x3FF));
		add(w, esc);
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
	add(&w, first ? "},\n  \"version\": 1\n}" : "\n  },\n  \"version\": 1\n}");
	if (size) out[w.n < size ? w.n : size - 1] = 0;
	return w.n;
}
