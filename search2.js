/*********************************************************
   The web API interface to the query system.  This uses
   the query daemons instead of calling the query
   programs directly.  This way the index files are only
   loaded into memory once (by the daemons).  This version
   uses one continuous socket connection for each query
   daemon during the duration of the session (and when
   session is finished, the daemons would terminate).

   Copyright © 2026 Mark Craig

   https://www.youtube.com/MrMcSoftware
**********************************************************/

const app = require("express")();
const express = require("express");
const fs = require("fs");
const net = require('net');
const http = require('http');
const os = require('os');
// potentially useful: os.hostname(), os.EOL, os.platform() ("linux" "win32"),
//    os.tmpdir(), os.release(), os.type() ("Linux" "Windows_NT")

var port = 3000;
var rport = 3000;
var host = "localhost";
var bm25 = false;
var secure = false;
var rscheme = "http";
var noconvert = false;
var gres;

console.log(os.hostname()+": "+os.platform()+" ("+os.type()+" "+os.release()+") Temp dir: "+os.tmpdir());
//console.log(os.EOL);

for (var i = 2; i < process.argv.length; i++)
	{
	if (process.argv[i].startsWith("-"))
		{
		switch (process.argv[i].charAt(1))
			{
			case 'p': port = process.argv[i].substring(2); break;
			case 'P': rport = process.argv[i].substring(2); break;
			case 'r': host = process.argv[i].substring(2); break;
			case 's': secure = true;
				https = require('https');
				options = { key: fs.readFileSync('key.pem'), cert: fs.readFileSync('cert.pem') };
				break;
			case 'S': rscheme = "https"; break;
			case 'u': noconvert = true; break;
			case 'h':
				console.log("\nUsage: node search2.js [-p{#}] [-P{#}] [-h{hostname}] [-s] [-S] [-u] [-h]");
				console.log("       -p - Specify port number (default: 3000)");
				console.log("       -P - Specify remote port number (default: 3000)");
				console.log("       -r - Specify remote hostname");
				console.log("       -s - Use secure https (might want to use with -p443)");
				console.log("       -S - Use secure https for remote host (might want to use with -P443)");
				console.log("       -u - Don't convert Unicode formats for file viewing");
				console.log("       -h - Help");
				process.exit(0);
			}
		}
	}

const socket = new net.Socket();
const socket2 = new net.Socket();
socket.setKeepAlive(true, 1000); // Enable keep-alive with 1 sec. initial delay
socket.setNoDelay(true); // Disable Nagle's algorithm (no buffering)
socket2.setKeepAlive(true, 1000);
socket2.setNoDelay(true);

socket.connect(
	{
	port: 8000,
	host: host,
	family: 4, // IPv4
	//localAddress: '127.0.0.1', // Local interface to bind to
	//localPort: 8000 // Local port to bind to
	}, () =>
		{
		console.log('Connected with options');
		console.log(`Local address: ${socket.localAddress}:${socket.localPort}`);
		console.log(`Remote address: ${socket.remoteAddress}:${socket.remotePort}`);
		console.log(`Remote family: ${socket.remoteFamily}`);
  
		});

socket2.connect(
	{
	port: 8001,
	host: host,
	family: 4, // IPv4
	}, () =>
		{
		console.log('Connected with options');
		console.log(`Local address: ${socket2.localAddress}:${socket2.localPort}`);
		console.log(`Remote address: ${socket2.remoteAddress}:${socket2.remotePort}`);
		console.log(`Remote family: ${socket2.remoteFamily}`);
  
		});

var expectedSize = null;      // number of bytes daemon says JSON body will be
var headerBuffer = "";        // collects partial header text
var responseData = "";        // collects JSON body bytes
var count = 0;

