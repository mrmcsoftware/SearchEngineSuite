/*********************************************************
   The TF-IDF incremental indexer program.  This program
   is somewhat unnecessary since the indexer's speed has
   been greatly increased.  This is optional version 2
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

    cc -o tfincr tfincr.c -lm

Windows, if using Microsoft Visual C compiler, compile with:

    cl tfincr.c

**********************************************************/

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <math.h>
#include <time.h>
#include "tfidf.h"

int next_token_id = 0;
struct VocabEntry **vocab_table;  // array of bucket heads
int vocab_bucket_count = 131072;    // e.g., 131072 (2^17)
unsigned char *seen = NULL;
int seen_size = 0;
int verb = 0;
int windowsize = 30;
int stride = 10;
struct VocabEntry **vocab_by_id = NULL;
uint32_t vocab_by_id_cap = 0;
uint32_t index_count = 0;
struct IndexEntry *entries = NULL;
struct VocabEntry *vocab;
time_t tstart, tend, tupdate;
int telapsed;
char message[256], cdate[256], udate[256];

struct FileList scan_directory(const char *root)
{
struct FileList ret = {0};
FILE *fp;
int numf = 0, i;
char str[32768];

if ((fp = fopen(root, "r")) == NULL) { printf("Can't open '%s'\n", root); return(ret); }
while (1)
	{
	fgets(str, 32767, fp);
	if (feof(fp)) { break; }
	numf++;
	}
fseek(fp, 0, SEEK_SET);
ret.count = numf;
ret.paths = (char **)malloc(sizeof(char *)*ret.count);
//ret.paths[0] = strdup("test.c");
i = 0;
while (1)
	{
	fgets(str, 32767, fp);
	if (feof(fp)) { break; }
	str[strlen(str)-1] = '\0';
	ret.paths[i] = strdup(str);
	i++;
	}
return(ret);
}

char **load_file_lines(const char *file, int *count)
{
FILE *fp;
int lc = 0, i, l;
char str[32768];
char **lines;

if ((fp = fopen(file, "r")) == NULL) { fprintf(stderr, "Can't open '%s'\n", file); *count = 0; return(NULL); }
while (1) { fgets(str, 32767, fp); if (feof(fp)) { break; } lc++; }
fseek(fp, 0, SEEK_SET);
lines = malloc(sizeof(char *)*(lc+1));
if (lines == NULL) { fprintf(stderr, "Can't allocate lines memory (%d lines)\n", lc); fclose(fp); *count = 0; return(NULL); }
i = 0;
while (1)
	{
	fgets(str, 32767, fp);
	if (feof(fp)) { break; }
	l = strlen(str);
	if (l > 0)
		{
		str[l-1] = '\0';
		if ((l > 1) && (str[l-2] == 13)) { str[l-2] = '\0'; }
		}
	lines[i] = strdup(str);
	if (lines[i] == NULL) { fprintf(stderr, "Can't allocate line memory (%d bytes)\n", (int)(strlen(str)+1)); lines[i] = ""; }
	i++;
	}
fclose(fp);
*count = lc;
return(lines);
}

void print_lines(char **lines, int line_count)
{
int i;

if (lines) { for (i = 0; i < line_count; i++) { printf("%s\n", lines[i]); } }
}

void free_lines(char **lines, int line_count)
{
int i;

if (lines == NULL) { return; }
for (i = 0; i < line_count; i++) { if (lines[i]) { free(lines[i]); } }
free(lines);
}

char *join_lines(char **lines, int start, int end)
{
int i, c = 0;
char *str;

for (i = start; i < end; i++) { c += strlen(lines[i])+1; }
str = malloc(sizeof(char)*(c+10));
if (str == NULL) { fprintf(stderr, "Can't allocate joined lines memory (%d bytes)\n", c); return(""); }
str[0] = '\0';
for (i = start; i < end; i++) { strcat(str, lines[i]); strcat(str, " "); }
return(str);
}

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

void ensure_seen_size(int n)
{
if (n <= seen_size) { return; }
seen = realloc(seen, n);
if (seen == NULL) { fprintf(stderr, "Can't allocate seen memory (%d bytes)\n", n); return; }
memset(seen + seen_size, 0, n - seen_size);
seen_size = n;
}

