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

  var DEFAULT_OPTIONS = {
    system: 'three-electrode',
    massBasis: 'single-electrode',
    deltaV: 'exclude-ir-drop',
    gcdMethod: 'full-average',
    energy: 'integral',
    efficiency: 'both',
    cycleMode: 'last',
    cycleIndex: 1,
    basis: 'material'
  };
  var OPTION_DEFS = [
    { key: 'system', values: ['three-electrode', 'two-electrode'] },
    { key: 'massBasis', values: ['single-electrode', 'total-mass'] },
    { key: 'deltaV', values: ['exclude-ir-drop', 'no-ir-drop', 'half-window'] },
    { key: 'gcdMethod', values: ['full-average', 'slope-half-window'] },
    { key: 'energy', values: ['integral', 'half-c-dv2'] },
    { key: 'efficiency', values: ['both', 'coulomb', 'energy'] },
    { key: 'cycleMode', values: ['last', 'specified', 'all'] },
    { key: 'cycleIndex', type: 'number' },
    { key: 'basis', values: ['material', 'device'] }
  ];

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
      'need.invalidCycle': '必须填入不小于 1 的整数',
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
      'result.tCharge': '充电时长 t_充',
      'result.tDischarge': '放电时长 t_放',
      'result.chargeIn': '充入容量 Q_充',
      'result.chargeOut': '放出容量 Q_放',
      'result.cycles.title': '各循环明细（共 {n} 圈）',
      'result.cycles.more': '仅显示前 {n} 圈；完整数据请在后续导出功能中获取。',
      'result.col.index': '圈号',
      'result.col.etaCoulomb': '库伦效率 η_c (%)',
      'result.col.etaEnergy': '能量效率 η_E (%)',

      'chart.gcd.vt': '电压–时间曲线（V–t）',
      'chart.gcd.it': '电流–时间曲线（I–t）',
      'chart.cv.iv': '电流–电压曲线（I–V）',
      'chart.cv.vt': '电压–时间曲线（V–t）',
      'chart.x.t': '时间 (s)',
      'chart.x.v': '电压 (V)',
      'chart.y.v': '电压 (V)',
      'chart.y.i': '电流 (A)',
      'chart.empty': '有效数据点不足，无法绘制曲线',

      'options.title': '口径面板',
      'options.col.opt': '口径',
      'options.col.value': '取值',
      'options.col.state': '状态',
      'options.note': '默认值即规范口径；改动任一项会立即按新口径重新计算。',
      'option.default': '默认',
      'option.nondefault': '非默认',
      'option.allDefault': '本次计算全部使用默认口径。',
      'option.currentNonDefault': '当前所选的非默认口径：{list}',
      'option.sep': '；',
      'opt.system.label': '电极体系',
      'opt.system.three-electrode': '三电极（单电极）',
      'opt.system.two-electrode': '两电极（器件）',
      'opt.massBasis.label': '质量口径',
      'opt.massBasis.single-electrode': '单电极活性物质质量 m_e',
      'opt.massBasis.total-mass': '两电极总质量 m_total',
      'opt.deltaV.label': '电压窗口 ΔV（GCD）',
      'opt.deltaV.exclude-ir-drop': '放电段扣除 IR drop',
      'opt.deltaV.no-ir-drop': '首尾点压降，不扣 IR drop',
      'opt.deltaV.half-window': '半窗口（EDLC 线性近似）',
      'opt.gcdMethod.label': 'GCD 电容算法',
      'opt.gcdMethod.full-average': '全程平均 I·Δt/ΔV',
      'opt.gcdMethod.slope-half-window': '半窗斜率',
      'opt.energy.label': '能量算法',
      'opt.energy.integral': '∫V·I dt 积分',
      'opt.energy.half-c-dv2': '½·C·ΔV²（线性 EDLC）',
      'opt.efficiency.label': '效率显示',
      'opt.efficiency.both': '库伦效率 + 能量效率',
      'opt.efficiency.coulomb': '仅库伦效率 η_c',
      'opt.efficiency.energy': '仅能量效率 η_E',
      'opt.cycleMode.label': '多圈处理（GCD）',
      'opt.cycleMode.last': '末圈',
      'opt.cycleMode.specified': '指定圈',
      'opt.cycleMode.all': '全部圈',
      'opt.cycleIndex.label': '指定循环号（GCD）',
      'opt.basis.label': '归一化基准',
      'opt.basis.material': '材料级（按活性物质质量）',
      'opt.basis.device': '器件级',

      'method.title': '方法学说明',
      'method.copy': '复制方法学说明',
      'method.copied': '已复制',
      'method.copyFail': '复制失败，请手动选择文本',

      'export.title': '导出结果',
      'export.html': '导出 HTML 报告',
      'export.csv': '导出 CSV',
      'export.done': '已下载 {name}',
      'batch.title': '5 · 批量导出',
      'batch.hint': '一次选择多个 GCD / CV 文件（最多 50 个），按自动识别与默认口径计算，打包为 ZIP：每个文件一份 REPORT.html 与 result.csv，另附 summary.csv。',
      'batch.choose': '选择多个文件',
      'batch.zip': '打包下载 ZIP',
      'batch.zipDone': '已打包 {n} 个文件',
      'batch.selected': '已选择 {n} 个文件',
      'batch.tooMany': '单次批量最多 50 个文件，当前选择了 {n} 个',
      'batch.invalid': '以下文件不符合要求（仅支持 .csv/.tsv/.txt/.dat，且不超过 20 MB）：{names}',
      'batch.noFiles': '请先选择要打包的文件',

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
      'need.invalidCycle': 'must be an integer of at least 1',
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
      'result.tCharge': 'Charge time t_charge',
      'result.tDischarge': 'Discharge time t_discharge',
      'result.chargeIn': 'Charge capacity Q_in',
      'result.chargeOut': 'Discharge capacity Q_out',
      'result.cycles.title': 'Per-cycle details ({n} cycles)',
      'result.cycles.more': 'Showing the first {n} cycles only; use export for the full data.',
      'result.col.index': 'Cycle',
      'result.col.etaCoulomb': 'Coulombic efficiency η_c (%)',
      'result.col.etaEnergy': 'Energy efficiency η_E (%)',

      'chart.gcd.vt': 'Voltage–time curve (V–t)',
      'chart.gcd.it': 'Current–time curve (I–t)',
      'chart.cv.iv': 'Current–voltage curve (I–V)',
      'chart.cv.vt': 'Voltage–time curve (V–t)',
      'chart.x.t': 'Time (s)',
      'chart.x.v': 'Voltage (V)',
      'chart.y.v': 'Voltage (V)',
      'chart.y.i': 'Current (A)',
      'chart.empty': 'Not enough valid data points to draw the curve',

      'options.title': 'Calculation options',
      'options.col.opt': 'Option',
      'options.col.value': 'Value',
      'options.col.state': 'Status',
      'options.note': 'Defaults follow the protocol; changing any option recalculates immediately.',
      'option.default': 'default',
      'option.nondefault': 'non-default',
      'option.allDefault': 'All settings are at their default values for this run.',
      'option.currentNonDefault': 'Selected non-default options: {list}',
      'option.sep': '; ',
      'opt.system.label': 'Electrode system',
      'opt.system.three-electrode': 'three-electrode (single electrode)',
      'opt.system.two-electrode': 'two-electrode (device)',
      'opt.massBasis.label': 'Mass basis',
      'opt.massBasis.single-electrode': 'single-electrode active mass m_e',
      'opt.massBasis.total-mass': 'total mass of both electrodes m_total',
      'opt.deltaV.label': 'Voltage window ΔV (GCD)',
      'opt.deltaV.exclude-ir-drop': 'discharge segment, IR drop excluded',
      'opt.deltaV.no-ir-drop': 'first-to-last drop, no IR-drop correction',
      'opt.deltaV.half-window': 'half window (linear EDLC approximation)',
      'opt.gcdMethod.label': 'GCD capacitance method',
      'opt.gcdMethod.full-average': 'full-segment average I·Δt/ΔV',
      'opt.gcdMethod.slope-half-window': 'half-window slope',
      'opt.energy.label': 'Energy method',
      'opt.energy.integral': 'integral ∫V·I dt',
      'opt.energy.half-c-dv2': '½·C·ΔV² (linear EDLC)',
      'opt.efficiency.label': 'Efficiency shown',
      'opt.efficiency.both': 'Coulombic + energy',
      'opt.efficiency.coulomb': 'Coulombic η_c only',
      'opt.efficiency.energy': 'Energy η_E only',
      'opt.cycleMode.label': 'Multi-cycle handling (GCD)',
      'opt.cycleMode.last': 'last cycle',
      'opt.cycleMode.specified': 'specified cycle',
      'opt.cycleMode.all': 'all cycles',
      'opt.cycleIndex.label': 'Cycle number (GCD)',
      'opt.basis.label': 'Normalization basis',
      'opt.basis.material': 'material level (per active mass)',
      'opt.basis.device': 'device level',

      'method.title': 'Methods text',
      'method.copy': 'Copy methods text',
      'method.copied': 'Copied',
      'method.copyFail': 'Copy failed — select the text manually',

      'export.title': 'Export results',
      'export.html': 'Export HTML report',
      'export.csv': 'Export CSV',
      'export.done': 'Downloaded {name}',
      'batch.title': '5 · Batch export',
      'batch.hint': 'Select several GCD / CV files (up to 50). Each is analyzed with detected parameters and default options and packed into a ZIP with one REPORT.html and result.csv per file plus summary.csv.',
      'batch.choose': 'Choose multiple files',
      'batch.zip': 'Download ZIP',
      'batch.zipDone': 'Packed {n} files',
      'batch.selected': '{n} files selected',
      'batch.tooMany': 'At most 50 files per batch; {n} selected',
      'batch.invalid': 'These files are not accepted (only .csv/.tsv/.txt/.dat up to 20 MB): {names}',
      'batch.noFiles': 'Choose files to pack first',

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
    options: null,
    parsing: false,
    parseAlert: null,
    analyzeAlert: null,
    exportBusy: false,
    exportMsg: null,
    batchFiles: [],
    batchBusy: false,
    batchAlert: null,
    batchStatus: null
  };
  var analyzeSeq = 0; // last-request-wins token for /api/analyze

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
      invalid: { mass: false, current: false, scanRate: false },
      cycleIndex: false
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
        (det.currentDensityAperG && det.currentDensityAperG.found) ||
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
    if (st.options && st.options.cycleMode === 'specified') {
      var ci = st.options.cycleIndex;
      res.cycleIndex = !(typeof ci === 'number' && isFinite(ci) && Math.floor(ci) === ci && ci >= 1);
      if (res.cycleIndex) res.ok = false;
    }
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
    if (st.options) {
      req.options = {};
      for (var ok in DEFAULT_OPTIONS) {
        req.options[ok] = st.options[ok] !== undefined ? st.options[ok] : DEFAULT_OPTIONS[ok];
      }
      var ci = req.options.cycleIndex;
      if (!(typeof ci === 'number' && isFinite(ci) && Math.floor(ci) === ci && ci >= 1)) delete req.options.cycleIndex;
    }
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
      fields: state.fields,
      options: state.options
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
    analyzeSeq++;
    state.result = null;
    state.options = null;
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
    renderBatch();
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

  // ------------------------------------------------------------------
  // D8: charts (hand-written SVG), options panel, methods text
  // ------------------------------------------------------------------
  function niceTicks(min, max, count) {
    count = count || 5;
    if (!isFinite(min) || !isFinite(max)) return null;
    if (min > max) { var swap = min; min = max; max = swap; }
    if (min === max) {
      var pad = Math.abs(min) > 1e-12 ? Math.abs(min) * 0.1 : 1;
      min -= pad; max += pad;
    }
    var raw = (max - min) / count;
    var mag = Math.pow(10, Math.floor(Math.log(raw) / Math.LN10));
    var norm = raw / mag;
    var mult = norm <= 1 ? 1 : (norm <= 2 ? 2 : (norm <= 5 ? 5 : 10));
    var step = mag * mult;
    var lo = Math.floor(min / step + 1e-9) * step;
    var hi = Math.ceil(max / step - 1e-9) * step;
    var n = Math.round((hi - lo) / step);
    if (!(n >= 1) || n > 40) return null;
    var ticks = [];
    for (var i = 0; i <= n; i++) ticks.push(lo + i * step);
    return { min: lo, max: hi, step: step, ticks: ticks };
  }

  function fmtTick(v, step) {
    if (Math.abs(v) <= Math.abs(step) * 1e-9) return '0';
    var dec = Math.min(10, Math.max(0, 1 - Math.floor(Math.log(Math.abs(step)) / Math.LN10)));
    var s = v.toFixed(dec);
    if (s.indexOf('.') >= 0) s = s.replace(/0+$/, '').replace(/\.$/, '');
    if (s === '-0') s = '0';
    return s;
  }

  /**
   * Build one line-chart figure as an HTML string (pure; no DOM needed).
   * Returns '' when fewer than 2 finite points are available.
   */
  function svgLineChart(spec) {
    var w = spec.width || 640;
    var h = spec.height || 320;
    var m = { l: 64, r: 16, t: 14, b: 44 };
    var pw = w - m.l - m.r;
    var ph = h - m.t - m.b;
    var rawX = spec.xs || [], rawY = spec.ys || [];
    var n = Math.min(rawX.length, rawY.length);
    var xs = [], ys = [];
    for (var i = 0; i < n; i++) {
      if (rawX[i] === null || rawY[i] === null || rawX[i] === '' || rawY[i] === '') continue;
      var xv = Number(rawX[i]), yv = Number(rawY[i]);
      if (!isFinite(xv) || !isFinite(yv)) continue;
      xs.push(xv); ys.push(yv);
    }
    if (xs.length < 2) return '';
    var xmin = xs[0], xmax = xs[0], ymin = ys[0], ymax = ys[0];
    for (var j = 1; j < xs.length; j++) {
      if (xs[j] < xmin) xmin = xs[j];
      if (xs[j] > xmax) xmax = xs[j];
      if (ys[j] < ymin) ymin = ys[j];
      if (ys[j] > ymax) ymax = ys[j];
    }
    var xt = niceTicks(xmin, xmax, 6) || niceTicks(xmin, xmax, 4);
    var yt = niceTicks(ymin, ymax, 5) || niceTicks(ymin, ymax, 4);
    if (!xt || !yt) return '';
    var sx = function (v) { return m.l + (v - xt.min) / (xt.max - xt.min) * pw; };
    var sy = function (v) { return m.t + ph - (v - yt.min) / (yt.max - yt.min) * ph; };

    var out = '';
    var k;
    for (k = 0; k < yt.ticks.length; k++) {
      var gy = sy(yt.ticks[k]);
      out += '<line x1="' + m.l + '" y1="' + gy.toFixed(1) + '" x2="' + (m.l + pw) + '" y2="' + gy.toFixed(1) + '" stroke="#e6ebf1" stroke-width="1"></line>';
      out += '<line x1="' + (m.l - 4) + '" y1="' + gy.toFixed(1) + '" x2="' + m.l + '" y2="' + gy.toFixed(1) + '" stroke="#94a3b8" stroke-width="1"></line>';
      out += '<text x="' + (m.l - 8) + '" y="' + (gy + 4).toFixed(1) + '" text-anchor="end" font-size="11" fill="#64748b">' + esc(fmtTick(yt.ticks[k], yt.step)) + '</text>';
    }
    for (k = 0; k < xt.ticks.length; k++) {
      var gx = sx(xt.ticks[k]);
      out += '<line x1="' + gx.toFixed(1) + '" y1="' + m.t + '" x2="' + gx.toFixed(1) + '" y2="' + (m.t + ph) + '" stroke="#f0f3f7" stroke-width="1"></line>';
      out += '<line x1="' + gx.toFixed(1) + '" y1="' + (m.t + ph) + '" x2="' + gx.toFixed(1) + '" y2="' + (m.t + ph + 4) + '" stroke="#94a3b8" stroke-width="1"></line>';
      out += '<text x="' + gx.toFixed(1) + '" y="' + (m.t + ph + 17) + '" text-anchor="middle" font-size="11" fill="#64748b">' + esc(fmtTick(xt.ticks[k], xt.step)) + '</text>';
    }
    out += '<line x1="' + m.l + '" y1="' + m.t + '" x2="' + m.l + '" y2="' + (m.t + ph) + '" stroke="#94a3b8" stroke-width="1"></line>';
    out += '<line x1="' + m.l + '" y1="' + (m.t + ph) + '" x2="' + (m.l + pw) + '" y2="' + (m.t + ph) + '" stroke="#94a3b8" stroke-width="1"></line>';

    // decimate very long series for rendering (<= 600 points, endpoints kept)
    var maxPts = 600;
    var idxs = [];
    if (xs.length <= maxPts) {
      for (j = 0; j < xs.length; j++) idxs.push(j);
    } else {
      var stepIdx = (xs.length - 1) / (maxPts - 1);
      for (j = 0; j < maxPts; j++) idxs.push(Math.round(j * stepIdx));
    }
    var d = '';
    for (k = 0; k < idxs.length; k++) {
      var jj = idxs[k];
      d += (k === 0 ? 'M' : ' L') + sx(xs[jj]).toFixed(1) + ' ' + sy(ys[jj]).toFixed(1);
    }
    out += '<path d="' + d + '" fill="none" stroke="#0f766e" stroke-width="2" stroke-linejoin="round" stroke-linecap="round"></path>';

    if (spec.xLabel) out += '<text x="' + (m.l + pw / 2).toFixed(1) + '" y="' + (h - 8) + '" text-anchor="middle" font-size="12" fill="#475569">' + esc(spec.xLabel) + '</text>';
    if (spec.yLabel) out += '<text transform="rotate(-90 16 ' + (m.t + ph / 2).toFixed(1) + ')" x="16" y="' + (m.t + ph / 2).toFixed(1) + '" text-anchor="middle" font-size="12" fill="#475569">' + esc(spec.yLabel) + '</text>';

    return '<figure class="chart"><figcaption class="chart-title">' + esc(spec.title || '') + '</figcaption>' +
      '<svg viewBox="0 0 ' + w + ' ' + h + '" role="img" aria-label="' + esc(spec.title || '') + '" preserveAspectRatio="xMidYMid meet">' + out + '</svg></figure>';
  }

  function chartOrEmpty(title, xLabel, yLabel, xs, ys) {
    var svg = svgLineChart({ title: title, xLabel: xLabel, yLabel: yLabel, xs: xs, ys: ys });
    if (svg) return svg;
    return '<figure class="chart chart-empty"><figcaption class="chart-title">' + esc(title) + '</figcaption>' +
      '<p class="muted">' + esc(t('chart.empty')) + '</p></figure>';
  }

  function finiteCount(arr) {
    var n = 0;
    if (!arr) return 0;
    for (var i = 0; i < arr.length; i++) {
      if (typeof arr[i] === 'number' && isFinite(arr[i])) n++;
    }
    return n;
  }

  // Optional I-t chart (constant-current GCD carries no current column): skip it
  // instead of showing an "insufficient data" placeholder.
  function buildCharts(d) {
    var s = d.series || {};
    var list = [];
    if (d.testType === 'GCD') {
      list.push(chartOrEmpty(t('chart.gcd.vt'), t('chart.x.t'), t('chart.y.v'), s.t, s.v));
      if (finiteCount(s.i) >= 2) list.push(chartOrEmpty(t('chart.gcd.it'), t('chart.x.t'), t('chart.y.i'), s.t, s.i));
    } else if (d.testType === 'CV') {
      list.push(chartOrEmpty(t('chart.cv.iv'), t('chart.x.v'), t('chart.y.i'), s.v, s.i));
      list.push(chartOrEmpty(t('chart.cv.vt'), t('chart.x.t'), t('chart.y.v'), s.t, s.v));
    }
    return list;
  }

  function normalizeOptions(o) {
    var out = {};
    for (var k in DEFAULT_OPTIONS) {
      if (!Object.prototype.hasOwnProperty.call(DEFAULT_OPTIONS, k)) continue;
      var dv = DEFAULT_OPTIONS[k];
      if (o && Object.prototype.hasOwnProperty.call(o, k) && o[k] !== undefined && o[k] !== null) {
        if (typeof dv === 'number') {
          var n = Number(o[k]);
          out[k] = isFinite(n) ? n : dv;
        } else {
          out[k] = String(o[k]);
        }
      } else {
        out[k] = dv;
      }
    }
    return out;
  }

  function currentOptions() {
    if (!state.options) {
      state.options = normalizeOptions(state.result && state.result.options);
    }
    return state.options;
  }

  function nonDefaultText(d) {
    if (!d || !d.nonDefault) return '';
    if (typeof d.nonDefault === 'string') return d.nonDefault;
    if (state.lang === 'en') return d.nonDefault.en || d.nonDefault.zh || '';
    return d.nonDefault.zh || d.nonDefault.en || '';
  }

  function optionChoiceText(def, val) {
    if (def.type === 'number') return String(val);
    return t('opt.' + def.key + '.' + val);
  }

  /** Local summary used while no server result is on screen (e.g. after a failed re-run). */
  function localNonDefaultText(o) {
    var parts = [];
    OPTION_DEFS.forEach(function (def) {
      if (def.key === 'cycleIndex' && o.cycleMode !== 'specified') return;
      var val = o[def.key] !== undefined ? o[def.key] : DEFAULT_OPTIONS[def.key];
      if (String(val) !== String(DEFAULT_OPTIONS[def.key])) {
        parts.push(t('opt.' + def.key + '.label') + '=' + optionChoiceText(def, val));
      }
    });
    if (!parts.length) return '';
    return t('option.currentNonDefault', { list: parts.join(t('option.sep')) });
  }

  function renderOptionsPanel() {
    var d = state.result;
    if (!els.optionsPanel) return;
    if (!d && !state.options) {
      els.optionsPanel.hidden = true;
      return;
    }
    els.optionsPanel.hidden = false;
    var o = currentOptions();
    var inv = computeMissing(readState()).cycleIndex;
    var rows = '';
    OPTION_DEFS.forEach(function (def) {
      if (def.key === 'cycleIndex' && o.cycleMode !== 'specified') return;
      var val = o[def.key] !== undefined ? o[def.key] : DEFAULT_OPTIONS[def.key];
      var label = t('opt.' + def.key + '.label');
      var control;
      if (def.type === 'number') {
        control = '<input type="number" min="1" step="1" class="opt-number" data-opt="' + def.key + '" value="' + esc(val) + '" aria-label="' + esc(label) + '">' +
          '<span class="need-error opt-error"' + (inv ? '' : ' hidden') + '>' + esc(t('need.invalidCycle')) + '</span>';
      } else {
        control = '<select class="opt-select" data-opt="' + def.key + '" aria-label="' + esc(label) + '">' +
          def.values.map(function (v) {
            return '<option value="' + esc(v) + '"' + (String(v) === String(val) ? ' selected' : '') + '>' +
              esc(t('opt.' + def.key + '.' + v)) + '</option>';
          }).join('') + '</select>';
      }
      var isNonDefault = String(val) !== String(DEFAULT_OPTIONS[def.key]);
      var badge = isNonDefault
        ? '<span class="opt-badge">' + esc(t('option.nondefault')) + '</span>'
        : '<span class="opt-default">' + esc(t('option.default')) + '</span>';
      rows += '<tr data-optrow="' + def.key + '"' + (def.key === 'cycleIndex' && inv ? ' class="opt-invalid"' : '') + '>' +
        '<td>' + esc(label) + '</td>' +
        '<td>' + control + '</td>' +
        '<td>' + badge + '</td></tr>';
    });
    els.optionsBody.innerHTML = rows;
    var nd = nonDefaultText(d) || localNonDefaultText(o);
    els.optionsSummary.textContent = nd || t('option.allDefault');
    els.optionsSummary.classList.toggle('amber', !!nd);
  }

  function renderMethodPanel() {
    var d = state.result;
    if (!d || !d.method || !els.methodPanel) {
      if (els.methodPanel) els.methodPanel.hidden = true;
      return;
    }
    var text = state.lang === 'en'
      ? (d.method.en || d.method.zh || '')
      : (d.method.zh || d.method.en || '');
    els.methodPanel.hidden = false;
    els.methodText.textContent = text;
    els.copyMethodBtn.textContent = t('method.copy');
  }

  function updateCycleIndexError() {
    var inv = computeMissing(readState()).cycleIndex;
    if (!els.optionsBody) return;
    var row = els.optionsBody.querySelector('tr[data-optrow="cycleIndex"]');
    if (!row) return;
    row.classList.toggle('opt-invalid', !!inv);
    var err = row.querySelector('.opt-error');
    if (err) err.hidden = !inv;
  }

  function metric(label, value, unit) {
    return '<div class="metric"><div class="m-label">' + esc(label) + '</div>' +
      '<div class="m-value">' + esc(value) +
      (unit ? '<span class="m-unit">' + esc(unit) + '</span>' : '') + '</div></div>';
  }

  function pct(v) {
    return v === null || v === undefined ? null : v * 100;
  }

  function buildCyclesHtml(d, twoElectrode) {
    var cycles = d.result && d.result.cycles;
    if (d.testType !== 'GCD' || !cycles || !cycles.length) return '';
    var cols = [
      { label: t('result.col.index'), get: function (c) { return c.index; }, unit: '' },
      { label: t('result.capacitance'), get: function (c) { return fmtNum(c.capacitance); }, unit: 'F/g' }
    ];
    if (twoElectrode) cols.push({ label: t('result.capacitanceTotal'), get: function (c) { return fmtNum(c.capacitanceTotal); }, unit: 'F/g' });
    cols.push({ label: t('result.col.etaCoulomb'), get: function (c) { return fmtNum(pct(c.etaCoulomb)); }, unit: '' });
    cols.push({ label: t('result.col.etaEnergy'), get: function (c) { return fmtNum(pct(c.etaEnergy)); }, unit: '' });
    cols.push({ label: t('result.totalEnergy'), get: function (c) { return fmtNum(c.energy); }, unit: 'Wh/kg' });
    cols.push({ label: t('result.totalPower'), get: function (c) { return fmtNum(c.power); }, unit: 'W/kg' });
    cols.push({ label: t('result.irDrop'), get: function (c) { return fmtNum(c.irDrop); }, unit: 'V' });
    cols.push({ label: t('result.deltaV'), get: function (c) { return fmtNum(c.deltaV); }, unit: 'V' });
    cols.push({ label: t('result.tCharge'), get: function (c) { return fmtNum(c.tCharge); }, unit: 's' });
    cols.push({ label: t('result.tDischarge'), get: function (c) { return fmtNum(c.tDischarge); }, unit: 's' });
    var curIdx = d.result.main && d.result.main.index;
    var shown = cycles.slice(0, 200);
    var head = cols.map(function (c) {
      return '<th>' + esc(c.label) + (c.unit ? ' (' + esc(c.unit) + ')' : '') + '</th>';
    }).join('');
    var body = shown.map(function (cy) {
      var tds = cols.map(function (c) {
        return '<td>' + esc(c.get(cy)) + '</td>';
      }).join('');
      return '<tr' + (cy.index === curIdx ? ' class="cycle-current"' : '') + '>' + tds + '</tr>';
    }).join('');
    var more = cycles.length > shown.length
      ? '<p class="field-note">' + esc(t('result.cycles.more', { n: shown.length })) + '</p>' : '';
    return '<details class="cycles-box" id="cyclesBox"' + (cycles.length > 1 ? ' open' : '') + '>' +
      '<summary>' + esc(t('result.cycles.title', { n: cycles.length })) + '</summary>' +
      '<div class="table-wrap cycles-wrap"><table class="cycle-table"><thead><tr>' + head + '</tr></thead>' +
      '<tbody>' + body + '</tbody></table></div>' + more + '</details>';
  }

  // ------------------------------------------------------------------
  // D9: export (HTML report / CSV / batch ZIP)
  // ------------------------------------------------------------------
  function triggerDownload(blob, filename) {
    var url = URL.createObjectURL(blob);
    var a = document.createElement('a');
    a.href = url;
    a.download = filename;
    document.body.appendChild(a);
    a.click();
    document.body.removeChild(a);
    setTimeout(function () { URL.revokeObjectURL(url); }, 1000);
  }

  function fileNameFromDisposition(resp, fallback) {
    var cd = (resp.headers && resp.headers.get && resp.headers.get('Content-Disposition')) || '';
    var m = /filename="?([^";]+)"?/.exec(cd);
    return m ? m[1] : fallback;
  }

  function renderExportPanel() {
    if (!els.exportPanel) return;
    var has = !!state.result;
    els.exportPanel.hidden = !has;
    if (els.exportHtmlBtn) els.exportHtmlBtn.disabled = state.exportBusy || !has;
    if (els.exportCsvBtn) els.exportCsvBtn.disabled = state.exportBusy || !has;
    if (els.exportStatus) els.exportStatus.textContent = state.exportMsg ? alertText(state.exportMsg) : '';
  }

  function exportReport(format) {
    if (!state.result || state.exportBusy) return;
    var st = readState();
    var res = computeMissing(st);
    if (!res.ok) {
      state.exportMsg = { key: 'err.missing' };
      renderExportPanel();
      return;
    }
    var req = buildAnalyzeRequest(st, res);
    req.format = format;
    req.lang = state.lang;
    state.exportBusy = true;
    state.exportMsg = null;
    renderExportPanel();
    fetch('/api/report?lang=' + encodeURIComponent(state.lang), {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify(req)
    }).then(function (resp) {
      if (!resp.ok) {
        return readJson(resp).then(function (data) {
          throw { exportError: (data && data.error) || { code: 'http.' + resp.status, zh: t('err.http', { status: resp.status }), en: t('err.http', { status: resp.status }) } };
        });
      }
      var name = fileNameFromDisposition(resp, format === 'csv' ? 'result.csv' : 'REPORT.html');
      return resp.blob().then(function (blob) {
        triggerDownload(blob, name);
        state.exportMsg = { key: 'export.done', params: { name: name } };
      });
    }).catch(function (e) {
      state.exportMsg = { error: (e && e.exportError) || { code: 'http.0', zh: t('err.network'), en: t('err.network') } };
    }).then(function () {
      state.exportBusy = false;
      renderExportPanel();
    });
  }

  function batchFileAcceptable(file) {
    var m = /\.([A-Za-z0-9]+)$/.exec(file.name || '');
    var ext = m ? m[1].toLowerCase() : '';
    if (ALLOWED_EXT.indexOf(ext) < 0) return false;
    if (!(file.size > 0) || file.size > MAX_FILE_BYTES) return false;
    return true;
  }

  function renderBatch() {
    if (!els.batchCard) return;
    if (els.batchChooseBtn) els.batchChooseBtn.disabled = state.batchBusy;
    if (els.batchZipBtn) els.batchZipBtn.disabled = state.batchBusy || state.batchFiles.length === 0;
    if (els.batchAlert) {
      els.batchAlert.hidden = !state.batchAlert;
      els.batchAlert.textContent = state.batchAlert ? alertText(state.batchAlert) : '';
    }
    if (els.batchStatus) els.batchStatus.textContent = state.batchStatus ? alertText(state.batchStatus) : '';
    if (els.batchList) {
      els.batchList.hidden = state.batchFiles.length === 0;
      els.batchList.innerHTML = state.batchFiles.map(function (f) {
        return '<li>' + esc(f.name) + ' <span class="file-size">' + esc(formatSize(f.size || 0)) + '</span></li>';
      }).join('');
    }
  }

  function onBatchChoose(files) {
    if (state.batchBusy) return;
    var list = [];
    for (var i = 0; i < files.length; i++) list.push(files[i]);
    if (!list.length) return;
    if (list.length > 50) {
      state.batchAlert = { key: 'batch.tooMany', params: { n: list.length } };
      state.batchStatus = null;
      renderBatch();
      return;
    }
    var good = [];
    var bad = [];
    for (var j = 0; j < list.length; j++) {
      if (batchFileAcceptable(list[j])) good.push(list[j]); else bad.push(list[j].name);
    }
    state.batchFiles = good;
    state.batchStatus = good.length ? { key: 'batch.selected', params: { n: good.length } } : null;
    state.batchAlert = bad.length ? { key: 'batch.invalid', params: { names: bad.join(', ') } } : null;
    renderBatch();
  }

  function runBatchZip() {
    if (state.batchBusy) return;
    if (!state.batchFiles.length) {
      state.batchAlert = { key: 'batch.noFiles' };
      renderBatch();
      return;
    }
    state.batchBusy = true;
    state.batchAlert = null;
    state.batchStatus = null;
    renderBatch();
    Promise.all(state.batchFiles.map(function (f) {
      return readFileBase64(f).then(function (b64) { return { fileName: f.name, contentBase64: b64 }; });
    })).then(function (entries) {
      return fetch('/api/batch?lang=' + encodeURIComponent(state.lang), {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ files: entries, lang: state.lang })
      }).then(function (resp) {
        if (!resp.ok) {
          return readJson(resp).then(function (data) {
            throw { exportError: (data && data.error) || { code: 'http.' + resp.status, zh: t('err.http', { status: resp.status }), en: t('err.http', { status: resp.status }) } };
          });
        }
        var name = fileNameFromDisposition(resp, 'eds-batch.zip');
        return resp.blob().then(function (blob) {
          triggerDownload(blob, name);
          state.batchStatus = { key: 'batch.zipDone', params: { n: entries.length } };
        });
      });
    }).catch(function (e) {
      if (e && e.isFileRead) state.batchAlert = { key: 'err.read' };
      else state.batchAlert = { error: (e && e.exportError) || { code: 'http.0', zh: t('err.network'), en: t('err.network') } };
    }).then(function () {
      state.batchBusy = false;
      renderBatch();
    });
  }

  function renderResult() {
    renderExportPanel();
    if (!state.result && !state.options) {
      els.resultCard.hidden = true;
      els.resultBody.innerHTML = '';
      renderOptionsPanel();
      renderMethodPanel();
      return;
    }
    els.resultCard.hidden = false;
    if (!state.result) {
      // No result on screen (e.g. the re-run failed) but keep the options panel
      // reachable so the user can fix the setting that caused the error.
      els.resultBody.innerHTML = '';
      renderOptionsPanel();
      renderMethodPanel();
      return;
    }
    var d = state.result;
    var meta = [];
    if (d.fileName) meta.push(d.fileName);
    if (d.sampleName) meta.push(t('param.sample') + ': ' + d.sampleName);
    var html = meta.length ? '<p class="result-meta">' + esc(meta.join(' · ')) + '</p>' : '';

    var nd = nonDefaultText(d);
    if (nd) html += '<div class="alert alert-warn result-banner" id="nonDefaultBanner">' + esc(nd) + '</div>';

    var charts = buildCharts(d);
    if (charts.length) html += '<div class="charts" id="resultCharts">' + charts.join('') + '</div>';

    var grid = [];
    var twoElectrode = !!(d.options && d.options.system === 'two-electrode');
    if (d.testType === 'GCD') {
      var m = (d.result && d.result.main) || {};
      grid.push(metric(t('result.cycle'), String(m.index != null ? m.index : '—'), ''));
      grid.push(metric(t('result.capacitance'), fmtNum(m.capacitance), 'F/g'));
      if (twoElectrode) grid.push(metric(t('result.capacitanceTotal'), fmtNum(m.capacitanceTotal), 'F/g'));
      grid.push(metric(t('result.totalEnergy'), fmtNum(m.energy), 'Wh/kg'));
      grid.push(metric(t('result.totalPower'), fmtNum(m.power), 'W/kg'));
      grid.push(metric(t('result.etaCoulomb'), fmtNum(pct(m.etaCoulomb)), '%'));
      grid.push(metric(t('result.etaEnergy'), fmtNum(pct(m.etaEnergy)), '%'));
      grid.push(metric(t('result.irDrop'), fmtNum(m.irDrop), 'V'));
      grid.push(metric(t('result.deltaV'), fmtNum(m.deltaV), 'V'));
      grid.push(metric(t('result.tCharge'), fmtNum(m.tCharge), 's'));
      grid.push(metric(t('result.tDischarge'), fmtNum(m.tDischarge), 's'));
      grid.push(metric(t('result.chargeIn'), fmtNum(m.chargeIn), 'C'));
      grid.push(metric(t('result.chargeOut'), fmtNum(m.chargeOut), 'C'));
    } else if (d.testType === 'CV') {
      var c = d.result || {};
      grid.push(metric(t('result.capacitance'), fmtNum(c.capacitance), 'F/g'));
      if (twoElectrode) grid.push(metric(t('result.capacitanceTotal'), fmtNum(c.capacitanceTotal), 'F/g'));
      grid.push(metric(t('result.deltaV'), fmtNum(c.deltaV), 'V'));
      grid.push(metric(t('result.scanRate'), fmtNum(c.scanRateVs), 'V/s'));
      grid.push(metric(t('result.integral'), fmtNum(c.integral), 'A·V'));
    }
    html += '<div class="result-grid">' + grid.join('') + '</div>';
    html += buildCyclesHtml(d, twoElectrode);
    if (d.warnings && d.warnings.length) {
      html += '<div class="alert alert-warn" style="margin-top:12px">' +
        d.warnings.map(function (w) { return '<div>' + esc(msgText(w)) + '</div>'; }).join('') + '</div>';
    }
    els.resultBody.innerHTML = html;
    renderOptionsPanel();
    renderMethodPanel();
  }

  // ------------------------------------------------------------------
  // D8: option edits, methods copy
  // ------------------------------------------------------------------
  function copyToClipboard(text) {
    if (typeof navigator !== 'undefined' && navigator.clipboard && navigator.clipboard.writeText) {
      return navigator.clipboard.writeText(text);
    }
    return new Promise(function (resolve, reject) {
      try {
        var ta = document.createElement('textarea');
        ta.value = text;
        ta.setAttribute('readonly', '');
        ta.style.position = 'fixed';
        ta.style.opacity = '0';
        document.body.appendChild(ta);
        ta.select();
        var ok = document.execCommand('copy');
        document.body.removeChild(ta);
        if (ok) resolve(); else reject(new Error('copy failed'));
      } catch (err) { reject(err); }
    });
  }

  var copyTimer = null;
  function flashCopyBtn(msg) {
    if (!els.copyMethodBtn) return;
    els.copyMethodBtn.textContent = msg;
    if (copyTimer) clearTimeout(copyTimer);
    copyTimer = setTimeout(function () {
      if (els.copyMethodBtn) els.copyMethodBtn.textContent = t('method.copy');
    }, 1600);
  }

  function onCopyMethod() {
    var d = state.result;
    if (!d || !d.method) return;
    var text = state.lang === 'en'
      ? (d.method.en || d.method.zh || '')
      : (d.method.zh || d.method.en || '');
    if (!text) return;
    copyToClipboard(text).then(function () {
      flashCopyBtn(t('method.copied'));
    }).catch(function () {
      flashCopyBtn(t('method.copyFail'));
    });
  }

  function onOptionInput(e) {
    var el = e.target;
    if (!el || !el.getAttribute) return;
    if (el.getAttribute('data-opt') !== 'cycleIndex') return;
    var o = currentOptions();
    var raw = String(el.value == null ? '' : el.value).trim();
    var n = raw === '' ? NaN : Number(raw);
    var valid = isFinite(n) && Math.floor(n) === n && n >= 1;
    o.cycleIndex = valid ? n : raw;
    updateCycleIndexError();
    refreshNeedState();
  }

  function onOptionChange(e) {
    var el = e.target;
    if (!el || !el.getAttribute) return;
    var key = el.getAttribute('data-opt');
    if (!key || !Object.prototype.hasOwnProperty.call(DEFAULT_OPTIONS, key)) return;
    var o = currentOptions();
    if (key === 'cycleIndex') {
      var raw = String(el.value == null ? '' : el.value).trim();
      var n = raw === '' ? NaN : Number(raw);
      var valid = isFinite(n) && Math.floor(n) === n && n >= 1;
      o.cycleIndex = valid ? n : raw;
    } else {
      o[key] = el.value;
    }
    renderOptionsPanel();
    refreshNeedState();
    var res = computeMissing(readState());
    if (res.ok && state.options && !state.parsing) runAnalyze();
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
    state.options = null;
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
    analyzeSeq++;
    state.parsed = null;
    state.file = null;
    state.result = null;
    state.options = null;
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
    var mySeq = ++analyzeSeq;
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
      if (mySeq !== analyzeSeq) return;
      var resp = out.resp;
      var data = out.data;
      if (!data) { state.analyzeAlert = { key: 'err.badJson' }; state.result = null; return; }
      if (!resp.ok || data.ok !== true) {
        state.analyzeAlert = { error: data.error || { code: 'http.' + resp.status, zh: t('err.http', { status: resp.status }), en: t('err.http', { status: resp.status }) } };
        state.result = null;
        return;
      }
      state.result = data;
      state.options = normalizeOptions(data.options);
      state.analyzeAlert = null;
    }).catch(function () {
      if (mySeq !== analyzeSeq) return;
      state.analyzeAlert = { key: 'err.network' };
      state.result = null;
    }).then(function () {
      if (mySeq !== analyzeSeq) return;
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
      resultBody: $('resultBody'),
      optionsPanel: $('optionsPanel'),
      optionsSummary: $('optionsSummary'),
      optionsBody: $('optionsBody'),
      methodPanel: $('methodPanel'),
      methodText: $('methodText'),
      copyMethodBtn: $('copyMethodBtn'),
      exportPanel: $('exportPanel'),
      exportHtmlBtn: $('exportHtmlBtn'),
      exportCsvBtn: $('exportCsvBtn'),
      exportStatus: $('exportStatus'),
      batchCard: $('batchCard'),
      batchInput: $('batchInput'),
      batchChooseBtn: $('batchChooseBtn'),
      batchZipBtn: $('batchZipBtn'),
      batchList: $('batchList'),
      batchStatus: $('batchStatus'),
      batchAlert: $('batchAlert')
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
    els.optionsBody.addEventListener('input', onOptionInput);
    els.optionsBody.addEventListener('change', onOptionChange);
    els.copyMethodBtn.addEventListener('click', onCopyMethod);
    els.exportHtmlBtn.addEventListener('click', function () { exportReport('html'); });
    els.exportCsvBtn.addEventListener('click', function () { exportReport('csv'); });
    els.batchChooseBtn.addEventListener('click', function () { if (!state.batchBusy) els.batchInput.click(); });
    els.batchInput.addEventListener('change', function () {
      var list = els.batchInput.files ? Array.prototype.slice.call(els.batchInput.files) : [];
      els.batchInput.value = '';
      if (list.length) onBatchChoose(list);
    });
    els.batchZipBtn.addEventListener('click', runBatchZip);

    render();
  }

  // expose pure helpers to tests (node) and for debugging in the browser console
  var API = {
    I18N: I18N,
    ROLE_UNITS: ROLE_UNITS,
    ROLE_DEFAULT_UNIT: ROLE_DEFAULT_UNIT,
    ROLE_ORDER: ROLE_ORDER,
    DEFAULT_OPTIONS: DEFAULT_OPTIONS,
    OPTION_DEFS: OPTION_DEFS,
    normalizeOptions: normalizeOptions,
    niceTicks: niceTicks,
    fmtTick: fmtTick,
    svgLineChart: svgLineChart,
    buildCharts: buildCharts,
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
