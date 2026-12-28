import { spawn } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

// Usage: start `eds serve --port 8799` at the repo root, then run
// `node tests/web/browser-test.mjs` (optional env EDS_TEST_URL / EDS_EDGE).
const EDGE = 'D:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe';
const ALT_EDGE = 'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe';
const exe = process.env.EDS_EDGE || (fs.existsSync(EDGE) ? EDGE : ALT_EDGE);
const PROFILE = path.join(os.tmpdir(), 'eds-web-test-profile');
const DBG_PORT = 9333;
const APP = process.env.EDS_TEST_URL || 'http://127.0.0.1:8799/';

fs.rmSync(PROFILE, { recursive: true, force: true });
const edge = spawn(exe, ['--headless=new', '--disable-gpu', '--no-first-run', '--no-default-browser-check',
  '--remote-debugging-port=' + DBG_PORT, '--user-data-dir=' + PROFILE, '--window-size=1280,900', 'about:blank'], { stdio: 'ignore' });

const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
async function jget(url) { const r = await fetch(url); return r.json(); }

let target = null;
for (let i = 0; i < 80 && !target; i++) {
  try {
    const list = await jget(`http://127.0.0.1:${DBG_PORT}/json/list`);
    target = list.find((t) => t.type === 'page' && t.webSocketDebuggerUrl);
  } catch (e) { /* wait */ }
  if (!target) await sleep(200);
}
if (!target) { console.error('EDGE_NOT_READY'); process.exit(2); }

const ws = new WebSocket(target.webSocketDebuggerUrl);
await new Promise((res, rej) => { ws.onopen = () => res(); ws.onerror = () => rej(new Error('ws error')); });

let seq = 1;
const pending = new Map();
const waiters = new Map();
const consoleErrors = [];
const exceptions = [];
ws.onmessage = (ev) => {
  const m = JSON.parse(ev.data);
  if (m.id) {
    const p = pending.get(m.id); pending.delete(m.id);
    if (m.error) p.rej(new Error(m.error.message)); else p.res(m.result);
    return;
  }
  if (m.method === 'Runtime.exceptionThrown') exceptions.push(String(m.params.exceptionDetails.exception?.description || m.params.exceptionDetails.text));
  if (m.method === 'Runtime.consoleAPICalled' && m.params.type === 'error') consoleErrors.push(m.params.args.map((a) => a.value ?? a.description).join(' '));
  const arr = waiters.get(m.method);
  if (arr && arr.length) arr.shift()(m.params);
};
function send(method, params = {}) {
  return new Promise((res, rej) => { const id = seq++; pending.set(id, { res, rej }); ws.send(JSON.stringify({ id, method, params })); });
}
function waitEvent(method, timeout = 15000) {
  return new Promise((res, rej) => {
    if (!waiters.has(method)) waiters.set(method, []);
    const arr = waiters.get(method);
    const t = setTimeout(() => { const i = arr.indexOf(fn); if (i >= 0) arr.splice(i, 1); rej(new Error('timeout ' + method)); }, timeout);
    const fn = (p) => { clearTimeout(t); res(p); };
    arr.push(fn);
  });
}
async function evaluate(expr) {
  const r = await send('Runtime.evaluate', { expression: expr, awaitPromise: true, returnByValue: true });
  if (r.exceptionDetails) throw new Error('eval: ' + (r.exceptionDetails.exception?.description || r.exceptionDetails.text) + ' <= ' + expr.slice(0, 160));
  return r.result.value;
}
async function waitFor(expr, timeout = 15000) {
  const end = Date.now() + timeout;
  while (Date.now() < end) {
    try { if (await evaluate(expr)) return true; } catch (e) { /* retry */ }
    await sleep(80);
  }
  throw new Error('waitFor timeout: ' + expr);
}
await send('Page.enable'); await send('Runtime.enable'); await send('Log.enable'); await send('DOM.enable');
async function goto(url) { const p = waitEvent('Page.loadEventFired'); await send('Page.navigate', { url }); await p; }
async function reload() { const p = waitEvent('Page.loadEventFired'); await send('Page.reload', { ignoreCache: true }); await p; }