struct VocabEntry *vocab_get_or_add_entry(const char *token)
{
unsigned h = fnv1a_hash(token) & (vocab_bucket_count - 1);
struct VocabEntry *e = vocab_table[h];

while (e)
	{
	if (strcmp(e->token, token) == 0) return(e);
	e = e->next;
	}

// Not found - create new entry
e = malloc(sizeof(*e));
if (e == NULL) { fprintf(stderr, "Can't allocate vocab entry (%d bytes)\n", (int)(sizeof(*e))); return(vocab_table[h]); }
e->token = strdup(token);
if (e->token == NULL) { fprintf(stderr, "Can't allocate token memory (%d bytes)\n", (int)(strlen(token))); }
e->id = next_token_id++;
e->doc_count = 0;
e->next = vocab_table[h];
vocab_table[h] = e;

/* --- ensure vocab_by_id is large enough --- */
if (e->id >= vocab_by_id_cap)
	{
	vocab_by_id_cap = vocab_by_id_cap ? vocab_by_id_cap * 2 : 1024;
	vocab_by_id = realloc(vocab_by_id, vocab_by_id_cap * sizeof(*vocab_by_id));
	}
/* store pointer */
vocab_by_id[e->id] = e;

return(e);
}

void tf_add(struct TFVector *tf, int token_id)
{
int i;
for (i = 0; i < tf->count; i++)
	{
	if ((tf->entries) && (tf->entries[i].token_id == token_id))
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
	if (tf->entries == NULL) { fprintf(stderr, "Can't allocate entry memory (%d bytes)\n", (int)(tf->capacity*sizeof(struct TFEntry))); return; }
	}

tf->entries[tf->count].token_id = token_id;
tf->entries[tf->count].tf = 1.0f;
tf->count++;
}

void token_callback(const char *token, void *userdata)
{
struct TFVector *tf = userdata;
int id;

//printf("token: '%s'\n", token);
struct VocabEntry *e = vocab_get_or_add_entry(token); // returns pointer
if ((e) && (tf)) { tf_add(tf, e->id); }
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

void index_snippet(const char *text, struct Vector *outvec)
{
char buf[256];
int len = 0;
const char *p;
int pos = 0; /* token position counter */

outvec->count = 0;
outvec->entries = NULL;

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
			int id;
			buf[len] = '\0';
			id = vocab_lookup(buf);
			if (id >= 0)
				{
				/* find or create entry */
				int i, found = 0;
				for (i = 0; i < outvec->count; i++)
					{
					if (outvec->entries[i].token_id == id)
						{
						/* append position */
						struct VectorEntry *ve = &outvec->entries[i];
						ve->positions = realloc(ve->positions, (ve->count+1)*sizeof(uint16_t));
						ve->positions[ve->count] = pos;
						ve->count++;
						found = 1;
						}
					}

				if (!found)
					{
					/* new token */
					outvec->entries = realloc(outvec->entries, (outvec->count+1)*sizeof(struct VectorEntry));
					outvec->entries[outvec->count].token_id = id;
					outvec->entries[outvec->count].weight = 0.0f; /* filled later */
					outvec->entries[outvec->count].count = 1;
					outvec->entries[outvec->count].positions = malloc(sizeof(uint16_t));
					outvec->entries[outvec->count].positions[0] = pos;
					outvec->count++;
					}
				}
			else { printf("THIS SHOULDN'T HAPPEN\n"); }
			len = 0;
			pos++;
			}
		if (c == '\0') break;
		}
	}
}

void tokenize(const char *text, TokenCallback cb, struct TFVector *tf)
{
char buf[256];
int len = 0;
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
			cb(buf, tf);      // send token to vocab / TF builder
			len = 0;
			}
		if (c == '\0') break;
		}
	}
}

void write_header(FILE *out, uint32_t vocab_count, uint32_t index_count)
{
struct IndexHeader hdr;
hdr.magic             = 0x44494654;   // 'TFID'
hdr.version           = 2; // New proximity version
hdr.vocab_count       = vocab_count;
hdr.index_count       = index_count;
hdr.window_size       = windowsize;
hdr.stride            = stride;
//hdr.create_time       = tstart;
hdr.indexing_duration = telapsed;
//hdr.last_update_time  = tupdate;
// MARK - will likely have daylight saving problem, but close enough
strcpy(hdr.udate, udate);
strcpy(hdr.cdate, cdate);
strcpy(hdr.note, message);

fwrite(&hdr, sizeof(hdr), 1, out);
}

