// 重新生成 examples/ 下的模拟示例数据（可复现，全部为模拟数据，非实测）
// 用法：node scripts/make-examples.mjs
// 所有文件均以 LF 换行、UTF-8（无 BOM）写出。
import { writeFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { dirname, join } from 'node:path';

const root = join(dirname(fileURLToPath(import.meta.url)), '..');
const out = (name) => join(root, 'examples', name);

// 1) GCD 示例：m=2 mg，I=1 mA，0..1 V，充 100 s，放 100 s，起始 IR drop 0.05 V
{
  const lines = [
    '# 模拟数据（simulated data），非实验数据，仅用于演示恒流充放电（GCD）分析',
    '# 假设：活性物质质量 m = 2.0 mg，恒定电流 I = 1.0 mA，电压窗口 0-1.0 V',
    '# 充电 0-100 s 电压 0 -> 1.00 V；放电 101-201 s 首点因 IR drop 为 0.95 V 再降到 0 V',
    'mass = 2.0 mg',
    'current = 1.0 mA',
    'time (s),voltage (V),current (A)',
  ];
  for (let t = 0; t <= 100; t++) lines.push(`${t},${(t / 100).toFixed(2)},0.001`);
  for (let t = 101; t <= 201; t++) lines.push(`${t},${(0.95 * (201 - t) / 100).toFixed(4)},-0.001`);
  writeFileSync(out('gcd_demo.csv'), lines.join('\n') + '\n');
}

// 2) CV 示例：m=2 mg，扫速 100 mV/s，0..1 V 矩形理想 CV，电流 ±1 mA
{
  const lines = [
    '# 模拟数据（simulated data），非实验数据，仅用于演示循环伏安（CV）分析',
    '# 假设：m = 2.0 mg，扫速 100 mV/s，0-1.0 V，±1.0 mA 矩形理想 CV',
    'mass = 2.0 mg',
    'scan rate = 100 mV/s',
    'time (s),voltage (V),current (A)',
  ];
  for (let k = 0; k <= 100; k++) {
    const v = k / 100;
    lines.push(`${(v / 0.1).toFixed(2)},${v.toFixed(2)},0.001`);
  }
  for (let k = 1; k <= 100; k++) {
    const v = 1 - k / 100;
    lines.push(`${(10 + (1 - v) / 0.1).toFixed(2)},${v.toFixed(2)},-0.001`);
  }
  writeFileSync(out('cv_demo.csv'), lines.join('\n') + '\n');
}

// 3) 缺参数 GCD：只有 time/voltage，需要在界面补 mass 与 current
{
  const lines = [
    '# 模拟数据（simulated data），非实验数据',
    '# 故意不写质量和电流：上传后界面会让你补填 m = 2 mg、I = 1 mA',
    'time (s),voltage (V)',
  ];
  for (let t = 0; t <= 100; t++) lines.push(`${t},${(t / 100).toFixed(2)}`);
  for (let t = 101; t <= 201; t++) lines.push(`${t},${(0.95 * (201 - t) / 100).toFixed(4)}`);
  writeFileSync(out('gcd_missing_params.csv'), lines.join('\n') + '\n');
}

// 4) EIS 示例：识别为交流阻抗，界面提示第一版不支持计算
{
  const lines = [
    '# 模拟数据（simulated data），非实验数据',
    '# 频率/实部/虚部：第一版只识别为 EIS，不进行计算',
    'frequency (Hz),z_real (ohm),z_imag (ohm)',
  ];
  for (let k = 0; k < 8; k++) {
    const f = 100000 / Math.pow(10, k * 0.75);
    const omega = 2 * Math.PI * f;
    const zr = 10 + 20 / (1 + Math.pow(omega * 0.01, 0.8));
    const zi = -20 / (1 + Math.pow(omega * 0.01, 0.8)) * 0.8;
    lines.push(`${f.toFixed(2)},${zr.toFixed(3)},${zi.toFixed(3)}`);
  }
  writeFileSync(out('eis_demo.csv'), lines.join('\n') + '\n');
}

// 5) 含缺失值/重复表头/脚注的 GCD：演示清洗与跳过行数报告
{
  const lines = [
    '# 模拟数据（simulated data），含注释、缺失值与重复表头，用于演示清洗',
    'mass = 2.0 mg',
    'current = 1.0 mA',
    'time (s),voltage (V),current (A)',
  ];
  for (let t = 0; t <= 100; t++) {
    if (t === 50) { lines.push('50,NA,0.001'); continue; }
    lines.push(`${t},${(t / 100).toFixed(2)},0.001`);
  }
  lines.push('time (s),voltage (V),current (A)'); // 重复表头，应跳过
  for (let t = 101; t <= 201; t++) lines.push(`${t},${(0.95 * (201 - t) / 100).toFixed(4)},-0.001`);
  lines.push('# 仪器脚注：这是模拟数据，不是实测结果');
  writeFileSync(out('gcd_messy_demo.csv'), lines.join('\n') + '\n');
}

console.log('examples written: gcd_demo.csv, cv_demo.csv, gcd_missing_params.csv, eis_demo.csv, gcd_messy_demo.csv');
