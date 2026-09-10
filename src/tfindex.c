/*********************************************************
   The TF-IDF indexer program.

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

    cc -o tfindex tfindex.c -lm

Windows, if using Microsoft Visual C compiler, compile with:

    cl tfindex.c

**********************************************************/

#ifdef __linux
#define _GNU_SOURCE
#define stricmp strcasecmp
#endif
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
time_t tstart, tend;
int telapsed;
char message[256];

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

//printf("token: '%s'\n",token);
struct VocabEntry *e = vocab_get_or_add_entry(token); // returns pointer
if ((e) && (tf)) { tf_add(tf, e->id); }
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
hdr.version           = 1;
hdr.vocab_count       = vocab_count;
hdr.index_count       = index_count;
hdr.window_size       = windowsize;
hdr.stride            = stride;
//hdr.create_time       = tstart;
hdr.indexing_duration = telapsed;
//hdr.last_update_time  = 0;
hdr.udate[0]          = '\0';
// MARK - will likely have daylight saving problem, but close enough
strftime(hdr.cdate, 80, "%a %b %d %X %Y", localtime(&tstart));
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

	uint32_t len = (uint32_t)strlen(e->filepath);
	fwrite(&len, 4, 1, out);
	fwrite(e->filepath, 1, len, out);

	fwrite(&e->start_line, 4, 1, out);

	vlen = e->vec.count;
	fwrite(&vlen, 4, 1, out);

	fwrite(e->vec.entries, sizeof(struct VectorEntry), vlen, out);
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
if (verb > 1) { printf("File position after header: %ld\n", ftell(out)); }
write_vocab(out, vocab, vocab_count);
if (verb > 1) { printf("File position after vocab: %ld\n", ftell(out)); }
write_idf(out, idf, vocab_count);
if (verb > 1) { printf("File position after idf: %ld\n", ftell(out)); }
write_index_entries(out, entries, index_count);
if (verb > 1) { printf("File position after index entries: %ld\n", ftell(out)); }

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

qsort(e->vec.entries, e->vec.count, sizeof(struct VectorEntry), compare_ve);

(*index_count)++;
}

int compare_by_id(const void *a, const void *b)
{
const struct VocabEntry *A = a;
const struct VocabEntry *B = b;
return(A->id - B->id);
}

void free_entries(struct IndexEntry *entries, uint32_t index_count)
{
uint32_t i, j;

for (i = 0; i < index_count; i++)
	{
	struct IndexEntry *e = &entries[i];
	if (e->filepath) { free(e->filepath); }
	if (e->vec.entries) { free(e->vec.entries); }
	}
free(entries);
}

void free_filelist(struct FileList files)
{
int i;

if (files.paths)
	{
	for (i = 0; i < files.count; i++)
		{
		if (files.paths[i]) { free(files.paths[i]); }
		}
	free(files.paths);
	}
}

void usage()
{
printf("Usage: tfindex [-w{#}] [-s{#}] [-f{filename}] [-v[#]] [-m{string}] [-h]\n               [{indexfilename}]\n");
printf("               -w - Specify window size\n");
printf("               -s - Specify stride\n");
printf("               -f - Specify list of files to index (default: filelist)\n");
printf("               -v - Verbose output\n");
printf("               -m - Specify a message to put in the index file (max 256 chars)\n");
printf("               -h - Help\n");
printf("               {indexfilename} - Specify index filename (default: tfidf.idx)\n");
exit(1);
}

int main(int argc, char **argv)
{
char root[300];
char out[300];
struct VocabEntry *vocab;
uint32_t vocab_count = 0;
struct IndexEntry *entries = NULL;
uint32_t index_count = 0;
int f, start, line_count, b;
uint32_t i;
float *idf;
struct FileList files;

strcpy(out, "tfidf.idx");
strcpy(root, "filelist");
message[0] = '\0';
for (i = 1; i < argc; i++)
	{
	if (argv[i][0] == '-')
		{
		switch (argv[i][1])
			{
			case 'w': sscanf(argv[i]+2, "%d", &windowsize); break;
			case 's': sscanf(argv[i]+2, "%d", &stride); break;
			case 'f': strcpy(root, argv[i]+2); break;
			case 'v': verb = 1; if (argv[i][2] != '\0') { sscanf(argv[i], "%d", &verb); } break;
			case 'm': strcpy(message, argv[i]+2); break;
			case 'h':
			default:
				usage(); break;
			}
		}
	else { strcpy(out,argv[i]); }
	}

tstart = time(NULL);

/* Walk files under root */
files = scan_directory(root);

vocab_table = calloc(vocab_bucket_count, sizeof(struct VocabEntry *));
for (f = 0; f < files.count; f++)
	{
	char **lines;
	char *snippet;
	struct TFVector tfv = {0};
	struct Vector tf;

	if (verb) { printf("%d: %s (%d) (%d)\n", f, files.paths[f], index_count, next_token_id); }
#ifdef PROCESS_PDF
	if (stricmp(files.paths[f]+strlen(files.paths[f])-4, ".pdf") == 0)
		{
		char *s, str[512];
#ifdef __linux
		s = "/tmp/docascii.out";
#else
		s = "c:\\windows\\temp\\docascii.out";
#endif
		switch (PROCESS_PDF)
			{
			case 2: sprintf(str, "pdftotext \"%s\" %s", files.paths[f], s);
				break;
			case 3: sprintf(str, "pstotext \"%s\" > %s", files.paths[f], s);
				break;
			case 1:
			default:
				sprintf(str, "ps2ascii \"%s\" %s", files.paths[f], s); break;
			}
		system(str);
		lines = load_file_lines("/tmp/docascii.out", &line_count);
		remove(s);
		}
	else
#endif
		{ lines = load_file_lines(files.paths[f], &line_count); }
	//print_lines(lines, line_count);
	/* Sliding windows */
	for (start = 0; start < line_count; start += stride)
		{
		int k, b;
		struct TFVector tfv={0};
		int end = start + windowsize;
		if (end > line_count) end = line_count;

		snippet = join_lines(lines, start, end);
		//printf("**'%s'\n",snippet);

		/* Tokenize */
		tokenize(snippet, token_callback, &tfv);

		if (snippet) { free(snippet); }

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

		/* Store snippet (TF only) */
		append_snippet(&entries, &index_count, files.paths[f], start + 1, &tf);

		if (tf.entries) { free(tf.entries); }
		}
	free_lines(lines, line_count);
	}

free_filelist(files);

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

printf("vocab_count: %d index_count: %d\n",vocab_count,index_count);
/* Compute IDF */
if (verb) { printf("Now computing IDF\n"); }
idf = compute_idf(vocab, vocab_count, index_count);

if (verb) { printf("Now finalizing vectors\n"); }
/* Convert TF -> TF-IDF -> normalize */
for (i = 0; i < index_count; i++)
	finalize_vector(&entries[i].vec, idf);

tend = time(NULL);
telapsed = (int)(tend-tstart); b = telapsed/3600; i = (telapsed-b*3600)/60;
printf("Elapsed time: %d:%02d:%02d\n", b, i, (int)telapsed-b*3600-i*60);

if (verb) { printf("Now writing index file\n"); }
/* Write index */
write_index_file(out, vocab, vocab_count, idf, entries, index_count);

if (verb) { printf("Done indexing\n"); }

#ifdef FREE_ALL // Disabled by default because OS can do it faster

free_entries(entries, index_count);
if (vocab) { free(vocab); }
if (idf) { free(idf); }

#endif

return(0);
}
