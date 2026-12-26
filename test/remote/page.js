// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
// page.js <port> <host> <file>: the page of the board (FruitJamWeb.c) as a browser would run it, with
// a few objects in place of the browser's: it sends three files
const http = require('http'), fs = require('fs');
const [port, host, file] = process.argv.slice(2);
function call(method, path, body, done) {
  const r = http.request({ host: '127.0.0.1', port, method, path, agent: false, headers: Object.assign({ Host: host, Origin: 'http://' + host }, body ? { 'Content-Length': body.length } : {}) }, a => {
    let t = '';
    a.on('data', d => t += d);
    a.on('end', () => done(a.statusCode, t));
  });
  r.on('error', () => done(0, ''));
  r.end(body);
  return r;
}
call('GET', '/', null, (code, page) => {
  const el = {}, lines = [];
  const make = () => ({ textContent: '', value: '', appendChild(c) { lines.push(c); return c; } });
  global.document = { getElementById: i => el[i] = el[i] || make(), createElement: make };
  global.confirm = t => { console.log('     asked: ' + t); return true; };
  global.XMLHttpRequest = class {
    constructor() { this.upload = {}; }
    open(m, u) { this.m = m; this.u = u; }
    abort() { this.gone = true; if (this.r) this.r.destroy(); this.onabort(); }
    async send(b) {
      const body = b ? Buffer.from(await b.arrayBuffer()) : null;
      this.r = call(this.m, this.u, body, (c, t) => {
        if (this.gone) return;
        this.status = c;
        this.responseText = t;
        if (this.upload.onprogress) this.upload.onprogress({ loaded: b.size });
        if (c) this.onload(); else this.onerror();
      });
    }
  };
  document.getElementById('d').value = '/zxspectrum/tapes';
  (0, eval)(page.split('<script>')[1].split('</script>')[0]);
  const d = fs.readFileSync(file);
  const f = (name, b) => { const x = new Blob([b]); return Object.assign(x, { name }); };
  el.f.onchange({ target: { files: [f('new \u00e9 file.tap', d), f('there.tap', d), f('empty.tap', Buffer.alloc(0))], value: 'x' } });
  const t0 = Date.now(), timer = setInterval(() => {
    const ok = lines.length === 3 && lines.every(l => l.textContent.includes(': done'));
    if (!ok && Date.now() - t0 < 60000) return;
    clearInterval(timer);
    for (const l of lines) console.log('     ' + l.textContent);
    process.exit(ok ? 0 : 1);
  }, 100);
});