void write_vocab(FILE *out, struct VocabEntry *vocab, uint32_t vocab_count)
{
uint32_t i;
for (i = 0; i < vocab_count; i++)
	{
	uint32_t len = (uint32_t)strlen(vocab[i].token);

	fwrite(&len, 4, 1, out);
	fwrite(vocab[i].token, 1, len, out);
	fwrite(&vocab[i].doc_count, 4, 1, out);
	}
}

void write_idf(FILE *out, float *idf, uint32_t vocab_count)
{
fwrite(idf, sizeof(float), vocab_count, out);
}

void write_index_entries(FILE *out, struct IndexEntry *entries, uint32_t index_count)
{
uint32_t i;

for (i = 0; i < index_count; i++)
	{
	struct IndexEntry *e = &entries[i];
	uint32_t vlen;
	int j;

	uint32_t len = (uint32_t)strlen(e->filepath);
	fwrite(&len, 4, 1, out);
	fwrite(e->filepath, 1, len, out);

	fwrite(&e->start_line, 4, 1, out);

	vlen = e->vec.count;
	fwrite(&vlen, 4, 1, out);

#ifdef FASTER_READ
	fwrite(e->vec.entries, sizeof(struct VectorEntry), vlen, out);
#endif

	for (j = 0; j < vlen; j++)
		{
#ifndef FASTER_READ
		fwrite(&e->vec.entries[j].token_id, 4, 1, out);
		fwrite(&e->vec.entries[j].weight, 4, 1, out);
		fwrite(&e->vec.entries[j].count, sizeof(uint16_t), 1, out);
#endif
		fwrite(e->vec.entries[j].positions, sizeof(uint16_t), e->vec.entries[j].count, out);
		}
	}
}

void write_index_file(const char *filename, struct VocabEntry *vocab, uint32_t vocab_count, float *idf, struct IndexEntry *entries, uint32_t index_count)
{
FILE *out;
if ((out = fopen(filename, "wb")) == NULL)
	{
	printf("Can't write '%s'\n", filename);
	return;
	}

write_header(out, vocab_count, index_count);
write_vocab(out, vocab, vocab_count);
write_idf(out, idf, vocab_count);
write_index_entries(out, entries, index_count);

fclose(out);
}

struct Vector build_tf(struct TFVector *tfv)
{
int i;
struct Vector out = {0};
out.count = tfv->count;
out.entries = malloc(out.count * sizeof(struct VectorEntry));
if (out.entries == NULL) { fprintf(stderr, "Can't allocate entries memory (%d bytes)\n", (int)(out.count*sizeof(struct VectorEntry))); out.count = 0; return(out); }

for (i = 0; i < tfv->count; i++)
	{
	out.entries[i].token_id = tfv->entries[i].token_id;
	out.entries[i].weight   = tfv->entries[i].tf;   // raw TF for now
	}

return(out);
}

float *compute_idf(struct VocabEntry *vocab, uint32_t vocab_count, uint32_t index_count)
{
float *idf = malloc(sizeof(float) * vocab_count);
uint32_t i;

for (i = 0; i < vocab_count; i++)
	{
	int dc = vocab[i].doc_count;
	idf[i] = logf((index_count + 1.0f) / (dc + 1.0f)) + 1.0f;
	}

return(idf);
}

void finalize_vector(struct Vector *vec, float *idf)
{
float norm = 0.0f;
int i;

for (i = 0; i < vec->count; i++)
	{
	int id = vec->entries[i].token_id;
	float tfidf = vec->entries[i].weight * idf[id];
	vec->entries[i].weight = tfidf;
	norm += tfidf * tfidf;
	}

norm = sqrtf(norm);
if (norm < 1e-8f) return;

for (i = 0; i < vec->count; i++)
	vec->entries[i].weight /= norm;
}

int compare_ve(const void *a, const void *b)
{
const struct VectorEntry *A = a;
const struct VectorEntry *B = b;
return(A->token_id - B->token_id);
}

