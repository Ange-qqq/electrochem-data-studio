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

// ---------- D8 browser checks: results, charts, options, method copy, i18n ----------
async function fresh() {
  await goto(APP);
  await evaluate(`localStorage.clear()`);
  await reload();
  await waitFor(`document.readyState === 'complete' && !!document.getElementById('langBtn')`);
}
function cvData() {
  const L = ['time,voltage,current'];
  for (let k = 0; k <= 100; k++) L.push(k + ',' + (k / 100).toFixed(3) + ',0.001');
  for (let k = 1; k <= 100; k++) L.push((100 + k) + ',' + (1 - k / 100).toFixed(3) + ',-0.001');
  return L.join('\n');
}
async function readResult() {
  return evaluate(`(() => {
    const q = (s) => document.querySelector(s);
    const metrics = Array.from(document.querySelectorAll('#resultBody .metric')).map(m => ({
      label: m.querySelector('.m-label').textContent,
      value: m.querySelector('.m-value').textContent,
      unit: ((m.querySelector('.m-unit')||{}).textContent || '')
    }));
    return {
      visible: !q('#resultCard').hidden,
      charts: document.querySelectorAll('#resultCharts svg').length,
      chartTitles: Array.from(document.querySelectorAll('#resultCharts .chart-title')).map(e => e.textContent),
      paths: document.querySelectorAll('#resultCharts svg path').length,
      texts: document.querySelectorAll('#resultCharts svg text').length,
      metrics,
      opts: Array.from(document.querySelectorAll('#optionsBody tr')).map(r => ({
        key: r.getAttribute('data-optrow'),
        label: r.children[0].textContent,
        value: (r.querySelector('select, input') || {}).value,
        badge: ((r.querySelector('.opt-badge, .opt-default') || {}).textContent || '')
      })),
      summary: (q('#optionsSummary')||{}).textContent || '',
      summaryAmber: q('#optionsSummary') ? q('#optionsSummary').classList.contains('amber') : false,
      banner: q('#nonDefaultBanner') ? q('#nonDefaultBanner').textContent : null,
      method: (q('#methodText')||{}).textContent || '',
      methodVisible: !!q('#methodPanel') && !q('#methodPanel').hidden,
      copyBtn: (q('#copyMethodBtn')||{}).textContent || '',
      cycles: q('#cyclesBox') ? {
        rows: document.querySelectorAll('#cyclesBox tbody tr').length,
        head: document.querySelectorAll('#cyclesBox thead th').length,
        current: document.querySelectorAll('#cyclesBox tbody tr.cycle-current').length,
        open: q('#cyclesBox').hasAttribute('open')
      } : null,
      bad: /NaN|undefined/.test(q('#resultBody').innerHTML),
      alertText: q('#analyzeAlert') && !q('#analyzeAlert').hidden ? q('#analyzeAlert').textContent : null,
      warnText: (q('#resultBody .alert-warn')||{}).textContent || ''
    };
  })()`);
}
async function setOption(key, value) {
  await evaluate(`(() => { const el = document.querySelector('#optionsBody [data-opt="${key}"]'); el.value = ${JSON.stringify(value)}; el.dispatchEvent(new Event('change', {bubbles:true})); })()`);
}

// 1. GCD default run
await fresh();
await dropContent('gcd_valid.csv', gcdMissing());
await waitFor(`!document.getElementById('detectCard').hidden && document.getElementById('dzBusy').hidden`);
await setNeed('mass', '2');
await setNeed('current', '1');
await evaluate(`document.getElementById('analyzeBtn').click()`);
await waitFor(`document.querySelectorAll('#resultBody .metric').length > 0 && document.querySelectorAll('#resultCharts svg').length > 0 && !document.getElementById('optionsPanel').hidden`);
const g1 = await readResult();
check('GCD: 12 metric cards (three-electrode)', g1.metrics.length === 12, g1.metrics.length);
const cap1 = g1.metrics.find((m) => m.label.includes('C_e'));
check('GCD: C_e = 50 F/g', !!cap1 && Math.abs(parseFloat(cap1.value) - 50) < 0.5 && cap1.unit === 'F/g', cap1);
check('GCD: two efficiency cards with % unit', g1.metrics.filter((m) => m.unit === '%').length === 2, g1.metrics.filter((m) => m.unit === '%').length);
check('GCD: one V-t chart with path and tick text (no phantom I-t)', g1.charts === 1 && g1.chartTitles.length === 1 && g1.chartTitles[0].includes('V–t') && g1.paths >= 1 && g1.texts >= 4, { charts: g1.charts, titles: g1.chartTitles, paths: g1.paths, texts: g1.texts });
check('GCD: method text shown + copy button label', g1.methodVisible && g1.method.length > 20 && g1.copyBtn === '复制方法学说明', { len: g1.method.length, btn: g1.copyBtn });
check('GCD: cycles table 1 row, 10 cols, current row marked, closed', !!g1.cycles && g1.cycles.rows === 1 && g1.cycles.head === 10 && g1.cycles.current === 1 && g1.cycles.open === false, g1.cycles);
check('GCD: no NaN/undefined in result DOM', g1.bad === false);
check('GCD default: 8 option rows, all badges default', g1.opts.length === 8 && g1.opts.every((o) => o.badge === '默认') && g1.opts.every((o) => o.key !== 'cycleIndex'), g1.opts.map((o) => o.key + ':' + o.badge));
check('GCD default: summary says all default, no banner', g1.summary === '本次计算全部使用默认口径。' && g1.summaryAmber === false && g1.banner === null, { summary: g1.summary, banner: g1.banner });

