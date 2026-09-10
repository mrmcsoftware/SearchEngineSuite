/*********************************************************
   The TF-IDF query program.  This is optional version 2
   which facilitates proximity search.

   Copyright © 2026 Mark Craig

   https://www.youtube.com/MrMcSoftware

   Licensed under the Apache License, Version 2.0 (the "License");
   you may not use this file except in compliance with the License.
   You may obtain a copy of the License at

       http://www.apache.org/licenses/LICENSE-2.0

   Unless required by applicable law or agreed to in writing, software
   distributed under the License is distributed on an "AS IS" BASIS,
   WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
   See the License for the specific language governing permissions and
   limitations under the License.
**********************************************************

Use the appropriate provided makefile or:

Linux, compile with:

    cc -o tfquery tfquery.c -lm

Windows, if using Microsoft Visual C compiler, compile with:

    cl tfquery.c

**********************************************************/

#ifdef __linux
#define _GNU_SOURCE
#define stristr strcasestr
#include <unistd.h>
#endif
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdarg.h>
#include <ctype.h>
#include <math.h>
#include <time.h>
#include "tfidf.h"

struct VocabEntry **vocab_table;  // array of bucket heads
int vocab_bucket_count = 131072;    // e.g., 131072 (2^17)
char query_str[1025];
char out[32768];
int startres = 0;
int maxres = 0;
int require_all = 0;
int require_phrase = 0;
int require_literal = 0;
int require_proximity = 0;
int proximity_dist = 0;
int incremental = 0;
int positionit = 0;
int sortbyfilename = 0;
int json = 0;
int info = 0;
int timeit = 0;
int uniconvert = 0;
int wordcloud = 0;
char wcfile[512];
float thresh = 0.05;
uint32_t windowsize = 30, stride = 10;
// color output variables/flags
char *ansicols[2][11] =				// ANSI color escape codes
	{{ // light mode colors
		// probably for light mode, should either disable color (-C) or choose
		// more appropriate colors
	"\033[0;30;7m", /* black reverse */
	"\033[0;33;3m", /* dark yellow */
	"\033[0;36;3m", /* dark cyan */
	"\033[0;32;3m", /* dark green */
	"\033[97;41m", /* red reverse white letters */
	//"\033[0;31;7m", /* red reverse black letters */
	//"\033[0;91;7m", /* bright red reverse black letters */
	"\033[0;91;1m", /* bold red */
	"\033[0;95;1m", /* bold bright magenta */
	"\033[0;34;1m", /* bold blue */
	"\033[0;93;7m", /* bright yellow reverse */
	"\033[0;30;3m", /* dark gray */
	"\033[0;30;1m" /*  bold black */
	},
	{ // dark mode colors
	"\033[0;37;7m", /* white reverse */
	"\033[0;33;1m", /* bold yellow */
	"\033[0;36;1m", /* bold cyan */
	"\033[0;32;1m", /* bold green */
	"\033[97;41m", /* red reverse white letters */
	//"\033[0;31;7m", /* red reverse black letters */
	//"\033[0;91;7m", /* bright red reverse black letters */
	"\033[0;91;1m", /* bold red */
	"\033[0;95;1m", /* bold bright magenta */
	"\033[0;34;1m", /* bold blue */
	"\033[0;93;7m", /* bright yellow reverse */
	"\033[0;37;0m", /* white */
	"\033[0;37;1m" /* bold white */
	}};
char **cols = ansicols[1];
char highlon[32], highloff[32];
int col = 1, b = 9, bw = 0, override = 0, highlight = 1, highlc = 4;
int numsearch = 0;
char *search[512];

#ifndef __linux
/*
// MARK - one way to do stristr but I don't like it
#include <windows.h>
#include <shlwapi.h>
#define stristr StrStrI
*/

char *stristr(const char *haystack, const char *needle)
{
do
	{
	const char *h = haystack;
	const char *n = needle;
	while (tolower((unsigned char) *h) == tolower((unsigned char) *n) && *n)
		{
		h++;
		n++;
		}
	if (*n == 0) { return((char *)haystack); }
	}
while (*haystack++);
return(NULL);
}
#endif

unsigned fnv1a_hash(const char *s)
{
unsigned h = 2166136261u;
while (*s)
	{
	h ^= (unsigned char)*s++;
	h *= 16777619u;
	}
return(h);
}

void rebuild_vocab_hash(struct VocabEntry *vocab, uint32_t vocab_count)
{
uint32_t i;
for (i = 0; i < vocab_bucket_count; i++)
	vocab_table[i] = NULL;

for (i = 0; i < vocab_count; i++)
	{
	struct VocabEntry *e = &vocab[i];
	//unsigned h = fnv1a_hash(e->token) % vocab_bucket_count;
	unsigned h = fnv1a_hash(e->token) & (vocab_bucket_count - 1);
	e->next = vocab_table[h];
	vocab_table[h] = e;
	//printf("vocab: %s\n", vocab[i].token);
	}
}

int vocab_lookup(const char *token)
{
//unsigned h = fnv1a_hash(token) % vocab_bucket_count;
unsigned h = fnv1a_hash(token) & (vocab_bucket_count - 1);
struct VocabEntry *e = vocab_table[h];

while (e)
	{
	if (strcmp(e->token, token) == 0) { return(e->id); }
	e = e->next;
	}

// Not found
return(-1);
}