void append_snippet(struct IndexEntry **entries, uint32_t *index_count, char *path, int start, struct Vector *tf)
{
int i;
struct IndexEntry *e;
*entries = realloc(*entries, (*index_count + 1) * sizeof(struct IndexEntry));
if (*entries == NULL) { fprintf(stderr, "Can't allocate entries memory (append) (%d bytes)\n", (int)((*index_count+1)*sizeof(struct IndexEntry))); return; }

e = &(*entries)[*index_count];

e->filepath   = strdup(path);
if (e->filepath == NULL) { fprintf(stderr, "Can't allocate filepath memory (%d bytes)\n", (int)(strlen(path))); }
e->start_line = start;

// Copy vector
e->vec.count   = tf->count;
e->vec.entries = malloc(tf->count * sizeof(struct VectorEntry));
if (e->vec.entries == NULL) { fprintf(stderr, "Can't allocate vec.entries memory (%d bytes)\n", (int)(tf->count*sizeof(struct VectorEntry))); return; }
memcpy(e->vec.entries, tf->entries, tf->count * sizeof(struct VectorEntry));

for (i = 0; i < tf->count; i++)
	{
	int size = e->vec.entries[i].count * sizeof(uint16_t);
	e->vec.entries[i].positions = malloc(size);
	memcpy(e->vec.entries[i].positions, tf->entries[i].positions, size);
	}

qsort(e->vec.entries, e->vec.count, sizeof(struct VectorEntry), compare_ve);

(*index_count)++;
}

int compare_by_id(const void *a, const void *b)
{
const struct VocabEntry *A = a;
const struct VocabEntry *B = b;
return(A->id - B->id);
}

struct Vector merge_tf_and_positions(struct Vector *tf, struct Vector *pos)
{
struct Vector out = {0};
int i, j;

if (tf->count != pos->count) { fprintf(stderr, "Token mismatch %d vs. %d\n", tf->count, pos->count); }
// Worst case: every token has positions
out.count   = tf->count;
out.entries = malloc(out.count * sizeof(struct VectorEntry));
if (!out.entries)
	{
	fprintf(stderr, "Can't allocate merged vector (%d bytes)\n",
		(int)(out.count * sizeof(struct VectorEntry)));
	out.count = 0;
	return(out);
	}

// Copy TF entries first
for (i = 0; i < tf->count; i++)
	{
	out.entries[i].token_id  = tf->entries[i].token_id;
	out.entries[i].weight    = tf->entries[i].weight;   // TF for now
	out.entries[i].count     = 0;
	out.entries[i].positions = NULL;
	}

// For each positional entry, attach positions to matching token_id
for (j = 0; j < pos->count; j++)
	{
	int id = pos->entries[j].token_id;
	int found = 0;

	// find matching entry in out
	for (i = 0; i < out.count; i++)
		{
		if (out.entries[i].token_id == id)
			{
			out.entries[i].count     = pos->entries[j].count;
			out.entries[i].positions = pos->entries[j].positions;
			found = 1;
			break;
			}
		}
	// Should be found: both tokenizers SHOULD produce the same token set.
	if (!found) { out.entries[i].count = 0; out.entries[i].positions = NULL; }
	}

// Sort by token_id for consistency
qsort(out.entries, out.count, sizeof(struct VectorEntry), compare_ve);

return(out);
}

struct LoadedIndex load_index_file(const char *filename)
{
struct LoadedIndex L = {0};
struct IndexHeader hdr;
uint32_t i;
FILE *in;

if ((in = fopen(filename, "rb")) == NULL) { return(L); }

fread(&hdr, sizeof(hdr), 1, in);

if (hdr.magic != 0x44494654) { printf("Not a TF-IDF index file\n"); exit(1); }

if (hdr.version != 2) { printf("Not a position match / proximity index\n"); exit(1); }

windowsize = hdr.window_size;
stride = hdr.stride;
//tstart = hdr.create_time;
telapsed = hdr.indexing_duration;
strcpy(cdate, hdr.cdate);
strcpy(message, hdr.note);
strftime(udate, 80, "%a %b %d %X %Y", localtime(&tupdate));
L.vocab_count = hdr.vocab_count;
L.index_count = hdr.index_count;
//printf("vocab_count: %d index_count: %d\n", hdr.vocab_count, hdr.index_count);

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
	if (i >= next_token_id) { next_token_id = i+1; }
	}

