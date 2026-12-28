#include "eds/api.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "eds/analyze.hpp"
#include "eds/detect.hpp"
#include "eds/jsonread.hpp"
#include "eds/parser.hpp"
#include "eds/report.hpp"
#include "eds/text.hpp"
#include "eds/units.hpp"
#include "eds/zip.hpp"

namespace eds {
namespace {

// ---------------------------------------------------------------------------
// 小工具
// ---------------------------------------------------------------------------
bool startsWith(const std::string& s, const std::string& p) {
  return s.size() >= p.size() && s.compare(0, p.size(), p) == 0;
}
bool endsWith(const std::string& s, const std::string& p) {
  return s.size() >= p.size() && s.compare(s.size() - p.size(), p.size(), p) == 0;
}
std::string trimAscii(const std::string& s) {
  size_t a = 0, b = s.size();
  while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
  while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
  return s.substr(a, b - a);
}
// prefix + mid + suffix → 返回 mid；不匹配返回 false
bool sliceBetween(const std::string& s, const std::string& prefix, const std::string& suffix,
                  std::string& mid) {
  if (s.size() < prefix.size() + suffix.size()) return false;
  if (!startsWith(s, prefix) || !endsWith(s, suffix)) return false;
  mid = s.substr(prefix.size(), s.size() - prefix.size() - suffix.size());
  return true;
}
// prefix + a + sep + b + suffix
bool sliceTwo(const std::string& s, const std::string& prefix, const std::string& sep,
              const std::string& suffix, std::string& a, std::string& b) {
  if (!startsWith(s, prefix) || !endsWith(s, suffix)) return false;
  if (s.size() < prefix.size() + sep.size() + suffix.size()) return false;
  const std::string inner = s.substr(prefix.size(), s.size() - prefix.size() - suffix.size());
  const size_t p = inner.find(sep);
  if (p == std::string::npos) return false;
  a = inner.substr(0, p);
  b = inner.substr(p + sep.size());
  return true;
}
std::string subst2(const char* fmt, const std::string& a, const std::string& b) {
  char buf[1024];
  std::snprintf(buf, sizeof(buf), fmt, a.c_str(), b.c_str());
  return buf;
}

std::string replaceAllLocal(std::string s, const std::string& from, const std::string& to) {
  if (from.empty()) return s;
  size_t pos = 0;
  while ((pos = s.find(from, pos)) != std::string::npos) {
    s.replace(pos, from.size(), to);
    pos += to.size();
  }
  return s;
}

// ---------------------------------------------------------------------------
// 中英消息映射（核心层只产中文；这里给出英文，覆盖不到的回退原文）
// ---------------------------------------------------------------------------
struct Entry {
  const char* zh;
  const char* en;
};

const Entry kMessages[] = {
    // parser.cpp / text.cpp
    {"文件为空，无法解析", "The file is empty and cannot be parsed"},
    {"没有找到数据行（文件可能只有注释或参数行）", "No data rows found (the file may contain only comments or parameter lines)"},
    {"没有可解析的数据行", "No parsable data rows"},
    {"无法识别文件编码，请另存为 UTF-8 后重试", "Unsupported file encoding; save the file as UTF-8 and try again"},
    {"未检测到表头行，列名按位置自动命名，请确认列映射", "No header row detected; columns were named by position, please confirm the column mapping"},
    // detect.cpp
    {"质量为 0 或负值，请手动填写", "Mass is zero or negative; please enter it manually"},
    {"扫描速率为 0 或负值，请手动填写", "Scan rate is zero or negative; please enter it manually"},
    {"电流列恒为 0，无法用于计算，请检查文件", "The current column is constantly zero and cannot be used; please check the file"},
    {"未检测到表头行，列按位置猜测，请确认列映射", "No header row detected; columns were guessed by position, please confirm the column mapping"},
    {"文件名显示 GCD，但没有找到时间列和电压列，请确认列映射", "The file name suggests GCD, but no time and voltage columns were found; please confirm the column mapping"},
    {"文件名显示 CV，但没有找到电压列和电流列，请确认列映射", "The file name suggests CV, but no voltage and current columns were found; please confirm the column mapping"},
    {"文件名显示 CV，但数据列看起来是时间 + 电压（更像 GCD），请确认测试类型", "The file name suggests CV, but the columns look like time + voltage (more like GCD); please confirm the test type"},
    {"电流来自数据列（逐点变化）", "Current taken from the data column (varies per point)"},
    {"电流密度来自数据列（逐点变化）", "Current density taken from the data column (varies per point)"},
    {"检测到 EIS（交流阻抗）数据：第一版不支持计算，可查看识别结果但无法生成报告", "EIS (impedance) data detected: calculations are not supported in this version; you can view the detection result but no report can be generated"},
    // analyze.cpp 错误
    {"质量必须大于 0", "Mass must be greater than 0"},
    {"缺少电流：请提供电流列或恒定电流", "Current is missing: provide a current column or a constant current"},
    {"有效数据点不足（少于 3 个）", "Too few valid data points (fewer than 3)"},
    {"GCD 数据点少于 50，结果可能不稳定", "Fewer than 50 GCD data points; the result may be unstable"},
    {"时间列乱序，已按时间升序重排后再计算", "The time column was out of order; data was re-sorted by ascending time before calculation"},
    {"电流列没有正负切换，改用电压趋势判断充放电", "The current column does not change sign; charge/discharge was inferred from the voltage trend instead"},
    {"检测到放电在前的段，已按先充后放重排", "Discharge-first segments were detected and reordered to charge-then-discharge"},
    {"没有识别出充放电段", "No charge/discharge segments were recognized"},
    {"没有可用的充放电循环", "No usable charge/discharge cycle"},
    {"指定圈号不存在，已取末圈", "The specified cycle does not exist; the last cycle was used"},
    {"采样较稀（相邻点间隔超过放电时长的 2%），IR drop 估计误差较大", "Sampling is sparse (adjacent-point spacing exceeds 2% of the discharge duration); IR drop estimate may be inaccurate"},
    {"扫描速率必须大于 0", "Scan rate must be greater than 0"},
    {"电压窗口为 0", "The voltage window is 0"},
    {"CV 数据点少于 200，积分误差可能较大", "Fewer than 200 CV data points; integration error may be large"},
    {"CV 比电容按 ∫|I|dV / (2·m·v·ΔV) 计算，与 GCD 结果不混用", "CV specific capacitance uses ∫|I|dV / (2·m·v·ΔV) and is not mixed with GCD results"},
    {"没有数据点", "No data points"},
    {"当前按 material-level（单电极活性物质）归一化；器件级通常再除以 3~4，工具不自动换算", "Values are reported as material-level (single-electrode active mass); device-level values are typically ~3–4× lower and are not converted automatically"},
    {"两电极对称器件应在 0 → V_max 窗口内计算，当前数据含负电压，请确认", "A two-electrode symmetric cell should be evaluated over 0 → V_max; the data contains negative voltage, please confirm"},
    {"未提供循环号列，按充放电峰谷自动识别为 1 圈", "No cycle column provided; charge/discharge peaks were used to identify 1 cycle"},
};

std::string lookupEnglish(const std::string& zh) {
  for (const auto& e : kMessages) {
    if (zh == e.zh) return e.en;
  }
  return "";
}

// analyze.cpp 里按圈号动态生成的提示
struct CycleRule {
  const char* prefix;
  const char* suffix;
  const char* fmt;  // %s = 圈号
};
const CycleRule kCycleRules[] = {
    {"第 ", " 圈电流没有正负切换，改用电压趋势判断充放电", "Cycle %s: current does not change sign; charge/discharge inferred from voltage trend"},
    {"第 ", " 圈没有识别出充放电段", "Cycle %s: no charge/discharge segment recognized"},
    {"第 ", " 圈出现放电在前的段，已按先充后放重排", "Cycle %s: discharge-first segments reordered to charge-then-discharge"},
    {"第 ", " 圈没有可用的充放电对", "Cycle %s: no usable charge/discharge pair"},
    {"第 ", " 圈含多组充放电段，取最后一组", "Cycle %s: multiple charge/discharge groups; the last group was used"},
    {"第 ", " 圈未识别到充电段，效率按缺失处理", "Cycle %s: no charge segment recognized; efficiency treated as missing"},
    {"第 ", " 圈放电电流为 0，跳过", "Cycle %s: discharge current is 0; skipped"},
    {"第 ", " 圈放电时长为 0，跳过", "Cycle %s: discharge duration is 0; skipped"},
    {"第 ", " 圈充电时长为 0，无法计算库伦效率", "Cycle %s: charge duration is 0; Coulombic efficiency cannot be computed"},
    {"第 ", " 圈未观察到 IR drop（理想数据或采样未覆盖起始跌落）", "Cycle %s: no IR drop observed (ideal data or sampling does not cover the initial drop)"},
    {"第 ", " 圈斜率法拟合失败，改用全程平均", "Cycle %s: slope fit failed; full-average method was used instead"},
    {"第 ", " 圈放电段电压降为 0，无法计算比电容", "Cycle %s: discharge voltage drop is 0; capacitance cannot be computed"},
};

std::string translateDynamic(const std::string& zh) {
  std::string mid, a, b;

  // ---- analyze.cpp：按圈号 ----
  for (const auto& r : kCycleRules) {
    if (sliceBetween(zh, r.prefix, r.suffix, mid)) {
      char buf[512];
      std::snprintf(buf, sizeof(buf), r.fmt, mid.c_str());
      return buf;
    }
  }
  // 「第 N 圈 ½·C·ΔV² 与积分法相差 X%，曲线非线性，建议改用积分法」
  if (startsWith(zh, "第 ") && endsWith(zh, "%，曲线非线性，建议改用积分法")) {
    const std::string inner = zh.substr(2, zh.size() - 2 - strlen("%，曲线非线性，建议改用积分法"));
    const std::string sep = " 圈 ½·C·ΔV² 与积分法相差 ";
    const size_t p = inner.find(sep);
    if (p != std::string::npos) {
      return subst2("Cycle %s: ½·C·ΔV² differs from the integral method by %s%%; the curve is nonlinear, the integral method is recommended",
                    inner.substr(0, p), inner.substr(p + sep.size()));
    }
  }
  if (sliceBetween(zh, "未提供循环号列，按充放电峰谷自动识别为 ", " 圈", mid)) {
    return "No cycle column provided; charge/discharge peaks were used to identify " + mid + " cycle(s)";
  }

  // ---- detect.cpp：测试类型提示 ----
  if (sliceBetween(zh, "测试类型：", "，来自文件名", mid)) {
    std::string t = mid == "GCD（恒流充放电）"   ? "GCD (galvanostatic charge–discharge)"
                    : mid == "CV（循环伏安）"     ? "CV (cyclic voltammetry)"
                    : mid == "EIS（交流阻抗）"    ? "EIS (impedance)"
                                                : "to be confirmed";
    return "Test type: " + t + ", from file name";
  }
  if (sliceBetween(zh, "测试类型：", "，按列特征推断", mid)) {
    std::string t = mid == "GCD（恒流充放电）"   ? "GCD (galvanostatic charge–discharge)"
                    : mid == "CV（循环伏安）"     ? "CV (cyclic voltammetry)"
                    : mid == "EIS（交流阻抗）"    ? "EIS (impedance)"
                                                : "to be confirmed";
    return "Test type: " + t + ", inferred from column features";
  }

  // ---- detect.cpp：列单位 ----
  if (sliceTwo(zh, "列 \"", "\" 括号里的单位 \"", "\" 无法识别，已按默认单位处理", a, b)) {
    return subst2("Column \"%s\": the unit \"%s\" in parentheses is not recognized; the default unit was used", a, b);
  }
  if (endsWith(zh, "\" 无法识别，已按默认单位处理")) {
    const size_t p = zh.find("\" 括号里的单位 \"");
    if (p != std::string::npos && startsWith(zh, "列 \"")) {
      // 名字里含引号等极端情况：退化为通用句
      return "A column unit was not recognized; the default unit was used";
    }
  }
  if (sliceTwo(zh, "列 \"", "\" 的单位 \"", "\" 无法识别，请手动选择单位", a, b)) {
    return subst2("Column \"%s\": the unit \"%s\" is not recognized; please select the unit manually", a, b);
  }
  if (sliceBetween(zh, "参数行 \"", "\" 无法解析出数值，已忽略", mid)) {
    return "Parameter line \"" + mid + "\" has no numeric value and was ignored";
  }

  // ---- detect.cpp：多参数提示 ----
  if (sliceBetween(zh, "发现多个质量参数，已采用第一个（", "）", mid)) {
    return "Multiple mass parameters found; the first one was used (" + translateSource(mid) + ")";
  }
  if (sliceBetween(zh, "发现多个扫描速率参数，已采用第一个（", "）", mid)) {
    return "Multiple scan-rate parameters found; the first one was used (" + translateSource(mid) + ")";
  }
  if (sliceBetween(zh, "发现多个电流参数，已采用第一个（", "）", mid)) {
    return "Multiple current parameters found; the first one was used (" + translateSource(mid) + ")";
  }

  // ---- detect.cpp：质量 ----
  if (sliceTwo(zh, "质量来自文件名 \"", "\" → ", " mg", a, b)) {
    return "Mass from file name \"" + a + "\" → " + b + " mg";
  }
  if (startsWith(zh, "质量来自")) return "Mass from " + translateSource(zh.substr(strlen("质量来自")));
  if (startsWith(zh, "扫描速率来自文件名 \"")) {
    if (sliceTwo(zh, "扫描速率来自文件名 \"", "\" → ", " mV/s", a, b)) {
      return "Scan rate from file name \"" + a + "\" → " + b + " mV/s";
    }
  }
  if (startsWith(zh, "扫描速率来自")) return "Scan rate from " + translateSource(zh.substr(strlen("扫描速率来自")));
  if (startsWith(zh, "电流来自文件名 \"") && endsWith(zh, " mA")) {
    if (sliceTwo(zh, "电流来自文件名 \"", "\" → ", " mA", a, b)) {
      return "Current from file name \"" + a + "\" → " + b + " mA";
    }
  }
  if (startsWith(zh, "电流密度来自")) return "Current density from " + translateSource(zh.substr(strlen("电流密度来自")));
  if (startsWith(zh, "电流来自")) return "Current from " + translateSource(zh.substr(strlen("电流来自")));

  // ---- detect.cpp：参数取值/单位告警 ----
  if (sliceBetween(zh, "质量参数值不为正（", "）", mid)) return "Mass parameter is not positive (" + translateSource(mid) + ")";
  if (sliceTwo(zh, "质量参数的单位 \"", "\" 无法识别（", "）", a, b)) {
    return "Unrecognized mass unit \"" + a + "\" (" + translateSource(b) + ")";
  }
  if (sliceBetween(zh, "扫描速率不为正（", "）", mid)) return "Scan rate is not positive (" + translateSource(mid) + ")";
  if (sliceTwo(zh, "扫描速率的单位 \"", "\" 无法识别（", "）", a, b)) {
    return "Unrecognized scan-rate unit \"" + a + "\" (" + translateSource(b) + ")";
  }
  if (sliceBetween(zh, "电流参数为 0 或负值（", "）", mid)) return "Current parameter is zero or negative (" + translateSource(mid) + ")";
  if (sliceTwo(zh, "电流参数的单位 \"", "\" 无法识别（", "）", a, b)) {
    return "Unrecognized current unit \"" + a + "\" (" + translateSource(b) + ")";
  }
  if (sliceBetween(zh, "电流列的单位 \"", "\" 不支持，请手动选择单位", mid)) {
    return "The current column unit \"" + mid + "\" is not supported; please select the unit manually";
  }
  if (sliceBetween(zh, "电流密度列的单位 \"", "\" 不支持（A/g 与 A/cm2 不能互换），请手动处理", mid)) {
    return "The current-density column unit \"" + mid + "\" is not supported (A/g and A/cm2 are not interchangeable); please handle it manually";
  }
  if (sliceTwo(zh, "电流密度的单位 \"", "\" 不支持（A/g 与 A/cm2 不能互换）（", "）", a, b)) {
    return "The current-density unit \"" + a + "\" is not supported (A/g and A/cm2 are not interchangeable) (" + translateSource(b) + ")";
  }
  return "";
}

}  // namespace

// ---------------------------------------------------------------------------
// 公共：中英映射
// ---------------------------------------------------------------------------
Message translateMessage(const std::string& zh) {
  Message m;
  m.zh = zh;
  m.code = "runtime.message";
  const std::string exact = lookupEnglish(zh);
  if (!exact.empty()) {
    m.en = exact;
    return m;
  }
  const std::string dyn = translateDynamic(zh);
  if (!dyn.empty()) {
    m.en = dyn;
    return m;
  }
  // 未收录：英文回退为中文（界面仍能读到原文，不出现空串）
  m.en = zh;
  return m;
}

std::string translateSource(const std::string& src) {
  if (src.empty()) return src;
  std::string s = src;
  // 参数行：mass = 2.0 mg → Parameter line: mass = 2.0 mg
  if (startsWith(s, "参数行：")) s = "Parameter line: " + s.substr(strlen("参数行："));
  if (startsWith(s, "文件名：")) s = "File name: " + s.substr(strlen("文件名："));
  if (s.find("电流列（恒定）") != std::string::npos) s = "Current column (constant)";
  if (s.find("电流密度列（恒定）") != std::string::npos) s = "Current-density column (constant)";
  // 括号内中文备注
  s = replaceAllLocal(s, "（未写单位，按 mg）", " (no unit given, assumed mg)");
  s = replaceAllLocal(s, "（未写单位，按 mV/s）", " (no unit given, assumed mV/s)");
  s = replaceAllLocal(s, "（未写单位，按 A/g）", " (no unit given, assumed A/g)");
  s = replaceAllLocal(s, "（未写单位，按 mA）", " (no unit given, assumed mA)");
  return s;
}

Json messagesJson(const std::vector<std::string>& zhList) {
  Json a = Json::array();
  for (const auto& zh : zhList) {
    const auto m = translateMessage(zh);
    Json o = Json::object();
    o.set("code", Json::str(m.code));
    o.set("zh", Json::str(m.zh));
    o.set("en", Json::str(m.en));
    a.push(o);
  }
  return a;
}

ApiResult makeError(int status, const char* code, const std::string& zh, const std::string& en, Lang lang) {
  ApiResult r;
  r.ok = false;
  r.httpStatus = status;
  r.errorCode = code;
  r.errorZh = zh;
  r.errorEn = en;
  r.message = lang == Lang::Zh ? zh : en;
  Json o = Json::object();
  o.set("ok", Json::boolean(false));
  Json e = Json::object();
  e.set("code", Json::str(code));
  e.set("zh", Json::str(zh));
  e.set("en", Json::str(en));
  o.set("error", e);
  o.set("message", Json::str(r.message));
  r.json = o.dump();
  return r;
}

// ---------------------------------------------------------------------------
// base64
// ---------------------------------------------------------------------------
int b64Val(unsigned char c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a' + 26;
  if (c >= '0' && c <= '9') return c - '0' + 52;
  if (c == '+') return 62;
  if (c == '/') return 63;
  return -1;
}

bool isValidBase64(const std::string& in) {
  size_t n = 0;
  int pad = 0;
  for (unsigned char c : in) {
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
    if (c == '=') {
      ++pad;
      continue;
    }
    if (b64Val(c) < 0) return false;
    if (pad > 0) return false;  // 填充之后不能再有字符
    ++n;
  }
  return n % 4 != 1;  // 1 个字符无法解码
}

std::string decodeBase64(const std::string& in) {
  std::string out;
  out.reserve(in.size() / 4 * 3 + 3);
  int acc = 0, bits = 0;
  for (unsigned char c : in) {
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
    if (c == '=') break;
    const int v = b64Val(c);
    if (v < 0) return std::string();
    acc = (acc << 6) | v;
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      out.push_back(static_cast<char>((acc >> bits) & 0xFF));
    }
  }
  return out;
}

