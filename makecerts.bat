@echo off
setlocal enabledelayedexpansion

rem =========================================================================
rem
rem  - Creates a local CA (if it doesn't exist yet)
rem  - Generates a key + certificate for the given domain(s)
rem  - Handles Subject Alternative Names (SANs)
rem
rem  Usage:
rem    ./makecerts localhost
rem    ./makecerts localhost mycomputer myserver.mycompany.com
rem
rem  Output:
rem    - key.pem      (private key)
rem    - cert.pem     (certificate)
rem    - localCA.pem  (local Certificate Authority certificate)
rem
rem  Note:
rem    You will need to regenerate the private key and certificate after they
rem    expire in 27 months using the non-expired (unless it's been 10 years)
rem    local certificate authority (localCA.pem/localCA.key/localCA.srl).
rem
rem =========================================================================

set CA_DIR=.
set CA_KEY=%CA_DIR%\localCA.key
set CA_CERT=%CA_DIR%\localCA.pem
set CA_SERIAL=%CA_DIR%\localCA.srl

set DAYS_CA=3650
set DAYS_CERT=825

set OPENSSL_BIN=c:\openssl\bin\openssl

if exist %CA_KEY% (
	echo Using existing local CA in: %CA_DIR%
	goto lab
	)

echo Creating local CA in: %CA_DIR%
mkdir %CA_DIR% >NUL: 2>&1

rem Generate CA private key
%OPENSSL_BIN% genrsa -out %CA_KEY% 4096

rem Generate self-signed CA certificate (personalize if desired)
rem C - Country Name
rem ST - State or Province Name
rem L - Locality (City or County, etc.)
rem O - Organization
rem OU - Organizational Unit
rem CN - Common Name (can be a person's name)
rem There are other attributes that can be added (such as postal address, phone #)
%OPENSSL_BIN% req -x509 -new -nodes -key %CA_KEY% -sha256 -days %DAYS_CA% -out %CA_CERT% -subj "/C=US/ST=Local/L=Local/O=Local Dev CA/OU=Dev/CN=Local Development CA"

echo Local CA created:
echo   CA key : %CA_KEY%
echo   CA cert: %CA_CERT%
echo(

:lab

if "%1" == "" (
	echo No domains provided. Usage: %0 domain1 ^[domain2 ...^]
	goto end
	)

set all_domains=%*

set KEY_FILE=key.pem
set CSR_FILE=%1.csr
set CRT_FILE=cert.pem
set EXT_FILE=%tmp%\certtemp

echo Generating certificate for: %all_domains%
echo(

rem Build SAN list for OpenSSL
echo [ req ]> %EXT_FILE%
echo default_bits       = 2048>> %EXT_FILE%
echo prompt             = no>> %EXT_FILE%
echo default_md         = sha256>> %EXT_FILE%
echo req_extensions     = v3_req>> %EXT_FILE%
echo distinguished_name = dn>> %EXT_FILE%

echo [ dn ]>> %EXT_FILE%
echo CN = %1>> %EXT_FILE%

echo [ v3_req ]>> %EXT_FILE%
echo subjectAltName = @alt_names>> %EXT_FILE%

echo [ alt_names ]>> %EXT_FILE%

set /a c=1
for %%j in (%*) do (
	echo DNS.!c! = %%j>> %EXT_FILE%
	set /a c=c+1
	)

rem Generate private key for the domain
%OPENSSL_BIN% genrsa -out %KEY_FILE% 2048

rem Generate CSR using the SAN config
%OPENSSL_BIN% req -new -key %KEY_FILE% -out %CSR_FILE% -config %EXT_FILE%

rem Sign the certificate with the local CA
%OPENSSL_BIN% x509 -req -in %CSR_FILE% -CA %CA_CERT% -CAkey %CA_KEY% -CAcreateserial -CAserial %CA_SERIAL% -out %CRT_FILE% -days %DAYS_CERT% -sha256 -extfile %EXT_FILE% -extensions v3_req

rem echo(
rem type %EXT_FILE%
rem echo(

del %CSR_FILE% %EXT_FILE% > NUL: 2>&1

echo Done.
echo   Key file : %KEY_FILE%
echo   Cert file: %CRT_FILE%
echo(
echo Use these in Node.js, for example:
echo(
echo   const https = require('https');
echo   const fs = require('fs');
echo   const options =
echo     {
echo     key: fs.readFileSync('%KEY_FILE%'),
echo     cert: fs.readFileSync('%CRT_FILE%')
echo     };
echo(
echo   https.createServer(options, (req, res) =^>
echo     {
echo     res.writeHead(200);
echo     res.end('Hello HTTPS');
echo     }).listen(3000);
echo(
echo Or without an arrow function:
echo(
echo   https.createServer(options, function(req, res)
echo     {
echo     res.writeHead(200);
echo     res.end('Hello HTTPS');
echo     }).listen(3000);
echo(
:end