void tf_add(struct TFVector *tf, int token_id)
{
int i;
for (i = 0; i < tf->count; i++)
	{
	if (tf->entries[i].token_id == token_id)
		{
		tf->entries[i].tf += 1.0f;
		return;
		}
	}

// new token for this snippet
if (tf->count == tf->capacity)
	{
	tf->capacity = tf->capacity ? tf->capacity * 2 : 8;
	tf->entries = realloc(tf->entries, tf->capacity * sizeof(struct TFEntry));
	}

tf->entries[tf->count].token_id = token_id;
tf->entries[tf->count].tf = 1.0f;
tf->count++;
}

void token_callback(const char *token, void *userdata)
{
struct TFVector *tf = userdata;
int id;

id = vocab_lookup(token);
if (id >= 0) tf_add(tf, id);
}

void tokenize(const char *text, TokenCallback cb, struct TFVector *tf)
{
char buf[256];
int len = 0, i = 0;
const char *p;

for (p = text; ; p++)
	{
	char c = *p;
	int is_alnum = (c >= 'A' && c <= 'Z') ||
		(c >= 'a' && c <= 'z') ||
		(c >= '0' && c <= '9') ||
		(c == '_');

	if (is_alnum)
		{
		if (len < (int)sizeof(buf) - 1) { buf[len++] = (char)tolower((unsigned char)c); }
		}
	else
		{
		if (len > 0)
			{
 			buf[len] = '\0';
			/* if (highlight) */ { search[numsearch]=strdup(buf); numsearch++; }
			cb(buf, tf);      // send token to vocab / TF builder
			len = 0;
			}
		if (c == '\0') break;
		}
	}
}

void printerr(const char *fmt, ...)
{
va_list ap;
va_start(ap, fmt);
if (json)
	{
	vsprintf(out, fmt, ap);
	printf("{ \"totalresults\":0, \"error\":\"%s\", \"list\":[]}\n", out);
	}
else { vprintf(fmt, ap); printf("\n"); }
va_end(ap);
}

struct LoadedIndex load_index_file(const char *filename)
{
struct LoadedIndex L = {0};
struct IndexHeader hdr;
uint32_t i, b;
FILE *in;

if ((in = fopen(filename, "rb")) == NULL) { return(L); }

fread(&hdr, sizeof(hdr), 1, in);

if (hdr.magic != 0x44494654) { printerr("Not a TF-IDF index file"); exit(1); }

if (hdr.version != 2) { printf("Not a position match / proximity index\n"); exit(1); }

windowsize = hdr.window_size;
stride = hdr.stride;
L.vocab_count = hdr.vocab_count;
L.index_count = hdr.index_count;
//printf("vocab_count: %d index_count: %d\n",hdr.vocab_count,hdr.index_count);

if (info)
	{
	printf("%s%s:%s\n\n", cols[1], filename, cols[9]);
	printf("  %sCreated:%s %s\n", cols[2], cols[9], hdr.cdate);
	b = hdr.indexing_duration/3600; i = (hdr.indexing_duration-b*3600)/60;
	printf("  %sIndexing duration:%s %d:%02d:%02d\n", cols[2], cols[9], b, i, (int)hdr.indexing_duration-b*3600-i*60);
	if (hdr.udate[0] != '\0') { printf("  %sUpdated:%s %s\n", cols[2], cols[9], hdr.udate); }
	if (hdr.note[0] != '\0') { printf("  %sNote:%s %s\n", cols[2], cols[9], hdr.note); }
	printf("  %sWindow size:%s %d    %sStride:%s %d\n", cols[2], cols[9], hdr.window_size, cols[2], cols[9], hdr.stride);
	printf("  %sVocab count:%s %d    %sIndex count:%s %d\n", cols[2], cols[9], hdr.vocab_count, cols[2], cols[9], hdr.index_count);
	printf("  %sFormat version:%s %d\n", cols[2], cols[9], hdr.version);
	if (info == 1) { fclose(in); exit(1); }
	}

// --- Vocabulary ---
L.vocab = malloc(hdr.vocab_count * sizeof(struct VocabEntry));
for (i = 0; i < hdr.vocab_count; i++)
	{
	char *tok;
	uint32_t len, dc;
	fread(&len, 4, 1, in);

	tok = malloc(len + 1);
	fread(tok, 1, len, in);
	tok[len] = 0;

	fread(&dc, 4, 1, in);

	L.vocab[i].token     = tok;
	L.vocab[i].id        = i;
	L.vocab[i].doc_count = dc;
	L.vocab[i].next      = NULL;
	}

// --- IDF ---
L.idf = malloc(hdr.vocab_count * sizeof(float));
fread(L.idf, sizeof(float), hdr.vocab_count, in);

if (info == 2)
	{
	printf("\n  %sTokens:%s\n\n", cols[2], cols[9]);
	for (i = 0; i < hdr.vocab_count; i++)
		{
		printf("    %s%s%s (ID: %d  Doc count: %d  IDF: %f)%s\n", cols[10], L.vocab[i].token, cols[3], i, L.vocab[i].doc_count, L.idf[i], cols[9]);
		}
	}

// --- Index entries ---
L.entries = malloc(hdr.index_count * sizeof(struct IndexEntry));
for (i = 0; i < hdr.index_count; i++)
	{
	struct IndexEntry *e = &L.entries[i];
	int j;

	char *path;
	uint32_t len, vlen;
	fread(&len, 4, 1, in);

	path = malloc(len + 1);
	fread(path, 1, len, in);
	path[len] = 0;

	fread(&e->start_line, 4, 1, in);

	fread(&vlen, 4, 1, in);

	e->vec.entries = malloc(vlen * sizeof(struct VectorEntry));
	e->vec.count   = vlen;

#ifdef FASTER_READ
	fread(e->vec.entries, sizeof(struct VectorEntry), vlen, in);
#endif

	for (j = 0; j < vlen; j++)
		{
#ifndef FASTER_READ
		fread(&e->vec.entries[j].token_id, 4, 1, in);
		fread(&e->vec.entries[j].weight, 4, 1, in);
		fread(&e->vec.entries[j].count, sizeof(uint16_t), 1, in);
#endif
		e->vec.entries[j].positions = malloc(sizeof(uint16_t)*e->vec.entries[j].count);
		fread(e->vec.entries[j].positions, sizeof(uint16_t), e->vec.entries[j].count, in);
		}
	e->filepath = path;
	}

if (info == 3)
	{
	int j, k;
	for (i = 0; i < hdr.index_count; i++)
		{
		struct IndexEntry *e = &L.entries[i];
		printf("Snippet%d: %s %d\n", i, e->filepath, e->start_line);
		for (j = 0; j < e->vec.count; j++)
			{
			printf("Token %d: %s\n", e->vec.entries[j].token_id, L.vocab[e->vec.entries[j].token_id].token);
			for (k = 0; k < e->vec.entries[j].count; k++)
				{
				printf("  POSITIONS: %d ", e->vec.entries[j].positions[k]);
				}
			if (e->vec.entries[j].count > 0) printf("\n");
			}
		}
	}

fclose(in);
if (info) { exit(1); }
return(L);
}

