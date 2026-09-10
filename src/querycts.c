/*********************************************************
   Program to query the query daemons and display the
   results nicely in the terminal.  This version uses
   OpenSSL for secure communications.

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

To compile, you'll need both OpenSSL and the Jansson JSON
API library (https://github.com/akheron/jansson) installed
(or use yyjson (https://github.com/ibireme/yyjson))

Use the appropriate provided makefile or:

Linux, compile with:

    cc -o querycts querycts.c -lssl -lcrypto -ljansson
or, to use yyjson instead of jansson (assuming yyjson is in current directory):
    cc -DYYJSON -I. -o querycts querycts.c -lssl -lcrypto

Windows, if using Microsoft Visual C compiler, compile with:

    cl querycts.c
or, to use yyjson instead of jansson (assuming yyjson is in current directory):
    cl querycts.c /D YYJSON -I.

**********************************************************/

#define _USING_V110_SDK71_ // To get rid of sal_supp.h __useHeader warnings, etc

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <math.h>
#include <time.h>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
//#include <openssl/applink.c>
#pragma comment(lib,"libcrypto.lib")
#pragma comment(lib,"libssl.lib")
#pragma comment(lib,"ws2_32")
#else
#include <netdb.h>
#include <unistd.h>
#include <arpa/inet.h>
#endif
#include <openssl/ssl.h>
#include <openssl/err.h>
#ifdef YYJSON
#include <janssonlike.h>
yyjson_doc *_jsonDoc = NULL;
#else
#include <jansson.h>
#endif

#define BUFFER_SIZE 1024

int uniconvert = 0;
int startres = 0;
int maxres = 0;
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
char highlon[32], highloff[32], colhlon[16], colhloff[16];
int col = 1, b = 9, bw = 0, override = 0, highlight = 1, highlc = 4;
SSL_CTX *ssl_ctx = NULL;
SSL *conn = NULL;
int reallysecure = 1;
int verbose = 0;

void usage()
{
printf("Usage: querycts [-p{#}] [-m{#}] [-s{#}] [-a] [-P] [-L[2]] [-S] [-t{#}] [-f[#]]\n                [-R[#]] [-H{hostaddr}] [-O[#]] [-i] [-v] [-C] [-c] [-b] [-l]\n                [-I] [-M{#}] [-u] [-h] {searchstring}\n");
printf("                 -p - Specify number of preview lines to show (0 for none)\n");
printf("                 -m - Output a maximum of # matches (default: no maximum)\n");
printf("                 -s - Output starting at specified match\n");
printf("                 -a - Require all query words to appear (AND mode)\n");
printf("                 -P - Phrase search (words must appear consecutively)\n");
printf("                 -L - Require literal substring match (L2 for case sensitive)\n");
printf("                 -S - Toggle positioning preview text by first search term\n");
printf("                 -t - Specify score threshold (default: 0.05)\n");
printf("                 -f - Sort results by filename (2: fn+score, 3: fn+line number)\n");
printf("                 -R - Proximity match if available\n                       (default: proximity off, prox. distance: 5)\n");
printf("                 -H - Specify host ip address (default: 127.0.0.1)\n");
printf("                 -O - Specify port (8000: TF-IDF, 8001: BM25) (default: 8000)\n");
printf("                 -i - Insecure (don't use certificate to verify)\n");
printf("                 -v - Show verbose information about SSL connection\n");
printf("                 -C - Don't use color output\n");
printf("                 -c - Output ANSI colors even if output redirected\n");
printf("                 -b - Toggle use of bold white for preview text\n");
printf("                 -l - Use light mode colors\n");
printf("                 -I - Toggle highlighting of searched word(s)\n");
printf("                 -M - Specify color scheme of highlight (0-10) (default: 4)\n");
printf("                 -u - Convert Latin-1 or CP1252 to UTF-8 in preview lines\n");
printf("                 -h - Help\n");
exit(1);
}

void info_cb(const SSL *s, int where, int ret)
{
// print to stderr so information can be separate from JSON output.
// It is not actually an error
if (where & SSL_CB_HANDSHAKE_DONE)
	{
	fprintf(stderr, "Handshake done: %s, %s\n", SSL_get_version(s), SSL_CIPHER_get_name(SSL_get_current_cipher(s)));
	}
}

