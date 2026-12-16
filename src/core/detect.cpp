#include "eds/detect.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace eds {
namespace {

std::string lowerAscii(std::string s) {
  for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

std::string fmtNum(double v) {
  char buf[64];
  std::snprintf(buf, sizeof(buf), "%g", v);
  return std::string(buf);
}

std::string trimStr(const std::string& s) {
  size_t a = 0, b = s.size();
  while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
  while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
  return s.substr(a, b - a);
}

// 去目录、去扩展名；返回文件名（保持原大小写）
std::string baseName(const std::string& fileName) {
  size_t slash = fileName.find_last_of("/\\");
  std::string name = (slash == std::string::npos) ? fileName : fileName.substr(slash + 1);
  size_t dot = name.find_last_of('.');
  if (dot != std::string::npos && dot > 0) name = name.substr(0, dot);
  return name;
}

std::vector<std::string> tokensOf(const std::string& lowerBase) {
  std::vector<std::string> out;
  std::string cur;
  for (char c : lowerBase) {
    if (std::isalnum(static_cast<unsigned char>(c))) {
      cur.push_back(c);
    } else if (!cur.empty()) {
      out.push_back(cur);
      cur.clear();
    }
  }
  if (!cur.empty()) out.push_back(cur);
  return out;
}

// 判定测试类型：文件名 token 优先
TestType typeFromName(const std::string& lowerBase, bool& found) {
  found = false;
  const auto toks = tokensOf(lowerBase);
  for (const auto& t : toks) {
    if (t == "gcd" || t == "gdc" || t == "chargedischarge" || t == "ccd" || t == "galvanostatic") {
      found = true;
      return TestType::Gcd;
    }
  }
  for (const auto& t : toks) {
    if (t == "cv" || t == "cyclicvoltammetry" || t == "voltammetry") {
      found = true;
      return TestType::Cv;
    }
  }
  for (const auto& t : toks) {
    if (t == "eis" || t == "impedance" || t == "nyquist" || t == "bode") {
      found = true;
      return TestType::Eis;
    }
  }
  return TestType::Unknown;
}

struct FnMatch {
  bool found = false;
  double value = 0.0;
  std::string unit;
  std::string text;
};

struct FnToken {
  bool isNum = false;
  bool isUnit = false;
  double value = 0.0;
  std::string text;  // 原 token 文本
};

// 文件名按非字母数字/点 切 token；"2.0mg"、"20mvs"、"2.0_mg" 都能拆成 数值 + 单位
std::vector<FnToken> tokenizeFilename(const std::string& lowerBase) {
  std::vector<FnToken> out;
  std::string cur;
  auto flush = [&]() {
    if (cur.empty()) return;
    // 纯数字
    {
      try {
        size_t used = 0;
        FnToken t;
        t.text = cur;
        t.value = std::stod(cur, &used);
        if (used == cur.size()) {
          t.isNum = true;
          out.push_back(t);
          cur.clear();
          return;
        }
      } catch (...) {
      }
    }
    // 纯字母（或字母+数字后缀的已知单位，如 mv_s 会被切为 mv, s 后按单字母处理）
    bool allAlpha = true;
    for (char c : cur) {
      if (!std::isalpha(static_cast<unsigned char>(c))) allAlpha = false;
    }
    if (allAlpha) {
      FnToken t;
      t.text = cur;
      t.isUnit = true;
      out.push_back(t);
      cur.clear();
      return;
    }
    // 数字 + 字母（如 2.0mg、20mvs、10ma）
    size_t i = 0;
    while (i < cur.size() && (std::isdigit(static_cast<unsigned char>(cur[i])) || cur[i] == '.')) ++i;
    if (i > 0 && i < cur.size()) {
      bool alphaOnlyAfter = true;
      for (size_t q = i; q < cur.size(); ++q) {
        if (!std::isalpha(static_cast<unsigned char>(cur[q]))) alphaOnlyAfter = false;
      }
      if (alphaOnlyAfter) {
        try {
          size_t used = 0;
          const double v = std::stod(cur.substr(0, i), &used);
          if (used == i) {
            FnToken num;
            num.text = cur.substr(0, i);
            num.value = v;
            num.isNum = true;
            out.push_back(num);
            FnToken unit;
            unit.text = cur.substr(i);
            unit.isUnit = true;
            out.push_back(unit);
            cur.clear();
            return;
          }
        } catch (...) {
        }
      }
    }
    FnToken other;
    other.text = cur;
    out.push_back(other);
    cur.clear();
  };
  for (char c : lowerBase) {
    const unsigned char uc = static_cast<unsigned char>(c);
    if (std::isalnum(uc) || c == '.') {
      cur.push_back(c);
    } else {
      flush();
    }
  }
  flush();
  return out;
}

// 在文件名（小写）里找"数字 + 单位"；units 为归一化后的写法（去 _ 和 /）
FnMatch findNumberUnit(const std::string& lowerBase, const std::vector<std::string>& normUnits) {
  FnMatch r;
  const auto toks = tokenizeFilename(lowerBase);
  for (size_t i = 0; i < toks.size(); ++i) {
    const FnToken& t = toks[i];
    if (!t.isNum) continue;
    std::string unit = t.isUnit && t.text.size() && std::isalpha(static_cast<unsigned char>(t.text[0])) ? t.text : "";
    if (unit.empty() && i + 1 < toks.size() && toks[i + 1].isUnit) unit = toks[i + 1].text;
    if (unit.empty() && i + 2 < toks.size() && toks[i + 1].isUnit && toks[i + 2].isUnit) {
      // "20mV_s" → 20 + mv + s
      unit = toks[i + 1].text + toks[i + 2].text;
    }
    if (unit.empty()) continue;
    std::string norm;
    for (char ch : unit) {
      if (ch != '_' && ch != '/') norm.push_back(ch);
    }
    for (const auto& u : normUnits) {
      if (norm == u) {
        r.found = true;
        r.value = t.value;
        r.unit = unit;
        r.text = t.text + (t.isUnit && t.text.size() && std::isalpha(static_cast<unsigned char>(t.text[0])) ? "" : unit);
        return r;
      }
    }
  }
  return r;
}

std::string normKey(const std::string& key) {
  std::string out;
  for (char ch : lowerAscii(key)) {
    const unsigned char c = static_cast<unsigned char>(ch);
    if (std::isalnum(c)) out.push_back(static_cast<char>(c));
  }
  return out;
}

enum class ParamKind { None, Mass, Current, CurrentDensity, ScanRate };

ParamKind classifyParamKey(const std::string& key) {
  const std::string k = normKey(key);
  if (k == "mass" || k == "activemass" || k == "massloading" || k == "activematerialmass" || k == "loading" ||
      k == "质量" || k == "活性物质质量") {
    return ParamKind::Mass;
  }
  if (k == "current" || k == "电流") return ParamKind::Current;
  if (k == "currentdensity" || k == "currentdensityag" || k == "电流密度") return ParamKind::CurrentDensity;
  if (k == "scanrate" || k == "scanratevalue" || k == "scanspeed" || k == "sweeprate" ||
      k == "sweepratevalue" || k == "扫描速率" || k == "扫速") {
    return ParamKind::ScanRate;
  }
  return ParamKind::None;
}

bool isConstantColumn(const std::vector<double>& values, double& value) {
  double mn = 0.0, mx = 0.0;
  bool any = false;
  for (double v : values) {
    if (!std::isfinite(v)) continue;
    if (!any) {
      mn = mx = v;
      any = true;
    } else {
      mn = std::min(mn, v);
      mx = std::max(mx, v);
    }
  }
  if (!any) return false;
  const double scale = std::max(std::fabs(mn), std::fabs(mx));
  const double tol = std::max(1e-12, 1e-9 * scale);
  if (mx - mn <= tol) {
    value = 0.5 * (mn + mx);
    return true;
  }
  return false;
}

}  // namespace

const char* testTypeName(TestType t) {
  switch (t) {
    case TestType::Gcd: return "gcd";
    case TestType::Cv: return "cv";
    case TestType::Eis: return "eis";
    default: return "unknown";
  }
}

bool Detection::hasTimeColumn() const { return findRole(ColumnRole::Time) >= 0; }
bool Detection::hasVoltageColumn() const { return findRole(ColumnRole::Voltage) >= 0; }

int Detection::findRole(ColumnRole r) const {
  for (const auto& c : columns) {
    if (c.role == r) return c.index;
  }
  return -1;
}

int Detection::countRole(ColumnRole r) const {
  int n = 0;
  for (const auto& c : columns) {
    if (c.role == r) ++n;
  }
  return n;
}

Detection detect(const ParsedData& data, const std::string& fileName) {
  Detection d;
  if (!data.ok) {
    d.error = data.error.empty() ? "解析失败，无法识别" : data.error;
    return d;
  }

  const std::string base = baseName(fileName);
  const std::string baseLower = lowerAscii(base);
  const std::string nameLower = lowerAscii(fileName);
  d.sampleName = base.empty() ? "sample" : base;
  d.sampleSource = "文件名";

  // ---- 测试类型（先把文件名与列角色都拿到） ----
  bool nameTyped = false;
  TestType byName = typeFromName(baseLower, nameTyped);

  // ---- 列角色 ----
  for (const auto& col : data.columns) {
    ColumnRoleGuess g;
    g.index = col.index;
    ColumnRole r = matchColumnRole(col.name);
    if (r != ColumnRole::Unknown) {
      g.role = r;
      g.roleFromName = true;
    }
    g.unit = col.unit;
    if (g.unit.empty()) {
      // 默认单位（按角色）
      g.unitFromDefault = true;
      switch (r) {
        case ColumnRole::Time: g.unit = "s"; break;
        case ColumnRole::Voltage: g.unit = "V"; break;
        case ColumnRole::Current: g.unit = "A"; break;
        case ColumnRole::CurrentDensity: g.unit = "A/g"; break;
        case ColumnRole::Charge: g.unit = "C"; break;
        case ColumnRole::Frequency: g.unit = "Hz"; break;
        default: g.unit.clear(); break;
      }
      // 括号里有内容但不是已知单位（如 "Time (fortnight)"）：splitNameUnit 不拆，
      // 这里把括号内容当单位再查一次，给出"按默认单位处理"的警告
      const size_t open = col.name.find('(');
      const size_t close = open == std::string::npos ? std::string::npos : col.name.find(')', open);
      if (open != std::string::npos && close != std::string::npos && close > open + 1) {
        const std::string inside = trimStr(col.name.substr(open + 1, close - open - 1));
        if (!findUnit(inside)) {
          d.warnings.push_back("列 \"" + col.name + "\" 括号里的单位 \"" + inside + "\" 无法识别，已按默认单位处理");
        }
      }
    } else if (!findUnit(g.unit)) {
      d.warnings.push_back("列 \"" + col.name + "\" 的单位 \"" + g.unit + "\" 无法识别，请手动选择单位");
    }
    d.columns.push_back(g);
  }

  // ---- 无表头时的位置推断 ----
  if (!data.hasHeader) {
    const size_t n = d.columns.size();
    auto setRole = [&](size_t idx, ColumnRole r, const char* unit) {
      if (idx >= n) return;
      d.columns[idx].role = r;
      d.columns[idx].roleFromName = false;
      d.columns[idx].unit = unit;
      d.columns[idx].unitFromDefault = true;
    };
    if (byName == TestType::Cv) {
      setRole(0, ColumnRole::Voltage, "V");
      setRole(1, ColumnRole::Current, "A");
    } else if (byName == TestType::Eis) {
      setRole(0, ColumnRole::Frequency, "Hz");
    } else {
      setRole(0, ColumnRole::Time, "s");
      setRole(1, ColumnRole::Voltage, "V");
      setRole(2, ColumnRole::Current, "A");
    }
    d.warnings.push_back("未检测到表头行，列按位置猜测，请确认列映射");
  }

  // ---- 测试类型判定 ----
  if (nameTyped) {
    d.testType = byName;
    d.testTypeFromName = true;
    d.testTypeNeedConfirm = false;
  } else {
    // 列特征
    const bool hasT = d.hasTimeColumn();
    const bool hasV = d.hasVoltageColumn();
    const bool hasI = d.findRole(ColumnRole::Current) >= 0 || d.findRole(ColumnRole::CurrentDensity) >= 0;
    const bool hasF = d.findRole(ColumnRole::Frequency) >= 0;
    if (hasF) {
      d.testType = TestType::Eis;
      d.testTypeNeedConfirm = false;  // 频率列足以确认是 EIS
    } else if (hasT && hasV) {
      d.testType = TestType::Gcd;
      d.testTypeNeedConfirm = true;
    } else if (hasV && hasI) {
      d.testType = TestType::Cv;
      d.testTypeNeedConfirm = true;
    } else {
      d.testType = TestType::Unknown;
      d.testTypeNeedConfirm = true;
    }
  }
  if (d.testTypeFromName) {
    // 文件名说 CV，但列明显是时间+电压 → 后面冲突检查里提示
  }

  // 文件名与列特征的冲突提示
  if (d.testTypeFromName) {
    const bool hasTime = d.hasTimeColumn();
    const bool hasVoltage = d.hasVoltageColumn();
    const bool hasCurrentCol = d.findRole(ColumnRole::Current) >= 0 || d.findRole(ColumnRole::CurrentDensity) >= 0;
    if (d.testType == TestType::Gcd && !hasTime && !hasVoltage) {
      d.warnings.push_back("文件名显示 GCD，但没有找到时间列和电压列，请确认列映射");
    }
    if (d.testType == TestType::Cv && !hasVoltage && !hasCurrentCol) {
      d.warnings.push_back("文件名显示 CV，但没有找到电压列和电流列，请确认列映射");
    }
    if (d.testType == TestType::Cv && hasTime && !hasCurrentCol) {
      d.warnings.push_back("文件名显示 CV，但数据列看起来是时间 + 电压（更像 GCD），请确认测试类型");
    }
  }

  d.hints.push_back(std::string("测试类型：") +
                    (d.testType == TestType::Gcd        ? "GCD（恒流充放电）"
                     : d.testType == TestType::Cv       ? "CV（循环伏安）"
                     : d.testType == TestType::Eis      ? "EIS（交流阻抗）"
                                                        : "待确认") +
                    (d.testTypeFromName ? "，来自文件名" : "，按列特征推断"));

  // ---- 参数行与文件名 ----
  struct ParsedParam {
    ParamKind kind = ParamKind::None;
    double value = 0.0;
    std::string unit;
    std::string source;
  };
  std::vector<ParsedParam> params;

  // 参数行优先级高于文件名
  const FnMatch fnMass = findNumberUnit(baseLower, {"mg", "ug", "g"});
  const FnMatch fnCur = findNumberUnit(baseLower, {"ma", "ua", "a"});
  const FnMatch fnRate = findNumberUnit(baseLower, {"mvs", "vs"});

  for (const auto& p : data.parameters) {
    const ParamKind k = classifyParamKey(p.key);
    if (k == ParamKind::None) continue;
    const auto q = parseQuantity(p.value);
    if (!q) {
      d.warnings.push_back("参数行 \"" + p.key + " = " + p.value + "\" 无法解析出数值，已忽略");
      continue;
    }
    ParsedParam pp;
    pp.kind = k;
    pp.value = q->value;
    pp.unit = q->unit;
    pp.source = "参数行：" + p.key + " = " + p.value;
    params.push_back(pp);
  }

  // 质量：参数行 → 文件名 → 缺
  for (const auto& pp : params) {
    if (pp.kind != ParamKind::Mass) continue;
    if (d.massMg.found) {
      d.warnings.push_back("发现多个质量参数，已采用第一个（" + d.massMg.source + "）");
      break;
    }
    if (pp.unit.empty()) {
      d.massMg = {true, pp.value, "mg", pp.source + "（未写单位，按 mg）"};
      d.hints.push_back("质量来自" + d.massMg.source);
    } else if (auto conv = convertUnit(pp.value, pp.unit, "mg")) {
      if (*conv <= 0) {
        d.warnings.push_back("质量参数值不为正（" + pp.source + "）");
        continue;
      }
      d.massMg = {true, *conv, "mg", pp.source};
      d.hints.push_back("质量来自" + pp.source + " → " + fmtNum(*conv) + " mg");
    } else {
      d.warnings.push_back("质量参数的单位 \"" + pp.unit + "\" 无法识别（" + pp.source + "）");
    }
  }
  if (!d.massMg.found && fnMass.found) {
    if (auto conv = convertUnit(fnMass.value, fnMass.unit, "mg")) {
      if (*conv > 0) {
        d.massMg = {true, *conv, "mg", "文件名：" + fnMass.text};
        d.hints.push_back("质量来自文件名 \"" + fnMass.text + "\" → " + fmtNum(*conv) + " mg");
      }
    }
  }

  // 扫描速率：参数行 → 文件名 → 缺
  for (const auto& pp : params) {
    if (pp.kind != ParamKind::ScanRate) continue;
    if (d.scanRateMvS.found) {
      d.warnings.push_back("发现多个扫描速率参数，已采用第一个（" + d.scanRateMvS.source + "）");
      break;
    }
    if (pp.unit.empty()) {
      d.scanRateMvS = {true, pp.value, "mV/s", pp.source + "（未写单位，按 mV/s）"};
      d.hints.push_back("扫描速率来自" + d.scanRateMvS.source);
    } else if (auto conv = convertUnit(pp.value, pp.unit, "mV/s")) {
      if (*conv <= 0) {
        d.warnings.push_back("扫描速率不为正（" + pp.source + "）");
        continue;
      }
      d.scanRateMvS = {true, *conv, "mV/s", pp.source};
      d.hints.push_back("扫描速率来自" + pp.source + " → " + fmtNum(*conv) + " mV/s");
    } else {
      d.warnings.push_back("扫描速率的单位 \"" + pp.unit + "\" 无法识别（" + pp.source + "）");
    }
  }
  if (!d.scanRateMvS.found && fnRate.found) {
    if (auto conv = convertUnit(fnRate.value, fnRate.unit, "mV/s")) {
      if (*conv > 0) {
        d.scanRateMvS = {true, *conv, "mV/s", "文件名：" + fnRate.text};
        d.hints.push_back("扫描速率来自文件名 \"" + fnRate.text + "\" → " + fmtNum(*conv) + " mV/s");
      }
    }
  }

  // 电流列（按角色；电流密度列也算电流来源）
  const int curIdx = d.findRole(ColumnRole::Current);
  const int curDensIdx = d.findRole(ColumnRole::CurrentDensity);
  double colCurrent = 0.0;
  bool colCurrentConst = false;
  if (curIdx >= 0) {
    d.hasCurrentColumn = true;
    const auto& col = data.columns[static_cast<size_t>(curIdx)];
    const auto& guess = d.columns[static_cast<size_t>(curIdx)];
    colCurrentConst = isConstantColumn(col.values, colCurrent);
    if (colCurrentConst) {
      if (auto conv = convertUnit(std::fabs(colCurrent), guess.unit, "mA")) {
        if (*conv > 0) {
          d.currentMa = {true, *conv, "mA", "电流列（恒定）"};
          d.hints.push_back("电流来自数据列（恒定 " + fmtNum(*conv) + " mA）");
        } else {
          d.warnings.push_back("电流列恒为 0，无法用于计算，请检查文件");
        }
      } else {
        d.warnings.push_back("电流列的单位 \"" + guess.unit + "\" 不支持，请手动选择单位");
      }
    } else {
      d.currentFromColumn = true;
      d.hints.push_back("电流来自数据列（逐点变化）");
    }
  }
  if (curDensIdx >= 0) {
    d.hasCurrentColumn = true;
    const auto& col = data.columns[static_cast<size_t>(curDensIdx)];
    const auto& guess = d.columns[static_cast<size_t>(curDensIdx)];
    double cd = 0.0;
    if (isConstantColumn(col.values, cd)) {
      if (auto conv = convertUnit(std::fabs(cd), guess.unit, "A/g")) {
        if (*conv > 0) {
          d.currentDensityAperG = {true, *conv, "A/g", "电流密度列（恒定）"};
          d.hints.push_back("电流密度来自数据列（恒定 " + fmtNum(*conv) + " A/g）");
        }
      } else {
        d.warnings.push_back("电流密度列的单位 \"" + guess.unit + "\" 不支持（A/g 与 A/cm2 不能互换），请手动处理");
      }
    } else {
      d.currentFromColumn = true;
      d.hints.push_back("电流密度来自数据列（逐点变化）");
    }
  }

  // 电流参数（参数行 / 文件名）——只在电流列没有给出单值时才用
  if (!d.currentMa.found && !d.currentFromColumn) {
    for (const auto& pp : params) {
      if (pp.kind != ParamKind::Current) continue;
      if (d.currentMa.found) {
        d.warnings.push_back("发现多个电流参数，已采用第一个（" + d.currentMa.source + "）");
        break;
      }
      if (pp.unit.empty()) {
        d.currentMa = {true, std::fabs(pp.value), "mA", pp.source + "（未写单位，按 mA）"};
      } else if (auto conv = convertUnit(std::fabs(pp.value), pp.unit, "mA")) {
        d.currentMa = {true, *conv, "mA", pp.source};
      } else {
        d.warnings.push_back("电流参数的单位 \"" + pp.unit + "\" 无法识别（" + pp.source + "）");
        continue;
      }
      if (d.currentMa.value <= 0) {
        d.warnings.push_back("电流参数为 0 或负值（" + pp.source + "）");
        d.currentMa.found = false;
        continue;
      }
      d.hints.push_back("电流来自" + d.currentMa.source + " → " + fmtNum(d.currentMa.value) + " mA");
    }
    if (!d.currentMa.found && fnCur.found) {
      if (auto conv = convertUnit(fnCur.value, fnCur.unit, "mA")) {
        if (*conv > 0) {
          d.currentMa = {true, *conv, "mA", "文件名：" + fnCur.text};
          d.hints.push_back("电流来自文件名 \"" + fnCur.text + "\" → " + fmtNum(*conv) + " mA");
        }
      }
    }
  }

  // ---- 电流密度参数 ----
  if (!d.currentDensityAperG.found && !d.currentFromColumn) {
    for (const auto& pp : params) {
      if (pp.kind != ParamKind::CurrentDensity) continue;
      if (pp.unit.empty()) {
        d.currentDensityAperG = {true, pp.value, "A/g", pp.source + "（未写单位，按 A/g）"};
        d.hints.push_back("电流密度来自" + d.currentDensityAperG.source);
      } else if (auto conv = convertUnit(pp.value, pp.unit, "A/g")) {
        d.currentDensityAperG = {true, *conv, "A/g", pp.source};
        d.hints.push_back("电流密度来自" + pp.source + " → " + fmtNum(*conv) + " A/g");
      } else {
        d.warnings.push_back("电流密度的单位 \"" + pp.unit + "\" 不支持（A/g 与 A/cm2 不能互换）（" + pp.source + "）");
      }
      break;
    }
  }

  // ---- 缺项 ----
  switch (d.testType) {
    case TestType::Gcd: {
      if (!d.massMg.found) d.missing.push_back("mass");
      const bool hasCurrent = d.currentMa.found || d.currentFromColumn || d.currentDensityAperG.found;
      if (!hasCurrent) d.missing.push_back("current");
      if (d.findRole(ColumnRole::Time) < 0) d.missing.push_back("column:time");
      if (d.findRole(ColumnRole::Voltage) < 0) d.missing.push_back("column:voltage");
      break;
    }
    case TestType::Cv: {
      if (!d.massMg.found) d.missing.push_back("mass");
      if (!d.scanRateMvS.found) d.missing.push_back("scanRate");
      if (d.findRole(ColumnRole::Voltage) < 0) d.missing.push_back("column:voltage");
      if (d.findRole(ColumnRole::Current) < 0) d.missing.push_back("column:current");
      break;
    }
    case TestType::Eis: {
      d.hints.push_back("检测到 EIS（交流阻抗）数据：第一版不支持计算，可查看识别结果但无法生成报告");
      break;
    }
    case TestType::Unknown: {
      d.missing.push_back("testType");
      break;
    }
  }

  if (d.massMg.found && d.massMg.value <= 0) {
    d.warnings.push_back("质量为 0 或负值，请手动填写");
    d.missing.push_back("mass");
  }
  if (d.testType == TestType::Cv && d.scanRateMvS.found && d.scanRateMvS.value <= 0) {
    d.warnings.push_back("扫描速率为 0 或负值，请手动填写");
    d.missing.push_back("scanRate");
  }

  d.ok = true;
  return d;
}

}  // namespace eds