struct Vector build_query_tf(struct TFVector *tfv, uint32_t vocab_count)
{
int i;
struct Vector out = {0};
out.entries = malloc(tfv->count * sizeof(struct VectorEntry));

for (i = 0; i < tfv->count; i++)
	{
	int id = tfv->entries[i].token_id;
	if (id < 0 || id >= (int)vocab_count) continue;

	out.entries[out.count].token_id = id;
	out.entries[out.count].weight   = tfv->entries[i].tf;
	out.count++;
	}

return(out);
}

struct Vector finalize_query_vector(struct Vector *qtf, float *idf)
{
int i;
float norm = 0.0f;
struct Vector out = {0};
out.count = qtf->count;
out.entries = malloc(out.count * sizeof(struct VectorEntry));

for (i = 0; i < qtf->count; i++)
	{
	int id = qtf->entries[i].token_id;
	float tfidf = qtf->entries[i].weight * idf[id];
	out.entries[i].token_id = id;
	out.entries[i].weight   = tfidf;
	norm += tfidf * tfidf;
	}

norm = sqrtf(norm);
if (norm > 1e-8f)
	{
	for (i = 0; i < out.count; i++)
		out.entries[i].weight /= norm;
	}

return(out);
}

int binary_search(uint16_t *a, int n, uint16_t x)
{
int lo = 0, hi = n-1;

while (lo <= hi)
	{
	int mid = (lo + hi) >> 1;
	if (a[mid] == x) return(1);
	if (a[mid] < x) lo = mid + 1;
	else hi = mid - 1;
	}

return(0);
}

int proximity_match_positions(struct Vector *snippet, uint32_t *qtoks, int qcount, int max_dist)
{
int i, q;

/* find first token entry */
struct VectorEntry *first = NULL;
for (i = 0; i < snippet->count; i++)
	{
	if (snippet->entries[i].token_id == qtoks[0])
		{
		first = &snippet->entries[i];
		break;
		}
	}
if (!first) return(0);

/* try each position of first token */
for (i = 0; i < first->count; i++)
	{
	uint16_t p0 = first->positions[i];
	int ok = 1, found = 0, lo, hi;
	uint16_t minp, maxp;

	for (q = 1; q < qcount; q++)
		{
		/* find snippet entry for qtoks[q] */
		struct VectorEntry *e = NULL;
		int j;
		for (j = 0; j < snippet->count; j++)
			{
			if (snippet->entries[j].token_id == qtoks[q])
				{
				e = &snippet->entries[j];
				break;
				}
			}
		if (!e) { ok = 0; break; }

		/* allowable range for this token */
		minp = p0 + q;
		maxp = p0 + max_dist;

		/* binary search for any position in [minp .. maxp] */
		found = 0;
		lo = 0; hi = e->count - 1;

		while (lo <= hi)
			{
			int mid = (lo + hi) >> 1;
			uint16_t pos = e->positions[mid];

			if (pos < minp) lo = mid + 1;
			else if (pos > maxp) hi = mid - 1;
			else { found = 1; break; }
			}

		if (!found) { ok = 0; break; }
		}

	if (ok) return(1);
	}

return(0);
}

int phrase_match_positions(struct Vector *snippet, uint32_t *qtoks, int qcount)
{
int i;

// qtoks[] = token_ids of query in order
// snippet->entries[] sorted by token_id

/* find first token entry */
struct VectorEntry *first = NULL;
for (i = 0; i < snippet->count; i++)
	{
	if (snippet->entries[i].token_id == qtoks[0])
		{
		first = &snippet->entries[i];
		break;
		}
	}
if (!first) return(0);

/* try each position of first token */
for (i = 0; i < first->count; i++)
	{
	uint16_t p = first->positions[i], q;
	int ok = 1;

	for (q = 1; q < qcount; q++)
		{
		/* find snippet entry for qtoks[q] */
		struct VectorEntry *e = NULL;
		int j;
		for (j = 0; j < snippet->count; j++)
			{
			if (snippet->entries[j].token_id == qtoks[q])
				{
				e = &snippet->entries[j];
				break;
				}
			}
		if (!e) { ok = 0; break; }

		// Check if (p + q) exists in e->positions
		if (!binary_search(e->positions, (int)(e->count), (uint16_t)(p + q))) { ok = 0; break; }
		}

	if (ok) return(1);
	}

return(0);
}