let pass = 0; const fails = [];
function check(name, cond, extra) {
  if (cond) { pass++; console.log('PASS  ' + name); }
  else { fails.push(name); console.log('FAIL  ' + name + (extra !== undefined ? ' :: ' + JSON.stringify(extra) : '')); }
}

function gcdMissing() {
  const L = ['time,voltage'];
  for (let k = 0; k <= 100; k++) L.push(k + ',' + (k / 100).toFixed(3));
  for (let k = 1; k <= 100; k++) L.push((100 + k) + ',' + (1 - k / 100).toFixed(3));
  return L.join('\n');
}
function gcdCols() {
  const L = ['t_unknown,voltage,current'];
  for (let k = 0; k <= 100; k++) L.push(k + ',' + (k / 100).toFixed(3) + ',0.001');
  for (let k = 1; k <= 100; k++) L.push((100 + k) + ',' + (1 - k / 100).toFixed(3) + ',-0.001');
  return L.join('\n');
}
async function dropContent(name, content) {
  return evaluate(`(() => {
    const f = new File([${JSON.stringify(content)}], ${JSON.stringify(name)}, {type:'text/csv'});
    const dt = new DataTransfer(); dt.items.add(f);
    document.getElementById('dropzone').dispatchEvent(new DragEvent('drop', {bubbles:true, cancelable:true, dataTransfer: dt}));
    return f.size;
  })()`);
}
async function dropBinary(name, size) {
  return evaluate(`(() => {
    const f = new File([new Uint8Array(${size})], ${JSON.stringify(name)}, {type:'application/octet-stream'});
    const dt = new DataTransfer(); dt.items.add(f);
    document.getElementById('dropzone').dispatchEvent(new DragEvent('drop', {bubbles:true, cancelable:true, dataTransfer: dt}));
    return f.size;
  })()`);
}
async function setNeed(field, val) {
  return evaluate(`(() => { const el = document.getElementById('need-${field}'); el.value = ${JSON.stringify(val)}; el.dispatchEvent(new Event('input', {bubbles:true})); return el.value; })()`);
}
const S = `window.__q = (sel, root) => Array.from((root||document).querySelectorAll(sel));`;

// ---------- 1. fresh load, zh ----------
for (let attempt = 0; attempt < 2; attempt++) {
  try { await goto(APP); await evaluate(`localStorage.clear()`); await reload(); break; } catch (e) { if (attempt === 1) throw e; }
}
await waitFor(`document.readyState === 'complete' && !!document.getElementById('langBtn')`);
check('initial title zh', (await evaluate('document.title')) === '电化学数据工作台', await evaluate('document.title'));
check('EDS helper exposed', (await evaluate('typeof window.EDS')) === 'object');
check('no detect card before upload', (await evaluate(`document.getElementById('detectCard').hidden`)) === true);

// ---------- 2. upload gcd_missing.csv (missing mass + current) ----------
await dropContent('gcd_missing.csv', gcdMissing());
await waitFor(`!document.getElementById('detectCard').hidden && document.getElementById('dzBusy').hidden`);
const t1 = await evaluate(`(() => {
  return {
    type: document.getElementById('typeSelect').value,
    roles: Array.from(document.querySelectorAll('#mapBody tr')).map(r => r.querySelector('.col-role').value),
    units: Array.from(document.querySelectorAll('#mapBody tr')).map(r => r.querySelector('.col-unit').value),
    fields: Array.from(document.querySelectorAll('#needBody .need-row[data-field]')).map(r => r.getAttribute('data-field')),
    colrows: Array.from(document.querySelectorAll('#needBody .need-row[data-colrole]')).map(r => r.getAttribute('data-colrole')),
    foundEmpty: !!document.querySelector('#foundList .found-empty'),
    btnDisabled: document.getElementById('analyzeBtn').disabled,
    resultHidden: document.getElementById('resultCard').hidden,
    alertHidden: document.getElementById('alert').hidden,
    sample: document.getElementById('sampleInput').value
  };
})()`);
check('detect: type gcd', t1.type === 'gcd', t1.type);
check('detect: roles time,voltage', JSON.stringify(t1.roles) === JSON.stringify(['time', 'voltage']), t1.roles);
check('detect: units s,V', JSON.stringify(t1.units) === JSON.stringify(['s', 'V']), t1.units);
check('need: only mass + current', JSON.stringify(t1.fields) === JSON.stringify(['mass', 'current']), t1.fields);
check('need: no column pickers', t1.colrows.length === 0, t1.colrows);
check('found: empty message', t1.foundEmpty === true);
check('analyze disabled while missing', t1.btnDisabled === true);
check('result hidden initially', t1.resultHidden === true);
check('no alert on good parse', t1.alertHidden === true);
check('sample name prefilled', t1.sample === 'gcd_missing', t1.sample);

