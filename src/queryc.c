/*********************************************************
   Program to query the query daemons and display the
   results in JSON format.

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

    cc -o queryc queryc.c

Windows, if using Microsoft Visual C compiler, compile with:

    cl queryc.c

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
#pragma comment(lib,"ws2_32")
#else
#include <netdb.h>
#include <unistd.h>
#include <arpa/inet.h>
#endif

#define BUFFER_SIZE 1024

int uniconvert = 0;

void usage()
{
printf("Usage: queryc [-p{#}] [-m{#}] [-s{#}] [-a] [-P] [-L[2]] [-S] [-t{#}] [-f[#]]\n              [-R[#]] [-H{hostaddr}] [-O[#]] [-u] [-h] {searchstring}\n");
printf("               -p - Specify number of preview lines to show (0 for none)\n");
printf("               -m - Output a maximum of # matches (default: no maximum)\n");
printf("               -s - Output starting at specified match\n");
printf("               -a - Require all query words to appear (AND mode)\n");
printf("               -P - Phrase search (words must appear consecutively)\n");
printf("               -L - Require literal substring match (L2 for case sensitive)\n");
printf("               -S - Toggle positioning preview text by first search term\n");
printf("               -t - Specify score threshold (default: 0.05)\n");
printf("               -f - Sort results by filename (2: fn+score, 3: fn+line number)\n");
printf("               -R - Proximity match if available\n                     (default: proximity off, prox. distance: 5)\n");
printf("               -H - Specify host ip address (default: 127.0.0.1)\n");
printf("               -O - Specify port (8000: TF-IDF, 8001: BM25) (default: 8000)\n");
printf("               -u - Convert Latin-1 or CP1252 to UTF-8 in preview lines\n");
printf("               -h - Help\n");
exit(1);
}

int main(int argc, char **argv)
{
int startres = 0;
int maxres = 0;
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
			case 'u': uniconvert = 1; break;
			case 'h':
			default:
				usage(); break;
			}
		}
	else { strcpy(search, argv[i]); }
	}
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
send(sock, params, strlen(params), 0);
i = recv(sock, str, 256, 0);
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
	re = recv(sock, response+i, 8192, 0);
	if (re >= 0) { i += re; }
	//if (strstr(response, "ENDSOCKTRANS")) { break; }
	}
response[c] = '\0';
printf("%s", response);
free(response);
 
#ifdef _WIN32
closesocket(sock);
#else
close(sock);
#endif
return(0);
}