// JSON 数组：字符串列表
Json toJson(const std::vector<std::string>& v) {
  Json a = Json::array();
  for (const auto& s : v) a.push(Json::str(s));
  return a;
}

// 抽稀到最多 maxPoints 个点（首尾保留），用于曲线预览
std::vector<size_t> thinIndices(size_t n, size_t maxPoints) {
  std::vector<size_t> idx;
  if (n <= maxPoints) {
    idx.reserve(n);
    for (size_t k = 0; k < n; ++k) idx.push_back(k);
    return idx;
  }
  idx.reserve(maxPoints);
  const double step = static_cast<double>(n - 1) / static_cast<double>(maxPoints - 1);
  for (size_t k = 0; k < maxPoints; ++k) {
    const size_t p = static_cast<size_t>(std::llround(step * static_cast<double>(k)));
    if (idx.empty() || idx.back() != p) idx.push_back(std::min(p, n - 1));
  }
  return idx;
}

struct SeriesOut {
  Json t, v, i, q, cycle;
};

SeriesOut packSeries(const std::vector<double>& t, const std::vector<double>& v,
                     const std::vector<double>& i, const std::vector<double>& q,
                     const std::vector<int>& cyc) {
  SeriesOut s;
  s.t = Json::array();
  s.v = Json::array();
  s.i = Json::array();
  s.q = Json::array();
  s.cycle = Json::array();
  const size_t n = v.size();
  const auto idx = thinIndices(n, kMaxSeriesPoints);
  for (size_t k : idx) {
    s.t.push(k < t.size() ? Json::number(t[k]) : Json::null());
    s.v.push(Json::number(v[k]));
    s.i.push(k < i.size() ? Json::number(i[k]) : Json::null());
    s.q.push(k < q.size() ? Json::number(q[k]) : Json::null());
    s.cycle.push(k < cyc.size() ? Json::integer(cyc[k]) : Json::null());
  }
  return s;
}