socket.on('data', (data) =>
	{
	const chunk = data.toString();
	//console.log(chunk.length+" "+responseData.length+" chunk: '"+chunk.substring(0,32)+"'");

	// Check for sentinel
	if (expectedSize === null)
		{
		headerBuffer += chunk;

		// Text sentinel split in case this file was indexed
		const prefix = "tfquery"+"ResponseSize";
		const prefixIndex = headerBuffer.indexOf(prefix);
		//console.log("prefixIndex: '"+prefixIndex+"'");

		if (prefixIndex !== -1)
			{
			const afterPrefix = headerBuffer.substring(prefixIndex + prefix.length + 1);
			//console.log("afterPrefix: '"+afterPrefix+"'");

			// Extract the integer (stop when non-digit encountered)
			const match = afterPrefix.match(/^(\d+)/);
			//console.log(match);
			if (!match) return; // header incomplete, wait for more data

			expectedSize = parseInt(match[1], 10);
			//console.log("Size: "+expectedSize);

			// Extract any body bytes that followed the header
			const bodyStartIndex = prefixIndex + prefix.length + match[1].length + 1;
			const body = headerBuffer.substring(bodyStartIndex);
			//console.log("body='"+body+"'");

			responseData += body;
			count += body.length;

			// If we already have the full body, finish immediately
			if (count >= expectedSize) { finishResponse(responseData); }
			//if (responseData.length >= expectedSize) { finishResponse(responseData); }

			headerBuffer = "";
			}

		return; // wait for more data
		}

	// Get body
	responseData += chunk;
	count += data.length;

	//console.log("new length: "+responseData.length+" count: "+count);
	//console.log("end: "+responseData.substring(count-32));
	if (count >= expectedSize) { finishResponse(responseData); }
	//if (responseData.length >= expectedSize) { finishResponse(responseData); }
	});

function finishResponse(body)
	{
	//console.log("sending");
	gres.status(200).send(body);
	/*
	var stream=fs.createWriteStream("response")
		.on('finish',function()
			{ 
			gres.status(200).send(body);
			});
	stream.once('open',function(fd)
		{
		stream.write(body);
		stream.end();
		});
	*/

	// Reset for next query
	expectedSize = null;
	responseData = "";
	headerBuffer = "";
	count = 0;
	}

socket2.on('data', (data) =>
	{
	const chunk = data.toString();

	// Check for sentinel
	if (expectedSize === null)
		{
		headerBuffer += chunk;

		// Text sentinel split in case this file was indexed
		const prefix = "tfquery"+"ResponseSize";
		const prefixIndex = headerBuffer.indexOf(prefix);

		if (prefixIndex !== -1)
			{
			const afterPrefix = headerBuffer.substring(prefixIndex + prefix.length + 1);

			// Extract the integer (stop when non-digit encountered)
			const match = afterPrefix.match(/^(\d+)/);
			if (!match) return; // header incomplete, wait for more data

			expectedSize = parseInt(match[1], 10);
			//console.log("Size: "+expectedSize);

			// Extract any body bytes that followed the header
			const bodyStartIndex = prefixIndex + prefix.length + match[1].length + 1;
			const body = headerBuffer.substring(bodyStartIndex);
			//console.log("body='"+body+"'");

			responseData += body;
			count += body.length;

			// If we already have the full body, finish immediately
			if (count >= expectedSize) { finishResponse(responseData); }
			//if (responseData.length >= expectedSize) { finishResponse(responseData); }

			headerBuffer = "";
			}

		return; // wait for more data
		}

	// Get body
	responseData += chunk;
	count += data.length;

	if (count >= expectedSize) { finishResponse(responseData); }
	//if (responseData.length >= expectedSize) { finishResponse(responseData); }
	});

socket.on('end', () =>
	{
	console.log('Response complete');
	console.log(`Total bytes received: ${socket.bytesRead}`);
	console.log(`Total bytes sent: ${socket.bytesWritten}`);
	});

socket2.on('end', () =>
	{
	console.log('Response complete');
	console.log(`Total bytes received: ${socket.bytesRead}`);
	console.log(`Total bytes sent: ${socket.bytesWritten}`);
	});

socket.on('error', (err) =>
	{
	console.error(`Socket error: ${err.message}`);
	});

socket2.on('error', (err) =>
	{
	console.error(`Socket error: ${err.message}`);
	});

function getRemoteFile(filename)
{
console.log(rscheme+"://"+host+":"+rport+"/file/"+filename);
http.get(rscheme+"://"+host+":"+rport+"/file/"+filename, (res) =>
	{
	const { statusCode } = res;
	var error;
	if (statusCode !== 200) { error = new Error('Request Failed.\n' + `Status Code: ${statusCode}`); }
	if (error)
		{
		console.error("ERROR: "+error.message);
		res.resume();
		return("");
		}
	res.setEncoding('utf8');
	var rawData = '';
	res.on('data', (chunk) => { rawData += chunk; });
	res.on('end', () =>
		{
		try
			{
			gres.write(rawData);
			return(gres.end());
			}
		catch (e) { console.error("ERROR2: "+e.message); }
		});
	}).on('error', (e) => { console.error(`ERROR3: Got error: ${e.message}`); });
}