// ---------- 3. invalid input handling ----------
await setNeed('mass', '-5');
let inv = await evaluate(`(() => { const r = document.querySelector('#needBody .need-row[data-field="mass"]'); return { inv: r.classList.contains('invalid'), err: !r.querySelector('.need-error').hidden, dis: document.getElementById('analyzeBtn').disabled }; })()`);
check('negative mass -> invalid row + error shown + disabled', inv.inv && inv.err && inv.dis, inv);
await setNeed('mass', 'abc');
inv = await evaluate(`document.querySelector('#needBody .need-row[data-field="mass"]').classList.contains('invalid')`);
check('non-numeric mass -> invalid', inv === true, inv);
await setNeed('mass', '0');
inv = await evaluate(`document.querySelector('#needBody .need-row[data-field="mass"]').classList.contains('invalid')`);
check('zero mass -> invalid', inv === true, inv);
await setNeed('mass', '2');
let st3 = await evaluate(`(() => ({ inv: document.querySelector('#needBody .need-row[data-field="mass"]').classList.contains('invalid'), ok: document.querySelector('#needBody .need-row[data-field="mass"]').classList.contains('ok'), dis: document.getElementById('analyzeBtn').disabled }))()`);
check('valid mass -> row ok, still disabled (current missing)', st3.ok && !st3.inv && st3.dis === true, st3);
await setNeed('current', '1');
st3 = await evaluate(`document.getElementById('analyzeBtn').disabled`);
check('current filled -> analyze enabled', st3 === false, st3);

// ---------- 4. analyze -> result ----------
await evaluate(`document.getElementById('analyzeBtn').click()`);
await waitFor(`!document.getElementById('resultCard').hidden && document.querySelectorAll('#resultBody .metric').length > 0`);
const res1 = await evaluate(`(() => ({
  meta: (document.querySelector('#resultBody .result-meta')||{}).textContent || '',
  metrics: Array.from(document.querySelectorAll('#resultBody .metric')).map(m => ({ label: m.querySelector('.m-label').textContent, value: m.querySelector('.m-value').textContent })),
  note: (document.querySelector('#resultCard .result-note')||{}).textContent || '',
  charts: document.querySelectorAll('#resultBody #resultCharts svg').length,
  alert: document.getElementById('analyzeAlert').hidden
}))()`);
const cap = res1.metrics.find((m) => m.label.includes('比电容'));
const capVal = cap ? parseFloat(cap.value) : NaN;
check('result shown for gcd_missing', res1.metrics.length >= 6, res1.metrics.length);
check('C_e = 50 F/g (gcd_missing)', Math.abs(capVal - 50) < 0.5, cap && cap.value);
check('result meta has filename', res1.meta.includes('gcd_missing.csv'), res1.meta);
check('no analyze alert', res1.alert === true);
check('D8: GCD chart rendered, D7 note removed', res1.note === '' && res1.charts === 1, { note: res1.note, charts: res1.charts });