// ---------------------------------------------------------------------------
// 请求字段读取
// ---------------------------------------------------------------------------
bool readContent(const JsonValue& root, std::string& content, int& httpStatus, std::string& ec,
                 std::string& zh, std::string& en) {
  if (const JsonValue* c = root.find("content")) {
    if (!c->isNull()) {
      if (!c->isString()) {
        httpStatus = 400;
        ec = errc::BadJson;
        zh = "content 必须是字符串";
        en = "content must be a string";
        return false;
      }
      content = c->strVal;
      return true;
    }
  }
  if (const JsonValue* b = root.find("contentBase64")) {
    if (!b->isNull()) {
      if (!b->isString()) {
        httpStatus = 400;
        ec = errc::BadJson;
        zh = "contentBase64 必须是字符串";
        en = "contentBase64 must be a string";
        return false;
      }
      if (!isValidBase64(b->strVal)) {
        httpStatus = 400;
        ec = "request.bad_base64";
        zh = "contentBase64 不是合法的 base64 文本";
        en = "contentBase64 is not valid base64 text";
        return false;
      }
      content = decodeBase64(b->strVal);
      return true;
    }
  }
  httpStatus = 400;
  ec = errc::MissingParam;
  zh = "缺少文件内容（content 或 contentBase64）";
  en = "File content is missing (content or contentBase64)";
  return false;
}

bool readColMap(const JsonValue& root, std::vector<int>& cols, int& httpStatus, std::string& ec,
                std::string& zh, std::string& en) {
  cols.clear();
  const JsonValue* v = root.find("columns");
  if (!v || v->isNull()) return true;
  if (!v->isArray()) {
    httpStatus = 400;
    ec = errc::BadColumn;
    zh = "columns 必须是列下标数组或角色映射对象";
    en = "columns must be an array of column indices or a role-to-index object";
    return false;
  }
  for (const auto& e : v->arr) {
    if (!e.isNumber() || e.numVal < 0 || e.numVal != std::floor(e.numVal)) {
      httpStatus = 400;
      ec = errc::BadColumn;
      zh = "columns 里只能是非负整数列下标";
      en = "columns may contain only non-negative integer column indices";
      return false;
    }
    cols.push_back(static_cast<int>(e.numVal));
  }
  return true;
}

// ---------------------------------------------------------------------------
// 业务实现
// ---------------------------------------------------------------------------
const char* kRoleName[] = {"time", "voltage", "current", "currentDensity", "charge", "cycle", "frequency", "unknown"};

const char* roleNameOf(ColumnRole r) {
  const int i = static_cast<int>(r);
  return (i >= 0 && i < 8) ? kRoleName[i] : "unknown";
}

bool roleFromName(const std::string& s, ColumnRole& r) {
  if (s == "time") { r = ColumnRole::Time; return true; }
  if (s == "voltage") { r = ColumnRole::Voltage; return true; }
  if (s == "current") { r = ColumnRole::Current; return true; }
  if (s == "currentDensity") { r = ColumnRole::CurrentDensity; return true; }
  if (s == "charge") { r = ColumnRole::Charge; return true; }
  if (s == "cycle") { r = ColumnRole::Cycle; return true; }
  if (s == "frequency") { r = ColumnRole::Frequency; return true; }
  return false;
}

Json paramJson(const DetectedParam& p, Lang lang) {
  Json o = Json::object();
  o.set("found", Json::boolean(p.found));
  o.set("value", p.found ? Json::number(p.value) : Json::null());
  o.set("unit", Json::str(p.unit));
  o.set("source", Json::str(lang == Lang::Zh ? p.source : translateSource(p.source)));
  return o;
}

Json detectionJson(const Detection& d, Lang lang) {
  Json o = Json::object();
  o.set("testType", Json::str(testTypeName(d.testType)));
  o.set("fromName", Json::boolean(d.testTypeFromName));
  o.set("needConfirm", Json::boolean(d.testTypeNeedConfirm));
  o.set("sampleName", Json::str(d.sampleName));
  o.set("sampleSource", Json::str(lang == Lang::Zh ? d.sampleSource : translateSource(d.sampleSource)));
  o.set("massMg", paramJson(d.massMg, lang));
  o.set("currentMa", paramJson(d.currentMa, lang));
  o.set("currentDensityAperG", paramJson(d.currentDensityAperG, lang));
  o.set("scanRateMvS", paramJson(d.scanRateMvS, lang));
  o.set("hasCurrentColumn", Json::boolean(d.hasCurrentColumn));
  o.set("currentFromColumn", Json::boolean(d.currentFromColumn));
  o.set("currentConstant", Json::boolean(d.currentConstant));
  o.set("missing", toJson(d.missing));
  o.set("hints", messagesJson(d.hints));
  o.set("warnings", messagesJson(d.warnings));
  return o;
}

