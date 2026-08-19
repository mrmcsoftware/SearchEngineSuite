CC = cl.exe

#SSLFLAGS =
SSLFLAGS = /DEXTRA_SSL_DIAG
#SSLFLAGS = /DEXTRA_SSL_DIAG /DOLD_OPENSSL
#JSON = jansson.lib
JSON = /DYYJSON /I.

ALL = ..\tfindex.exe ..\bm25index.exe ..\tfincr.exe ..\bm25incr.exe ..\tfquery.exe ..\bm25query.exe ..\tfqueryd.exe ..\bm25queryd.exe ..\tfqueryds.exe ..\bm25queryds.exe ..\queryc.exe ..\querycs.exe ..\queryct.exe ..\querycts.exe

all: $(ALL)

..\tfindex.exe: tfindex.c tfidf.h
	$(CC) /Fe..\tfindex.exe tfindex.c

..\bm25index.exe: bm25index.c tfidf.h
	$(CC) /Fe..\bm25index.exe bm25index.c

..\tfincr.exe: tfincr.c tfidf.h
	$(CC) /Fe..\tfincr.exe tfincr.c

..\bm25incr.exe: bm25incr.c tfidf.h
	$(CC) /Fe..\bm25incr.exe bm25incr.c

..\tfquery.exe: tfquery.c tfidf.h
	$(CC) /Fe..\tfquery.exe tfquery.c

..\bm25query.exe: bm25query.c tfidf.h
	$(CC) /Fe..\bm25query.exe bm25query.c

..\tfqueryd.exe: tfqueryd.c tfidf.h
	$(CC) /Fe..\tfqueryd.exe tfqueryd.c

..\bm25queryd.exe: bm25queryd.c tfidf.h
	$(CC) /Fe..\bm25queryd.exe bm25queryd.c

..\tfqueryds.exe: tfqueryds.c tfidf.h config.h
	$(CC) /Fe..\tfqueryds.exe tfqueryds.c $(SSLFLAGS)

..\bm25queryds.exe: bm25queryds.c tfidf.h config.h
	$(CC) /Fe..\bm25queryds.exe bm25queryds.c $(SSLFLAGS)

..\queryc.exe: queryc.c
	$(CC) /Fe..\queryc.exe queryc.c

..\querycs.exe: querycs.c
	$(CC) /Fe..\querycs.exe querycs.c $(SSLFLAGS)

..\queryct.exe: queryct.c
	$(CC) /Fe..\queryct.exe queryct.c $(JSON)

..\querycts.exe: querycts.c
	$(CC) /Fe..\querycts.exe querycts.c $(JSON) $(SSLFLAGS)

clean:
	del *.obj $(ALL) >NUL: 2>&1

cleanobj:
	del *.obj >NUL: 2>&1