// 2. copy method text
await evaluate(`(() => { window.__copied = null; Object.defineProperty(navigator, 'clipboard', { value: { writeText: function (t) { window.__copied = t; return Promise.resolve(); } }, configurable: true }); document.getElementById('copyMethodBtn').click(); })()`);
await sleep(120);
const c1 = await evaluate(`({ copied: window.__copied, btn: document.getElementById('copyMethodBtn').textContent })`);
check('copy: clipboard gets the exact method text', c1.copied === g1.method, c1.copied ? c1.copied.length : null);
check('copy: button flashes 已复制', c1.btn === '已复制', c1.btn);
await sleep(1750);
check('copy: button label reverts after 1.6s', (await evaluate(`document.getElementById('copyMethodBtn').textContent`)) === '复制方法学说明');

// 3. option change -> auto re-run, banner, badge, method text
await setOption('system', 'two-electrode');
await waitFor(`document.querySelectorAll('#resultBody .metric').length === 13 && !!document.getElementById('nonDefaultBanner')`);
const g2 = await readResult();
check('two-electrode: 13 cards incl C_total', g2.metrics.length === 13 && g2.metrics.some((m) => m.label.includes('C_total') && m.unit === 'F/g'), g2.metrics.map((m) => m.label));
check('two-electrode: banner + non-default badge + amber summary', !!g2.banner && g2.banner.includes('两电极') && g2.opts.find((o) => o.key === 'system').badge === '非默认' && g2.summaryAmber === true && g2.summary.includes('两电极'), { banner: g2.banner, summary: g2.summary });
check('two-electrode: method text re-generated', g2.method !== g1.method && g2.method.length > 20);
check('two-electrode: cycles table now 11 columns', !!g2.cycles && g2.cycles.head === 11, g2.cycles);

// 4. cycleMode specified -> cycleIndex row; 999 falls back with warning; invalid blocks
await setOption('cycleMode', 'specified');
await waitFor(`document.querySelectorAll('#resultBody .metric').length === 13 && !!document.querySelector('#optionsBody input[data-opt="cycleIndex"]')`);
let g3 = await readResult();
check('cycleMode=specified: 9 rows, cycleIndex=1, non-default badge', g3.opts.length === 9 && g3.opts.find((o) => o.key === 'cycleIndex').value === '1' && g3.opts.find((o) => o.key === 'cycleMode').badge === '非默认', g3.opts.map((o) => o.key + '=' + o.value));
await setOption('cycleIndex', '999');
await waitFor(`document.querySelectorAll('#resultBody .metric').length === 13 && !!document.getElementById('nonDefaultBanner') && document.getElementById('nonDefaultBanner').textContent.includes('999')`);
g3 = await readResult();
check('cycleIndex=999: server falls back to last cycle with warning shown', g3.metrics.length === 13 && g3.warnText.includes('999'), { warn: g3.warnText.slice(0, 80) });
await evaluate(`(() => { const i = document.querySelector('#optionsBody input[data-opt="cycleIndex"]'); i.value = ''; i.dispatchEvent(new Event('input', {bubbles:true})); })()`);
await sleep(80);
let inv = await evaluate(`(() => ({ inv: document.querySelector('#optionsBody tr[data-optrow="cycleIndex"]').classList.contains('opt-invalid'), err: !document.querySelector('#optionsBody .opt-error').hidden, dis: document.getElementById('analyzeBtn').disabled }))()`);
check('cycleIndex empty: row invalid, error shown, analyze disabled', inv.inv && inv.err && inv.dis, inv);
await evaluate(`(() => { const i = document.querySelector('#optionsBody input[data-opt="cycleIndex"]'); i.value = '1'; i.dispatchEvent(new Event('input', {bubbles:true})); i.dispatchEvent(new Event('change', {bubbles:true})); })()`);
await waitFor(`document.querySelectorAll('#resultBody .metric').length === 13 && !document.getElementById('nonDefaultBanner').textContent.includes('999')`);
check('cycleIndex=1: valid again, analyze enabled', (await evaluate(`document.getElementById('analyzeBtn').disabled`)) === false);