struct Loaded {
  ParsedData data;
  Detection det;
};

// 解析 + 识别公共流程；失败时填 err（message 已按请求语言）。
bool loadFile(const JsonValue& root, const std::string& fileName, Lang lang, Loaded& out, ApiResult& err) {
  static const char* kAllowedExt[] = {"csv", "tsv", "txt", "dat"};
  const size_t dot = fileName.find_last_of('.');
  if (dot != std::string::npos) {
    std::string ext = fileName.substr(dot + 1);
    for (auto& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    bool ok = false;
    for (const char* e : kAllowedExt) if (ext == e) ok = true;
    if (!ok) {
      err = makeError(400, errc::Parse, "只支持 CSV / TSV / TXT / DAT 文本文件", "Only CSV / TSV / TXT / DAT text files are supported", lang);
      return false;
    }
  }
  std::string content;
  int httpStatus = 400;
  std::string ec, zh, en;
  if (!readContent(root, content, httpStatus, ec, zh, en)) {
    err = makeError(httpStatus, ec.c_str(), zh, en, lang);
    return false;
  }
  if (content.size() > kMaxFileBytes) {
    err = makeError(413, errc::FileTooLarge, "文件超过 20 MB 上限，请拆分后重试", "The file exceeds the 20 MB limit; split it and try again", lang);
    return false;
  }
  out.data = parseText(content);
  if (!out.data.ok) {
    const std::string& d = out.data.error;
    const char* code = errc::Parse;
    if (d.find("编码") != std::string::npos) code = errc::Encoding;
    else if (d.find("为空") != std::string::npos || d.find("没有找到数据行") != std::string::npos ||
             d.find("没有可解析的数据行") != std::string::npos) code = errc::Empty;
    err = makeError(400, code, d, translateMessage(d).en, lang);
    return false;
  }
  out.det = detect(out.data, fileName);
  if (!out.det.ok) {
    const std::string& d = out.det.error;
    err = makeError(400, errc::Parse, d.empty() ? std::string("解析失败，无法识别") : d,
                    d.empty() ? std::string("Parsing failed") : translateMessage(d).en, lang);
    return false;
  }
  return true;
}

// 列角色映射：优先按 columns 对象（role → index）；兼容旧 columns 数组（按固定角色顺序）。
bool buildRoleMap(const JsonValue& root, const Detection& det, int nCols, std::vector<int>& roleToIdx,
                  int& httpStatus, std::string& ec, std::string& zh, std::string& en) {
  roleToIdx.assign(7, -1);
  const JsonValue* cols = root.find("columns");
  if (!cols || cols->isNull()) {
    for (const auto& c : det.columns) {
      const int r = static_cast<int>(c.role);
      if (r >= 0 && r < 7 && roleToIdx[static_cast<size_t>(r)] < 0) roleToIdx[static_cast<size_t>(r)] = c.index;
    }
    return true;
  }
  if (cols->isObject()) {
    for (const auto& kv : cols->obj) {
      ColumnRole r;
      if (!roleFromName(kv.first, r)) {
        httpStatus = 400; ec = errc::BadColumn;
        zh = "columns 里有未知角色：" + kv.first;
        en = "Unknown column role: " + kv.first;
        return false;
      }
      if (!kv.second.isNumber() || kv.second.numVal != std::floor(kv.second.numVal)) {
        httpStatus = 400; ec = errc::BadColumn;
        zh = "列下标必须是整数：" + kv.first;
        en = "Column index must be an integer: " + kv.first;
        return false;
      }
      const int idx = static_cast<int>(kv.second.numVal);
      if (idx < -1 || idx >= nCols) {
        httpStatus = 400; ec = errc::BadColumn;
        zh = "列下标越界：" + kv.first;
        en = "Column index out of range: " + kv.first;
        return false;
      }
      roleToIdx[static_cast<size_t>(r)] = idx;  // -1 表示不用这一列
    }
    return true;
  }
  std::vector<int> arr;
  if (!readColMap(root, arr, httpStatus, ec, zh, en)) return false;
  const ColumnRole order[7] = {ColumnRole::Time, ColumnRole::Voltage, ColumnRole::Current, ColumnRole::CurrentDensity,
                               ColumnRole::Charge, ColumnRole::Cycle, ColumnRole::Frequency};
  for (size_t k = 0; k < arr.size() && k < 7; ++k) {
    if (arr[k] < 0 || arr[k] >= nCols) {
      httpStatus = 400; ec = errc::BadColumn;
      zh = "列下标越界";
      en = "Column index out of range";
      return false;
    }
    roleToIdx[static_cast<size_t>(order[k])] = arr[k];
  }
  return true;
}

// 读取一列并换算单位
bool convertColumn(const ParsedColumn& col, const std::string& fromUnit, const std::string& toUnit,
                   std::vector<double>& out, int& httpStatus, std::string& ec, std::string& zh, std::string& en) {
  out = col.values;
  if (fromUnit == toUnit) return true;
  if (auto c = convertUnit(1.0, fromUnit, toUnit)) {
    for (double& x : out) x = x * (*c);
    return true;
  }
  httpStatus = 400; ec = errc::BadColumn;
  zh = "列 \"" + col.name + "\" 的单位 \"" + fromUnit + "\" 无法换算为 " + toUnit;
  en = "The unit \"" + fromUnit + "\" of column \"" + col.name + "\" cannot be converted to " + toUnit;
  return false;
}

bool optNumber(const JsonValue& root, const char* key, double& out, bool& present,
               int& httpStatus, std::string& ec, std::string& zh, std::string& en) {
  present = false;
  const JsonValue* v = root.find(key);
  if (!v || v->isNull()) return true;
  if (!v->isNumber()) {
    httpStatus = 400; ec = errc::BadOption;
    zh = std::string(key) + " 必须是数字";
    en = std::string(key) + " must be a number";
    return false;
  }
  out = v->numVal;
  present = true;
  return true;
}

bool optString(const JsonValue& root, const char* key, std::string& out, bool& present,
               int& httpStatus, std::string& ec, std::string& zh, std::string& en) {
  present = false;
  const JsonValue* v = root.find(key);
  if (!v || v->isNull()) return true;
  if (!v->isString()) {
    httpStatus = 400; ec = errc::BadOption;
    zh = std::string(key) + " 必须是字符串";
    en = std::string(key) + " must be a string";
    return false;
  }
  out = v->strVal;
  present = true;
  return true;
}

bool parseOptions(const JsonValue& root, CalcOptions& opt, int& httpStatus, std::string& ec,
                  std::string& zh, std::string& en) {
  const JsonValue* o = root.find("options");
  if (!o || o->isNull()) return true;
  if (!o->isObject()) {
    httpStatus = 400; ec = errc::BadOption;
    zh = "options 必须是对象"; en = "options must be an object";
    return false;
  }
  auto pick = [&](const char* key, const std::vector<const char*>& allowed, int& idx) -> bool {
    const JsonValue* v = o->find(key);
    if (!v || v->isNull()) return true;
    if (!v->isString()) {
      httpStatus = 400; ec = errc::BadOption;
      zh = std::string(key) + " 必须是字符串"; en = std::string(key) + " must be a string";
      return false;
    }
    int found = -1;
    for (size_t k = 0; k < allowed.size(); ++k) if (v->strVal == allowed[k]) found = static_cast<int>(k);
    if (found < 0) {
      std::string all;
      for (size_t k = 0; k < allowed.size(); ++k) { if (k) all += " / "; all += allowed[k]; }
      httpStatus = 400; ec = errc::BadOption;
      zh = std::string(key) + " 的取值必须是 " + all;
      en = std::string(key) + " must be one of: " + all;
      return false;
    }
    idx = found;
    return true;
  };
  int t = 0;
  if (!pick("system", {"three-electrode", "two-electrode"}, t)) return false;
  if (o->find("system")) opt.system = t == 0 ? ElectrodeSystem::ThreeElectrode : ElectrodeSystem::TwoElectrode;
  if (!pick("massBasis", {"single-electrode", "total-mass"}, t)) return false;
  if (o->find("massBasis")) opt.massBasis = t == 0 ? MassBasis::SingleElectrodeMass : MassBasis::TotalMass;
  if (!pick("deltaV", {"exclude-ir-drop", "no-ir-drop", "half-window"}, t)) return false;
  if (o->find("deltaV")) opt.deltaVMode = t == 0 ? DeltaVMode::ExcludeIrDrop : (t == 1 ? DeltaVMode::NoIrDrop : DeltaVMode::HalfWindow);
  if (!pick("gcdMethod", {"full-average", "slope-half-window"}, t)) return false;
  if (o->find("gcdMethod")) opt.gcdMethod = t == 0 ? GcdMethod::FullAverage : GcdMethod::SlopeHalfWindow;
  if (!pick("energy", {"integral", "half-c-dv2"}, t)) return false;
  if (o->find("energy")) opt.energyMode = t == 0 ? EnergyMode::Integral : EnergyMode::HalfCSquared;
  if (!pick("efficiency", {"both", "coulomb", "energy"}, t)) return false;
  if (o->find("efficiency")) opt.efficiency = t == 0 ? EfficiencyShow::Both : (t == 1 ? EfficiencyShow::Coulomb : EfficiencyShow::Energy);
  if (!pick("cycleMode", {"last", "specified", "all"}, t)) return false;
  if (o->find("cycleMode")) opt.cycleMode = t == 0 ? CycleMode::Last : (t == 1 ? CycleMode::Specified : CycleMode::All);
  if (const JsonValue* v = o->find("cycleIndex")) {
    if (!v->isNull()) {
      if (!v->isNumber() || v->numVal < 1 || v->numVal != std::floor(v->numVal)) {
        httpStatus = 400; ec = errc::BadOption;
        zh = "cycleIndex 必须是正整数"; en = "cycleIndex must be a positive integer";
        return false;
      }
      opt.cycleIndex = static_cast<int>(v->numVal);
    }
  }
  if (!pick("basis", {"material", "device"}, t)) return false;
  if (o->find("basis")) opt.basis = t == 0 ? Basis::MaterialLevel : Basis::DeviceLevel;
  return true;
}

const char* systemStr(ElectrodeSystem s) { return s == ElectrodeSystem::TwoElectrode ? "two-electrode" : "three-electrode"; }
const char* basisStr(MassBasis s) { return s == MassBasis::TotalMass ? "total-mass" : "single-electrode"; }
const char* dvStr(DeltaVMode s) { return s == DeltaVMode::ExcludeIrDrop ? "exclude-ir-drop" : (s == DeltaVMode::NoIrDrop ? "no-ir-drop" : "half-window"); }
const char* gmStr(GcdMethod s) { return s == GcdMethod::SlopeHalfWindow ? "slope-half-window" : "full-average"; }
const char* emStr(EnergyMode s) { return s == EnergyMode::HalfCSquared ? "half-c-dv2" : "integral"; }
const char* efStr(EfficiencyShow s) { return s == EfficiencyShow::Coulomb ? "coulomb" : (s == EfficiencyShow::Energy ? "energy" : "both"); }
const char* cmStr(CycleMode s) { return s == CycleMode::Specified ? "specified" : (s == CycleMode::All ? "all" : "last"); }
const char* bsStr(Basis s) { return s == Basis::DeviceLevel ? "device" : "material"; }

Json optionsJson(const CalcOptions& o) {
  Json j = Json::object();
  j.set("system", Json::str(systemStr(o.system)));
  j.set("massBasis", Json::str(basisStr(o.massBasis)));
  j.set("deltaV", Json::str(dvStr(o.deltaVMode)));
  j.set("gcdMethod", Json::str(gmStr(o.gcdMethod)));
  j.set("energy", Json::str(emStr(o.energyMode)));
  j.set("efficiency", Json::str(efStr(o.efficiency)));
  j.set("cycleMode", Json::str(cmStr(o.cycleMode)));
  j.set("cycleIndex", Json::integer(o.cycleIndex));
  j.set("basis", Json::str(bsStr(o.basis)));
  return j;
}

Json cycleJson(const GcdCycleResult& c) {
  Json j = Json::object();
  j.set("index", Json::integer(c.index));
  j.set("tCharge", Json::number(c.tCharge));
  j.set("tDischarge", Json::number(c.tDischarge));
  j.set("chargeIn", Json::number(c.chargeIn));
  j.set("chargeOut", Json::number(c.chargeOut));
  j.set("etaCoulomb", Json::number(c.etaCoulomb));
  j.set("etaEnergy", Json::number(c.etaEnergy));
  j.set("irDrop", Json::number(c.irDrop));
  j.set("deltaV", Json::number(c.deltaV));
  j.set("capacitance", Json::number(c.capacitance));
  j.set("capacitanceTotal", Json::number(c.capacitanceTotal));
  j.set("energy", Json::number(c.energy));
  j.set("power", Json::number(c.power));
  j.set("halfCsqDeviation", Json::number(c.halfCsqDeviation));
  j.set("energyCharge", Json::number(c.energyCharge));
  j.set("energyIntegral", Json::number(c.energyIntegral));
  j.set("pointsCharge", Json::integer(c.pointsCharge));
  j.set("pointsDischarge", Json::integer(c.pointsDischarge));
  return j;
}

}  // namespace

