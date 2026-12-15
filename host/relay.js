'use strict';
// Serves the web app and relays browser WebSocket <-> backend TCP. No dependencies.
//   node host/relay.js <QNX_VM_IP>   live mode
//   node host/relay.js --test        test server (no QNX)
const http = require('http');
const net = require('net');
const fs = require('fs');
const path = require('path');
const crypto = require('crypto');

const arg = process.argv[2];
if (!arg) { console.error('usage: node host/relay.js <QNX_VM_IP> | --test'); process.exit(1); }
const mock = arg === '--test';
const target = mock ? { host: '127.0.0.1', port: Number(process.env.MOCK_PORT || 9001) } : { host: arg, port: 9000 };
const HTTP_PORT = Number(process.env.PORT || 8080);
const WEB = path.join(__dirname, '..', 'web');
const TYPES = { '.html': 'text/html; charset=utf-8', '.js': 'text/javascript', '.css': 'text/css', '.woff2': 'font/woff2' };

const server = http.createServer((req, res) => {
  const rel = req.url.split('?')[0];
  const file = path.join(WEB, rel === '/' ? 'index.html' : rel);
  if (!file.startsWith(WEB + path.sep)) { res.writeHead(403); return res.end(); }
  fs.readFile(file, (err, data) => {
    if (err) { res.writeHead(404); return res.end('not found'); }
    res.writeHead(200, {
      'Content-Type': TYPES[path.extname(file)] || 'application/octet-stream',
      'Cache-Control': 'no-store, no-cache, must-revalidate, max-age=0',
    });
    res.end(data);
  });
});

function frame(text, opcode = 1) {
  const body = Buffer.from(text);
  const head = body.length < 126 ? Buffer.from([0x80 | opcode, body.length])
    : Buffer.from([0x80 | opcode, 126, body.length >> 8, body.length & 255]);
  return Buffer.concat([head, body]);
}

server.on('upgrade', (req, ws) => {
  // Only pages served from this machine may drive the car.
  const origin = req.headers.origin;
  if (origin && !/^http:\/\/(localhost|127\.0\.0\.1)(:\d+)?$/.test(origin)) return ws.destroy();
  const accept = crypto.createHash('sha1')
    .update(req.headers['sec-websocket-key'] + '258EAFA5-E914-47DA-95CA-C5AB0DC85B11').digest('base64');
  ws.write('HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n' +
    `Sec-WebSocket-Accept: ${accept}\r\n\r\n`);
  ws.setNoDelay(true);

  const tcp = net.connect(target);
  tcp.setNoDelay(true);
  let lines = '', inbuf = Buffer.alloc(0);

  tcp.on('data', (d) => {
    lines += d;
    let nl;
    while ((nl = lines.indexOf('\n')) >= 0) {
      ws.write(frame(lines.slice(0, nl)));
      lines = lines.slice(nl + 1);
    }
  });
  tcp.on('error', (e) => console.error(`backend ${target.host}:${target.port}: ${e.message}`));
  tcp.on('close', () => ws.end());

  ws.on('data', (chunk) => {
    inbuf = Buffer.concat([inbuf, chunk]);
    while (inbuf.length >= 6) {
      const opcode = inbuf[0] & 15;
      const len = inbuf[1] & 127;
      // Commands are tiny, masked, unfragmented frames; anything else is closed.
      if (!(inbuf[0] & 0x80) || !(inbuf[1] & 0x80) || len > 125) return ws.destroy();
      if (inbuf.length < 6 + len) break;
      const mask = inbuf.subarray(2, 6);
      const body = Buffer.from(inbuf.subarray(6, 6 + len));
      for (let i = 0; i < len; i++) body[i] ^= mask[i & 3];
      inbuf = inbuf.subarray(6 + len);
      if (opcode === 8) return ws.end();
      if (opcode === 1) tcp.write(body.toString().replace(/[\r\n]/g, ' ') + '\n');
    }
  });
  ws.on('error', () => {});
  ws.on('close', () => tcp.destroy());
});

server.listen(HTTP_PORT, '127.0.0.1', () =>
  console.log(`open http://localhost:${HTTP_PORT}  (${mock ? 'test server, NOT QNX' : 'QNX at ' + arg})`));