int prefilter(struct Vector *qvec, struct Vector *idx_vec)
{
int i = 0, j = 0;

while (i < qvec->count && j < idx_vec->count)
	{
	int qi = qvec->entries[i].token_id;
	int sj = idx_vec->entries[j].token_id;

	if (qi == sj) return(1);
	if (qi < sj) i++;
	else j++;
	}

return(0);
}

int prefilter_and(struct Vector *qvec, struct Vector *idx_vec)
{
int i = 0, j = 0;

while (i < qvec->count && j < idx_vec->count)
	{
	int qi = qvec->entries[i].token_id;
	int sj = idx_vec->entries[j].token_id;

	if (qi == sj) { i++; j++; } // matched this query token
	else if (qi < sj) { return(0); } // snippet skipped a needed token
	else j++; // advance snippet
	}

return(i == qvec->count); // true only if all tokens matched
}

float cosine_similarity(const struct Vector *q, const struct Vector *s)
{
int i = 0, j = 0;
float sum = 0.0f;

while ((i < q->count) && (j < s->count))
	{
	int qi = q->entries[i].token_id;
	int sj = s->entries[j].token_id;

	if (qi == sj)
		{
		sum += q->entries[i].weight * s->entries[j].weight;
		i++; j++;
		}
	else if (qi < sj) { i++; }
	else { j++; }
	}

return(sum);
}

void add_result(struct SearchResult **results, int *count, float score, char *filepath, int start_line)
{
struct SearchResult *r;
*results = realloc(*results, (*count + 1) * sizeof(struct SearchResult));

r = &(*results)[*count];
r->score = score;
r->filepath = filepath;
r->start_line = start_line;
r->preview = NULL;

(*count)++;
}

char *extract_preview(const char *filepath, int start_line, int num)
{
FILE *fp;
int lc = 0;
char str[32768];

if ((fp = fopen(filepath, "r")) == NULL) { return("No preview\n"); }
out[0] = '\0';
if (positionit) { num = windowsize; }
while (1)
	{
	fgets(str, 32767, fp);
	if (feof(fp)) { break; }
	if (strlen(str) > 1024) { str[1024] = '\0'; }
	if ((lc >= start_line-1) && (lc < start_line+num))
		{
		//str[strlen(str)-1] = '\0';
		strcat(out, str);
		}
	lc++;
	}
fclose(fp);
return(out);
}

void dedupe_results(struct SearchResult *results, int *count)
{
int out = 0;
int i, j, overlap = windowsize-stride;

if (overlap < 0) { overlap = 0; }
for (i = 0; i < *count; i++)
	{
	int keep = 1;

	for (j = 0; j < out; j++)
		{
		if (strcmp(results[i].filepath, results[j].filepath) == 0)
			{
			int d = abs(results[i].start_line - results[j].start_line);
			if (d < overlap)
				{   // overlap threshold
				keep = 0;
				break;
				}
			}
		}

	if (keep) { results[out++] = results[i]; }
	}

*count = out;
}

int compare_ve(const void *a, const void *b)
{
const struct VectorEntry *A = a;
const struct VectorEntry *B = b;
return(A->token_id - B->token_id);
}

int compare_scores(const void *a, const void *b)
{
float sa = ((struct SearchResult *)a)->score;
float sb = ((struct SearchResult *)b)->score;
return((sa < sb) - (sa > sb));   // descending
}

int compare_filenames(const void *a, const void *b)
{
int r = strcmp(((struct SearchResult *)a)->filepath, ((struct SearchResult *)b)->filepath);
if (r == 0)
	{
	if (sortbyfilename == 3)
		{
		int la = ((struct SearchResult *)a)->start_line;
		int lb = ((struct SearchResult *)b)->start_line;
		return((la > lb) - (la < lb));
		}
	else if (sortbyfilename == 2)
		{
		float sa = ((struct SearchResult *)a)->score;
		float sb = ((struct SearchResult *)b)->score;
		return((sa < sb) - (sa > sb));   // descending
		}
	}
return(r);
}

void sort_results(struct SearchResult *results, int count)
{
if (sortbyfilename) { qsort(results, count, sizeof(struct SearchResult), compare_filenames); }
else { qsort(results, count, sizeof(struct SearchResult), compare_scores); }
}

/* CP1252 0x80-0x9F to Unicode */

static const uint16_t cp1252_table[32] =
	{
	0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
	0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
	0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
	0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178
	};

size_t latin1_to_utf8(const unsigned char *in, size_t in_len, unsigned char *out)
{
size_t i, o = 0;

for (i = 0; i < in_len; i++)
	{
	unsigned char c = in[i];

	if (c < 0x80) { out[o++] = c; } /* ASCII */
	else if (c >= 0x80 && c <= 0x9F)
		{
		uint16_t code = cp1252_table[c - 0x80];
		if (code < 0x0800)
			{
			out[o++] = 0xC0 | (code >> 6);
			out[o++] = 0x80 | (code & 0x3F);
			}
		else
			{
			out[o++] = 0xE0 | (code >> 12);
			out[o++] = 0x80 | ((code >> 6) & 0x3F);
			out[o++] = 0x80 | (code & 0x3F);
			}
		}
	else
		{
		/* Latin-1 / CP1252 U+0080..U+00FF */
		out[o++] = 0xC0 | (c >> 6);
		out[o++] = 0x80 | (c & 0x3F);
		}
	}
return(o);
}

/* Strict UTF-8 validator. */

