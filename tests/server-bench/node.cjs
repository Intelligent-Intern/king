const fs = require('node:fs');
const http2 = require('node:http2');
const [port, cert, key] = process.argv.slice(2);
const small = Buffer.alloc(64, 'K');
const large = Buffer.alloc(16384, 'L');
const server = http2.createSecureServer({
  cert: fs.readFileSync(cert), key: fs.readFileSync(key), minVersion: 'TLSv1.3', ciphers: 'TLS_AES_128_GCM_SHA256',
});
server.on('stream', (stream, headers) => {
  if (headers[':path'] === '/wait') {
    setTimeout(() => {
      stream.respond({ ':status': 200, 'content-type': 'application/octet-stream' });
      stream.end(small);
    }, 10);
    return;
  }
  stream.respond({ ':status': 200, 'content-type': 'application/octet-stream' });
  stream.end(headers[':path'] === '/large' ? large : small);
});
server.listen(Number(port), '127.0.0.1');
