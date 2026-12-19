#include "eds/method.hpp"

#include <cmath>
#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

namespace eds {
namespace {

std::string fmt(double v) {
  if (!std::isfinite(v)) return "—";
  if (v == 0.0) return "0";
  const double a = std::fabs(v);
  char buf[64];
  if (a >= 1e6 || a < 1e-3) {
    std::snprintf(buf, sizeof(buf), "%.3g", v);
    std::string s(buf);
    // 保证科学计数用 e+NN / e-NN 形式
    return s;
  }
  std::snprintf(buf, sizeof(buf), "%.3g", v);
  return std::string(buf);
}

std::string pct(double ratio) { return fmt(ratio * 100.0) + "%"; }

bool isGcdLike(const std::string& t) { return t == "GCD" || t == "Gcd" || t == "gcd"; }
bool isCvLike(const std::string& t) { return t == "CV" || t == "Cv" || t == "cv"; }

std::string joinList(const std::vector<std::string>& items, const std::string& sep) {
  std::string out;
  for (size_t k = 0; k < items.size(); ++k) {
    if (k) out += sep;
    out += items[k];
  }
  return out;
}

// 全部选项的具体内容（按 scope 第 3 节顺序）
std::vector<OptionText> allOptions(const CalcOptions& opt, Lang lang) {
  const bool zh = lang == Lang::Zh;
  std::vector<OptionText> out;

  // #1 体系 / #2 质量口径
  if (opt.system == ElectrodeSystem::ThreeElectrode) {
    out.push_back({"system", zh ? "体系" : "Cell", zh ? "三电极" : "Three-electrode",
                   zh ? "C = I·Δt/(m_e·ΔV)" : "C = I·Δt/(m_e·ΔV)"});
    out.push_back({"massBasis", zh ? "质量口径" : "Mass basis",
                   zh ? "单电极活性物质质量 m_e" : "Single-electrode active material mass m_e",
                   zh ? "C_e = C_cell/m_e" : "C_e = C_cell/m_e"});
  } else {
    out.push_back({"system", zh ? "体系" : "Cell", zh ? "两电极对称器件" : "Two-electrode symmetric cell",
                   zh ? "C_cell = I·Δt/ΔV" : "C_cell = I·Δt/ΔV"});
    if (opt.massBasis == MassBasis::SingleElectrodeMass) {
      out.push_back({"massBasis", zh ? "质量口径" : "Mass basis",
                     zh ? "单电极活性物质质量 m_e" : "Single-electrode active material mass m_e",
                     zh ? "C_e = 2·C_cell/m_e；C_total = C_cell/m_total（m_total = 2·m_e）"
                        : "C_e = 2·C_cell/m_e; C_total = C_cell/m_total (m_total = 2·m_e)"});
    } else {
      out.push_back({"massBasis", zh ? "质量口径" : "Mass basis",
                     zh ? "两电极总质量 m_total" : "Total cell mass m_total",
                     zh ? "C_e = 4·C_cell/m_total；C_total = C_cell/m_total"
                        : "C_e = 4·C_cell/m_total; C_total = C_cell/m_total"});
    }
  }

  // #3 ΔV
  switch (opt.deltaVMode) {
    case DeltaVMode::ExcludeIrDrop:
      out.push_back({"deltaV", zh ? "ΔV 取法" : "ΔV", zh ? "扣 IR drop 的放电段压降" : "Discharge-segment drop excluding IR drop",
                     zh ? "ΔV = V_max(扣 IR 后) − V_min，取放电段" : "ΔV = V_max(after IR drop) − V_min over the discharge segment"});
      break;
    case DeltaVMode::NoIrDrop:
      out.push_back({"deltaV", zh ? "ΔV 取法" : "ΔV", zh ? "首尾点，不扣 IR drop" : "First-to-last point, no IR-drop correction",
                     zh ? "ΔV = V_max(放电前峰值) − V_min，含起始跌落" : "ΔV = V_max(pre-discharge peak) − V_min, includes the initial drop"});
      break;
    case DeltaVMode::HalfWindow:
      out.push_back({"deltaV", zh ? "ΔV 取法" : "ΔV", zh ? "V_max → ½·V_max 窗口" : "V_max → ½·V_max window",
                     zh ? "ΔV 取放电段电压降的一半" : "ΔV = half of the discharge-segment voltage span"});
      break;
  }

  // #4 GCD 电容算法
  if (opt.gcdMethod == GcdMethod::SlopeHalfWindow)
    out.push_back({"gcdMethod", zh ? "GCD 电容算法" : "GCD capacitance algorithm",
                   zh ? "放电斜率 dV/dt（取 V_max → ½·V_max 段线性拟合）" : "Discharge slope dV/dt (linear fit over V_max → ½·V_max)",
                   zh ? "C_cell = I/|dV/dt|；仅适用于线性 EDLC" : "C_cell = I/|dV/dt|; valid for linear EDLC only"});
  else
    out.push_back({"gcdMethod", zh ? "GCD 电容算法" : "GCD capacitance algorithm",
                   zh ? "全程平均（I·Δt/ΔV）" : "Full average (I·Δt/ΔV)", ""});

  // #5 效率
  switch (opt.efficiency) {
    case EfficiencyShow::Both:
      out.push_back({"efficiency", zh ? "效率" : "Efficiency", zh ? "库伦 η_c 与能量 η_E 都显示" : "Coulomb η_c and energy η_E both shown", ""});
      break;
    case EfficiencyShow::Coulomb:
      out.push_back({"efficiency", zh ? "效率" : "Efficiency", zh ? "仅显示库伦 η_c" : "Coulomb η_c only", ""});
      break;
    case EfficiencyShow::Energy:
      out.push_back({"efficiency", zh ? "效率" : "Efficiency", zh ? "仅显示能量 η_E" : "Energy η_E only", ""});
      break;
  }

  // #6 能量算法
  if (opt.energyMode == EnergyMode::HalfCSquared)
    out.push_back({"energy", zh ? "能量算法" : "Energy algorithm", zh ? "½·C·ΔV²" : "½·C·ΔV²",
                   zh ? "仅适用于线性 EDLC" : "linear EDLC only"});
  else
    out.push_back({"energy", zh ? "能量算法" : "Energy algorithm", zh ? "放电段积分" : "Discharge-segment integral",
                   zh ? "E = ∫V·I dt/(3.6·m)" : "E = ∫V·I dt/(3.6·m)"});

  // #7 归一化基准
  if (opt.basis == Basis::DeviceLevel)
    out.push_back({"basis", zh ? "归一化基准" : "Normalization basis", zh ? "两电极器件级（device-level）" : "Two-electrode device-level",
                   zh ? "报告标注 device-level；器件级值一般约为材料级 ÷3–4，工具不自动换算"
                      : "Reported as device-level; device-level values are typically ~material-level ÷ 3–4, not converted automatically"});
  else
    out.push_back({"basis", zh ? "归一化基准" : "Normalization basis", zh ? "单电极（material-level）" : "Single-electrode (material-level)",
                   zh ? "报告标注 material-level" : "Reported as material-level"});

  // #8 多圈处理
  if (opt.cycleMode == CycleMode::All)
    out.push_back({"cycleMode", zh ? "多圈处理" : "Multi-cycle handling", zh ? "全部圈（输出逐圈表）" : "All cycles (per-cycle table)",
                   zh ? "末圈之外的全部圈逐圈列出" : "Every cycle listed individually, not only the last"});
  else if (opt.cycleMode == CycleMode::Specified)
    out.push_back({"cycleMode", zh ? "多圈处理" : "Multi-cycle handling",
                   (zh ? "指定圈号：第 " : "Specified cycle: #") + std::to_string(opt.cycleIndex),
                   zh ? "指定圈号不存在时退回末圈并提示" : "Falls back to the last cycle with a warning if the index is missing"});
  else
    out.push_back({"cycleMode", zh ? "多圈处理" : "Multi-cycle handling", zh ? "末圈" : "Last cycle", ""});

  return out;
}

std::string pickText(const OptionText& o, Lang lang) {
  const bool zh = lang == Lang::Zh;
  std::string s = o.name + (zh ? "=" : " = ") + o.value;
  if (!o.detail.empty()) s += (zh ? "（" : " (") + o.detail + (zh ? "）" : ")");
  return s;
}

}  // namespace

std::string formatNumber(double v) { return fmt(v); }

std::vector<std::string> nonDefaultKeys(const CalcOptions& opt, const std::string& testType) {
  const CalcOptions d;  // 默认口径
  std::vector<std::string> keys;
  const bool cv = isCvLike(testType);
  const bool gcd = isGcdLike(testType);
  if (opt.system != d.system) keys.push_back("system");
  if (opt.system == ElectrodeSystem::TwoElectrode && opt.massBasis != d.massBasis) keys.push_back("massBasis");
  if (!cv && opt.deltaVMode != d.deltaVMode) keys.push_back("deltaV");
  if (!cv && opt.gcdMethod != d.gcdMethod) keys.push_back("gcdMethod");
  if (opt.efficiency != d.efficiency) keys.push_back("efficiency");
  if (!cv && opt.energyMode != d.energyMode) keys.push_back("energy");
  if (opt.basis != d.basis) keys.push_back("basis");
  if (gcd && opt.cycleMode != d.cycleMode) keys.push_back("cycleMode");
  return keys;
}

std::vector<OptionText> describeOptions(const CalcOptions& opt, const std::string& testType, Lang lang,
                                        bool includeInactive) {
  const bool cv = isCvLike(testType);
  std::vector<OptionText> out;
  for (const auto& o : allOptions(opt, lang)) {
    if (!includeInactive && cv && (o.key == "deltaV" || o.key == "gcdMethod" || o.key == "energy" || o.key == "cycleMode"))
      continue;
    out.push_back(o);
  }
  return out;
}

std::string nonDefaultSummary(const CalcOptions& opt, const std::string& testType, Lang lang) {
  const bool zh = lang == Lang::Zh;
  const auto keys = nonDefaultKeys(opt, testType);
  if (keys.empty()) return "";
  std::vector<std::string> parts;
  for (const auto& o : describeOptions(opt, testType, lang)) {
    for (const auto& k : keys)
      if (o.key == k) parts.push_back(zh ? "「" + pickText(o, lang) + "」" : "\"" + pickText(o, lang) + "\"");
  }
  if (parts.empty()) return "";
  return (zh ? "本次运行使用了非默认口径：" : "Non-default settings used in this run: ") + joinList(parts, zh ? "；" : "; ");
}

std::string methodText(const MethodInfo& in) {
  const bool zh = in.lang == Lang::Zh;
  const CalcOptions& opt = in.opt;
  const bool gcd = in.hasGcd;
  const bool cv = in.hasCv && !in.hasGcd;
  std::ostringstream os;

  os << (zh ? "# 方法学说明\n\n" : "# Methods\n\n");
  os << (zh ? "- 测试类型：" : "- Test type: ") << (in.testType.empty() ? (zh ? "（待确认）" : "(to be confirmed)") : in.testType) << "\n";
  if (!in.fileName.empty()) os << (zh ? "- 数据文件：" : "- Data file: ") << in.fileName << "\n";
  os << (zh ? "- 样品：" : "- Sample: ") << (in.sampleName.empty() ? (zh ? "（未填写）" : "(not set)") : in.sampleName) << "\n";
  if (!in.note.empty()) os << (zh ? "- 备注：" : "- Note: ") << in.note << "\n";
  os << "\n";

  // 全部生效口径
  os << (zh ? "## 计算口径\n\n" : "## Calculation settings\n\n");
  for (const auto& o : allOptions(opt, in.lang)) {
    if (cv && (o.key == "deltaV" || o.key == "gcdMethod" || o.key == "energy" || o.key == "cycleMode")) continue;
    os << "- " << pickText(o, in.lang) << "\n";
  }
  os << "\n";

  // 选项细说：公式与出处
  os << (zh ? "## 公式与出处\n\n" : "## Formulas and sources\n\n");
  if (gcd || cv) {
    os << (zh ? "- 比电容：" : "- Specific capacitance: ");
    if (cv) {
      os << (zh ? "C = ∫|I|dV/(2·m·v·ΔV)" : "C = ∫|I|dV/(2·m·v·ΔV)");
      os << (zh ? "（CV 积分；与 GCD 结果不混用）" : " (CV integration; not mixed with GCD results)");
    } else if (opt.gcdMethod == GcdMethod::SlopeHalfWindow) {
      os << (zh ? "C_cell = I/|dV/dt|（放电段 V_max → ½·V_max 线性拟合；仅适用于线性 EDLC）"
                : "C_cell = I/|dV/dt| (linear fit over discharge V_max → ½·V_max; linear EDLC only)");
    } else {
      os << (zh ? "C_cell = I·Δt/ΔV；" : "C_cell = I·Δt/ΔV; ");
      if (opt.system == ElectrodeSystem::TwoElectrode) {
        os << (opt.massBasis == MassBasis::SingleElectrodeMass
                   ? (zh ? "两电极：C_e = 2·C_cell/m_e，C_total = C_cell/m_total（m_total = 2·m_e）"
                         : "two-electrode: C_e = 2·C_cell/m_e, C_total = C_cell/m_total (m_total = 2·m_e)")
                   : (zh ? "两电极：C_e = 4·C_cell/m_total，C_total = C_cell/m_total"
                         : "two-electrode: C_e = 4·C_cell/m_total, C_total = C_cell/m_total"));
      } else {
        os << (zh ? "三电极：C_e = C_cell/m_e" : "three-electrode: C_e = C_cell/m_e");
      }
    }
    os << "\n";
  }
  if (gcd) {
    os << (zh ? "- ΔV 取值：" : "- ΔV: ");
    if (opt.deltaVMode == DeltaVMode::ExcludeIrDrop)
      os << (zh ? "放电段实际压降，扣除起始 IR drop；IR drop = 放电前最高点 − 放电首点"
                : "actual drop over the discharge segment, excluding the initial IR drop; IR drop = pre-discharge peak − first discharge point");
    else if (opt.deltaVMode == DeltaVMode::NoIrDrop)
      os << (zh ? "首尾点（不扣 IR drop），ΔV = 放电前峰值 − 放电终点"
                : "first-to-last point (no IR-drop correction), ΔV = pre-discharge peak − discharge end");
    else
      os << (zh ? "V_max → ½·V_max 窗口：ΔV = 放电段压降的一半" : "V_max → ½·V_max window: ΔV = half of the discharge-segment span");
    os << "\n";

    os << (zh ? "- 能量：" : "- Energy: ");
    if (opt.energyMode == EnergyMode::HalfCSquared)
      os << (zh ? "E = ½·C·ΔV²（仅适用于线性 EDLC；与积分法相差超过 2% 时提示改用积分）"
                : "E = ½·C·ΔV² (linear EDLC only; a warning is shown if it deviates >2% from the integral)");
    else
      os << (zh ? "E = ∫V·I dt/(3.6·m)，对放电段积分" : "E = ∫V·I dt/(3.6·m), integrated over the discharge segment");
    os << "\n";

    os << (zh ? "- 功率：" : "- Power: ") << (zh ? "P = E/t_放电（平均功率）" : "P = E/t_discharge (average power)") << "\n";

    os << (zh ? "- 效率：" : "- Efficiency: ");
    if (opt.efficiency == EfficiencyShow::Coulomb)
      os << (zh ? "η_c = Q_d/Q_c（有容量列用容量比，否则用 Δt_d/Δt_c）"
                : "η_c = Q_d/Q_c (charge column if present, otherwise Δt_d/Δt_c)");
    else if (opt.efficiency == EfficiencyShow::Energy)
      os << (zh ? "η_E = E_d/E_c（放电段与充电段能量积分之比）"
                : "η_E = E_d/E_c (ratio of integrated discharge to charge energy)");
    else {
      os << (zh ? "η_c = Q_d/Q_c（有容量列用容量比，否则用 Δt_d/Δt_c）；η_E = E_d/E_c（能量积分比）"
                : "η_c = Q_d/Q_c (charge column if present, otherwise Δt_d/Δt_c); η_E = E_d/E_c (integrated energy ratio)");
    }
    os << "\n";
  }
  if (gcd) {
    os << (zh ? "- 多圈处理：" : "- Multi-cycle: ");
    if (opt.cycleMode == CycleMode::All)
      os << (zh ? "全部圈逐圈计算并列出" : "all cycles computed and listed individually");
    else if (opt.cycleMode == CycleMode::Specified)
      os << (zh ? "指定第 " + std::to_string(opt.cycleIndex) + " 圈" : "cycle #" + std::to_string(opt.cycleIndex) + " specified");
    else
      os << (zh ? "取末圈" : "last cycle");
    if (in.cycleCount > 0) os << (zh ? "（共识别 " + std::to_string(in.cycleCount) + " 圈）" : " (" + std::to_string(in.cycleCount) + " cycles detected)");
    os << "\n";
  }
  os << (zh ? "- 归一化基准：" : "- Normalization basis: ")
     << (opt.basis == Basis::DeviceLevel
             ? (zh ? "两电极器件级（device-level），按器件整体归一化"
                   : "two-electrode device-level, normalized to the whole device")
             : (zh ? "单电极（material-level），按单电极活性物质质量归一化"
                   : "single-electrode (material-level), normalized to the active-material mass of one electrode"))
     << "\n";
  os << (zh ? "- 出处：Stoller & Ruoff, Energy Environ. Sci. 2010, 3, 1294；Zhang & Pan, Adv. Energy Mater. 2015, 5, 1401401；Laheäär et al., Electrochem. Commun. 2015, 60, 21；Mathis et al., Adv. Energy Mater. 2019, 9, 1902007（详见 docs/references.md）\n"
         : "- Sources: Stoller & Ruoff, Energy Environ. Sci. 2010, 3, 1294; Zhang & Pan, Adv. Energy Mater. 2015, 5, 1401401; Laheäär et al., Electrochem. Commun. 2015, 60, 21; Mathis et al., Adv. Energy Mater. 2019, 9, 1902007 (see docs/references.md)\n");
  os << "\n";

  // 非默认选项具体内容
  const std::string nd = nonDefaultSummary(opt, in.testType, in.lang);
  if (!nd.empty()) {
    os << (zh ? "## 非默认口径\n\n" : "## Non-default settings\n\n") << "- " << nd << "\n\n";
  }

  // 固定提示
  os << (zh ? "## 说明\n\n" : "## Notes\n\n");
  os << (zh ? "- 电池型材料应报告容量（C/g 或 mAh/g）而非 F/g，本工具第一版只输出 F/g 并在此提示。\n"
            : "- Battery-type materials should report capacity (C/g or mAh/g) rather than F/g; this tool outputs F/g only and notes this limitation.\n");
  os << (zh ? "- 两电极对称器件应在 0 → V_max 窗口内计算，数据不应跨 0 V。\n"
            : "- A two-electrode symmetric cell should be evaluated over the 0 → V_max window without crossing 0 V.\n");
  if (opt.system == ElectrodeSystem::ThreeElectrode && opt.basis == Basis::MaterialLevel)
    os << (zh ? "- 单电极口径下的 E、P 与两电极器件级数值不能直接比较。\n"
              : "- Single-electrode E and P values are not directly comparable with two-electrode device-level values.\n");
  os << "\n";

  // 结果表
  if (gcd) {
    os << (zh ? "## 结果\n\n" : "## Results\n\n");
    os << (zh ? "- 比电容 C_e：" : "- Specific capacitance C_e: ") << fmt(in.gcd.capacitance) << " F/g\n";
    if (opt.system == ElectrodeSystem::TwoElectrode)
      os << (zh ? "- 器件总质量比电容 C_total：" : "- Total-mass specific capacitance C_total: ") << fmt(in.gcd.capacitanceTotal) << " F/g\n";
    if (opt.efficiency != EfficiencyShow::Energy)
      os << (zh ? "- 库伦效率 η_c：" : "- Coulombic efficiency η_c: ") << pct(in.gcd.etaCoulomb) << "\n";
    if (opt.efficiency != EfficiencyShow::Coulomb)
      os << (zh ? "- 能量效率 η_E：" : "- Energy efficiency η_E: ") << pct(in.gcd.etaEnergy) << "\n";
    os << (zh ? "- IR drop：" : "- IR drop: ") << fmt(in.gcd.irDrop) << " V\n";
    os << (zh ? "- 放电段 ΔV：" : "- Discharge ΔV: ") << fmt(in.gcd.deltaV) << " V\n";
    os << (zh ? "- 能量密度 E：" : "- Energy density E: ") << fmt(in.gcd.energy) << " Wh/kg\n";
    os << (zh ? "- 功率密度 P：" : "- Power density P: ") << fmt(in.gcd.power) << " W/kg\n";
    os << (zh ? "- 采用圈号：" : "- Cycle used: ") << in.gcd.index << (in.cycleCount > 0 ? (zh ? "（共 " + std::to_string(in.cycleCount) + " 圈）" : " of " + std::to_string(in.cycleCount)) : "") << "\n";
  } else if (cv) {
    os << (zh ? "## 结果\n\n" : "## Results\n\n");
    os << (zh ? "- CV 比电容 C_e：" : "- CV specific capacitance C_e: ") << fmt(in.cv.capacitance) << " F/g\n";
    if (opt.system == ElectrodeSystem::TwoElectrode)
      os << (zh ? "- 器件总质量比电容 C_total：" : "- Total-mass specific capacitance C_total: ") << fmt(in.cv.capacitanceTotal) << " F/g\n";
    os << (zh ? "- 积分 ∫|I|dV：" : "- Integral ∫|I|dV: ") << fmt(in.cv.integral) << " A·V\n";
    os << (zh ? "- 扫描速率：" : "- Scan rate: ") << fmt(in.cv.scanRateVs) << " V/s\n";
    os << (zh ? "- 电压窗口 ΔV：" : "- Voltage window ΔV: ") << fmt(in.cv.deltaV) << " V\n";
  }
  os << (zh ? "\n单位：C 为 F/g；E 为 Wh/kg；P 为 W/kg；时间 s；电压 V。\n" : "\nUnits: C in F/g; E in Wh/kg; P in W/kg; time in s; voltage in V.\n");
  return os.str();
}

}  // namespace eds