int is_valid_utf8(const unsigned char *s, size_t len)
{
size_t i = 0;
while (i < len)
	{
	unsigned char c = s[i];
	if (c < 0x80) { i++; } /* ASCII */
	else if ((c >> 5) == 0x6)
		{
		/* 110xxxxx 10xxxxxx */
		if (i + 1 >= len) return(0);
		if ((s[i+1] >> 6) != 0x2) return(0);
		i += 2;
		}
	else if ((c >> 4) == 0xE)
		{
		/* 1110xxxx 10xxxxxx 10xxxxxx */
		if (i + 2 >= len) return(0);
		if ((s[i+1] >> 6) != 0x2) return(0);
		if ((s[i+2] >> 6) != 0x2) return(0);
		i += 3;
		}
	else if ((c >> 3) == 0x1E)
		{
		/* 11110xxx 10xxxxxx 10xxxxxx 10xxxxxx */
		if (i + 3 >= len) return(0);
		if ((s[i+1] >> 6) != 0x2) return(0);
		if ((s[i+2] >> 6) != 0x2) return(0);
		if ((s[i+3] >> 6) != 0x2) return(0);
		i += 4;
		}
	else
		{
		/* Invalid leading byte */
		return(0);
		}
	}
return(1);
}

void convert_sentinel(char s, int *c)
{
int inc = 14;
char *outc;
outc = out + *c;
// sentinel broken up in case this file indexed
if (s == 1) { strcpy(outc, " H1GhL"); strcat(outc, "1GhT_-1 "); }
else if (s == 2) { strcpy(outc, " h1gHl"); strcat(outc, "1gHt_-0 "); }
else { outc[0] = 0x1e; outc[1] = s; inc = 2; } /* wasn't a sentinel */
*c+=inc;
}

void print_json_escaped(char *s)
{
int i, c = 0, l = strlen(s);

out[0] = '\0';
for (i = 0; i < l; i++)
	{
	switch (s[i])
		{
		case '"': out[c] = '\\'; c++; out[c] = '"'; c++; break;
		case '\t': out[c] = '\\'; c++; out[c] = 't'; c++; break;
		case '\\': out[c] = '\\'; c++; out[c] = '\\'; c++; break;
		case 0x1e: convert_sentinel(s[i+1], &c); i++; break;
		case 13: break;
		case 12: break; // Ctrl-l (form feed)
		default: out[c] = s[i]; c++;
		}
	}
out[c] = '\0';
printf("\n\"%s\"", out);
}

void display_result(int i, struct SearchResult *results, int preview)
{
int j;

if (json)
	{
	const char *s=results[i].filepath;
#ifndef __linux
	int c = 0;
	for (j = 0; j < strlen(s); j++)
		{
		if (s[j] != '\\') { out[c] = s[j]; c++; }
		else { out[c] = '\\'; c++; out[c] = '\\'; c++; }
		}
	out[c] = '\0';
	s = out;
#endif
	printf("{ \"num\":%d, \"score\":%.2f, \"file\":\"%s\", \"start\":%d", i+1, results[i].score, s, results[i].start_line);
	}
else
	{
	printf("%s%d: %.2f  %s%s%s:%d%s\n",
		cols[3], i+1,
		results[i].score,
		cols[1], results[i].filepath, cols[2],
		results[i].start_line, cols[b]);
	}

if (preview)
	{
	if (positionit)
		{
		char *lines[256], *p0 = results[i].preview, *p;
		int l = strlen(p0);
		int line_count = 0, j, preview_start = 0, preview_end, match_line = -1;

		p = results[i].preview;
		for (j = 0; j < l; j++)
			{
			if (p0[j] == '\n') { lines[line_count] = p; p0[j] = '\0'; p = p0+j+1; line_count++; }
			}
		if (p[0] != '\0') { lines[line_count] = p; line_count++; }
/*
		// MARK - This method gets rid of blank lines, I'm not sure I like that
		while ((lines[line_count] = strtok(p, "\n")) != NULL)
			{
			line_count++;
			if (line_count >= 256) { break; }
			p = NULL;
			}
*/
		for (j = 0; j < line_count; j++)
			{
			if (require_literal == 2) { if (strstr(lines[j], query_str)) { match_line = j; break; } }
			else { if (stristr(lines[j], query_str)) { match_line = j; break; } }
			}
		if (match_line >= 0)
			{
			preview_start = match_line - 2;
			if (preview_start < 0) { preview_start = 0; }
			}
		preview_end = preview_start + preview;
		if (preview_end > line_count) { preview_end = line_count; }
		out[0] = '\0';
		for (j = preview_start; j < preview_end; j++) { strcat(out, lines[j]); strcat(out, "\n"); }
		if (results[i].preview) { free(results[i].preview); }
		results[i].preview = strdup(out);
		}
	if (highlight)
		{
		char *str, *s2, *s3, *strp;
		int ls, h = highlc, lch = strlen(cols[h]), lcn = strlen(cols[b]);
		int count = 0;
		// None of these buffer allocation methods are perfect (that's why the
		// 4096 fudge factor), but which one is better?
		for (j = 0; j < numsearch; j++)
			{
			ls = strlen(search[j]);
			s3 = (char *)results[i].preview;
			while ((s2 = (char *)stristr(s3, search[j])) != NULL)
				{
				count++;
				s3 = s2+ls;
				}
			}
		count = count*4+strlen(results[i].preview)+4096;
		/*
		or (1.5*4.0) (at least 1 character token and delimiter):
		count = 6*strlen(results[i].preview)+4096;
		and no above counting
		or (2.0*4.0) (worst case scenario - every character matches):
		count = 8*strlen(results[i].preview)+4096;
		or inside j loop:
		count = 5*strlen(results[i].preview)+4096;
		*/
		for (j = 0; j < numsearch; j++)
			{
			ls = strlen(search[j]);
			s3 = (char *)results[i].preview;
			str = calloc(count, sizeof(char));
			strp = str;
			while ((s2 = (char *)stristr(s3, search[j])) != NULL)
				{
				int o = s2-s3, p;
				p = strlen(str); strp = str+p;
				strncpy(strp, s3, o); strcpy(strp+o, cols[h]);
				strncpy(strp+o+lch, s2, ls);
				strncpy(strp+o+lch+ls, cols[b], lcn);
				s3 = s2+ls;
				}
			strcat(strp, s3);
			if (results[i].preview) { free(results[i].preview); }
			results[i].preview = strdup(str);
			if (str) { free(str); }
			}
		}
	if (uniconvert)
		{
		unsigned char *utf8 = NULL;
		size_t ulen = 0;
		j = strlen(results[i].preview);
		if (!is_valid_utf8(results[i].preview, j))
			{
			utf8 = malloc(j * 2 + 1);
			ulen = latin1_to_utf8(results[i].preview, j, utf8);
			utf8[ulen] = '\0';
			results[i].preview = strdup(utf8);
			free(utf8);
			}
		}
	if (json)
		{
		//printf(", \"preview\":\"%s\" }\n",results[i].preview);
		char *lines[256], *p0 = results[i].preview, *p;
		int l = strlen(p0);
		int line_count = 0, j, preview_start = 0, preview_end, match_line = -1;

		printf(", \"preview\":[");
		p = results[i].preview;
		for (j = 0; j < l; j++)
			{
			if (p0[j] == '\n') { p0[j] = '\0'; if (line_count != 0) { printf(","); } print_json_escaped(p); p = p0+j+1; line_count++; }
			}
		if (p[0] != '\0') { if (line_count != 0) { printf(","); } print_json_escaped(p); }
		printf("]}");
		}
	else { printf("%s\n", results[i].preview); }
	}
else if (json) { printf("}\n"); }
else { printf("\n"); }
}

