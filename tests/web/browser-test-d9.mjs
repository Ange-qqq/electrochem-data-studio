import { spawn } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

// D9 export E2E: single HTML / CSV download, batch ZIP download, i18n, error-free page.
// Usage: start `eds serve --port 8799` at the repo root, then `node tests/web/browser-test-d9.mjs`.
const EDGE = 'D:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe';
const ALT_EDGE = 'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe';
const exe = process.env.EDS_EDGE || (fs.existsSync(EDGE) ? EDGE : ALT_EDGE);
const PROFILE = path.join(os.tmpdir(), 'eds-web-test-d9-profile');
const DL = path.join(os.tmpdir(), 'eds-d9-dl-' + process.pid);
const DBG_PORT = 9334;
const APP = process.env.EDS_TEST_URL || 'http://127.0.0.1:8799/';

fs.rmSync(PROFILE, { recursive: true, force: true });
fs.rmSync(DL, { recursive: true, force: true });
fs.mkdirSync(DL, { recursive: true });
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
try { await send('Page.setDownloadBehavior', { behavior: 'allow', downloadPath: DL }); } catch (e) { /* fallback below */ }
try { await send('Browser.setDownloadBehavior', { behavior: 'allow', downloadPath: DL }); } catch (e) { /* ignore */ }
async function goto(url) { const p = waitEvent('Page.loadEventFired'); await send('Page.navigate', { url }); await p; }
async function reload() { const p = waitEvent('Page.loadEventFired'); await send('Page.reload', { ignoreCache: true }); await p; }

let pass = 0; const fails = [];
function check(name, cond, extra) {
  if (cond) { pass++; console.log('PASS  ' + name); }
  else { fails.push(name); console.log('FAIL  ' + name + (extra !== undefined ? ' :: ' + JSON.stringify(extra) : '')); }
}

