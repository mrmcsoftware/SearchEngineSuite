/*********************************************************
   The web API interface to the query system.  This
   calls the query programs directly - thus is inefficient
   since the index would be reread every time (though
   likely cached by the OS).  This version uses spawn
   instead of exec, so it doesn't have the data size
   limitation of exec.

   Copyright © 2026 Mark Craig

   https://www.youtube.com/MrMcSoftware
**********************************************************/
/********************************************************/

// Set these to the appropriate directories:

const LINUX_QUERY_PATH =    "./"
const LINUX_QUERY_V2_PATH = "./v2/"
const WIN32_QUERY_PATH =    ".\\"
const WIN32_QUERY_V2_PATH = ".\\v2\\"

/********************* END OF CONFIG ********************/

const app = require("express")();
const express = require("express");
const fs = require("fs");
const { spawn } = require("child_process");
const os = require('os');
// potentially useful: os.hostname(), os.EOL, os.platform() ("linux" "win32"),
//    os.tmpdir(), os.release(), os.type() ("Linux" "Windows_NT")

var scomm1 = "", scomm2 = "", scomm1p = "", scomm2p = "";
var index1 = "", index2 = ""; index1p = "", index2p = "";
var port = 3000;
var windows = false;
var secure = false;
var noconvert = false;

console.log(os.hostname()+": "+os.platform()+" ("+os.type()+" "+os.release()+") Temp dir: "+os.tmpdir());
//console.log(os.EOL);

for (var i = 2; i < process.argv.length; i++)
	{
	if (process.argv[i].startsWith("-"))
		{
		switch (process.argv[i].charAt(1))
			{
			case 'p': port = process.argv[i].substring(2); break;
			case 's': secure = true;
				https = require('https');
				options = { key: fs.readFileSync('key.pem'), cert: fs.readFileSync('cert.pem') };
				break;
			case 'u': noconvert = true; break;
			case 'h':
				console.log("\nUsage: node searchn.js [-p{#}] [-s] [-u] [-h]");
				console.log("       -p - Specify port number (default: 3000)");
				console.log("       -s - Use secure https (might want to use with -p443)");
				console.log("       -u - Don't convert Unicode formats for file viewing");
				console.log("       -h - Help");
				process.exit(0);
			}
		}
	}

if (os.platform() !== "win32")
	{
	scomm1 = LINUX_QUERY_PATH+"tfquery";
	scomm2 = LINUX_QUERY_PATH+"bm25query";
	scomm1p = LINUX_QUERY_V2_PATH+"tfquery";
	scomm2p = LINUX_QUERY_V2_PATH+"bm25query";
	index1 = "-i"+LINUX_QUERY_PATH+"tfidf.idx";
	index2 = "-i"+LINUX_QUERY_PATH+"bm25.idx";
	index1p = "-i"+LINUX_QUERY_V2_PATH+"tfidf.idx";
	index2p = "-i"+LINUX_QUERY_V2_PATH+"bm25.idx";
	}
else
	{
	scomm1 = WIN32_QUERY_PATH+"tfquery";
	scomm2 = WIN32_QUERY_PATH+"bm25query";
	scomm1p = WIN32_QUERY_V2_PATH+"tfquery";
	scomm2p = WIN32_QUERY_V2_PATH+"bm25query";
	index1 = "-i"+WIN32_QUERY_PATH+"tfidf.idx";
	index2 = "-i"+WIN32_QUERY_PATH+"bm25.idx";
	index1p = "-i"+WIN32_QUERY_V2_PATH+"tfidf.idx";
	index2p = "-i"+WIN32_QUERY_V2_PATH+"bm25.idx";
	windows = true;
	}

app.get("/search", (req,res) =>
	{
	if (req.headers.origin !== undefined) { res.setHeader("Access-Control-Allow-Origin", req.headers.origin); }
	var params=[];
	var comm;
	params.push("-S");
	params.push("-j");
	if (req.query.algor === "1") { comm = req.query.mode==="5"?scomm2p:scomm2; params.push(req.query.mode==="5"?index2p:index2); }
	else { comm = req.query.mode==="5"?scomm1p:scomm1; params.push(req.query.mode==="5"?index1p:index1); }
	params.push(req.query.q);
	if (req.query.preview) { params.push("-p"+req.query.preview); }
	if (req.query.sort)
		{
		switch (req.query.sort)
			{
			case "1": params.push("-f2"); break;
			case "2": params.push("-f3"); break;
			}
		}
	if (req.query.pagin)
		{
		switch (req.query.pagin)
			{
			case "1": params.push("-m10 "); break;
			case "2": params.push("-m20 "); break;
			case "3": params.push("-m50 "); break;
			}
		}
	if (req.query.startnum)
		{
		params.push("-s"+req.query.startnum);
		}
	if (req.query.uniconvert)
		{
		params.push("-u");
		}
	if (req.query.mode)
		{
		switch (req.query.mode)
			{
			case "1": params.push("-a "); break;
			case "2": params.push("-P "); break;
			case "3": params.push("-L "); break;
			case "4": params.push("-L2 "); break;
			case "5": params.push("-R"+req.query.proxdist+" "); break;
			}
		}
	if (req.query.threshold)
		{
		params.push("-t"+req.query.threshold+" ");
		}
	console.log(comm+" "+params);
	const child = spawn(comm, params);
	var data = "";
	child.stdout.setEncoding('utf8');
	child.stdout.on('data', chunk => data += chunk);
	child.stdout.on('close', () =>
		{
		//if (windows) { stdout = stdout.replace(/\r/g, ""); }
		var out = data.substring(0, 22);
		console.log("done: "+out);
			
		res.status(200).send(JSON.parse(data));
		});
	child.on('error', (error) =>
		{
		console.log(`error: ${error.message}`);
		});
	//res.status(200).text(stdout);
	});

app.get("/wordcloud", (req,res) =>
	{
	if (req.headers.origin !== undefined) { res.setHeader("Access-Control-Allow-Origin", req.headers.origin); }
	var params=[];
	var comm;
	params.push("-j");
	if (req.query.algor === "1") { comm = req.query.mode==="5"?scomm2p:scomm2; params.push(req.query.mode==="5"?index2p:index2); }
	else { comm = req.query.mode==="5"?scomm1p:scomm1; params.push(req.query.mode==="5"?index1p:index1); }
	if (req.query.wordcloud === "1") { params.push("-W"); }
	else if (req.query.wordcloud === "2")
		{
		// Technically Linux does allow ":" in filenames, but I would never use it
		if (req.query.file.includes(":")) { filen = req.query.file.replace(/\//g, "\\"); }
		else { filen = req.query.file; }
		filen = filen.replace(/%20/g, " ");
		params.push("-W"+filen);
		}
	console.log(comm+" "+params);
	const child = spawn(comm, params);
	var data = "";
	child.stdout.setEncoding('utf8');
	child.stdout.on('data', chunk => data += chunk);
	child.stdout.on('close', () =>
		{
		//if (windows) { stdout = stdout.replace(/\r/g, ""); }
		var out = data.substring(0, 22);
		console.log("done: "+out);
			
		res.status(200).send(JSON.parse(data));
		});
	child.on('error', (error) =>
		{
		console.log(`error: ${error.message}`);
		});
	//res.status(200).text(stdout);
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
	var filen;
	if (windows) { filen = req.params.file+req.params[0]; }
	else { filen = "/"+req.params.file+req.params[0]; }
	filen = filen.replace(/%20/g, " ");
	console.log(filen);
	if (req.headers.origin !== undefined) { res.setHeader("Access-Control-Allow-Origin", req.headers.origin); }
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