printf("next_token_id: %d\n", next_token_id);
// Don't need IDF, will have to recompute anyway
//fseek(in, hdr.vocab_count * sizeof(float), SEEK_CUR);
L.idf = malloc(hdr.vocab_count * sizeof(float));
fread(L.idf, sizeof(float), hdr.vocab_count, in);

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

fclose(in);
return(L);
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
	/* --- ensure vocab_by_id is large enough --- */
	if (e->id >= vocab_by_id_cap)
		{
		vocab_by_id_cap = vocab_by_id_cap ? vocab_by_id_cap * 2 : 1024;
		vocab_by_id = realloc(vocab_by_id, vocab_by_id_cap * sizeof(*vocab_by_id));
		}
	/* store pointer */
	vocab_by_id[e->id] = e;
	}
}

void delete(char *filepath)
{
int i, j, start = -1, end = index_count, off;
struct IndexEntry *e, *ef;

for (i = 0; i < index_count; i++)
	{
	e = &entries[i];
	if (strcmp(e->filepath, filepath)==0) { start = i; break; }
	}
//printf("start: %d\n",start);
if (start >= 0)
	{
	for (i = start; i < index_count; i++)
		{
		e = &entries[i];
		if (strcmp(e->filepath, filepath)!=0) { end = i; break; }
		}
//printf("end: %d\n",end);
	for (i = start; i < end; i++)
		{
		e = &entries[i];
		for (j = 0; j < e->vec.count; j++)
			{
			if (vocab[e->vec.entries[j].token_id].doc_count > 0) { vocab[e->vec.entries[j].token_id].doc_count--; }
			if (e->vec.entries[j].positions) { free(e->vec.entries[j].positions); }
			}
		if (e->vec.entries) { free(e->vec.entries); }
		if (e->filepath) { free(e->filepath); }
		}
	off = end-start;
	for (i = end; i <= index_count; i++)
		{
		ef = &entries[i];
		e = &entries[i-off];
		e->filepath = ef->filepath;
		e->start_line = ef->start_line;
		e->vec = ef->vec;
		}
	for (i = index_count-off; i < index_count; i++) { e = &entries[i]; e->filepath = ""; } // probably unnecessary
	index_count -= off;
	}
}

void add(char *filepath)
{
char **lines;
char *snippet;
struct TFVector tfv = {0};
struct Vector tf;
struct Vector posvec;
int start, line_count;

if (verb) { printf("Add: %s (%d) (%d)\n", filepath, index_count, next_token_id); }
lines = load_file_lines(filepath, &line_count);
//print_lines(lines, line_count);
/* Sliding windows */
for (start = 0; start < line_count; start += stride)
	{
	int k, b;
	struct TFVector tfv = {0};
	struct Vector combined;
	int end = start + windowsize;
	if (end > line_count) end = line_count;

	snippet = join_lines(lines, start, end);
	//printf("**'%s'\n", snippet);

	/* Tokenize */
	tokenize(snippet, token_callback, &tfv);

	// Ensure seen[] is large enough
	ensure_seen_size(next_token_id);
	if ((seen) && (tfv.entries))
		{
		memset(seen, 0, next_token_id);

		// Count doc occurrences once per snippet
		for (k = 0; k < tfv.count; k++)
			{
			int id = tfv.entries[k].token_id;
			if ((id < seen_size) && (!seen[id]))
				{
				seen[id] = 1;
				vocab_by_id[id]->doc_count++;
				}
			}
		}

	/* Build TF */
	tf = build_tf(&tfv);

	/* Build proximity vector (positions) */
	index_snippet(snippet, &posvec);

	if (snippet) { free(snippet); }

	/* Merge TF and positions into a single vector */
	combined = merge_tf_and_positions(&tf, &posvec);

	/* Store snippet (TF-IDF + positions) */
	append_snippet(&entries, &index_count, filepath, start + 1, &combined);
	if (tf.entries) { free(tf.entries); }
	if (combined.entries)
		{
		int j;
		for (j = 0; j < combined.count; j++) { free(combined.entries[j].positions); }
		free(combined.entries);
		}
	if (posvec.entries) { free(posvec.entries); }
	posvec.entries = NULL;
	posvec.count = 0;
	}
free_lines(lines, line_count);
}

void change(char *filepath)
{
delete(filepath);
add(filepath);
}