// ---------- 5. column-pick flow: gcd_cols.csv ----------
await dropContent('gcd_cols.csv', gcdCols());
await waitFor(`!document.getElementById('detectCard').hidden && document.getElementById('dzBusy').hidden && document.getElementById('resultCard').hidden`);
const t5 = await evaluate(`(() => ({
  type: document.getElementById('typeSelect').value,
  fields: Array.from(document.querySelectorAll('#needBody .need-row[data-field]')).map(r => r.getAttribute('data-field')),
  colrows: Array.from(document.querySelectorAll('#needBody .need-row[data-colrole]')).map(r => r.getAttribute('data-colrole')),
  roles: Array.from(document.querySelectorAll('#mapBody tr')).map(r => r.querySelector('.col-role').value)
}))()`);
check('gcd_cols: type gcd', t5.type === 'gcd', t5.type);
check('gcd_cols: need mass + time column only', JSON.stringify(t5.fields) === JSON.stringify(['mass']) && JSON.stringify(t5.colrows) === JSON.stringify(['time']), t5);
check('gcd_cols: roles unknown,voltage,current', JSON.stringify(t5.roles) === JSON.stringify(['unknown', 'voltage', 'current']), t5.roles);
await setNeed('mass', '2');
let dis5 = await evaluate(`document.getElementById('analyzeBtn').disabled`);
check('gcd_cols: disabled before choosing time column', dis5 === true, dis5);
await evaluate(`(() => { const s = document.getElementById('needcol-time'); s.value = '0'; s.dispatchEvent(new Event('change', {bubbles:true})); })()`);
await sleep(60);
const t5b = await evaluate(`(() => ({
  roles: Array.from(document.querySelectorAll('#mapBody tr')).map(r => r.querySelector('.col-role').value),
  units: Array.from(document.querySelectorAll('#mapBody tr')).map(r => r.querySelector('.col-unit').value),
  needRows: document.querySelectorAll('#needBody .need-row').length,
  okMsg: !!document.querySelector('#needBody .need-ok'),
  dis: document.getElementById('analyzeBtn').disabled
}))()`);
check('gcd_cols: pick time -> map role time, unit s', t5b.roles[0] === 'time' && t5b.units[0] === 's', t5b);
check('gcd_cols: all good msg + analyze enabled', t5b.okMsg && t5b.dis === false, t5b);
await evaluate(`document.getElementById('analyzeBtn').click()`);
try { await waitFor(`!document.getElementById('resultCard').hidden && document.querySelectorAll('#resultBody .metric').length > 0`, 6000); } catch (e) { console.log('NOTE  gcd_cols analyze did not show result'); }
const cap5 = await evaluate(`(() => { const m = Array.from(document.querySelectorAll('#resultBody .metric')).find(x => x.querySelector('.m-label').textContent.includes('比电容')); return m ? parseFloat(m.querySelector('.m-value').textContent) : NaN; })()`);
check('gcd_cols: C_e = 50 F/g after column pick', Math.abs(cap5 - 50) < 0.5, cap5);

// ---------- 6. language switch + persistence ----------
await evaluate(`document.getElementById('langBtn').click()`);
const en = await evaluate(`(() => ({
  title: document.title, lang: document.documentElement.lang, ls: localStorage.getItem('eds.lang'),
  capLabel: (Array.from(document.querySelectorAll('#resultBody .metric .m-label')).map(x => x.textContent).find(x => x.includes('capacitance')) || ''),
  btn: document.getElementById('langBtn').textContent,
  needTitle: (document.querySelector('#needCard h2')||{}).textContent || ''
}))()`);
check('EN: title/label switched', en.title === 'Electrochemistry Data Studio' && en.lang === 'en', en);
check('EN: result metric label English', en.capLabel.includes('Specific capacitance'), en.capLabel);
check('EN: localStorage persists en', en.ls === 'en', en.ls);
check('EN: switch button shows 中文', en.btn === '中文', en.btn);
await reload();
await waitFor(`document.readyState === 'complete' && !!document.getElementById('langBtn')`);
const en2 = await evaluate(`(() => ({ title: document.title, lang: document.documentElement.lang, detectHidden: document.getElementById('detectCard').hidden }))()`);
check('EN persists after reload', en2.title === 'Electrochemistry Data Studio' && en2.lang === 'en' && en2.detectHidden === true, en2);
await evaluate(`document.getElementById('langBtn').click()`);
const zh2 = await evaluate(`(() => ({ title: document.title, ls: localStorage.getItem('eds.lang') }))()`);
check('switch back zh', zh2.title === '电化学数据工作台' && zh2.ls === 'zh', zh2);

