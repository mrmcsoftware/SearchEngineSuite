#ifndef TFIDF_H
#define TFIDF_H

#ifdef __linux__
#include <stdint.h>
#else
#define uint32_t unsigned int
#define uint16_t unsigned short
#define sqrtf sqrt
#define logf log
#endif

/* -----------------------------
   Vocabulary
   ----------------------------- */

struct VocabEntry
	{
	char *token;        /* token string */
	int   id;           /* implicit ID (index in vocab array) */
	int   doc_count;    /* number of snippets containing this token */
	struct VocabEntry *next;
	};

/* -----------------------------
   Sparse Vector
   ----------------------------- */

struct VectorEntry
	{
	int      token_id;     /* ID into vocab */
	float    weight;       /* normalized TF-IDF weight */
	uint16_t count;        /* number of occurrences */
	uint16_t *positions;   /* sorted list of positions within snippet window */
	};

struct Vector
	{
	struct VectorEntry *entries;
	int                 count;
	};

/* -----------------------------
   Snippet Index Entry
   ----------------------------- */

struct IndexEntry
	{
	char        *filepath;   /* file path for this snippet */
	int          start_line; /* starting line number */
	struct Vector vec;       /* normalized TF-IDF vector */
	};

/* -----------------------------
   Loaded Index (runtime)
   ----------------------------- */

struct LoadedIndex
	{
	struct VocabEntry *vocab;     /* array of vocab entries */
	float             *idf;       /* IDF array */
	struct IndexEntry *entries;   /* snippet entries */
	uint32_t           vocab_count;
	uint32_t           index_count;
	};

/* -----------------------------
   Search Result
   ----------------------------- */

struct SearchResult
	{
	float score;
	const char *filepath;
	int   start_line;
	char *preview;      /* extracted preview text */
	};

/* -----------------------------
   Index File Header (on disk)
   ----------------------------- */

struct IndexHeader
	{
	uint32_t magic; // "TFID" = 0x44494654, "BM25" = 0x35324D42 (in memory)
	uint32_t vocab_count;
	uint32_t index_count;
	uint32_t window_size;
	uint32_t stride;
	uint32_t indexing_duration;
	char cdate[80];
	char udate[80];
	char note[256];
	int version;
	};

struct TFEntry
	{
	int token_id;
	float tf;
	};

struct TFVector
	{
	struct TFEntry *entries;
	int count;
	int capacity;
	};

struct FileList
	{
	char **paths;
	int count;
	};

typedef void (*TokenCallback)(const char *token, void *userdata);

#endif /* TFIDF_H */