void ShutdownSSL()
{
if (conn)
	{
	SSL_shutdown(conn);
	SSL_free(conn);
	}
if (ssl_ctx) { SSL_CTX_free(ssl_ctx); }
#ifdef OLD_OPENSSL
ERR_remove_state(0); // deprecated
#endif
//ERR_free_strings(); // deprecated
//EVP_cleanup(); // deprecated
}

void InitializeSSL()
{
SSL_load_error_strings();
SSL_library_init(); // deprecated
//OpenSSL_add_all_algorithms(); // deprecated
//ssl_ctx = SSL_CTX_new(TLSv1_2_client_method());
#ifdef OLD_OPENSSL
ssl_ctx = SSL_CTX_new(SSLv23_client_method());
#else
ssl_ctx = SSL_CTX_new(TLS_client_method());
#endif
if (!ssl_ctx) { fprintf(stderr, "SSL_CTX_new failed\n"); ERR_print_errors_fp(stderr); exit(1); }
if (verbose) { SSL_CTX_set_info_callback(ssl_ctx, info_cb); }
if (reallysecure)
	{
	X509_VERIFY_PARAM *param;
	if (!SSL_CTX_load_verify_locations(ssl_ctx, "localCA.pem", NULL))
		{
		printf("Failed to load CA\n");
		ERR_print_errors_fp(stderr);
		ShutdownSSL();
		exit(1);
		}
	// Enable certificate verification
	SSL_CTX_set_verify(ssl_ctx, SSL_VERIFY_PEER, NULL);
#ifndef OLD_OPENSSL
	// Enforce hostname checking
	param = SSL_CTX_get0_param(ssl_ctx);
	X509_VERIFY_PARAM_set1_host(param, "localhost", 0);
#endif
	}
}

void DescribeSSL()
{
SSL_SESSION *sess;
X509 *peer;
BIO *bio;
char *buf;
long len;
const char *proto = SSL_get_version(conn);
const SSL_CIPHER *cipher = SSL_get_current_cipher(conn);
const char *cipher_name = SSL_CIPHER_get_name(cipher);
fprintf(stderr, "TLS protocol: %s\n", proto);
fprintf(stderr, "Cipher suite: %s\n", cipher_name);
peer = SSL_get_peer_certificate(conn);
bio = BIO_new(BIO_s_mem());
if (!bio) { fprintf(stderr, "Can't get BIO\n"); X509_free(peer); return; }
if (peer)
	{
	fprintf(stderr, "Peer subject: ");
	X509_NAME_print_ex(bio, X509_get_subject_name(peer), 0, XN_FLAG_ONELINE);
	len = BIO_get_mem_data(bio, &buf);
	fwrite(buf, 1, len, stderr);
	//X509_NAME_print_ex_fp(stderr, X509_get_subject_name(peer), 0, XN_FLAG_ONELINE);
	fprintf(stderr, "\nPeer issuer: ");
	BIO_reset(bio);
	X509_NAME_print_ex(bio, X509_get_issuer_name(peer), 0, XN_FLAG_ONELINE);
	len = BIO_get_mem_data(bio, &buf);
	fwrite(buf, 1, len, stderr);
	//X509_NAME_print_ex_fp(stderr, X509_get_issuer_name(peer), 0, XN_FLAG_ONELINE);
	fprintf(stderr, "\n");
	BIO_reset(bio);
	X509_free(peer);
	}
else { fprintf(stderr, "No peer certificate.\n"); }
#ifdef EXTRA_SSL_DIAG
sess = SSL_get_session(conn);
//if (sess) { SSL_SESSION_print_fp(stderr, sess); }
if (sess)
	{
	SSL_SESSION_print(bio, sess);
	len = BIO_get_mem_data(bio, &buf);
	fwrite(buf, 1, len, stderr);
	BIO_reset(bio);
	}
#endif
}

json_t *load_json(const char *text)
{
#ifdef YYJSON
yyjson_doc *root;

root=yyjson_read(text, strlen(text), 0);
_jsonDoc = root;
if (root) { return(yyjson_doc_get_root(root)); }
else
	{
	fprintf(stderr, "json error\n");
	return((json_t *)0);
	}
#else
json_t *root;
json_error_t error;

root = json_loads(text, 0, &error);
if (root) { return(root); }
else
	{
	fprintf(stderr, "json error on line %d: %s\n", error.line, error.text);
	return((json_t *)0);
	}
#endif
}