app.get("/search", (req,res) =>
	{
	if (req.headers.origin !== undefined) { res.setHeader("Access-Control-Allow-Origin", req.headers.origin); }
	var comm = "-S ";
	if (req.query.algor === "1") { bm25 = true; } else { bm25 = false; }
	if (req.query.preview) { comm += "-p"+req.query.preview+" "; }
	if (req.query.sort)
		{
		switch (req.query.sort)
			{
			case "1": comm += "-f2 "; break;
			case "2": comm += "-f3 "; break;
			}
		}
	if (req.query.pagin)
		{
		switch (req.query.pagin)
			{
			case "1": comm += "-m10 "; break;
			case "2": comm += "-m20 "; break;
			case "3": comm += "-m50 "; break;
			}
		}
	if (req.query.startnum)
		{
		comm += "-s"+req.query.startnum+" ";
		}
	if (req.query.mode)
		{
		switch (req.query.mode)
			{
			case "1": comm += "-a "; break;
			case "2": comm += "-P "; break;
			case "3": comm += "-L "; break;
			case "4": comm += "-L2 "; break;
			case "5": comm += "-R"+req.query.proxdist+" "; break;
			}
		}
	if (req.query.threshold)
		{
		comm += "-t"+req.query.threshold+" ";
		}
	if (req.query.uniconvert)
		{
		comm += "-u ";
		}
	comm += '\n'+req.query.q;
	console.log(comm);
	if (bm25) { socket2.write(comm); }
	else { socket.write(comm); }
	gres = res;
	});