void usage()
{
printf("Usage: tfincr [-f{filename}] [-v] [-h] [{indexfilename}]\n");
printf("               -f - Specify list of files to index (default: filelist)\n");
printf("               -v - Verbose output\n");
printf("               -h - Help\n");
printf("               {indexfilename} - Specify index filename (default: tfidf.idx)\n");
exit(1);
}

int main(int argc, char **argv)
{
char root[300], root2[320];
char out[300];
uint32_t vocab_count = 0;
int f, b;
uint32_t i;
float *idf;
struct FileList files;
struct LoadedIndex idx;

strcpy(out, "tfidf.idx");
strcpy(root, "filelist");
for (i = 1; i < argc; i++)
	{
	if (argv[i][0] == '-')
		{
		switch (argv[i][1])
			{
			case 'f': strcpy(root, argv[i]+2); break;
			case 'v': verb = 1; break;
			case 'h':
			default:
				usage(); break;
			}
		}
	else { strcpy(out, argv[i]); }
	}

tupdate = time(NULL);
vocab_table = calloc(vocab_bucket_count, sizeof(struct VocabEntry *));
idx = load_index_file(out);
index_count = idx.index_count;
vocab_count = idx.vocab_count;
printf("vocab_count=%d\n", vocab_count);
entries = idx.entries;
vocab = idx.vocab;
idf = idx.idf;
if (vocab_by_id_cap < vocab_count) { vocab_by_id_cap = vocab_count; }
vocab_by_id = malloc(vocab_by_id_cap * sizeof(*vocab_by_id));
rebuild_vocab_hash(vocab, vocab_count);

/* Walk files under root */

sprintf(root2, "%s.delete", root);
files = scan_directory(root2);

for (f = 0; f < files.count; f++)
	{
	delete(files.paths[f]);
	}
if (files.paths) { free(files.paths); }

sprintf(root2, "%s.change", root);
files = scan_directory(root2);

for (f = 0; f < files.count; f++)
	{
	delete(files.paths[f]);
	change(files.paths[f]);
	}
if (files.paths) { free(files.paths); }

sprintf(root2, "%s.add", root);
files = scan_directory(root2);

for (f = 0; f < files.count; f++)
	{
	add(files.paths[f]);
	}
if (files.paths) { free(files.paths); }

if (verb) { printf("Done scanning files.  Now counting vocab.\n"); }
vocab_count = 0;
for (b = 0; b < vocab_bucket_count; b++)
	{
	struct VocabEntry *e = vocab_table[b];
	while (e)
		{
		vocab_count++;
		e = e->next;
		}
	}

if (verb) { printf("Done counting.  Now building dense vocab array\n"); }
// Build dense vocab array
vocab = malloc(vocab_count * sizeof(struct VocabEntry));
if (vocab == NULL) { fprintf(stderr, "Can't allocate dense vocab memory (%d bytes)\n", (int)(vocab_count*sizeof(struct VocabEntry))); exit(0); }
i = 0;
for (b = 0; b < vocab_bucket_count; b++)
	{
	struct VocabEntry *e = vocab_table[b];
	while (e)
		{
		vocab[i] = *e;
		vocab[i].next = NULL;
		i++;
		e = e->next;
		}
	}

if (verb) { printf("Done building.  Now sorting vocab array\n"); }
qsort(vocab, vocab_count, sizeof(struct VocabEntry), compare_by_id);

printf("vocab_count: %d index_count: %d\n", vocab_count, index_count);
/* Compute IDF */
//if (verb) { printf("Now computing IDF\n"); }
idf = compute_idf(vocab, vocab_count, index_count);

if (verb) { printf("Now finalizing vectors\n"); }
/* Convert TF -> TF-IDF -> normalize */
for (i = 0; i < index_count; i++)
	finalize_vector(&entries[i].vec, idf);

tend = time(NULL); f = (int)(tend-tupdate); b = f/3600; i = (f-b*3600)/60;
printf("Elapsed time: %d:%02d:%02d\n", b, i, f-b*3600-i*60);

if (verb) { printf("Now writing index file\n"); }
/* Write index */
strcat(out, ".new");
write_index_file(out, vocab, vocab_count, idf, entries, index_count);

if (verb) { printf("Done indexing\n"); }
return(0);
}