// 5. energy option switch and back, then restore all defaults
await setOption('energy', 'half-c-dv2');
await waitFor(`!!document.getElementById('nonDefaultBanner') && document.getElementById('nonDefaultBanner').textContent.includes('能量算法')`);
g3 = await readResult();
check('energy=half-c-dv2: badge + banner mention energy', g3.opts.find((o) => o.key === 'energy').badge === '非默认' && g3.banner.includes('半') || g3.banner.includes('C·'), g3.banner);
await setOption('energy', 'integral');
await setOption('cycleMode', 'last');
await setOption('system', 'three-electrode');
await waitFor(`document.querySelectorAll('#resultBody .metric').length === 12 && !document.getElementById('nonDefaultBanner')`);
g3 = await readResult();
check('restore defaults: banner gone, 8 rows, summary all default', g3.banner === null && g3.opts.length === 8 && g3.summary === '本次计算全部使用默认口径。' && g3.summaryAmber === false, { rows: g3.opts.length, summary: g3.summary });

// 6. language switch while result is shown
await evaluate(`document.getElementById('langBtn').click()`);
await waitFor(`document.documentElement.lang === 'en'`);
const e1 = await readResult();
check('EN: chart title / metrics / option labels translated', e1.chartTitles[0].includes('Voltage–time') && e1.opts.find((o) => o.key === 'system').label === 'Electrode system' && e1.opts.every((o) => o.badge === 'default') && e1.summary === 'All settings are at their default values for this run.', { title: e1.chartTitles[0], label: e1.opts[0].label });
check('EN: method text becomes English + copy label', e1.method !== g1.method && e1.method.includes('Method') && e1.copyBtn === 'Copy methods text', e1.method.slice(0, 50));
check('EN: result metric label', e1.metrics.some((m) => m.label.includes('Specific capacitance')), e1.metrics.map((m) => m.label).slice(0, 3));
await evaluate(`document.getElementById('langBtn').click()`);
await waitFor(`document.documentElement.lang === 'zh-CN'`);
check('back to zh after result shown', (await evaluate(`document.title`)) === '电化学数据工作台');

// 7. CV flow -> two charts, four cards, no cycles table
await dropContent('cv_sample.csv', cvData());
await waitFor(`!document.getElementById('detectCard').hidden && document.getElementById('dzBusy').hidden && document.getElementById('resultCard').hidden`);
check('CV: detected as cv', (await evaluate(`document.getElementById('typeSelect').value`)) === 'cv');
await setNeed('mass', '2');
const cvRows = await evaluate(`Array.from(document.querySelectorAll('#needBody .need-row[data-field]')).map(r => r.getAttribute('data-field'))`);
if (cvRows.includes('scan')) await setNeed('scan', '50');
await evaluate(`document.getElementById('analyzeBtn').click()`);
await waitFor(`document.querySelectorAll('#resultBody .metric').length > 0 && document.querySelectorAll('#resultCharts svg').length === 2 && !document.getElementById('optionsPanel').hidden`);
const cv = await readResult();
check('CV: 2 charts I–V and V–t', cv.charts === 2 && cv.chartTitles.some((t) => t.includes('I–V')) && cv.chartTitles.some((t) => t.includes('V–t')), cv.chartTitles);
check('CV: 4 metric cards, no cycles table', cv.metrics.length === 4 && cv.cycles === null, { metrics: cv.metrics.length, cycles: cv.cycles });
check('CV: C_e = 10 F/g', (() => { const m = cv.metrics.find((x) => x.label.includes('C_e')); return !!m && Math.abs(parseFloat(m.value) - 10) < 0.05; })(), cv.metrics.map((m) => m.value));
check('CV: 8 option rows, no C_total card', cv.opts.length === 8 && !cv.metrics.some((m) => m.label.includes('C_total')));
check('CV: no NaN/undefined in result DOM', cv.bad === false);
await setOption('system', 'two-electrode');
await waitFor(`document.querySelectorAll('#resultBody .metric').length === 5 && !!document.getElementById('nonDefaultBanner')`);
check('CV two-electrode: C_total card added', (await readResult()).metrics.some((m) => m.label.includes('C_total')));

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