int printResults(char *string)
{
json_t *root, *totalResults, *list, *result, *num, *score, *file, *start;
json_t *preview, *line;
int i, j, c, count;

root = load_json(string);
if (!root) { return(0); }
totalResults = json_object_get(root, "totalresults");
count = (int)json_integer_value(totalResults);
printf("   %s%d Results", cols[10], count);
c = count;
if (maxres)
	{
	if (c > maxres) { c = maxres+startres; if (c > count) { c = count; } }
	printf("  (Showing %d - %d)", startres, c-1);
	}
printf("%s\n\n", cols[b]);
list = json_object_get(root, "list");
if ((json_is_array(list)) && (json_array_size(list) > 0))
	{
	for (i = 0; i < json_array_size(list); i++)
		{
		result = json_array_get(list, i);
		num = json_object_get(result, "num");
		score = json_object_get(result, "score");
		file = json_object_get(result, "file");
		start = json_object_get(result, "start");
		preview = json_object_get(result, "preview");
		//display_result(i, results, preview);
		printf("%s%d: %.2f  %s%s%s:%d%s\n",
			cols[3], (int)json_integer_value(num),
			(float)json_real_value(score),
			cols[1], json_string_value(file), cols[2],
			(int)json_integer_value(start), cols[b]);
		if ((json_is_array(preview)) && (json_array_size(preview) > 0))
			{
			int ls, lch = strlen(colhlon), lcn = strlen(colhloff);
			ls = strlen(highlon);
			for (j = 0; j < json_array_size(preview); j++)
				{
				char *str, *s2, *s3, *strp;
				line = json_array_get(preview, j);
				s3 = (char *)json_string_value(line);
				str = calloc(strlen(s3)*2, sizeof(char));
				strp = str;
				while ((s2 = (char *)strstr(s3, highlon)) != NULL)
					{
					int o = s2-s3, p, o2;
					p = strlen(str); strp = str+p;
					strncpy(strp, s3, o); strcpy(strp+o, colhlon);
					s3 = (char *)strstr(s2+ls, highloff);
					o2 = s3-(s2+ls);
					strncpy(strp+o+lch, s2+ls, o2);
					strcpy(strp+o+lch+o2, colhloff);
					s3 += ls;
					}
				strcat(strp, s3);
				printf("%s\n", str);
				if (str) { free(str); }
				}
			printf("\n");
			}
		}
	}
return(1);
}

