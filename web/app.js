(function () {
  'use strict';

  var MAX_FILE_BYTES = 20 * 1024 * 1024;
  var ALLOWED_EXT = ['csv', 'tsv', 'txt', 'dat'];
  var LANG_KEY = 'eds.lang';

  var MASS_UNITS = ['mg', 'g', 'ug'];
  var CURRENT_UNITS = ['mA', 'A', 'uA'];
  var SCAN_UNITS = ['mV/s', 'V/s'];
  var KIND_FACTORS = {
    mass: { mg: 1, g: 1000, ug: 0.001 },
    current: { mA: 1, A: 1000, uA: 0.001 },
    scan: { 'mV/s': 1, 'V/s': 1000 }
  };

  var ROLE_ORDER = ['time', 'voltage', 'current', 'currentDensity', 'charge', 'cycle', 'frequency', 'unknown'];
  var ROLE_UNITS = {
    time: ['s', 'ms', 'min', 'h'],
    voltage: ['V', 'mV'],
    current: ['A', 'mA', 'uA'],
    currentDensity: ['A/g', 'mA/g', 'uA/g', 'A/cm2', 'mA/cm2'],
    charge: ['C', 'mC', 'mAh', 'Ah'],
    frequency: ['Hz'],
    cycle: [],
    unknown: []
  };
  var ROLE_DEFAULT_UNIT = {
    time: 's', voltage: 'V', current: 'A', currentDensity: 'A/g',
    charge: 'C', frequency: 'Hz', cycle: '', unknown: ''
  };
  var UNIT_LABEL = { ug: 'μg', uA: 'μA', 'uA/g': 'μA/g' };

  var I18N = {
    zh: {
      'app.title': '电化学数据工作台',
      'app.subtitle': '上传 GCD / CV 数据，自动识别参数并计算比电容、能量与效率',
      'lang.label': 'EN',
      'lang.aria': '切换到英文',

      'upload.title': '1 · 上传数据文件',
      'upload.drop': '点击选择文件，或将文件拖到此处',
      'upload.hint': '支持 .csv / .tsv / .txt / .dat，单文件不超过 20 MB',
      'upload.parsing': '正在解析…',
      'upload.rechoose': '更换文件',

      'detect.title': '2 · 识别结果',
      'detect.testType': '测试类型',
      'detect.sample': '样品名',
      'detect.typeAuto': '由文件名 / 列特征自动推断',
      'detect.typeConfirm': '按列特征推断，把握不大，请确认测试类型',
      'detect.typeUnknown': '无法确定测试类型（GCD 或 CV），请手动选择',
      'detect.eis': '检测到 EIS（交流阻抗）数据：第一版不支持计算，仅可查看识别结果',
      'detect.found': '已从文件识别',
      'detect.foundEmpty': '文件里没有可直接识别的参数，请在下方「需要你填」中补齐',
      'detect.hints': '识别依据',
      'detect.warnings': '提示与警告',
      'detect.map': '列映射',
      'detect.col.index': '列',
      'detect.col.name': '列名',
      'detect.col.role': '角色',
      'detect.col.unit': '单位',
      'detect.col.source': '来源',
      'detect.src.name': '列名识别',
      'detect.src.pos': '按位置推断',
      'detect.src.defaultUnit': '默认单位',
      'detect.preview': '数据预览（前 {n} 行，共 {total} 行）',

      'role.time': '时间',
      'role.voltage': '电压',
      'role.current': '电流',
      'role.currentDensity': '电流密度',
      'role.charge': '容量',
      'role.cycle': '循环号',
      'role.frequency': '频率',
      'role.unknown': '未使用',

      'param.mass': '质量 m',
      'param.current': '电流 I',
      'param.currentDensity': '电流密度 j',
      'param.scanRate': '扫描速率 v',
      'param.sample': '样品名',
      'src.currentColumn': '来自电流列（逐点）',
      'src.fromColumn': '来自数据列',

      'need.title': '3 · 需要你填',
      'need.allGood': '参数齐全，可以开始计算',
      'need.mass': '质量 m',
      'need.current': '电流 I（或在列映射里指定电流 / 电流密度列）',
      'need.scanRate': '扫描速率 v',
      'need.col.time': '时间列（在列映射或下方指定）',
      'need.col.voltage': '电压列（在列映射或下方指定）',
      'need.col.current': '电流列（在列映射或下方指定）',
      'need.col.pick': '请选择…',
      'need.col.option': '第 {i} 列：{name}',
      'need.invalid': '必须填入大于 0 的数值',
      'need.placeholder': '数值',

      'btn.analyze': '开始计算',
      'btn.calculating': '计算中…',

      'result.title': '4 · 计算结果',
      'result.capacitance': '比电容 C_e',
      'result.capacitanceTotal': '总电容 C_total',
      'result.totalEnergy': '能量密度 E',
      'result.totalPower': '功率密度 P',
      'result.etaCoulomb': '库伦效率 η_c',
      'result.etaEnergy': '能量效率 η_E',
      'result.irDrop': 'IR drop',
      'result.deltaV': '电压窗口 ΔV',
      'result.scanRate': '扫描速率 v',
      'result.integral': '积分 ∫|I|dV',
      'result.cycle': '代表循环',
      'result.note': '当前为最小结果展示；完整指标卡、GCD / CV 曲线、口径面板与方法学复制将在后续版本加入。',

      'err.ext': '不支持的文件类型：{ext}（仅支持 .csv / .tsv / .txt / .dat）',
      'err.noExt': '（无扩展名）',
      'err.tooLarge': '文件超过 20 MB 上限（当前 {mb} MB）',
      'err.empty': '文件是空的',
      'err.read': '文件读取失败，请重试',
      'err.network': '无法连接本地服务（请确认已运行 eds serve）',
      'err.badJson': '服务返回的数据无法解析',
      'err.unknown': '发生未知错误',
      'err.missing': '请先补齐标红的缺项',
      'err.http': '请求失败（HTTP {status}）',

      'meta.encoding': '编码',
      'meta.delimiter': '分隔符',
      'meta.rows': '数据行',
      'meta.skipped': '跳过行',
      'meta.header': '表头',
      'meta.hasHeader': '有',
      'meta.noHeader': '无',

      'delim.comma': '逗号 (,)',
      'delim.tab': '制表符',
      'delim.semicolon': '分号 (;)',
      'delim.space': '空白',
      'delim.pipe': '竖线 (|)',
      'delim.other': '其他',

      'test.gcd': 'GCD（恒流充放电）',
      'test.cv': 'CV（循环伏安）',
      'test.eis': 'EIS（交流阻抗）',
      'test.pick': '请选择测试类型'
    },
    en: {
      'app.title': 'Electrochemistry Data Studio',
      'app.subtitle': 'Upload GCD / CV data; detect parameters and compute specific capacitance, energy and efficiency',
      'lang.label': '中文',
      'lang.aria': 'Switch to Chinese',

      'upload.title': '1 · Upload data file',
      'upload.drop': 'Click to choose a file, or drop it here',
      'upload.hint': 'Supports .csv / .tsv / .txt / .dat, up to 20 MB',
      'upload.parsing': 'Parsing…',
      'upload.rechoose': 'Choose another',

      'detect.title': '2 · Detection result',
      'detect.testType': 'Test type',
      'detect.sample': 'Sample name',
      'detect.typeAuto': 'auto-detected from file name / columns',
      'detect.typeConfirm': 'Inferred from columns with low confidence — please confirm the test type',
      'detect.typeUnknown': 'Could not determine the test type (GCD or CV) — please select it manually',
      'detect.eis': 'EIS (impedance) data detected: calculations are not supported in this version; only the detection result is shown',
      'detect.found': 'Detected from the file',
      'detect.foundEmpty': 'No parameters could be detected from the file — fill them in under "Needs your input" below',
      'detect.hints': 'Detection basis',
      'detect.warnings': 'Notes and warnings',
      'detect.map': 'Column mapping',
      'detect.col.index': 'Col',
      'detect.col.name': 'Column name',
      'detect.col.role': 'Role',
      'detect.col.unit': 'Unit',
      'detect.col.source': 'Source',
      'detect.src.name': 'from name',
      'detect.src.pos': 'by position',
      'detect.src.defaultUnit': 'default unit',
      'detect.preview': 'Data preview (first {n} of {total} rows)',

      'role.time': 'Time',
      'role.voltage': 'Voltage',
      'role.current': 'Current',
      'role.currentDensity': 'Current density',
      'role.charge': 'Charge',
      'role.cycle': 'Cycle',
      'role.frequency': 'Frequency',
      'role.unknown': 'Unused',

      'param.mass': 'Mass m',
      'param.current': 'Current I',
      'param.currentDensity': 'Current density j',
      'param.scanRate': 'Scan rate v',
      'param.sample': 'Sample name',
      'src.currentColumn': 'from the current column (per point)',
      'src.fromColumn': 'from a data column',

      'need.title': '3 · Needs your input',
      'need.allGood': 'All parameters present — ready to calculate',
      'need.mass': 'Mass m',
      'need.current': 'Current I (or map a current / current-density column above)',
      'need.scanRate': 'Scan rate v',
      'need.col.time': 'Time column (map it above or choose below)',
      'need.col.voltage': 'Voltage column (map it above or choose below)',
      'need.col.current': 'Current column (map it above or choose below)',
      'need.col.pick': 'Choose…',
      'need.col.option': 'Column {i}: {name}',
      'need.invalid': 'must be a number greater than 0',
      'need.placeholder': 'value',

      'btn.analyze': 'Calculate',
      'btn.calculating': 'Calculating…',

      'result.title': '4 · Calculation result',
      'result.capacitance': 'Specific capacitance C_e',
      'result.capacitanceTotal': 'Total capacitance C_total',
      'result.totalEnergy': 'Energy density E',
      'result.totalPower': 'Power density P',
      'result.etaCoulomb': 'Coulombic efficiency η_c',
      'result.etaEnergy': 'Energy efficiency η_E',
      'result.irDrop': 'IR drop',
      'result.deltaV': 'Voltage window ΔV',
      'result.scanRate': 'Scan rate v',
      'result.integral': 'Integral ∫|I|dV',
      'result.cycle': 'Representative cycle',
      'result.note': 'This is a minimal result view; metric cards, GCD / CV curves, the options panel and method-text copy will arrive in later versions.',

      'err.ext': 'Unsupported file type: {ext} (only .csv / .tsv / .txt / .dat)',
      'err.noExt': '(no extension)',
      'err.tooLarge': 'File exceeds the 20 MB limit ({mb} MB)',
      'err.empty': 'File is empty',
      'err.read': 'Could not read the file; please try again',
      'err.network': 'Cannot reach the local service (make sure eds serve is running)',
      'err.badJson': 'The service response could not be parsed',
      'err.unknown': 'An unknown error occurred',
      'err.missing': 'Please fill in the highlighted missing items first',
      'err.http': 'Request failed (HTTP {status})',

      'meta.encoding': 'Encoding',
      'meta.delimiter': 'Delimiter',
      'meta.rows': 'Data rows',
      'meta.skipped': 'Skipped rows',
      'meta.header': 'Header',
      'meta.hasHeader': 'yes',
      'meta.noHeader': 'no',

      'delim.comma': 'comma (,)',
      'delim.tab': 'tab',
      'delim.semicolon': 'semicolon (;)',
      'delim.space': 'whitespace',
      'delim.pipe': 'pipe (|)',
      'delim.other': 'other',

      'test.gcd': 'GCD (galvanostatic charge–discharge)',
      'test.cv': 'CV (cyclic voltammetry)',
      'test.eis': 'EIS (impedance)',
      'test.pick': 'Choose the test type'
    }
  };

  // ------------------------------------------------------------------
  // application state
  // ------------------------------------------------------------------
  var state = {
    lang: 'zh',
    parsed: null,
    file: null,
    columns: [],
    testType: '',
    sampleName: '',
    fields: {
      mass: { text: '', unit: 'mg' },
      current: { text: '', unit: 'mA' },
      scan: { text: '', unit: 'mV/s' }
    },
    result: null,
    parsing: false,
    parseAlert: null,
    analyzeAlert: null
  };

  // ------------------------------------------------------------------
  // pure helpers (also exercised by node tests via module.exports)
  // ------------------------------------------------------------------
  function esc(s) {
    return String(s == null ? '' : s)
      .replace(/&/g, '&amp;')
      .replace(/</g, '&lt;')
      .replace(/>/g, '&gt;')
      .replace(/"/g, '&quot;')
      .replace(/'/g, '&#39;');
  }

  function t(key, params) {
    var table = I18N[state.lang] || I18N.zh;
    var s = table[key];
    if (s === undefined) s = I18N.zh[key];
    if (s === undefined) return key;
    if (params) {
      s = s.replace(/\{(\w+)\}/g, function (m, k) {
        return params[k] !== undefined ? String(params[k]) : m;
      });
    }
    return s;
  }

  function unitLabel(u) {
    return UNIT_LABEL[u] || u;
  }

  function fmtNum(v) {
    if (v === null || v === undefined || v === '') return '—';
    var n = Number(v);
    if (!isFinite(n)) return '—';
    if (n === 0) return '0';
    var a = Math.abs(n);
    if (a >= 1e5 || a < 1e-3) return n.toExponential(3).replace(/\.?0+e/, 'e');
    return String(Number(n.toPrecision(4)));
  }

  function parseNum(text) {
    var s = String(text == null ? '' : text).trim();
    if (s === '') return null;
    s = s.replace(',', '.');
    if (!/^[+-]?(\d+\.?\d*|\.\d+)([eE][+-]?\d+)?$/.test(s)) return null;
    var n = Number(s);
    return isFinite(n) ? n : null;
  }

  function toBase(n, kind, unit) {
    var table = KIND_FACTORS[kind];
    if (!table) return null;
    var f = table[unit];
    if (f === undefined) return null;
    return n * f;
  }

  function readField(field, kind) {
    var raw = field && field.text != null ? String(field.text).trim() : '';
    if (raw === '') return { value: 0, invalid: false, empty: true };
    var n = parseNum(raw);
    var v = n === null ? null : toBase(n, kind, field.unit);
    if (v === null || !(v > 0)) return { value: 0, invalid: true, empty: false };
    return { value: v, invalid: false, empty: false };
  }

  function roleMap(columns) {
    var m = {};
    (columns || []).forEach(function (c) {
      if (c && c.role && c.role !== 'unknown' && m[c.role] === undefined) m[c.role] = c.index;
    });
    return m;
  }

  function unitAllowed(role, unit) {
    var list = ROLE_UNITS[role] || [];
    return list.indexOf(unit) >= 0;
  }

  function normalizeColumns(data) {
    var seen = {};
    return ((data && data.columns) || []).map(function (c) {
      var role = c.role || 'unknown';
      var fromName = !!c.roleFromName;
      if (role !== 'unknown') {
        if (seen[role]) { role = 'unknown'; fromName = false; }
        else seen[role] = true;
      }
      if (role === 'unknown' || role === 'cycle') {
        // no unit applies to these roles
      }
      return {
        index: c.index,
        name: c.name,
        unit: c.unit || '',
        role: role,
        roleFromName: fromName && role !== 'unknown',
        unitFromDefault: !!c.unitFromDefault
      };
    });
  }

  /**
   * Returns what is still missing for the current state.
   * Boolean true in the result means "missing / needs input".
   */
  function computeMissing(st) {
    var parsed = st.parsed || {};
    var det = parsed.detection || {};
    var roles = roleMap(st.columns || []);
    var type = st.testType || '';
    var res = {
      supported: false,
      reason: '',
      ok: false,
      type: false,
      mass: false,
      current: false,
      scanRate: false,
      cols: { time: false, voltage: false, current: false },
      values: { massMg: 0, currentMa: 0, scanRateMvS: 0 },
      invalid: { mass: false, current: false, scanRate: false }
    };

    if (type === 'eis') { res.reason = 'eis'; return res; }
    if (type !== 'gcd' && type !== 'cv') { res.type = true; return res; }
    res.supported = true;

    var mass = readField(st.fields && st.fields.mass, 'mass');
    var massOk = !!((det.massMg && det.massMg.found && Number(det.massMg.value) > 0) || mass.value > 0);
    res.mass = !massOk;
    res.invalid.mass = mass.invalid;
    res.values.massMg = mass.value;

    if (type === 'gcd') {
      var cur = readField(st.fields && st.fields.current, 'current');
      var currentOk = !!((det.currentMa && det.currentMa.found) ||
        roles.current !== undefined || roles.currentDensity !== undefined || cur.value > 0);
      res.current = !currentOk;
      res.invalid.current = cur.invalid;
      res.values.currentMa = cur.value;
      res.cols.time = roles.time === undefined;
      res.cols.voltage = roles.voltage === undefined;
    } else {
      var scan = readField(st.fields && st.fields.scan, 'scan');
      var scanOk = !!((det.scanRateMvS && det.scanRateMvS.found && Number(det.scanRateMvS.value) > 0) || scan.value > 0);
      res.scanRate = !scanOk;
      res.invalid.scanRate = scan.invalid;
      res.values.scanRateMvS = scan.value;
      res.cols.voltage = roles.voltage === undefined;
      res.cols.current = roles.current === undefined;
    }

    res.ok = !res.type && !res.mass && !res.current && !res.scanRate &&
      !res.cols.time && !res.cols.voltage && !res.cols.current;
    return res;
  }

  function buildAnalyzeRequest(st, res) {
    var req = {
      fileName: (st.file && st.file.name) || (st.parsed && st.parsed.fileName) || '',
      contentBase64: (st.file && st.file.base64) || '',
      testType: st.testType === 'eis' ? 'eis' : (st.testType || 'unknown'),
      columns: {},
      units: {}
    };
    (st.columns || []).forEach(function (col) {
      if (col.role && col.role !== 'unknown') {
        req.columns[col.role] = col.index;
        if (col.unit) req.units[col.role] = col.unit;
      }
    });
    if (res.values.massMg > 0) req.massMg = res.values.massMg;
    if (res.values.currentMa > 0) req.currentMa = res.values.currentMa;
    if (res.values.scanRateMvS > 0) req.scanRateMvS = res.values.scanRateMvS;
    if (st.sampleName) req.sampleName = st.sampleName;
    return req;
  }

  /** Assign a role to one column, keeping roles unique. Mutates columns; returns target. */
  function applyRole(columns, target, role) {
    if (ROLE_ORDER.indexOf(role) < 0) role = 'unknown';
    (columns || []).forEach(function (c) {
      if (c !== target && role !== 'unknown' && c.role === role) {
        c.role = 'unknown';
        c.unit = '';
        c.unitFromDefault = false;
        c.roleFromName = false;
      }
    });
    var prev = target.role;
    target.role = role;
    if (role === 'unknown' || role === 'cycle') {
      target.unit = '';
      target.unitFromDefault = false;
    } else if (prev !== role || !unitAllowed(role, target.unit)) {
      target.unit = ROLE_DEFAULT_UNIT[role] || '';
      target.unitFromDefault = true;
    }
    target.roleFromName = false;
    return target;
  }

  function msgText(m) {
    if (!m) return '';
    if (typeof m === 'string') return m;
    if (state.lang === 'en') return m.en || m.zh || m.code || '';
    return m.zh || m.en || m.code || '';
  }

  /** Source strings arrive localized for the parse request language; map the common parts. */
  function localizeSource(s) {
    if (!s) return '';
    var out = String(s);
    if (state.lang === 'en') {
      out = out.replace(/^参数行：/, 'Parameter line: ').replace(/^文件名：/, 'File name: ');
      out = out.replace('电流密度列（恒定）', 'Current-density column (constant)');
      out = out.replace('电流列（恒定）', 'Current column (constant)');
      out = out.replace('（逐点）', ' (per point)');
      out = out.replace('（未写单位，按 mg）', ' (no unit given, assumed mg)');
      out = out.replace('（未写单位，按 mV/s）', ' (no unit given, assumed mV/s)');
      out = out.replace('（未写单位，按 A/g）', ' (no unit given, assumed A/g)');
      out = out.replace('（未写单位，按 mA）', ' (no unit given, assumed mA)');
      if (out === '文件名') out = 'File name';
    } else {
      out = out.replace(/^Parameter line: /, '参数行：').replace(/^File name: /, '文件名：');
      out = out.replace('Current-density column (constant)', '电流密度列（恒定）');
      out = out.replace('Current column (constant)', '电流列（恒定）');
      out = out.replace(' (per point)', '（逐点）');
      out = out.replace(' (no unit given, assumed mg)', '（未写单位，按 mg）');
      out = out.replace(' (no unit given, assumed mV/s)', '（未写单位，按 mV/s）');
      out = out.replace(' (no unit given, assumed A/g)', '（未写单位，按 A/g）');
      out = out.replace(' (no unit given, assumed mA)', '（未写单位，按 mA）');
      if (out === 'File name') out = '文件名';
    }
    return out;
  }

  // ------------------------------------------------------------------
  // DOM references (assigned in init)
  // ------------------------------------------------------------------
  var els = {};

  function $(id) { return document.getElementById(id); }

  function readState() {
    return {
      parsed: state.parsed,
      file: state.file,
      columns: state.columns,
      testType: state.testType,
      sampleName: state.sampleName,
      fields: state.fields
    };
  }

  function alertText(a) {
    if (!a) return '';
    if (a.error) {
      var e = a.error;
      if (state.lang === 'en') return e.en || e.zh || e.code || '';
      return e.zh || e.en || e.code || '';
    }
    return t(a.key, a.params);
  }

  function renderParseAlert() {
    els.alert.hidden = !state.parseAlert;
    els.alert.textContent = state.parseAlert ? alertText(state.parseAlert) : '';
  }

  function renderAnalyzeAlert() {
    els.analyzeAlert.hidden = !state.analyzeAlert;
    els.analyzeAlert.textContent = state.analyzeAlert ? alertText(state.analyzeAlert) : '';
  }

  function clearResult() {
    state.result = null;
    state.analyzeAlert = null;
    renderAnalyzeAlert();
    renderResult();
  }

  function delimLabel(d) {
    if (d === ',') return t('delim.comma');
    if (d === '\t') return t('delim.tab');
    if (d === ';') return t('delim.semicolon');
    if (d === '|') return t('delim.pipe');
    if (d === ' ' || d === null || d === undefined) return t('delim.space');
    return t('delim.other');
  }

  function formatSize(n) {
    if (n < 1024) return n + ' B';
    if (n < 1024 * 1024) return (n / 1024).toFixed(1) + ' KB';
    return (n / 1024 / 1024).toFixed(2) + ' MB';
  }

  // ------------------------------------------------------------------
  // i18n
  // ------------------------------------------------------------------
  function applyI18n() {
    document.documentElement.lang = state.lang === 'en' ? 'en' : 'zh-CN';
    var nodes = document.querySelectorAll('[data-i18n]');
    for (var i = 0; i < nodes.length; i++) {
      var k = nodes[i].getAttribute('data-i18n');
      var v = t(k);
      if (nodes[i].tagName === 'TITLE') document.title = v;
      else nodes[i].textContent = v;
    }
    els.langBtn.textContent = t('lang.label');
    els.langBtn.setAttribute('aria-label', t('lang.aria'));
  }

  function loadLang() {
    try {
      var s = window.localStorage.getItem(LANG_KEY);
      if (s === 'zh' || s === 'en') return s;
    } catch (e) { /* storage may be unavailable */ }
    try {
      var q = new URLSearchParams(window.location.search).get('lang');
      if (q === 'en' || q === 'zh') return q;
    } catch (e) { /* ignore */ }
    return 'zh';
  }

  function saveLang() {
    try { window.localStorage.setItem(LANG_KEY, state.lang); } catch (e) { /* ignore */ }
  }

  function onLangClick() {
    state.lang = state.lang === 'zh' ? 'en' : 'zh';
    saveLang();
    render();
  }

  // ------------------------------------------------------------------
  // rendering
  // ------------------------------------------------------------------
  function render() {
    applyI18n();
    renderParseAlert();
    renderAnalyzeAlert();
    if (state.parsed) {
      renderDetection();
      renderNeed();
    } else {
      els.detectCard.hidden = true;
      els.needCard.hidden = true;
    }
    renderResult();
  }

  function roleLabel(role) {
    return t('role.' + role);
  }

  function updateTypeUI() {
    var det = (state.parsed && state.parsed.detection) || {};
    var note = '';
    var amber = false;
    var warn = '';
    if (state.testType === 'eis') {
      warn = t('detect.eis');
    } else if (!state.testType) {
      note = t('detect.typeUnknown');
      amber = true;
    } else if (state.testType === det.testType && det.needConfirm) {
      note = t('detect.typeConfirm');
      amber = true;
    }
    els.typeNote.hidden = !note;
    els.typeNote.textContent = note;
    els.typeNote.classList.toggle('amber', amber);
    els.typeWarn.hidden = !warn;
    els.typeWarn.textContent = warn;
  }

  function chip(label, value) {
    return '<span class="meta-chip"><span>' + esc(label) + '</span><b>' + esc(value) + '</b></span>';
  }

  function renderDetection() {
    var data = state.parsed;
    if (!data) return;
    var det = data.detection || {};
    els.detectCard.hidden = false;

    // file facts
    var meta = [];
    meta.push(chip(t('meta.encoding'), data.encoding || '—'));
    meta.push(chip(t('meta.delimiter'), delimLabel(data.delimiter)));
    meta.push(chip(t('meta.header'), data.hasHeader ? t('meta.hasHeader') : t('meta.noHeader')));
    meta.push(chip(t('meta.rows'), String(data.rows != null ? data.rows : '—')));
    if (data.stats && data.stats.skippedRows > 0) meta.push(chip(t('meta.skipped'), String(data.stats.skippedRows)));
    els.fileMeta.innerHTML = meta.join('');

    // test type select
    var opts = '';
    if (det.testType === 'unknown' || !state.testType) {
      opts += '<option value="">' + esc(t('test.pick')) + '</option>';
    }
    opts += '<option value="gcd">' + esc(t('test.gcd')) + '</option>';
    opts += '<option value="cv">' + esc(t('test.cv')) + '</option>';
    if (det.testType === 'eis' || state.testType === 'eis') {
      opts += '<option value="eis">' + esc(t('test.eis')) + '</option>';
    }
    els.typeSelect.innerHTML = opts;
    els.typeSelect.value = state.testType;
    updateTypeUI();

    // sample name
    els.sampleInput.value = state.sampleName;
    var srcNote = det.sampleSource ? localizeSource(det.sampleSource) : '';
    els.sampleNote.hidden = !srcNote;
    els.sampleNote.textContent = srcNote;

    // detected parameters
    var items = [];
    if (det.massMg && det.massMg.found && Number(det.massMg.value) > 0) {
      items.push({ label: t('param.mass'), value: fmtNum(det.massMg.value) + ' mg', src: localizeSource(det.massMg.source) });
    }
    if (det.currentMa && det.currentMa.found) {
      items.push({ label: t('param.current'), value: fmtNum(det.currentMa.value) + ' mA', src: localizeSource(det.currentMa.source) });
    } else if (det.currentFromColumn) {
      items.push({ label: t('param.current'), value: t('src.currentColumn'), src: '' });
    }
    if (det.currentDensityAperG && det.currentDensityAperG.found && !(det.currentMa && det.currentMa.found)) {
      items.push({ label: t('param.currentDensity'), value: fmtNum(det.currentDensityAperG.value) + ' A/g', src: localizeSource(det.currentDensityAperG.source) });
    }
    if (det.scanRateMvS && det.scanRateMvS.found && Number(det.scanRateMvS.value) > 0) {
      items.push({ label: t('param.scanRate'), value: fmtNum(det.scanRateMvS.value) + ' mV/s', src: localizeSource(det.scanRateMvS.source) });
    }
    if (items.length) {
      els.foundList.innerHTML = items.map(function (it) {
        return '<li><div class="f-label">' + esc(it.label) + '</div>' +
          '<div class="f-value">' + esc(it.value) + '</div>' +
          (it.src ? '<div class="f-src">' + esc(it.src) + '</div>' : '') + '</li>';
      }).join('');
    } else {
      els.foundList.innerHTML = '<li class="found-empty">' + esc(t('detect.foundEmpty')) + '</li>';
    }

    // detection basis (hints)
    var hints = det.hints || [];
    els.hintsBlock.hidden = !hints.length;
    els.hintsList.innerHTML = hints.map(function (h) {
      return '<li>' + esc(msgText(h)) + '</li>';
    }).join('');

    // warnings (file-level + detection-level, deduplicated)
    var seen = {};
    var warnings = (data.warnings || []).concat(det.warnings || []).filter(function (w) {
      var k = (w.code || '') + '|' + (w.zh || w);
      if (seen[k]) return false;
      seen[k] = true;
      return true;
    });
    els.warnBlock.hidden = !warnings.length;
    els.warnList.innerHTML = warnings.map(function (w) {
      return '<li>' + esc(msgText(w)) + '</li>';
    }).join('');

    // column mapping table
    var rows = '';
    state.columns.forEach(function (col, i) {
      var roleOpts = ROLE_ORDER.map(function (r) {
        return '<option value="' + r + '"' + (r === col.role ? ' selected' : '') + '>' + esc(roleLabel(r)) + '</option>';
      }).join('');
      var allowed = ROLE_UNITS[col.role] || [];
      var unitOpts = '';
      var unitDisabled = false;
      if (!allowed.length) {
        unitOpts = '<option value="">—</option>';
        unitDisabled = true;
      } else {
        var list = allowed.slice();
        if (col.unit && list.indexOf(col.unit) < 0) list.unshift(col.unit);
        unitOpts = list.map(function (u) {
          return '<option value="' + esc(u) + '"' + (u === col.unit ? ' selected' : '') + '>' + esc(unitLabel(u)) + '</option>';
        }).join('');
      }
      var parts = [];
      if (col.role !== 'unknown') parts.push(col.roleFromName ? t('detect.src.name') : t('detect.src.pos'));
      if (col.role !== 'unknown' && col.unitFromDefault) parts.push(t('detect.src.defaultUnit'));
      rows += '<tr data-idx="' + i + '">' +
        '<td class="col-index">' + (col.index + 1) + '</td>' +
        '<td class="col-name">' + esc(col.name) + '</td>' +
        '<td><select class="col-role" data-idx="' + i + '" aria-label="' + esc(t('detect.col.role')) + '">' + roleOpts + '</select></td>' +
        '<td><select class="col-unit" data-idx="' + i + '" aria-label="' + esc(t('detect.col.unit')) + '"' + (unitDisabled ? ' disabled' : '') + '>' + unitOpts + '</select></td>' +
        '<td class="col-src">' + esc(parts.length ? parts.join(' · ') : '—') + '</td>' +
        '</tr>';
    });
    els.mapBody.innerHTML = rows;

    // preview
    var pv = data.preview || {};
    var pvRows = pv.rows || [];
    if (pvRows.length) {
      els.previewBox.hidden = false;
      els.previewSummary.textContent = t('detect.preview', {
        n: pvRows.length,
        total: pv.totalRows != null ? pv.totalRows : data.rows
      });
      var cols = data.columns || [];
      var html = '<thead><tr><th>#</th>';
      cols.forEach(function (c) { html += '<th>' + esc(c.name) + '</th>'; });
      html += '</tr></thead><tbody>';
      pvRows.forEach(function (r, ri) {
        html += '<tr><td>' + (ri + 1) + '</td>';
        for (var ci = 0; ci < cols.length; ci++) {
          html += '<td>' + esc(r[ci] != null ? r[ci] : '') + '</td>';
        }
        html += '</tr>';
      });
      html += '</tbody>';
      els.previewTable.innerHTML = html;
    } else {
      els.previewBox.hidden = true;
      els.previewTable.innerHTML = '';
    }
  }

  function fieldRow(fieldKey, label, field, units, invalid) {
    var unitOpts = units.map(function (u) {
      return '<option value="' + esc(u) + '"' + (u === field.unit ? ' selected' : '') + '>' + esc(unitLabel(u)) + '</option>';
    }).join('');
    return '<div class="need-row' + (invalid ? ' invalid' : '') + '" data-field="' + fieldKey + '">' +
      '<label class="need-label" for="need-' + fieldKey + '">' + esc(label) + '</label>' +
      '<div class="need-input">' +
      '<input id="need-' + fieldKey + '" class="need-value" type="text" inputmode="decimal" autocomplete="off" ' +
      'data-field="' + fieldKey + '" placeholder="' + esc(t('need.placeholder')) + '" value="' + esc(field.text) + '">' +
      '<select class="need-unit" data-field="' + fieldKey + '" aria-label="unit">' + unitOpts + '</select>' +
      '</div>' +
      '<span class="need-error"' + (invalid ? '' : ' hidden') + '>' + esc(t('need.invalid')) + '</span>' +
      '</div>';
  }

  function colRow(role, label) {
    var opts = '<option value="">' + esc(t('need.col.pick')) + '</option>';
    state.columns.forEach(function (c, i) {
      opts += '<option value="' + i + '">' + esc(t('need.col.option', { i: c.index + 1, name: c.name })) + '</option>';
    });
    return '<div class="need-row" data-colrole="' + role + '">' +
      '<label class="need-label" for="needcol-' + role + '">' + esc(label) + '</label>' +
      '<select id="needcol-' + role + '" class="need-col-pick" data-colrole="' + role + '">' + opts + '</select>' +
      '</div>';
  }

  function renderNeed() {
    if (!state.parsed) { els.needCard.hidden = true; return; }
    els.needCard.hidden = false;
    var res = computeMissing(readState());
    var html = '';
    if (res.reason === 'eis') {
      html = '<p class="need-note">' + esc(t('detect.eis')) + '</p>';
    } else if (res.type) {
      html = '<p class="need-note">' + esc(t('detect.typeUnknown')) + '</p>';
    } else {
      var rows = [];
      if (res.mass) rows.push(fieldRow('mass', t('need.mass'), state.fields.mass, MASS_UNITS, res.invalid.mass));
      if (res.current) rows.push(fieldRow('current', t('need.current'), state.fields.current, CURRENT_UNITS, res.invalid.current));
      if (res.scanRate) rows.push(fieldRow('scan', t('need.scanRate'), state.fields.scan, SCAN_UNITS, res.invalid.scanRate));
      if (res.cols.time) rows.push(colRow('time', t('need.col.time')));
      if (res.cols.voltage) rows.push(colRow('voltage', t('need.col.voltage')));
      if (res.cols.current) rows.push(colRow('current', t('need.col.current')));
      html = rows.length ? rows.join('') : '<p class="need-ok">✓ ' + esc(t('need.allGood')) + '</p>';
    }
    els.needBody.innerHTML = html;
    refreshNeedState();
  }

  function refreshNeedState() {
    if (!state.parsed) return;
    var res = computeMissing(readState());
    var rows = els.needBody.querySelectorAll('.need-row[data-field]');
    for (var i = 0; i < rows.length; i++) {
      var row = rows[i];
      var f = row.getAttribute('data-field');
      var inv = !!res.invalid[f];
      var stillMissing = f === 'mass' ? res.mass : (f === 'current' ? res.current : res.scanRate);
      row.classList.toggle('invalid', inv);
      row.classList.toggle('ok', !inv && !stillMissing);
      var err = row.querySelector('.need-error');
      if (err) err.hidden = !inv;
    }
    els.analyzeBtn.disabled = !res.ok || state.parsing;
  }

  function metric(label, value, unit) {
    return '<div class="metric"><div class="m-label">' + esc(label) + '</div>' +
      '<div class="m-value">' + esc(value) +
      (unit ? '<span class="m-unit">' + esc(unit) + '</span>' : '') + '</div></div>';
  }

  function renderResult() {
    if (!state.result) {
      els.resultCard.hidden = true;
      els.resultBody.innerHTML = '';
      return;
    }
    var d = state.result;
    els.resultCard.hidden = false;
    var meta = [];
    if (d.fileName) meta.push(d.fileName);
    if (d.sampleName) meta.push(t('param.sample') + ': ' + d.sampleName);
    var html = meta.length ? '<p class="result-meta">' + esc(meta.join(' · ')) + '</p>' : '';
    var grid = [];
    var twoElectrode = !!(d.options && d.options.system === 'two-electrode');
    if (d.testType === 'GCD') {
      var m = (d.result && d.result.main) || {};
      grid.push(metric(t('result.cycle'), String(m.index != null ? m.index : '—'), ''));
      grid.push(metric(t('result.capacitance'), fmtNum(m.capacitance), 'F/g'));
      if (twoElectrode) grid.push(metric(t('result.capacitanceTotal'), fmtNum(m.capacitanceTotal), 'F/g'));
      grid.push(metric(t('result.totalEnergy'), fmtNum(m.energy), 'Wh/kg'));
      grid.push(metric(t('result.totalPower'), fmtNum(m.power), 'W/kg'));
      grid.push(metric(t('result.etaCoulomb'), fmtNum(m.etaCoulomb != null ? m.etaCoulomb * 100 : null), '%'));
      grid.push(metric(t('result.etaEnergy'), fmtNum(m.etaEnergy != null ? m.etaEnergy * 100 : null), '%'));
      grid.push(metric(t('result.irDrop'), fmtNum(m.irDrop), 'V'));
      grid.push(metric(t('result.deltaV'), fmtNum(m.deltaV), 'V'));
    } else if (d.testType === 'CV') {
      var c = d.result || {};
      grid.push(metric(t('result.capacitance'), fmtNum(c.capacitance), 'F/g'));
      if (twoElectrode) grid.push(metric(t('result.capacitanceTotal'), fmtNum(c.capacitanceTotal), 'F/g'));
      grid.push(metric(t('result.deltaV'), fmtNum(c.deltaV), 'V'));
      grid.push(metric(t('result.scanRate'), fmtNum(c.scanRateVs), 'V/s'));
      grid.push(metric(t('result.integral'), fmtNum(c.integral), 'A·V'));
    }
    html += '<div class="result-grid">' + grid.join('') + '</div>';
    if (d.warnings && d.warnings.length) {
      html += '<div class="alert alert-warn" style="margin-top:12px">' +
        d.warnings.map(function (w) { return '<div>' + esc(msgText(w)) + '</div>'; }).join('') + '</div>';
    }
    els.resultBody.innerHTML = html;
  }

  // ------------------------------------------------------------------
  // state transitions
  // ------------------------------------------------------------------
  function showFileChip(file) {
    els.fileName.textContent = file.name || '';
    els.fileSize.textContent = formatSize(file.size || 0);
    els.fileChip.hidden = false;
  }

  function initFromParsed(data) {
    var det = data.detection || {};
    state.parsed = data;
    state.columns = normalizeColumns(data);
    state.testType = (det.testType === 'gcd' || det.testType === 'cv' || det.testType === 'eis') ? det.testType : '';
    state.sampleName = det.sampleName || data.fileName || '';
    state.fields = {
      mass: { text: '', unit: 'mg' },
      current: { text: '', unit: 'mA' },
      scan: { text: '', unit: 'mV/s' }
    };
    state.result = null;
    state.analyzeAlert = null;
  }

  function readFileBase64(file) {
    return new Promise(function (resolve, reject) {
      var reader = new FileReader();
      reader.onload = function () {
        var s = String(reader.result || '');
        var i = s.indexOf(',');
        resolve(i >= 0 ? s.slice(i + 1) : '');
      };
      reader.onerror = function () {
        var e = new Error('read failed');
        e.isFileRead = true;
        reject(e);
      };
      reader.readAsDataURL(file);
    });
  }

  function readJson(resp) {
    return resp.text().then(function (txt) {
      if (!txt) return null;
      try { return JSON.parse(txt); } catch (e) { return null; }
    });
  }

  function handleFile(file) {
    if (!file || state.parsing) return;
    state.parsed = null;
    state.file = null;
    state.result = null;
    state.analyzeAlert = null;
    state.parseAlert = null;
    showFileChip(file);
    render();

    var m = /\.([A-Za-z0-9]+)$/.exec(file.name || '');
    var ext = m ? m[1].toLowerCase() : '';
    if (ALLOWED_EXT.indexOf(ext) < 0) {
      state.parseAlert = { key: 'err.ext', params: { ext: ext || t('err.noExt') } };
      render();
      return;
    }
    if (!(file.size > 0)) {
      state.parseAlert = { key: 'err.empty' };
      render();
      return;
    }
    if (file.size > MAX_FILE_BYTES) {
      state.parseAlert = { key: 'err.tooLarge', params: { mb: (file.size / 1048576).toFixed(1) } };
      render();
      return;
    }

    state.parsing = true;
    els.dzBusy.hidden = false;
    els.dropzone.setAttribute('aria-busy', 'true');
    els.analyzeBtn.disabled = true;

    readFileBase64(file).then(function (base64) {
      return fetch('/api/parse?lang=' + encodeURIComponent(state.lang), {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ fileName: file.name, contentBase64: base64 })
      }).then(function (resp) {
        return readJson(resp).then(function (data) { return { resp: resp, data: data, base64: base64 }; });
      });
    }).then(function (out) {
      var resp = out.resp;
      var data = out.data;
      if (!data) { state.parseAlert = { key: 'err.badJson' }; return; }
      if (!resp.ok || data.ok !== true) {
        state.parseAlert = { error: data.error || { code: 'http.' + resp.status, zh: t('err.http', { status: resp.status }), en: t('err.http', { status: resp.status }) } };
        return;
      }
      state.file = { name: file.name, size: file.size, base64: out.base64 };
      initFromParsed(data);
      state.parseAlert = null;
    }).catch(function (e) {
      if (e && e.isFileRead) state.parseAlert = { key: 'err.read' };
      else state.parseAlert = { key: 'err.network' };
      state.parsed = null;
      state.file = null;
    }).then(function () {
      state.parsing = false;
      els.dzBusy.hidden = true;
      els.dropzone.removeAttribute('aria-busy');
      render();
    });
  }

  function onTypeChange() {
    if (!state.parsed) return;
    state.testType = els.typeSelect.value;
    clearResult();
    updateTypeUI();
    renderNeed();
  }

  function onMapChange(e) {
    var sel = e.target;
    if (!sel || !sel.getAttribute) return;
    var i = parseInt(sel.getAttribute('data-idx'), 10);
    if (isNaN(i) || !state.columns[i]) return;
    var col = state.columns[i];
    if (sel.classList.contains('col-role')) {
      clearResult();
      applyRole(state.columns, col, sel.value);
      renderDetection();
      renderNeed();
    } else if (sel.classList.contains('col-unit')) {
      col.unit = sel.value;
      col.unitFromDefault = false;
      clearResult();
      renderDetection();
      refreshNeedState();
    }
  }

  function onNeedInput(e) {
    var el = e.target;
    if (!el || !el.classList || !el.classList.contains('need-value')) return;
    var f = el.getAttribute('data-field');
    if (!state.fields[f]) return;
    state.fields[f].text = el.value;
    clearResult();
    refreshNeedState();
  }

  function onNeedChange(e) {
    var el = e.target;
    if (!el || !el.classList) return;
    if (el.classList.contains('need-unit')) {
      var f = el.getAttribute('data-field');
      if (!state.fields[f]) return;
      state.fields[f].unit = el.value;
      clearResult();
      refreshNeedState();
    } else if (el.classList.contains('need-col-pick')) {
      var role = el.getAttribute('data-colrole');
      var idx = parseInt(el.value, 10);
      if (isNaN(idx) || !state.columns[idx]) return;
      clearResult();
      applyRole(state.columns, state.columns[idx], role);
      renderDetection();
      renderNeed();
    }
  }

  function runAnalyze() {
    if (!state.parsed || state.parsing) return;
    var st = readState();
    var res = computeMissing(st);
    if (!res.ok) {
      state.analyzeAlert = { key: 'err.missing' };
      renderAnalyzeAlert();
      return;
    }
    els.analyzeBtn.disabled = true;
    els.analyzeBtn.textContent = t('btn.calculating');
    state.analyzeAlert = null;
    renderAnalyzeAlert();
    fetch('/api/analyze?lang=' + encodeURIComponent(state.lang), {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify(buildAnalyzeRequest(st, res))
    }).then(function (resp) {
      return readJson(resp).then(function (data) { return { resp: resp, data: data }; });
    }).then(function (out) {
      var resp = out.resp;
      var data = out.data;
      if (!data) { state.analyzeAlert = { key: 'err.badJson' }; state.result = null; return; }
      if (!resp.ok || data.ok !== true) {
        state.analyzeAlert = { error: data.error || { code: 'http.' + resp.status, zh: t('err.http', { status: resp.status }), en: t('err.http', { status: resp.status }) } };
        state.result = null;
        return;
      }
      state.result = data;
      state.analyzeAlert = null;
    }).catch(function () {
      state.analyzeAlert = { key: 'err.network' };
      state.result = null;
    }).then(function () {
      els.analyzeBtn.textContent = t('btn.analyze');
      refreshNeedState();
      renderAnalyzeAlert();
      renderResult();
    });
  }

  // ------------------------------------------------------------------
  // wiring
  // ------------------------------------------------------------------
  function init() {
    els = {
      langBtn: $('langBtn'),
      dropzone: $('dropzone'),
      dzBusy: $('dzBusy'),
      fileInput: $('fileInput'),
      fileChip: $('fileChip'),
      fileName: $('fileName'),
      fileSize: $('fileSize'),
      rechooseBtn: $('rechooseBtn'),
      alert: $('alert'),
      detectCard: $('detectCard'),
      fileMeta: $('fileMeta'),
      typeSelect: $('typeSelect'),
      typeNote: $('typeNote'),
      typeWarn: $('typeWarn'),
      sampleInput: $('sampleInput'),
      sampleNote: $('sampleNote'),
      foundList: $('foundList'),
      hintsBlock: $('hintsBlock'),
      hintsList: $('hintsList'),
      warnBlock: $('warnBlock'),
      warnList: $('warnList'),
      mapBody: $('mapBody'),
      previewBox: $('previewBox'),
      previewSummary: $('previewSummary'),
      previewTable: $('previewTable'),
      needCard: $('needCard'),
      needBody: $('needBody'),
      analyzeBtn: $('analyzeBtn'),
      analyzeAlert: $('analyzeAlert'),
      resultCard: $('resultCard'),
      resultBody: $('resultBody')
    };
    state.lang = loadLang();

    els.langBtn.addEventListener('click', onLangClick);
    els.dropzone.addEventListener('click', function () {
      if (!state.parsing) els.fileInput.click();
    });
    els.dropzone.addEventListener('keydown', function (e) {
      if ((e.key === 'Enter' || e.key === ' ') && !state.parsing) {
        e.preventDefault();
        els.fileInput.click();
      }
    });
    els.fileInput.addEventListener('change', function () {
      var f = els.fileInput.files && els.fileInput.files[0];
      els.fileInput.value = '';
      if (f) handleFile(f);
    });
    ['dragenter', 'dragover'].forEach(function (ev) {
      els.dropzone.addEventListener(ev, function (e) {
        e.preventDefault();
        e.stopPropagation();
        if (!state.parsing) els.dropzone.classList.add('dragover');
      });
    });
    els.dropzone.addEventListener('dragleave', function (e) {
      e.preventDefault();
      els.dropzone.classList.remove('dragover');
    });
    els.dropzone.addEventListener('drop', function (e) {
      e.preventDefault();
      e.stopPropagation();
      els.dropzone.classList.remove('dragover');
      if (state.parsing) return;
      var f = e.dataTransfer && e.dataTransfer.files && e.dataTransfer.files[0];
      if (f) handleFile(f);
    });
    window.addEventListener('dragover', function (e) { e.preventDefault(); });
    window.addEventListener('drop', function (e) { e.preventDefault(); });
    els.rechooseBtn.addEventListener('click', function () {
      if (!state.parsing) els.fileInput.click();
    });
    els.typeSelect.addEventListener('change', onTypeChange);
    els.sampleInput.addEventListener('input', function () { state.sampleName = els.sampleInput.value; });
    els.mapBody.addEventListener('change', onMapChange);
    els.needBody.addEventListener('input', onNeedInput);
    els.needBody.addEventListener('change', onNeedChange);
    els.analyzeBtn.addEventListener('click', runAnalyze);

    render();
  }

  // expose pure helpers to tests (node) and for debugging in the browser console
  var API = {
    I18N: I18N,
    ROLE_UNITS: ROLE_UNITS,
    ROLE_DEFAULT_UNIT: ROLE_DEFAULT_UNIT,
    ROLE_ORDER: ROLE_ORDER,
    computeMissing: computeMissing,
    buildAnalyzeRequest: buildAnalyzeRequest,
    normalizeColumns: normalizeColumns,
    applyRole: applyRole,
    readField: readField,
    parseNum: parseNum,
    fmtNum: fmtNum,
    roleMap: roleMap,
    unitAllowed: unitAllowed,
    setLangForTest: function (l) { state.lang = l; },
    setStateForTest: function (patch) { for (var k in patch) if (Object.prototype.hasOwnProperty.call(patch, k)) state[k] = patch[k]; }
  };
  if (typeof window !== 'undefined') window.EDS = API;
  if (typeof module !== 'undefined' && module.exports) module.exports = API;

  if (typeof document !== 'undefined') {
    if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', init);
    else init();
  }
})();