// ---------- 7. error cases ----------
async function expectAlert(name, runner, needle) {
  await runner();
  try { await waitFor(`!document.getElementById('alert').hidden`); } catch (e) { check(name, false, 'alert never shown'); return; }
  const txt = await evaluate(`document.getElementById('alert').textContent`);
  check(name, txt.includes(needle), txt);
}
await expectAlert('oversize (>20MB) rejected client-side', () => dropBinary('big.csv', 21 * 1024 * 1024), '20 MB');
await expectAlert('bad extension rejected', () => dropBinary('note.exe', 10), 'exe');
await expectAlert('empty file rejected', () => dropContent('empty.csv', ''), '文件是空的');
await dropBinary('note.exe', 10);
await sleep(80);
let state7 = await evaluate(`({ detectHidden: document.getElementById('detectCard').hidden, resultHidden: document.getElementById('resultCard').hidden, alert: document.getElementById('alert').textContent })`);
check('bad file clears detect/result cards', state7.detectHidden === true && state7.resultHidden === true, state7);

// ---------- 8. EIS file ----------
await dropContent('eis_test.csv', 'frequency,real,imag\n1000,1,2\n100,3,4\n10,5,6\n1,7,8');
await waitFor(`!document.getElementById('detectCard').hidden && document.getElementById('dzBusy').hidden && document.getElementById('alert').hidden`);
const t8 = await evaluate(`(() => ({
  type: document.getElementById('typeSelect').value,
  needText: (document.getElementById('needBody').textContent || ''),
  warn: (document.getElementById('typeWarn')||{}).textContent || '',
  warnHidden: document.getElementById('typeWarn').hidden,
  dis: document.getElementById('analyzeBtn').disabled,
  resultHidden: document.getElementById('resultCard').hidden
}))()`);
check('EIS: typeSelect = eis', t8.type === 'eis', t8.type);
check('EIS: need card shows EIS note', t8.needText.includes('EIS'), t8.needText);
check('EIS: analyze disabled', t8.dis === true);
check('EIS: typeWarn shown with EIS text', t8.warnHidden === false && t8.warn.includes('EIS'), t8);

// ---------- 9. unknown file -> manual type selection ----------
await dropContent('data.csv', 'a,b\n1,2\n3,4\n5,6\n7,8\n9,10');
await waitFor(`!document.getElementById('detectCard').hidden && document.getElementById('dzBusy').hidden`);
const t9 = await evaluate(`(() => ({
  type: document.getElementById('typeSelect').value,
  note: (document.getElementById('typeNote').textContent || ''),
  noteHidden: document.getElementById('typeNote').hidden,
  needText: (document.getElementById('needBody').textContent || ''),
  dis: document.getElementById('analyzeBtn').disabled
}))()`);
check('unknown: type selection empty', t9.type === '', t9.type);
check('unknown: prompt shown + analyze disabled', !t9.noteHidden && t9.note.includes('无法确定测试类型') && t9.dis === true, t9);
await evaluate(`(() => { const s = document.getElementById('typeSelect'); s.value = 'gcd'; s.dispatchEvent(new Event('change', {bubbles:true})); })()`);
await sleep(60);
const t9b = await evaluate(`(() => ({
  fields: Array.from(document.querySelectorAll('#needBody .need-row[data-field]')).map(r => r.getAttribute('data-field')),
  colrows: Array.from(document.querySelectorAll('#needBody .need-row[data-colrole]')).map(r => r.getAttribute('data-colrole'))
}))()`);
check('unknown -> gcd: asks mass,current + time,voltage pickers (current via constant field)',
  JSON.stringify(t9b.fields) === JSON.stringify(['mass', 'current']) && JSON.stringify(t9b.colrows) === JSON.stringify(['time', 'voltage']), t9b);