// ---------- fixtures ----------
function gcdFull() {
  const L = ['mass = 2.0 mg', 'time,voltage,current'];
  for (let k = 0; k <= 100; k++) L.push(k + ',' + (k / 100).toFixed(3) + ',0.001');
  for (let k = 0; k <= 100; k++) L.push((100 + k) + ',' + (1 - k / 100).toFixed(3) + ',-0.001');
  return L.join('\n');
}
function gcdMissing() {
  const L = ['time,voltage'];
  for (let k = 0; k <= 100; k++) L.push(k + ',' + (k / 100).toFixed(3));
  for (let k = 1; k <= 100; k++) L.push((100 + k) + ',' + (1 - k / 100).toFixed(3));
  return L.join('\n');
}
function cvFull() {
  const L = ['mass = 2.0 mg', 'scan rate = 100 mV/s', 'voltage,current'];
  for (let k = 0; k <= 100; k++) L.push((k / 100).toFixed(3) + ',0.001');
  for (let k = 1; k <= 100; k++) L.push((1 - k / 100).toFixed(3) + ',-0.001');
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
async function setNeed(field, val) {
  return evaluate(`(() => { const el = document.getElementById('need-${field}'); el.value = ${JSON.stringify(val)}; el.dispatchEvent(new Event('input', {bubbles:true})); return el.value; })()`);
}
async function chooseBatch(files) {
  return evaluate(`(() => {
    const dt = new DataTransfer();
    const files = ${JSON.stringify(files)};
    for (const f of files) dt.items.add(new File([f.content], f.name, {type:'text/csv'}));
    const input = document.getElementById('batchInput');
    input.files = dt.files;
    input.dispatchEvent(new Event('change', {bubbles:true}));
    return true;
  })()`);
}
function clearDL() { for (const f of fs.readdirSync(DL)) fs.rmSync(path.join(DL, f), { force: true, recursive: true }); }
async function waitFile(name, timeout = 12000) {
  const end = Date.now() + timeout;
  const p = path.join(DL, name);
  while (Date.now() < end) {
    try {
      const s = fs.statSync(p);
      if (s.size > 0 && !fs.existsSync(p + '.crdownload')) return p;
    } catch (e) { /* wait */ }
    await sleep(100);
  }
  throw new Error('download timeout: ' + name + ' :: dir=' + fs.readdirSync(DL).join(','));
}
function readZip(buf) {
  let eocd = -1;
  for (let i = buf.length - 22; i >= 0; i--) { if (buf.readUInt32LE(i) === 0x06054b50) { eocd = i; break; } }
  if (eocd < 0) throw new Error('no EOCD');
  const count = buf.readUInt16LE(eocd + 10);
  const cdOff = buf.readUInt32LE(eocd + 16);
  const out = {}; let p = cdOff;
  for (let i = 0; i < count; i++) {
    if (buf.readUInt32LE(p) !== 0x02014b50) throw new Error('bad central dir at ' + p);
    const method = buf.readUInt16LE(p + 10);
    const compSize = buf.readUInt32LE(p + 20);
    const nameLen = buf.readUInt16LE(p + 28);
    const extraLen = buf.readUInt16LE(p + 30);
    const cmtLen = buf.readUInt16LE(p + 32);
    const lo = buf.readUInt32LE(p + 42);
    if (method !== 0) throw new Error('not STORE: ' + method);
    const name = buf.slice(p + 46, p + 46 + nameLen).toString('utf8');
    const ln = buf.readUInt16LE(lo + 26);
    const le = buf.readUInt16LE(lo + 28);
    out[name] = buf.slice(lo + 30 + ln + le, lo + 30 + ln + le + compSize);
    p += 46 + nameLen + extraLen + cmtLen;
  }
  return out;
}

// ---------- start ----------
await goto(APP);
await evaluate(`localStorage.clear()`);
await reload();
await waitFor(`document.readyState === 'complete' && !!document.getElementById('langBtn')`);

// 1. initial state
let ui = await evaluate(`(() => ({
  exportHidden: document.getElementById('exportPanel').hidden,
  batchVisible: !!document.getElementById('batchCard') && !document.getElementById('batchCard').hidden,
  batchTitle: document.getElementById('batchTitle').textContent,
  batchHint: document.querySelector('#batchCard .field-note').textContent,
  zipDisabled: document.getElementById('batchZipBtn').disabled,
  chooseText: document.getElementById('batchChooseBtn').textContent
}))()`);
check('initial: export panel hidden before a result', ui.exportHidden === true, ui);
check('initial: batch card visible with zh title/hint/disabled zip', ui.batchVisible && ui.batchTitle === '5 · 批量导出' && ui.batchHint.includes('50') && ui.zipDisabled === true && ui.chooseText === '选择多个文件', ui);

// 2. result -> export panel
await dropContent('gcd_valid.csv', gcdMissing());
await waitFor(`!document.getElementById('detectCard').hidden && document.getElementById('dzBusy').hidden`);
await setNeed('mass', '2');
await setNeed('current', '1');
await evaluate(`document.getElementById('analyzeBtn').click()`);
await waitFor(`document.querySelectorAll('#resultBody .metric').length > 0 && !document.getElementById('exportPanel').hidden`);
ui = await evaluate(`(() => ({
  html: document.getElementById('exportHtmlBtn').textContent,
  csv: document.getElementById('exportCsvBtn').textContent,
  htmlDisabled: document.getElementById('exportHtmlBtn').disabled,
  csvDisabled: document.getElementById('exportCsvBtn').disabled
}))()`);
check('result: export panel shown, zh buttons enabled', ui.html === '导出 HTML 报告' && ui.csv === '导出 CSV' && !ui.htmlDisabled && !ui.csvDisabled, ui);

// 3. export HTML (zh)
clearDL();
await evaluate(`document.getElementById('exportHtmlBtn').click()`);
const htmlFile = await waitFile('REPORT.html');
const html = fs.readFileSync(htmlFile, 'utf8');
check('export HTML: file downloaded', html.length > 500, html.length);
check('export HTML: doctype + zh title + methods section', html.startsWith('<!DOCTYPE html>') && html.includes('电化学数据分析报告') && html.includes('方法学说明'), html.slice(0, 80));
check('export HTML: inline SVG curves present', html.includes('<svg') && html.includes('<polyline'), 'svg=' + (html.match(/<svg/g) || []).length);
check('export HTML: self-contained (no http/script/link)', !/https?:/.test(html) && !/<script/i.test(html) && !/<link/i.test(html));
check('export HTML: has result numbers (C_e 50) and file/sample name', html.includes('50') && html.includes('gcd_valid.csv'), '');
await waitFor(`document.getElementById('exportStatus').textContent === '已下载 REPORT.html'`);
check('export HTML: status shows downloaded file name', true);

// 4. export CSV (zh)
clearDL();
await evaluate(`document.getElementById('exportCsvBtn').click()`);
const csvFile = await waitFile('result.csv');
const csv = fs.readFileSync(csvFile, 'utf8');
check('export CSV: file downloaded with BOM', csv.charCodeAt(0) === 0xFEFF, csv.slice(0, 6));
check('export CSV: zh header with units + data row', csv.includes('比电容 C_e (F/g)') && csv.includes('gcd_valid.csv') && csv.includes('50'), csv.split(/\r?\n/).slice(0, 2));
await waitFor(`document.getElementById('exportStatus').textContent === '已下载 result.csv'`);
check('export CSV: status shows downloaded file name', true);

// 5. language switch while result shown -> export labels + status in English
await evaluate(`document.getElementById('langBtn').click()`);
await waitFor(`document.documentElement.lang === 'en'`);
ui = await evaluate(`(() => ({
  html: document.getElementById('exportHtmlBtn').textContent,
  csv: document.getElementById('exportCsvBtn').textContent,
  status: document.getElementById('exportStatus').textContent,
  batchTitle: document.getElementById('batchTitle').textContent,
  batchChoose: document.getElementById('batchChooseBtn').textContent,
  batchZip: document.getElementById('batchZipBtn').textContent
}))()`);
check('EN: export labels / status / batch card translated', ui.html === 'Export HTML report' && ui.csv === 'Export CSV' && ui.status === 'Downloaded result.csv' && ui.batchTitle === '5 · Batch export' && ui.batchChoose === 'Choose multiple files' && ui.batchZip === 'Download ZIP', ui);
clearDL();
await evaluate(`document.getElementById('exportCsvBtn').click()`);
const csvEnFile = await waitFile('result.csv');
const csvEn = fs.readFileSync(csvEnFile, 'utf8');
check('EN export CSV: english header, no zh header', csvEn.includes('C_e (F/g)') && csvEn.includes('Cycle') && !csvEn.includes('比电容'), csvEn.split(/\r?\n/)[0].slice(0, 120));
await evaluate(`document.getElementById('langBtn').click()`);
await waitFor(`document.documentElement.lang === 'zh-CN'`);

// 6. export reflects current options (two-electrode re-run) -> non-default visible in HTML
await evaluate(`(() => { const el = document.querySelector('#optionsBody [data-opt="system"]'); el.value = 'two-electrode'; el.dispatchEvent(new Event('change', {bubbles:true})); })()`);
await waitFor(`!!document.getElementById('nonDefaultBanner') && document.querySelectorAll('#resultBody .metric').length === 13`);
clearDL();
await evaluate(`document.getElementById('exportHtmlBtn').click()`);
const html2 = fs.readFileSync(await waitFile('REPORT.html'), 'utf8');
check('export HTML after option change: non-default two-electrode shown + C_total card', html2.includes('两电极（器件）') && html2.includes('非默认') && html2.includes('C_total'), '');

// 7. new file drop hides export panel until next result
await dropContent('gcd_valid2.csv', gcdMissing());
await waitFor(`!document.getElementById('detectCard').hidden && document.getElementById('exportPanel').hidden`);
check('new file: export panel hidden (old result cleared)', true);

// 8. batch validation: invalid file rejected, >50 rejected, valid list kept
await chooseBatch([{ name: 'ok_a.csv', content: gcdFull() }, { name: 'bad.exe', content: 'MZ' }]);
await waitFor(`document.querySelectorAll('#batchList li').length === 1 && !document.getElementById('batchAlert').hidden`);
ui = await evaluate(`(() => ({
  items: document.querySelectorAll('#batchList li').length,
  alert: document.getElementById('batchAlert').textContent,
  status: document.getElementById('batchStatus').textContent,
  zipDisabled: document.getElementById('batchZipBtn').disabled
}))()`);
check('batch: invalid file rejected with message, valid file listed', ui.items === 1 && ui.alert.includes('bad.exe') && ui.status === '已选择 1 个文件' && ui.zipDisabled === false, ui);
const many = [];
for (let i = 0; i < 51; i++) many.push({ name: 'g' + i + '.csv', content: gcdFull() });
await chooseBatch(many);
await waitFor(`document.getElementById('batchAlert').textContent.includes('50')`);
check('batch: >50 files refused with message', (await evaluate(`document.getElementById('batchAlert').textContent`)).includes('最多 50'), await evaluate(`document.getElementById('batchAlert').textContent`));
check('batch: previous valid list retained after >50 refusal', (await evaluate(`document.querySelectorAll('#batchList li').length`)) === 1);

// 9. batch export ZIP (zh): 5 files -> 11 entries
const batchFiles = [
  { name: 'gcd_a.csv', content: gcdFull() },
  { name: 'gcd_b.csv', content: gcdFull() },
  { name: 'gcd_c.csv', content: gcdFull() },
  { name: 'gcd_d.csv', content: gcdFull() },
  { name: 'cv_sample.csv', content: cvFull() }
];
await chooseBatch(batchFiles);
await waitFor(`document.querySelectorAll('#batchList li').length === 5 && document.getElementById('batchStatus').textContent === '已选择 5 个文件' && document.getElementById('batchAlert').hidden`);
clearDL();
await evaluate(`document.getElementById('batchZipBtn').click()`);
const zipPath = await waitFile('eds-batch.zip');
const zip = readZip(fs.readFileSync(zipPath));
const names = Object.keys(zip).sort();
const reports = names.filter((n) => n.endsWith('/REPORT.html'));
const csvs = names.filter((n) => n.endsWith('/result.csv'));
check('batch ZIP: 11 entries = 5 REPORT.html + 5 result.csv + summary.csv', names.length === 11 && reports.length === 5 && csvs.length === 5 && names.includes('summary.csv'), names);
check('batch ZIP: directories numbered and sanitized', names.includes('01_gcd_a/REPORT.html') && names.includes('01_gcd_a/result.csv') && names.includes('05_cv_sample/REPORT.html') && names.includes('05_cv_sample/result.csv'), names.slice(0, 4));
const r1 = zip['01_gcd_a/REPORT.html'].toString('utf8');
const r5 = zip['05_cv_sample/REPORT.html'].toString('utf8');
check('batch ZIP: per-file reports are full HTML (zh) with inline SVG', r1.startsWith('<!DOCTYPE html>') && r1.includes('电化学数据分析报告') && r1.includes('<svg') && r5.includes('<svg') && r5.includes('CV'), '');
const c1 = zip['01_gcd_a/result.csv'].toString('utf8');
const c5 = zip['05_cv_sample/result.csv'].toString('utf8');
check('batch ZIP: per-file CSVs have BOM/zh header (GCD and CV)', c1.charCodeAt(0) === 0xFEFF && c1.includes('比电容 C_e (F/g)') && c5.charCodeAt(0) === 0xFEFF && c5.includes('扫描速率 v (V/s)'), '');
const sum = zip['summary.csv'].toString('utf8');
const sumLines = sum.trim().split(/\r?\n/);
check('batch ZIP: summary.csv has header + 5 OK rows, all file names', sumLines.length === 6 && sumLines[0].includes('状态') && sumLines.slice(1).every((l) => l.includes(',OK,') && batchFiles.some((f) => l.includes(f.name))), sumLines.slice(0, 2));
await waitFor(`document.getElementById('batchStatus').textContent === '已打包 5 个文件'`);
check('batch ZIP: status shows packed count', true);

// 10. batch export in English
await evaluate(`document.getElementById('langBtn').click()`);
await waitFor(`document.documentElement.lang === 'en'`);
await chooseBatch([{ name: 'gcd_a.csv', content: gcdFull() }, { name: 'cv_sample.csv', content: cvFull() }]);
await waitFor(`document.querySelectorAll('#batchList li').length === 2 && document.getElementById('batchStatus').textContent === '2 files selected'`);
clearDL();
await evaluate(`document.getElementById('batchZipBtn').click()`);
const zipEn = readZip(fs.readFileSync(await waitFile('eds-batch.zip')));
const namesEn = Object.keys(zipEn).sort();
const sumEn = zipEn['summary.csv'].toString('utf8');
check('batch ZIP EN: 5 entries, English report title and summary header', namesEn.length === 5 && zipEn['01_gcd_a/REPORT.html'].toString('utf8').includes('Electrochemical Data Analysis Report') && sumEn.includes('Status') && sumEn.includes('Message') && sumEn.includes('No.'), namesEn);
check('batch ZIP EN: summary has 2 OK rows', sumEn.trim().split(/\r?\n/).length === 3 && sumEn.includes(',OK,'), sumEn);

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
fs.rmSync(DL, { recursive: true, force: true });
process.exit(fails.length ? 1 : 0);