app.get("/wordcloud", (req,res) =>
	{
	if (req.headers.origin !== undefined) { res.setHeader("Access-Control-Allow-Origin", req.headers.origin); }
	var comm = "";
	if (req.query.wordcloud === "1") { comm += "-W"; }
	else if (req.query.wordcloud === "2")
		{
		// Technically Linux does allow ":" in filenames, but I would never use it
		if (req.query.file.includes(":")) { filen = req.query.file.replace(/\//g, "\\"); }
		else { filen = req.query.file; }
		filen = filen.replace(/%20/g, " ");
		comm += "-W"+filen;
		}
	if (req.query.algor === "1") { bm25 = true; } else { bm25 = false; }
	console.log(comm);
	if (bm25) { socket2.write(comm); }
	else { socket.write(comm); }
	gres = res;
	});

app.get("/search.html", (req,res) =>
	{
	if (req.headers.origin !== undefined) { res.setHeader("Access-Control-Allow-Origin", req.headers.origin); }
	fs.readFile("search.html",
		function(err, data)
		{
		if (err) { console.log(err); return; }
		res.write(data);
		return(res.end());
		});
	});

app.get("/jquery.min.js", (req,res) =>
	{
	if (req.headers.origin !== undefined) { res.setHeader("Access-Control-Allow-Origin", req.headers.origin); }
	fs.readFile("jquery.min.js",
		function(err, data)
		{
		if (err) { console.log(err); return; }
		res.write(data);
		return(res.end());
		});
	});

app.get("/wordcloud2.js", (req,res) =>
	{
	if (req.headers.origin !== undefined) { res.setHeader("Access-Control-Allow-Origin", req.headers.origin); }
	fs.readFile("wordcloud2.js",
		function(err, data)
		{
		if (err) { console.log(err); return; }
		res.write(data);
		return(res.end());
		});
	});

const ENC_UNKNOWN = 0;
const ENC_UTF8 = 1;
const ENC_UTF8_BOM = 2;
const ENC_UTF16_LE = 3;
const ENC_UTF16_BE = 4;
const ENC_UTF32_LE = 5;
const ENC_UTF32_BE = 6;

/* CP1252 0x80-0x9F to Unicode */

const cp1252_table =
	[
	0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
	0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
	0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
	0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178
	];

function utf16_to_utf8(In, len, out, enc)
{
var o = 0;
var i = 0;

while (i + 1 < len)
	{
	var b1 = In[i];
	var b2 = In[i+1];
	var code = (enc == ENC_UTF16_LE) ? (b1 | (b2 << 8)) : (b2 | (b1 << 8));
	if (code < 0x80) { out[o++] = code; }
	else if (code < 0x800) { out[o++] = 0xC0 | (code >> 6); out[o++] = 0x80 | (code & 0x3F); }
	else { out[o++] = 0xE0 | (code >> 12); out[o++] = 0x80 | ((code >> 6) & 0x3F); out[o++] = 0x80 | (code & 0x3F); }
	i += 2;
	}
return(o);
}

function utf32_to_utf8(In, len, out, enc)
{
var o = 0;
var i = 0;

while (i + 3 < len)
	{
	var code;
	if (enc == ENC_UTF32_LE)
		{
		code =  In[i] | (In[i+1] << 8) | (In[i+2] << 16) | (In[i+3] << 24);
		}
	else
		{
		code =  (In[i] << 24) | (In[i+1] << 16) | (In[i+2] << 8) |  In[i+3];
		}
	/* Reject UTF-32 surrogate range */
	if (code >= 0xD800 && code <= 0xDFFF) code = 0xFFFD;
	/* Reject > U+10FFFF */
	if (code > 0x10FFFF) code = 0xFFFD;
	if (code < 0x80) { out[o++] = code; }
	else if (code < 0x800) { out[o++] = 0xC0 | (code >> 6); out[o++] = 0x80 | (code & 0x3F); }
	else if (code < 0x10000) { out[o++] = 0xE0 | (code >> 12); out[o++] = 0x80 | ((code >> 6) & 0x3F); out[o++] = 0x80 | (code & 0x3F); }
	else { out[o++] = 0xF0 | (code >> 18); out[o++] = 0x80 | ((code >> 12) & 0x3F); out[o++] = 0x80 | ((code >> 6) & 0x3F); out[o++] = 0x80 | (code & 0x3F); }
	i += 4;
	}
return(o);
}

function latin1_to_utf8(In, in_len, out)
{
var i, o = 0;

for (i = 0; i < in_len; i++)
	{
	var c = In[i];

	if (c < 0x80) { out[o++] = c; } /* ASCII */
	else if (c >= 0x80 && c <= 0x9F)
		{
		var code = cp1252_table[c - 0x80];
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

function is_valid_utf8(s, len)
{
var i = 0;
while (i < len)
	{
	var c = s[i];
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

function detect_bom(s, len)
{
if (len >= 3 && s[0] == 0xEF && s[1] == 0xBB && s[2] == 0xBF)
	return(ENC_UTF8_BOM);
if (len >= 2 && s[0] == 0xFF && s[1] == 0xFE)
	return(ENC_UTF16_LE);
if (len >= 2 && s[0] == 0xFE && s[1] == 0xFF)
	return(ENC_UTF16_BE);
if (len >= 4 && s[0] == 0xFF && s[1] == 0xFE && s[2] == 0x00 && s[3] == 0x00)
	return(ENC_UTF32_LE);
if (len >= 4 && s[0] == 0x00 && s[1] == 0x00 && s[2] == 0xFE && s[3] == 0xFF)
	return(ENC_UTF32_BE);
return(ENC_UNKNOWN);
}

app.get("/file/:file*?", (req,res,next) =>
	{
	//console.log("req.params.file: '"+req.params.file+"' req.params[0]: '"+req.params[0]+"'");
	if (req.headers.origin !== undefined) { res.setHeader("Access-Control-Allow-Origin", req.headers.origin); }
	if ((host !== "localhost") && (host !== os.hostname()))
		{
		gres = res;
		getRemoteFile(req.params.file+req.params[0]);
		return;
		}
	var filen;
	// Technically Linux does allow ":" in filenames, but I would never use it
	if (req.params.file.includes(":")) { filen = req.params.file+req.params[0]; }
	else { filen = "/"+req.params.file+req.params[0]; }
	filen = filen.replace(/%20/g, " ");
	console.log(filen);
	fs.readFile(filen,
		function(err, data)
		{
		if (err) { console.log(err); return; }
		if (noconvert)
			{
			res.write(data);
			return(res.end());
			}
		var enc = detect_bom(data, data.length);
		var out;
		if (enc === ENC_UTF8_BOM) { out = data.slice(3); /* strip BOM */ }
		else if (enc === ENC_UTF16_LE || enc === ENC_UTF16_BE)
			{
			var buf = Buffer.alloc(data.length * 2);
			var ulen = utf16_to_utf8(data, data.length, buf, enc);
			out = buf.slice(0, ulen);
			}
		else if (enc === ENC_UTF32_LE || enc === ENC_UTF32_BE)
			{
			var buf = Buffer.alloc(data.length * 2);
			var ulen = utf32_to_utf8(data, data.length, buf, enc);
			out = buf.slice(0, ulen);
			}
		else
			{
			if (is_valid_utf8(data, data.length)) { out = data; }
			else
				{
				var buf = Buffer.alloc(data.length * 2);
				var ulen = latin1_to_utf8(data, data.length, buf);
				out = buf.slice(0, ulen);
				}
			}
		res.setHeader("Content-Type", "text/plain; charset=utf-8");
		res.write(out);
		return(res.end());
		});
	});

if (secure) { https.createServer(options, app).listen(port, () => console.log("App is running...")); }
else { app.listen(port, () => console.log("App is running...")); }