await evaluate(`(() => { const s = document.getElementById('typeSelect'); s.value = 'cv'; s.dispatchEvent(new Event('change', {bubbles:true})); })()`);
await sleep(60);
const t9c = await evaluate(`(() => ({
  fields: Array.from(document.querySelectorAll('#needBody .need-row[data-field]')).map(r => r.getAttribute('data-field')),
  colrows: Array.from(document.querySelectorAll('#needBody .need-row[data-colrole]')).map(r => r.getAttribute('data-colrole'))
}))()`);
check('unknown -> cv: asks mass,scanRate + voltage,current pickers',
  JSON.stringify(t9c.fields) === JSON.stringify(['mass', 'scan']) && JSON.stringify(t9c.colrows) === JSON.stringify(['voltage', 'current']), t9c);

// ---------- 10. file input path (DOM.setFileInputFiles) ----------
await reload();
await waitFor(`document.readyState === 'complete' && !!document.getElementById('langBtn')`);
const doc = await send('DOM.getDocument', { depth: 1 });
const node = await send('DOM.querySelector', { nodeId: doc.root.nodeId, selector: '#fileInput' });
await send('DOM.setFileInputFiles', { nodeId: node.nodeId, files: [fileURLToPath(new URL('./fixtures/gcd_missing.csv', import.meta.url))] });
await waitFor(`!document.getElementById('detectCard').hidden && document.getElementById('dzBusy').hidden`);
const t10 = await evaluate(`({ chip: !document.getElementById('fileChip').hidden, name: document.getElementById('fileName').textContent, type: document.getElementById('typeSelect').value, fields: Array.from(document.querySelectorAll('#needBody .need-row[data-field]')).map(r => r.getAttribute('data-field')) })`);
check('file input: file chip + detection + missing form', t10.chip && t10.name === 'gcd_missing.csv' && t10.type === 'gcd' && JSON.stringify(t10.fields) === JSON.stringify(['mass', 'current']), t10);

// ---------- 11. current density param (no current column) satisfies current need ----------
{
  const L = ['current density = 0.5 A/g', 'time,voltage'];
  for (let k = 0; k <= 100; k++) L.push(k + ',' + (k / 100).toFixed(3));
  for (let k = 1; k <= 100; k++) L.push((100 + k) + ',' + (1 - k / 100).toFixed(3));
  await dropContent('gcd_cd_param.csv', L.join('\n'));
  await waitFor(`!document.getElementById('detectCard').hidden && document.getElementById('dzBusy').hidden && document.getElementById('alert').hidden`);
  const t11 = await evaluate(`Array.from(document.querySelectorAll('#needBody .need-row[data-field]')).map(r => r.getAttribute('data-field'))`);
  check('current density param: only mass field asked', JSON.stringify(t11) === JSON.stringify(['mass']), t11);
  await setNeed('mass', '2');
  await evaluate(`document.getElementById('analyzeBtn').click()`);
  await waitFor(`!document.getElementById('resultCard').hidden && document.querySelectorAll('#resultBody .metric').length > 0`);
  const c11 = await evaluate(`(() => { const ms = Array.from(document.querySelectorAll('#resultBody .metric')); const m = ms.find(x => (x.querySelector('.m-label')||{}).textContent && (x.querySelector('.m-label').textContent.includes('比电容') || x.querySelector('.m-label').textContent.includes('capacitance'))); return m ? parseFloat(m.querySelector('.m-value').textContent) : NaN; })()`);
  check('current density param: C = 50 F/g after mass fill', Math.abs(c11 - 50) < 0.5, c11);
}

// ---------- console health ----------
check('no uncaught page exceptions', exceptions.length === 0, exceptions.slice(0, 3));
check('no console errors', consoleErrors.length === 0, consoleErrors.slice(0, 3));

console.log(`\nSUMMARY pass=${pass} fail=${fails.length}`);
if (fails.length) console.log('FAILED: ' + fails.join(' | '));
try { ws.close(); } catch (e) { /* ignore */ }
await sleep(200);
try { edge.kill(); } catch (e) { /* ignore */ }
await sleep(300);
fs.rmSync(PROFILE, { recursive: true, force: true });
process.exit(fails.length ? 1 : 0);