void display_results(struct SearchResult *results, int count, int preview)
{
int i, j, c;

if (json) { printf("{ \"totalresults\":%d, \"list\":[\n",count); }
else { printf("   %s%d Results", cols[10], count); }
c = count;
if (maxres)
	{
	if (c > maxres) { c = maxres+startres; if (c > count) { c = count; } }
	if (!json) { printf("  (Showing %d - %d)", startres+1, c); }
	}
if (!json) { printf("%s\n\n", cols[b]); }
for (i = startres; i < c; i++)
	{
	display_result(i, results, preview);
	if ((json) && (i != c-1)) { printf(",\n"); }
	}
if (json) { printf("]}\n"); }
}

int literal_match(const char *filepath, int start_line, int window_size, const char *needle)
{
FILE *fp;
char line[32768];
char text[65536];
int len = 0;
int max = sizeof(text) - 1;
int lc = 0;

//printf("'%s'\n",filepath);
text[0] = '\0';

if ((fp = fopen(filepath, "r")) == NULL) { return(0); }

while (fgets(line, sizeof(line), fp))
	{
	if (lc >= start_line-1 && lc < start_line + window_size)
		{
		int L = strlen(line);

		/* Truncate absurdly long lines (minified JS, etc.) */
		if (L > 4096) { L = 4096; }

		if (len + L < max)
			{
			memcpy(text + len, line, L);
			len += L;
			text[len] = '\0';
			}
		}
	lc++;
	if (lc >= start_line + window_size) break;
	}

fclose(fp);

if (require_literal == 2) { return((char *)strstr(text, needle) != NULL); }
else { return((char *)stristr(text, needle) != NULL); }
}

void get_index_range_for_file(struct LoadedIndex *idx, char *file, int *start, int *end)
{
int i;

*start = -1;
*end = idx->index_count;
for (i = 0; i < idx->index_count; i++)
	{
	if (strcmp(file, idx->entries[i].filepath) == 0) { if (*start == -1) { *start = i; } }
	else if (*start != -1) { *end = i; break; }
	}
}

float get_tf_for_doc(struct LoadedIndex *idx, int n, int s, int e)
{
int i, j;
float sum = 0.0;

for (i = s; i < e; i++)
	{
	struct Vector *vec = &(idx->entries[i].vec);
	for (j = 0; j < vec->count; j++)
		{
		if (vec->entries[j].token_id == n) { sum += vec->entries[j].weight; }
		}
	}
return(sum);
}

void word_cloud(struct LoadedIndex *idx)
{
int i, s, e, terms = 0;
float weight, tf, maxv = -1000.0;
char str[600];

if (json) { printf("{ \"list\": [\n"); }
if (wordcloud == 1)
	{
	for (i = 0; i < idx->vocab_count; i++)
		{
		if (strlen(idx->vocab[i].token) <= 1) continue;
		weight = idx->vocab[i].doc_count;
		if (weight == 0) continue;
		if (weight > maxv) { maxv = weight; }
		if (json) { if (terms) { printf(",\n"); } printf("{ \"word\": \"%s\", \"weight\": %f }", idx->vocab[i].token, weight); }
		else { printf("%s %f\n", idx->vocab[i].token, weight); }
		//else { printf("%f %s\n", weight, idx->vocab[i].token); }
		terms++;
		}
	}
else
	{
	get_index_range_for_file(idx, wcfile, &s, &e);
	if (s == -1)
		{
		sprintf(str, "File '%s' not in index", wcfile);
		if (json) { printf("], \"error\": \"%s\" }\n", str); } else { fprintf(stderr, "%s\n", str); }
		return;
		}
	for (i = 0; i < idx->vocab_count; i++)
		{
		tf = get_tf_for_doc(idx, i, s, e);
		if (tf <= 0.0) continue;
		if (tf > maxv) { maxv = tf; }
		if (json) { if (terms) { printf(",\n"); } printf("{ \"word\": \"%s\", \"weight\": %f }", idx->vocab[i].token, tf); }
		else { printf("%s %f\n", idx->vocab[i].token, tf); }
		//else { printf("%f %s\n", tf, idx->vocab[i].token); }
		terms++;
		}
	}
if (json) { printf("\n], \"max\": %f }\n", maxv); }
}

