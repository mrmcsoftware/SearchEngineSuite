CC = cl.exe

#SSLFLAGS =
SSLFLAGS = /DEXTRA_SSL_DIAG
#SSLFLAGS = /DEXTRA_SSL_DIAG /DOLD_OPENSSL
#JSON = jansson.lib
JSON = /DYYJSON /I.

ALL = ..\..\v2\tfindex.exe ..\..\v2\bm25index.exe ..\..\v2\tfincr.exe ..\..\v2\bm25incr.exe ..\..\v2\tfquery.exe ..\..\v2\bm25query.exe ..\..\v2\tfqueryd.exe ..\..\v2\bm25queryd.exe ..\..\v2\tfqueryds.exe ..\..\v2\bm25queryds.exe

!if [if not exist ..\..\v2 mkdir ..\..\v2]
!endif

all: $(ALL)

..\..\v2\tfindex.exe: tfindex.c tfidf.h
	$(CC) /Fe..\..\v2\tfindex.exe tfindex.c

..\..\v2\bm25index.exe: bm25index.c tfidf.h
	$(CC) /Fe..\..\v2\bm25index.exe bm25index.c

..\..\v2\tfincr.exe: tfincr.c tfidf.h
	$(CC) /Fe..\..\v2\tfincr.exe tfincr.c

..\..\v2\bm25incr.exe: bm25incr.c tfidf.h
	$(CC) /Fe..\..\v2\bm25incr.exe bm25incr.c

..\..\v2\tfquery.exe: tfquery.c tfidf.h
	$(CC) /Fe..\..\v2\tfquery.exe tfquery.c

..\..\v2\bm25query.exe: bm25query.c tfidf.h
	$(CC) /Fe..\..\v2\bm25query.exe bm25query.c

..\..\v2\tfqueryd.exe: tfqueryd.c tfidf.h
	$(CC) /Fe..\..\v2\tfqueryd.exe tfqueryd.c

..\..\v2\bm25queryd.exe: bm25queryd.c tfidf.h
	$(CC) /Fe..\..\v2\bm25queryd.exe bm25queryd.c

..\..\v2\tfqueryds.exe: tfqueryds.c tfidf.h config.h
	$(CC) /Fe..\..\v2\tfqueryds.exe tfqueryds.c $(SSLFLAGS)

..\..\v2\bm25queryds.exe: bm25queryds.c tfidf.h config.h
	$(CC) /Fe..\..\v2\bm25queryds.exe bm25queryds.c $(SSLFLAGS)

clean:
	del *.obj $(ALL) >NUL: 2>&1

cleanobj:
	del *.obj >NUL: 2>&1