namespace eds {

ApiResult handleParse(const std::string& body, Lang lang) {
  JsonValue root;
  std::string perr;
  if (!parseJson(body, root, perr) || !root.isObject()) {
    return makeError(400, errc::BadJson, "请求体不是合法的 JSON 对象", "The request body is not a valid JSON object", lang);
  }
  const JsonValue* fn = root.find("fileName");
  if (!fn || !fn->isString() || fn->strVal.empty()) {
    return makeError(400, errc::MissingParam, "缺少 fileName", "fileName is missing", lang);
  }
  Loaded lo;
  ApiResult err;
  if (!loadFile(root, fn->strVal, lang, lo, err)) return err;
  const ParsedData& d = lo.data;
  const Detection& det = lo.det;
  Json o = Json::object();
  o.set("ok", Json::boolean(true));
  o.set("fileName", Json::str(fn->strVal));
  o.set("encoding", Json::str(d.encoding));
  o.set("delimiter", Json::str(std::string(1, d.delimiter)));
  o.set("hasHeader", Json::boolean(d.hasHeader));
  o.set("rows", Json::integer(static_cast<long long>(d.rows.size())));
  Json st = Json::object();
  st.set("totalLines", Json::integer(d.stats.totalLines));
  st.set("commentLines", Json::integer(d.stats.commentLines));
  st.set("parameterLines", Json::integer(d.stats.parameterLines));
  st.set("headerLines", Json::integer(d.stats.headerLines));
  st.set("dataRows", Json::integer(d.stats.dataRows));
  st.set("skippedRows", Json::integer(d.stats.skippedRows));
  st.set("badValueCells", Json::integer(d.stats.badValueCells));
  o.set("stats", st);
  Json params = Json::array();
  for (const auto& p : d.parameters) {
    Json po = Json::object();
    po.set("key", Json::str(p.key));
    po.set("value", Json::str(p.value));
    po.set("line", Json::integer(p.line));
    params.push(po);
  }
  o.set("parameters", params);
  Json cols = Json::array();
  for (size_t k = 0; k < d.columns.size() && k < det.columns.size(); ++k) {
    const auto& c = d.columns[k];
    const auto& g = det.columns[k];
    Json co = Json::object();
    co.set("index", Json::integer(c.index));
    co.set("name", Json::str(c.name));
    co.set("unit", Json::str(g.unit));
    co.set("role", Json::str(roleNameOf(g.role)));
    co.set("roleFromName", Json::boolean(g.roleFromName));
    co.set("unitFromDefault", Json::boolean(g.unitFromDefault));
    cols.push(co);
  }
  o.set("columns", cols);
  Json prev = Json::object();
  Json rows = Json::array();
  const size_t total = std::min(d.rows.size(), static_cast<size_t>(kPreviewRows));
  for (size_t r = 0; r < total; ++r) {
    Json row = Json::array();
    for (const auto& cell : d.rows[r].cells) row.push(Json::str(cell));
    rows.push(row);
  }
  prev.set("rows", rows);
  prev.set("totalRows", Json::integer(static_cast<long long>(d.rows.size())));
  o.set("preview", prev);
  o.set("detection", detectionJson(det, lang));
  o.set("warnings", messagesJson(d.warnings));
  ApiResult r;
  r.ok = true;
  r.json = o.dump();
  return r;
}

ApiResult handleAnalyze(const std::string& body, Lang lang) {
  JsonValue root;
  std::string perr;
  if (!parseJson(body, root, perr) || !root.isObject()) {
    return makeError(400, errc::BadJson, "请求体不是合法的 JSON 对象", "The request body is not a valid JSON object", lang);
  }
  const JsonValue* fn = root.find("fileName");
  if (!fn || !fn->isString() || fn->strVal.empty()) {
    return makeError(400, errc::MissingParam, "缺少 fileName", "fileName is missing", lang);
  }
  const std::string fileName = fn->strVal;
  Loaded lo;
  ApiResult err;
  if (!loadFile(root, fileName, lang, lo, err)) return err;
  const ParsedData& d = lo.data;
  const Detection& det = lo.det;

  // ---- 测试类型 ----
  TestType tt = det.testType;
  if (const JsonValue* v = root.find("testType")) {
    if (!v->isNull()) {
      if (!v->isString()) return makeError(400, errc::TestType, "testType 必须是字符串", "testType must be a string", lang);
      if (v->strVal == "gcd") tt = TestType::Gcd;
      else if (v->strVal == "cv") tt = TestType::Cv;
      else if (v->strVal == "eis") tt = TestType::Eis;
      else if (v->strVal == "unknown" || v->strVal.empty()) tt = TestType::Unknown;
      else return makeError(400, errc::TestType, "testType 只能是 gcd、cv 或 eis", "testType must be gcd, cv or eis", lang);
    }
  }
  if (tt == TestType::Eis) {
    return makeError(400, errc::TestType, "第一版不支持 EIS（交流阻抗）计算，可查看识别结果",
                     "EIS (impedance) calculations are not supported in this version; you can still view the detection result", lang);
  }
  if (tt == TestType::Unknown) {
    return makeError(400, errc::TestType, "无法确定测试类型（GCD 或 CV），请手动选择",
                     "The test type (GCD or CV) could not be determined; please select it manually", lang);
  }
  const std::string testTypeStr = tt == TestType::Gcd ? "GCD" : "CV";

  // ---- 列角色 ----
  int httpStatus = 400;
  std::string ec, zh, en;
  std::vector<int> roleToIdx;
  if (!buildRoleMap(root, det, static_cast<int>(d.columns.size()), roleToIdx, httpStatus, ec, zh, en)) {
    return makeError(httpStatus, ec.c_str(), zh, en, lang);
  }
  auto roleCol = [&](ColumnRole r) -> int { return roleToIdx[static_cast<size_t>(r)]; };
  auto colUnit = [&](int idx) -> std::string {
    if (idx < 0) return "";
    for (const auto& g : det.columns) if (g.index == idx) return g.unit;
    return "";
  };
  std::string unitOverride[7];
  if (const JsonValue* u = root.find("units")) {
    if (u->isObject()) {
      for (const auto& kv : u->obj) {
        ColumnRole r;
        if (roleFromName(kv.first, r) && kv.second.isString()) unitOverride[static_cast<size_t>(r)] = kv.second.strVal;
      }
    }
  }
  auto unitOf = [&](ColumnRole r) -> std::string {
    const std::string& ov = unitOverride[static_cast<size_t>(r)];
    if (!ov.empty()) return ov;
    const int idx = roleCol(r);
    return idx >= 0 ? colUnit(idx) : "";
  };

  // ---- 选项 ----
  CalcOptions opt;
  if (!parseOptions(root, opt, httpStatus, ec, zh, en)) {
    return makeError(httpStatus, ec.c_str(), zh, en, lang);
  }

  // ---- 参数（用户填写覆盖自动识别） ----
  double mass = det.massMg.found ? det.massMg.value : 0.0;
  double currentMa = det.currentMa.found ? det.currentMa.value : 0.0;
  double scanRate = det.scanRateMvS.found ? det.scanRateMvS.value : 0.0;
  double curDensity = det.currentDensityAperG.found ? det.currentDensityAperG.value : 0.0;
  bool present = false;
  if (!optNumber(root, "massMg", mass, present, httpStatus, ec, zh, en)) return makeError(httpStatus, ec.c_str(), zh, en, lang);
  if (!optNumber(root, "currentMa", currentMa, present, httpStatus, ec, zh, en)) return makeError(httpStatus, ec.c_str(), zh, en, lang);
  if (!optNumber(root, "scanRateMvS", scanRate, present, httpStatus, ec, zh, en)) return makeError(httpStatus, ec.c_str(), zh, en, lang);
  double curDensityReq = 0.0;
  if (!optNumber(root, "currentDensityAperG", curDensityReq, present, httpStatus, ec, zh, en)) return makeError(httpStatus, ec.c_str(), zh, en, lang);
  if (present) curDensity = curDensityReq;
  opt.massMg = mass;
  opt.currentMa = currentMa;
  opt.scanRateMvS = scanRate;
  std::string sampleName = det.sampleName;
  std::string note;
  if (!optString(root, "sampleName", sampleName, present, httpStatus, ec, zh, en)) return makeError(httpStatus, ec.c_str(), zh, en, lang);
  if (!optString(root, "note", note, present, httpStatus, ec, zh, en)) return makeError(httpStatus, ec.c_str(), zh, en, lang);

  const int tIdx = roleCol(ColumnRole::Time);
  const int vIdx = roleCol(ColumnRole::Voltage);
  const int iIdx = roleCol(ColumnRole::Current);
  const int jIdx = roleCol(ColumnRole::CurrentDensity);
  const int qIdx = roleCol(ColumnRole::Charge);
  const int cycIdx = roleCol(ColumnRole::Cycle);

  Json o = Json::object();
  o.set("ok", Json::boolean(true));
  o.set("testType", Json::str(testTypeStr));
  o.set("fileName", Json::str(fileName));
  o.set("sampleName", Json::str(sampleName));
  o.set("options", optionsJson(opt));

  std::vector<std::string> warnings;
  std::vector<std::string> errors;

  if (tt == TestType::Gcd) {
    if (tIdx < 0) return makeError(400, errc::BadColumn, "缺少时间列：请在列映射里指定 Time 列", "Time column is missing: please map a Time column", lang);
    if (vIdx < 0) return makeError(400, errc::BadColumn, "缺少电压列：请在列映射里指定 Voltage 列", "Voltage column is missing: please map a Voltage column", lang);
    GcdSeries s;
    if (!convertColumn(d.columns[static_cast<size_t>(tIdx)], unitOf(ColumnRole::Time), "s", s.t, httpStatus, ec, zh, en))
      return makeError(httpStatus, ec.c_str(), zh, en, lang);
    if (!convertColumn(d.columns[static_cast<size_t>(vIdx)], unitOf(ColumnRole::Voltage), "V", s.v, httpStatus, ec, zh, en))
      return makeError(httpStatus, ec.c_str(), zh, en, lang);
    if (iIdx >= 0) {
      if (!convertColumn(d.columns[static_cast<size_t>(iIdx)], unitOf(ColumnRole::Current), "A", s.i, httpStatus, ec, zh, en))
        return makeError(httpStatus, ec.c_str(), zh, en, lang);
    } else if (jIdx >= 0) {
      std::vector<double> j;
      if (!convertColumn(d.columns[static_cast<size_t>(jIdx)], unitOf(ColumnRole::CurrentDensity), "A/g", j, httpStatus, ec, zh, en))
        return makeError(httpStatus, ec.c_str(), zh, en, lang);
      const double massG = opt.massMg * 1e-3;  // mg → g
      if (!(massG > 0)) {
        return makeError(400, errc::AnalyzeFailed, "质量必须大于 0", "Mass must be greater than 0", lang);
      }
      s.i.resize(j.size());
      for (size_t k = 0; k < j.size(); ++k) s.i[k] = j[k] * massG;  // A/g × g = A
    } else if (curDensity > 0 && opt.massMg > 0 && !(opt.currentMa > 0)) {
      // 只有电流密度（参数行或恒定密度列，无电流列）时换算成恒定电流：A/g × mg = mA
      opt.currentMa = curDensity * opt.massMg;
    }
    if (qIdx >= 0) {
      if (!convertColumn(d.columns[static_cast<size_t>(qIdx)], unitOf(ColumnRole::Charge), "C", s.q, httpStatus, ec, zh, en))
        return makeError(httpStatus, ec.c_str(), zh, en, lang);
    }
    if (cycIdx >= 0) {
      const auto& v = d.columns[static_cast<size_t>(cycIdx)].values;
      s.cycle.resize(v.size());
      for (size_t k = 0; k < v.size(); ++k) {
        if (!std::isfinite(v[k])) s.cycle[k] = 0;
        else s.cycle[k] = static_cast<int>(std::llround(v[k]));
      }
    }
    const GcdResult res = analyzeGcd(s, opt);
    if (!res.ok) {
      const std::string zhErr = res.errors.empty() ? std::string("计算失败") : res.errors.front();
      return makeError(400, errc::AnalyzeFailed, zhErr, translateMessage(zhErr).en, lang);
    }
    const GcdCycleResult& main = res.main;
    Json result = Json::object();
    result.set("selectedIndex", Json::integer(res.selectedIndex));
    result.set("cycleCount", Json::integer(static_cast<long long>(res.cycles.size())));
    result.set("main", cycleJson(main));
    Json cyc = Json::array();
    for (const auto& c : res.cycles) cyc.push(cycleJson(c));
    result.set("cycles", cyc);
    result.set("droppedPoints", Json::integer(res.droppedPoints));
    o.set("result", result);
    for (const auto& w : res.warnings) warnings.push_back(w);

    MethodInfo mi;
    mi.testType = "GCD";
    mi.fileName = fileName;
    mi.sampleName = sampleName;
    mi.note = note;
    mi.opt = res.used;
    mi.hasGcd = true;
    mi.gcd = main;
    mi.cycleCount = static_cast<int>(res.cycles.size());
    mi.hasChargeColumn = s.hasCharge();
    Json method = Json::object();
    mi.lang = Lang::Zh;
    method.set("zh", Json::str(methodText(mi)));
    mi.lang = Lang::En;
    method.set("en", Json::str(methodText(mi)));
    o.set("method", method);
    Json nd = Json::object();
    nd.set("zh", Json::str(nonDefaultSummary(res.used, "GCD", Lang::Zh)));
    nd.set("en", Json::str(nonDefaultSummary(res.used, "GCD", Lang::En)));
    o.set("nonDefault", nd);
    const SeriesOut so = packSeries(s.t, s.v, s.i, s.q, s.cycle);
    Json series = Json::object();
    series.set("t", so.t);
    series.set("v", so.v);
    series.set("i", so.i);
    series.set("q", so.q);
    series.set("cycle", so.cycle);
    o.set("series", series);
  } else {
    if (vIdx < 0) return makeError(400, errc::BadColumn, "缺少电压列：请在列映射里指定 Voltage 列", "Voltage column is missing: please map a Voltage column", lang);
    if (iIdx < 0) return makeError(400, errc::BadColumn, "缺少电流列：请在列映射里指定 Current 列", "Current column is missing: please map a Current column", lang);
    CvSeries s;
    if (tIdx >= 0) {
      if (!convertColumn(d.columns[static_cast<size_t>(tIdx)], unitOf(ColumnRole::Time), "s", s.t, httpStatus, ec, zh, en))
        return makeError(httpStatus, ec.c_str(), zh, en, lang);
    }
    if (!convertColumn(d.columns[static_cast<size_t>(vIdx)], unitOf(ColumnRole::Voltage), "V", s.v, httpStatus, ec, zh, en))
      return makeError(httpStatus, ec.c_str(), zh, en, lang);
    if (!convertColumn(d.columns[static_cast<size_t>(iIdx)], unitOf(ColumnRole::Current), "A", s.i, httpStatus, ec, zh, en))
      return makeError(httpStatus, ec.c_str(), zh, en, lang);
    const CvResult res = analyzeCv(s, opt);
    if (!res.ok) {
      const std::string zhErr = res.errors.empty() ? std::string("计算失败") : res.errors.front();
      return makeError(400, errc::AnalyzeFailed, zhErr, translateMessage(zhErr).en, lang);
    }
    Json result = Json::object();
    result.set("deltaV", Json::number(res.deltaV));
    result.set("integral", Json::number(res.integral));
    result.set("capacitance", Json::number(res.capacitance));
    result.set("capacitanceTotal", Json::number(res.capacitanceTotal));
    result.set("scanRateVs", Json::number(res.scanRateVs));
    result.set("droppedPoints", Json::integer(res.droppedPoints));
    o.set("result", result);
    for (const auto& w : res.warnings) warnings.push_back(w);

    MethodInfo mi;
    mi.testType = "CV";
    mi.fileName = fileName;
    mi.sampleName = sampleName;
    mi.note = note;
    mi.opt = res.used;
    mi.hasCv = true;
    mi.cv = res;
    Json method = Json::object();
    mi.lang = Lang::Zh;
    method.set("zh", Json::str(methodText(mi)));
    mi.lang = Lang::En;
    method.set("en", Json::str(methodText(mi)));
    o.set("method", method);
    Json nd = Json::object();
    nd.set("zh", Json::str(nonDefaultSummary(res.used, "CV", Lang::Zh)));
    nd.set("en", Json::str(nonDefaultSummary(res.used, "CV", Lang::En)));
    o.set("nonDefault", nd);
    const SeriesOut so = packSeries(s.t, s.v, s.i, {}, {});
    Json series = Json::object();
    series.set("t", so.t);
    series.set("v", so.v);
    series.set("i", so.i);
    series.set("q", so.q);
    series.set("cycle", so.cycle);
    o.set("series", series);
  }
  o.set("warnings", messagesJson(warnings));
  o.set("errors", messagesJson(errors));
  ApiResult r;
  r.ok = true;
  r.json = o.dump();
  return r;
}

// ---------------------------------------------------------------------------
// 静态文件
// ---------------------------------------------------------------------------
std::string contentTypeOf(const std::string& path) {
  const size_t dot = path.find_last_of('.');
  std::string ext = dot == std::string::npos ? "" : path.substr(dot + 1);
  for (auto& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  if (ext == "html" || ext == "htm") return "text/html; charset=utf-8";
  if (ext == "css") return "text/css; charset=utf-8";
  if (ext == "js" || ext == "mjs") return "application/javascript; charset=utf-8";
  if (ext == "json") return "application/json; charset=utf-8";
  if (ext == "svg") return "image/svg+xml";
  if (ext == "png") return "image/png";
  if (ext == "jpg" || ext == "jpeg") return "image/jpeg";
  if (ext == "gif") return "image/gif";
  if (ext == "ico") return "image/x-icon";
  if (ext == "txt") return "text/plain; charset=utf-8";
  if (ext == "md") return "text/markdown; charset=utf-8";
  if (ext == "csv") return "text/csv; charset=utf-8";
  if (ext == "woff2") return "font/woff2";
  if (ext == "pdf") return "application/pdf";
  if (ext == "xml") return "application/xml; charset=utf-8";
  return "application/octet-stream";
}

std::string placeholderPage(Lang lang) {
  if (lang == Lang::En) {
    return "<!doctype html><html lang=\"en\"><head><meta charset=\"utf-8\"><title>Electrochem Data Studio</title></head>"
           "<body style=\"font-family:system-ui,sans-serif;max-width:640px;margin:64px auto;line-height:1.7\">"
           "<h1>Electrochem Data Studio</h1>"
           "<p>The backend is running, but the front-end files are not in place yet (web/index.html was not found).</p>"
           "<p>API endpoints: <code>POST /api/parse</code>, <code>POST /api/analyze</code>.</p>"
           "</body></html>";
  }
  return "<!doctype html><html lang=\"zh-CN\"><head><meta charset=\"utf-8\"><title>电化学数据工作台</title></head>"
         "<body style=\"font-family:system-ui,sans-serif;max-width:640px;margin:64px auto;line-height:1.7\">"
         "<h1>电化学数据工作台</h1>"
         "<p>本地服务已启动，但前端文件尚未就位（没有找到 web/index.html）。</p>"
         "<p>接口：<code>POST /api/parse</code>、<code>POST /api/analyze</code>。</p>"
         "</body></html>";
}

std::string percentDecode(const std::string& s) {
  std::string out;
  out.reserve(s.size());
  for (size_t k = 0; k < s.size(); ++k) {
    if (s[k] == '%' && k + 2 < s.size() && std::isxdigit(static_cast<unsigned char>(s[k + 1])) &&
        std::isxdigit(static_cast<unsigned char>(s[k + 2]))) {
      const std::string hex = s.substr(k + 1, 2);
      out.push_back(static_cast<char>(std::strtol(hex.c_str(), nullptr, 16)));
      k += 2;
    } else {
      out.push_back(s[k]);
    }
  }
  return out;
}

StaticResult handleStatic(const std::string& method, const std::string& urlPath, const std::string& webRoot, Lang lang) {
  StaticResult r;
  if (method != "GET" && method != "HEAD") {
    r.status = 405;
    r.ok = false;
    r.errorCode = errc::Method;
    r.errorZh = "只支持 GET / HEAD";
    r.errorEn = "Only GET / HEAD are supported";
    return r;
  }
  std::string path = urlPath;
  const size_t q = path.find('?');
  if (q != std::string::npos) path = path.substr(0, q);
  const size_t hash = path.find('#');
  if (hash != std::string::npos) path = path.substr(0, hash);
  path = percentDecode(path);

  // 路径安全：禁止绝对路径、上跳、反斜杠、盘符、NUL
  auto forbidden = [](const std::string& p) {
    if (p.find("..") != std::string::npos) return true;
    if (p.find('\\') != std::string::npos) return true;
    if (p.find(':') != std::string::npos) return true;
    if (p.find('\0') != std::string::npos) return true;
    return false;
  };
  auto notFound = [&](const char* zh, const char* en) {
    StaticResult n;
    n.status = 404;
    n.ok = false;
    n.errorCode = errc::NotFound;
    n.errorZh = zh;
    n.errorEn = en;
    n.contentType = "text/plain; charset=utf-8";
    n.content = lang == Lang::Zh ? zh : en;
    return n;
  };
  if (forbidden(path)) return notFound("路径不合法", "Invalid path");

  while (!path.empty() && path[0] == '/') path.erase(0, 1);
  if (path.empty()) path = "index.html";
  const bool wantIndex = (path == "index.html");

  namespace fs = std::filesystem;
  const fs::path root(webRoot);
  std::error_code fsec;
  if (!fs::is_directory(root, fsec)) {
    if (wantIndex) {
      r.status = 200;
      r.contentType = "text/html; charset=utf-8";
      r.content = placeholderPage(lang);
      return r;
    }
    return notFound("服务目录不存在", "Web root does not exist");
  }
  const fs::path full = root / fs::path(path);
  // 解析后必须仍在 webRoot 之下
  const fs::path canonRoot = fs::weakly_canonical(root, fsec);
  const fs::path canonFull = fs::weakly_canonical(full, fsec);
  std::string rs = canonRoot.generic_string(), fs2 = canonFull.generic_string();
  if (rs.empty() || fs2.rfind(rs, 0) != 0 || (fs2.size() > rs.size() && fs2[rs.size()] != '/')) {
    return notFound("路径不合法", "Invalid path");
  }
  if (!fs::is_regular_file(canonFull, fsec)) {
    if (wantIndex) {
      r.status = 200;
      r.contentType = "text/html; charset=utf-8";
      r.content = placeholderPage(lang);
      return r;
    }
    return notFound("文件不存在", "File not found");
  }
  std::ifstream in(canonFull, std::ios::binary);
  if (!in) return notFound("文件无法读取", "File cannot be read");
  std::string data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  r.status = 200;
  r.ok = true;
  r.contentType = contentTypeOf(path);
  r.content = std::move(data);
  return r;
}

// ---------------------------------------------------------------------------
// 导出：/api/report、/api/batch（D9）
// ---------------------------------------------------------------------------
namespace {

Json jsonValueToJson(const JsonValue& v) {
  switch (v.kind) {
    case JsonValue::Kind::Null: return Json::null();
    case JsonValue::Kind::Bool: return Json::boolean(v.boolVal);
    case JsonValue::Kind::Number: return Json::number(v.numVal);
    case JsonValue::Kind::String: return Json::str(v.strVal);
    case JsonValue::Kind::Array: {
      Json a = Json::array();
      for (const auto& x : v.arr) a.push(jsonValueToJson(x));
      return a;
    }
    case JsonValue::Kind::Object: {
      Json o = Json::object();
      for (const auto& kv : v.obj) o.set(kv.first, jsonValueToJson(kv.second));
      return o;
    }
  }
  return Json::null();
}

ApiFile fileError(const ApiResult& r) {
  ApiFile f;
  f.ok = false;
  f.httpStatus = r.ok ? 400 : r.httpStatus;
  f.contentType = "application/json; charset=utf-8";
  f.json = r.json;
  return f;
}

std::string errTextFor(const ApiResult& r, Lang lang) {
  if (lang == Lang::En && !r.errorEn.empty()) return r.errorEn;
  if (lang == Lang::Zh && !r.errorZh.empty()) return r.errorZh;
  if (!r.message.empty()) return r.message;
  return r.errorZh.empty() ? r.errorEn : r.errorZh;
}

// 批量 zip 里的子目录名：去掉目录部分和扩展名，替换文件系统特殊字符，按 UTF-8 边界截断
std::string sanitizeBatchBase(const std::string& fileName) {
  std::string base = fileName;
  const size_t slash = base.find_last_of("/\\");
  if (slash != std::string::npos) base = base.substr(slash + 1);
  const size_t dot = base.find_last_of('.');
  if (dot != std::string::npos && dot > 0) base = base.substr(0, dot);
  std::string out;
  for (unsigned char c : base) {
    if (c < 0x20 || c == 0x7f) continue;
    if (c == '<' || c == '>' || c == ':' || c == '"' || c == '|' || c == '?' || c == '*' || c == '/' || c == '\\') {
      out.push_back('_');
    } else if (c == ' ' || c == '\t') {
      out.push_back('_');
    } else {
      out.push_back(static_cast<char>(c));
    }
  }
  while (!out.empty() && (out.front() == '.' || out.front() == ' ' || out.front() == '_')) out.erase(out.begin());
  while (!out.empty() && (out.back() == '.' || out.back() == ' ' || out.back() == '_')) out.pop_back();
  if (out.empty()) out = "file";
  if (out.size() > 48) {
    size_t n = 48;
    while (n > 0 && (static_cast<unsigned char>(out[n]) & 0xC0) == 0x80) --n;
    out = out.substr(0, n);
  }
  return out;
}

}  // namespace

ApiFile handleReport(const std::string& body, Lang lang) {
  JsonValue root;
  std::string perr;
  if (!parseJson(body, root, perr) || !root.isObject()) {
    return fileError(makeError(400, errc::BadJson, "请求体不是合法的 JSON 对象", "The request body is not a valid JSON object", lang));
  }
  Lang rlang = lang;
  {
    std::string lv;
    if (root.getString("lang", lv)) {
      if (lv == "en") rlang = Lang::En;
      else if (lv == "zh") rlang = Lang::Zh;
    }
  }
  std::string format = "html";
  if (const JsonValue* fv = root.find("format")) {
    if (!fv->isString() || (fv->strVal != "html" && fv->strVal != "csv")) {
      return fileError(makeError(400, errc::BadOption, "format 只能是 html 或 csv", "format must be html or csv", rlang));
    }
    format = fv->strVal;
  }
  ApiResult a = handleAnalyze(body, rlang);
  if (!a.ok) return fileError(a);
  ApiFile f;
  f.ok = true;
  f.httpStatus = 200;
  if (format == "html") {
    f.contentType = "text/html; charset=utf-8";
    f.fileName = "REPORT.html";
    f.body = buildReportHtml(a.json, rlang);
  } else {
    f.contentType = "text/csv; charset=utf-8";
    f.fileName = "result.csv";
    f.body = buildResultCsv(a.json, rlang);
  }
  if (f.body.empty()) {
    return fileError(makeError(500, errc::Internal, "生成导出文件失败", "Failed to generate the export file", rlang));
  }
  return f;
}

ApiFile handleBatch(const std::string& body, Lang lang) {
  JsonValue root;
  std::string perr;
  if (!parseJson(body, root, perr) || !root.isObject()) {
    return fileError(makeError(400, errc::BadJson, "请求体不是合法的 JSON 对象", "The request body is not a valid JSON object", lang));
  }
  Lang blang = lang;
  {
    std::string lv;
    if (root.getString("lang", lv)) {
      if (lv == "en") blang = Lang::En;
      else if (lv == "zh") blang = Lang::Zh;
    }
  }
  const JsonValue* files = root.find("files");
  if (!files || !files->isArray()) {
    return fileError(makeError(400, errc::MissingParam, "缺少 files 数组", "files array is missing", blang));
  }
  if (files->arr.empty()) {
    return fileError(makeError(400, errc::MissingParam, "files 不能为空", "files must not be empty", blang));
  }
  if (files->arr.size() > kMaxBatchFiles) {
    return fileError(makeError(400, errc::TooManyFiles, "单次批量最多 50 个文件", "At most 50 files per batch", blang));
  }

  std::vector<ZipEntry> entries;
  std::vector<BatchSummaryRow> rows;
  rows.reserve(files->arr.size());
  for (size_t i = 0; i < files->arr.size(); ++i) {
    const JsonValue& entry = files->arr[i];
    std::string fn;
    if (!(entry.isObject() && entry.getString("fileName", fn) && !fn.empty())) {
      char fb[32];
      std::snprintf(fb, sizeof(fb), "file%02u", static_cast<unsigned>(i + 1));
      fn = fb;
    }
    BatchSummaryRow row;
    row.fileName = fn;
    if (!entry.isObject()) {
      row.errorMessage = blang == Lang::En ? "Each file entry must be a JSON object"
                                          : "文件条目必须是 JSON 对象";
      rows.push_back(row);
      continue;
    }
    const ApiResult a = handleAnalyze(jsonValueToJson(entry).dump(), blang);
    if (!a.ok) {
      row.errorMessage = errTextFor(a, blang);
      rows.push_back(row);
      continue;
    }
    row.analysisJson = a.json;
    char prefix[16];
    std::snprintf(prefix, sizeof(prefix), "%02u_", static_cast<unsigned>(i + 1));
    const std::string dir = prefix + sanitizeBatchBase(fn);
    ZipEntry html;
    html.name = dir + "/REPORT.html";
    html.data = buildReportHtml(a.json, blang);
    ZipEntry csv;
    csv.name = dir + "/result.csv";
    csv.data = buildResultCsv(a.json, blang);
    entries.push_back(std::move(html));
    entries.push_back(std::move(csv));
    rows.push_back(row);
  }

  ZipEntry summary;
  summary.name = "summary.csv";
  summary.data = buildSummaryCsv(rows, blang);
  entries.push_back(std::move(summary));

  ApiFile f;
  std::string zip, zerr;
  if (!makeZip(entries, zip, zerr)) {
    return fileError(makeError(500, errc::Internal, "打包 zip 失败：" + zerr, "Failed to build zip: " + zerr, blang));
  }
  f.ok = true;
  f.httpStatus = 200;
  f.contentType = "application/zip";
  f.fileName = "eds-batch.zip";
  f.body = std::move(zip);
  return f;
}

}  // namespace eds