void free_entries(struct IndexEntry *entries, uint32_t index_count)
{
uint32_t i, j;

for (i = 0; i < index_count; i++)
	{
	struct IndexEntry *e = &entries[i];
	if (e->filepath) { free(e->filepath); }
	if (e->vec.entries)
		{
		for (j = 0; j < e->vec.count; j++)
			{
			if (e->vec.entries[j].positions) { free(e->vec.entries[j].positions); }
			}
		free(e->vec.entries);
		}
	}
free(entries);
}

void usage()
{
printf("Usage: tfquery [-i{filename}] [-p{#}] [-m{#}] [-s{#}] [-C] [-c] [-b] [-l] [-H]\n               [-M{#}] [-a] [-P] [-L[2]] [-I] [-S] [-h] [-t{#}] [-f[#]] [-j]\n               [-F] [-v[2]] [-T] [-R[#]] [-u] [-W[{file}]] {searchstring}\n");
printf("               -i - Specify index filename (default: tfidf.idx)\n");
printf("               -p - Specify number of preview lines to show (0 for none)\n");
printf("               -m - Output a maximum of # matches (default: no maximum)\n");
printf("               -s - Output starting at specified match\n");
printf("               -C - Don't use color output\n");
printf("               -c - Output ANSI colors even if output redirected\n");
printf("               -b - Toggle use of bold white for preview text\n");
printf("               -l - Use light mode colors\n");
printf("               -H - Toggle highlighting of searched word(s)\n");
printf("               -M - Specify color scheme of highlight (0-10) (default: 4)\n");
printf("               -a - Require all query words to appear (AND mode)\n");
printf("               -P - Phrase search (words must appear consecutively)\n");
printf("               -L - Require literal substring match (L2 for case sensitive)\n");
printf("               -I - Toggle incremental showing literal matches (use with -L)\n");
printf("               -S - Toggle positioning preview text by first search term\n");
printf("               -t - Specify score threshold (default: 0.05)\n");
printf("               -f - Sort results by filename (2: fn+score, 3: fn+line number)\n");
printf("               -j - Output JSON\n");
printf("               -F - List files that were indexed in the index file\n");
printf("               -v - Print some info about the index file (2 to include vocab)\n");
printf("               -T - Show search elapsed time\n");
printf("               -R - Proximity match (default: proximity off, prox. distance: 5)\n");
printf("               -u - Convert Latin-1 or CP1252 to UTF-8 in preview lines\n");
printf("               -W - Provide word frequency data for word clouds\n");
printf("               -h - Help\n");
exit(1);
}