int main(int argc, char **argv)
{
int require_all = 0;
int require_phrase = 0;
int require_literal = 0;
int require_proximity = 0;
int proximity_dist = 0;
int positionit = 0;
int sortbyfilename = 0;
int prevnum = 8;
float thresh = 0.05;

char host[80];
unsigned short port = 8000;
int sock, c, i, j;
long res;
char str[512], search[256], params[512];
char *response;
struct sockaddr_in serv_addr;
#ifdef _WIN32
WSADATA wd={0};
WSAStartup(WINSOCK_VERSION,&wd);
#endif

search[0] = '\0';
strcpy(host, "127.0.0.1");
for (i = 1; i < argc; i++)
	{
	if (argv[i][0] == '-')
		{
		switch (argv[i][1])
			{
			case 'p': sscanf(argv[i]+2, "%d", &prevnum); break;
			case 'm': sscanf(argv[i]+2, "%d", &maxres); break;
			case 's': sscanf(argv[i]+2, "%d", &startres); break;
			case 'a': require_all = 1; break;
			case 'P': require_phrase = 1; break;
			case 'L': require_literal = 1; if (argv[i][2] != '\0') { sscanf(argv[i]+2, "%d", &require_literal); } break;
			case 'S': positionit = 1 - positionit; break;
			case 't': sscanf(argv[i]+2, "%f", &thresh); break;
			case 'f': sortbyfilename = 1 - sortbyfilename; if (argv[i][2] != '\0') { sscanf(argv[i]+2, "%d", &sortbyfilename); } break;
			case 'R': require_proximity = 1; if (argv[i][2] != '\0') { sscanf(argv[i]+2, "%d", &proximity_dist); } else { proximity_dist = 5; } break;
			case 'H': strcpy(host, argv[i]+2); break;
			case 'O': sscanf(argv[i]+2, "%hd", &port); break;
			case 'i': reallysecure = 0; break;
			case 'v': verbose = 1; break;
			case 'C': col = 0; break;
			case 'c': override = 1; break;
			case 'b': bw = 1 - bw; b = 9+bw; break;
			case 'l': cols = ansicols[0]; break;
			case 'I': highlight = 1 - highlight; break;
			case 'M': sscanf(argv[i]+2, "%d", &highlc); break;
			case 'u': uniconvert = 1; break;
			case 'h':
			default:
				usage(); break;
			}
		}
	else { strcpy(search, argv[i]); }
	}
// sentinel broken up in case this file indexed
strcpy(highlon, " H1GhL"); strcat(highlon, "1GhT_-1 ");
strcpy(highloff, " h1gHl"); strcat(highloff, "1gHt_-0 ");
// if redirecting output, don't use ANSI colors (unless override)
if (!(isatty(1) || override)) { col = 0; }
if (!col) { cols[0]=cols[1]=cols[2]=cols[3]=cols[4]=cols[5]=cols[6]=cols[7]=cols[8]=cols[9]=cols[10] = ""; highlight = 0; }
if (highlight) { strcpy(colhlon, cols[highlc]); strcpy(colhloff, cols[b]); }
else { colhlon[0] = colhloff[0] = '\0'; }
if (isalpha(host[0]))
	{
	struct hostent *hostip;
	hostip = gethostbyname(host);
	if (hostip == NULL)
		{
#ifdef _WIN32
		printf("Could not resolve host '%s': %d\n", host, WSAGetLastError());
#else
		extern int h_errno;
		printf("Could not resolve host '%s': %d\n", host, h_errno);
#endif
		exit(1);
		}
	strcpy(host, inet_ntoa(*(struct in_addr *)hostip->h_addr_list[0]));
	}
InitializeSSL();
sock = socket(AF_INET, SOCK_STREAM, 0);
serv_addr.sin_family = AF_INET;
serv_addr.sin_port = htons(port);
#ifdef _WIN32
serv_addr.sin_addr.s_addr = inet_addr(host);
#else
inet_pton(AF_INET, host, &serv_addr.sin_addr);
#endif
 
sprintf(params, "-p%d ", prevnum);
if (maxres) { sprintf(str, "-m%d ", maxres); strcat(params, str); }
if (startres) { sprintf(str, "-s%d ", startres); strcat(params, str); }
if (require_all) { strcat(params, "-a "); }
if (require_phrase) { strcat(params, "-P "); }
if (require_literal) { sprintf(str, "-L%d ", require_literal); strcat(params, str); }
if (positionit) { strcat(params, "-S "); }
if (thresh != 0.05) { sprintf(str, "-t%f ", thresh); strcat(params, str); }
if (sortbyfilename) { sprintf(str, "-f%d ", sortbyfilename); strcat(params, str); }
if (require_proximity) { sprintf(str, "-R%d ", proximity_dist); strcat(params, str); }
if (uniconvert) { strcat(params, "-u "); }
sprintf(str, "\n%s", search); strcat(params, str);
i = connect(sock, (struct sockaddr *)&serv_addr, sizeof(serv_addr));
if (i < 0) { printf("Can't connect to server\n"); exit(1); }
conn = SSL_new(ssl_ctx);
SSL_set_fd(conn, sock);
i = SSL_connect(conn);
if (i != 1) { printf("SSL error\n"); }
if (verbose) { DescribeSSL(); }
if (reallysecure)
	{
	res = SSL_get_verify_result(conn);
	if (res != X509_V_OK)
		{
		printf("Certificate verification failed: %ld\n", res);
		ShutdownSSL();
		exit(1);
		}
	}
SSL_write(conn, params, strlen(params));
i = SSL_read(conn, str, 256);
if (i >= 0) { str[i] = '\0'; }
sscanf(str, "%s %d", params, &c);
//printf("********** '%s' %d\n", params, c);
response = calloc(c+10, 1);
if (response == NULL) { printf("Can't allocate memory\n"); exit(1); }
i = 0;
for (j = 20; j < strlen(str); j++)
	{
	if (str[j] == '{') { i = strlen(str)-j; strcpy(response, str+j); break; }
	}
while (i < c)
	{
	int re;
	re = SSL_read(conn, response+i, 8192);
	if (re >= 0) { i += re; }
	//if (strstr(response, "ENDSOCKTRANS")) { break; }
	}
response[c] = '\0';
printResults(response);
free(response);
#ifdef YYJSON
yyjson_doc_free(_jsonDoc);
#endif
 
#ifdef _WIN32
closesocket(sock);
#else
close(sock);
#endif
ShutdownSSL();
return(0);
}