int main(int argc, char **argv)
{
char index_file[300];
int result_count = 0;
uint32_t i;
struct SearchResult *results = NULL;
struct TFVector tfv = {0};
struct Vector qtf;
struct Vector qvec;
struct LoadedIndex idx;
int prevnum = 8;
int listfiles = 0;
uint32_t *qtoks = NULL;
int qcount;
time_t tstart, tend;

strcpy(index_file, "tfidf.idx");
for (i = 1; i < argc; i++)
	{
	if (argv[i][0] == '-')
		{
		switch (argv[i][1])
			{
			case 'i': strcpy(index_file, argv[i]+2); break;
			case 'p': sscanf(argv[i]+2, "%d", &prevnum); break;
			case 'm': sscanf(argv[i]+2, "%d", &maxres); break;
			case 's': sscanf(argv[i]+2, "%d", &startres); startres--; break;
			case 'C': col = 0; break;
			case 'c': override = 1; break;
			case 'b': bw = 1 - bw; b = 9+bw; break;
			case 'l': cols = ansicols[0]; break;
			case 'H': highlight = 1 - highlight; break;
			case 'M': sscanf(argv[i]+2, "%d", &highlc); break;
			case 'a': require_all = 1; break;
			case 'P': require_phrase = 1; break;
			case 'L': require_literal = 1; if (argv[i][2] != '\0') { sscanf(argv[i]+2, "%d", &require_literal); } break;
			case 'I': incremental = 1 - incremental; break;
			case 'S': positionit = 1 - positionit; break;
			case 't': sscanf(argv[i]+2, "%f", &thresh); break;
			case 'f': sortbyfilename = 1 - sortbyfilename; if (argv[i][2] != '\0') { sscanf(argv[i]+2, "%d", &sortbyfilename); } break;
			case 'j': json = 1 - json; break;
			case 'F': listfiles = 1; break;
			case 'v': info = 1; if (argv[i][2] != '\0') { sscanf(argv[i]+2, "%d", &info); } break;
			case 'T': timeit = 1; break;
			case 'R': require_proximity = 1; if (argv[i][2] != '\0') { sscanf(argv[i]+2, "%d", &proximity_dist); } else { proximity_dist = 5; } break;
			case 'u': uniconvert = 1; break;
			case 'W': wordcloud = 1; if (argv[i][2] != '\0') { wordcloud = 2; strcpy(wcfile, argv[i]+2); } break;
			case 'h':
			default:
				usage(); break;
			}
		}
	else { strcpy(query_str,argv[i]); }
	}

if (timeit) { tstart = time(NULL); }
if (require_proximity) { require_phrase = require_literal = require_all = 0; }

if (json)
	{
	highlon[0] = 0x1E; highlon[1] = 0x01; highlon[2] = '\0';
	highloff[0] = 0x1E; highloff[1] = 0x02; highloff[2] = '\0';
	cols[highlc] = highlon;
	cols[b] = highloff;
	}
else
	{
	// if redirecting output, don't use ANSI colors (unless override)
	if (!(isatty(1) || override)) { col = 0; }
	if (!col) { cols[0]=cols[1]=cols[2]=cols[3]=cols[4]=cols[5]=cols[6]=cols[7]=cols[8]=cols[9]=cols[10] = ""; highlight = 0; }
	}

/* Load index */
idx = load_index_file(index_file);
if (idx.vocab_count == 0) { printerr("Can't process index file '%s'", index_file); exit(1); }

if (wordcloud) { word_cloud(&idx); exit(1); }
if (listfiles)
	{
	static char ofile[350];
	struct IndexEntry *e;

	for (i = 0; i < idx.index_count; i++)
		{
		e = &idx.entries[i];
		if (strcmp(e->filepath, ofile)!=0) { printf("%s\n", e->filepath); strcpy(ofile, e->filepath); }
		}
	exit(1);
	}

/* Build hash table for vocab lookup */
vocab_table = calloc(vocab_bucket_count, sizeof(struct VocabEntry *));
rebuild_vocab_hash(idx.vocab, idx.vocab_count);

/* Tokenize query */
tokenize(query_str, token_callback, &tfv);

/* Map tokens -> vocab IDs (no new tokens) */
qtf = build_query_tf(&tfv, idx.vocab_count);

/* TF -> TF-IDF -> normalize */
qvec = finalize_query_vector(&qtf, idx.idf);

if (qvec.count == 0)
	{
	//printf("No query tokens found in vocab.\n");
	//return(0);
	}

if ((require_proximity) || (require_phrase))
	{
	qtoks = malloc(qvec.count*sizeof(uint32_t));
	qcount = qvec.count;
	for (i = 0; i < qcount; i++) { qtoks[i] = qvec.entries[i].token_id; }
	}

qsort(qvec.entries, qvec.count, sizeof(struct VectorEntry), compare_ve);

/* Optional: query cache (never implemented) */
/*
uint64_t key = hash_query_vector(&qvec);
struct SearchResult *cached = cache_lookup(key);
if (cached)
	{
	display_results_cached(cached);
	return(0);
	}
*/

if (require_literal)
	{
	int j;
	for (i = 0; i < idx.index_count; i++)
		{
		if (!literal_match(idx.entries[i].filepath, idx.entries[i].start_line, windowsize, query_str)) { continue; }
		add_result(&results, &result_count, 1.00, idx.entries[i].filepath, idx.entries[i].start_line);
		if (incremental)
			{
			j = result_count-1;
			results[j].preview = strdup(extract_preview(results[j].filepath, results[j].start_line, prevnum-1));
			display_result(j, results, prevnum);
			}
		}
	}
else
	{
	/* Compute cosine similarity for each snippet */
	for (i = 0; i < idx.index_count; i++)
		{
		float score;

		if (require_phrase)
			{
			if (!prefilter_and(&qvec, &idx.entries[i].vec)) continue;

			if (!phrase_match_positions(&idx.entries[i].vec, qtoks, qcount)) { continue; }
			}
		else if (require_all) { if (!prefilter_and(&qvec, &idx.entries[i].vec)) continue; }
		else if (require_proximity)
			{
			if (!prefilter_and(&qvec, &idx.entries[i].vec)) continue;
			if (!proximity_match_positions(&idx.entries[i].vec, qtoks, qcount, proximity_dist)) { continue; }
			}
		else { if (!prefilter(&qvec, &idx.entries[i].vec)) continue; }

		score = cosine_similarity(&qvec, &idx.entries[i].vec);
		if (score < thresh) continue;

		add_result(&results, &result_count, score, idx.entries[i].filepath, idx.entries[i].start_line);
		}
	}

if ((require_literal) && (incremental))
	{
	if (b == 10) { printf("%s", cols[9]); }
	return(0);
	}

/* Deduplicate overlapping windows */
dedupe_results(results, &result_count);

/* Sort by score or filename */
sort_results(results, result_count);

/* Extract previews */
if (prevnum)
	{
	for (i = 0; i < result_count; i++)
		results[i].preview = strdup(extract_preview(results[i].filepath, results[i].start_line, prevnum-1));
	}

/* Cache (never implemented) */
//cache_store(key, results, result_count);

/* Display */
display_results(results, result_count, prevnum);
if (b == 10) { printf("%s", cols[9]); }

if (timeit)
	{
	int telapsed;
	tend = time(NULL);
	telapsed = (int)(tend-tstart); b = telapsed/3600; i = (telapsed-b*3600)/60;
	printf("Elapsed time: %d:%02d:%02d\n", b, i, (int)telapsed-b*3600-i*60);
	}

#ifdef FREE_ALL // Disabled by default because OS can do it faster

if (results)
	{
	for (i = 0; i < result_count; i++) { if (results[i].preview) { free(results[i].preview); } }
	free(results);
	}
if (tfv.entries) { free(tfv.entries); }
if (qtf.entries) { free(qtf.entries); }
if (qvec.entries) { free(qvec.entries); }
if (((require_proximity) || (require_phrase)) && (qtoks)) { free(qtoks); }
if (vocab_table) { free(vocab_table); }
free_entries(idx.entries, idx.index_count);
if (idx.vocab) { free(idx.vocab); }
if (idx.idf) { free(idx.idf); }

#endif

return(0);
}
