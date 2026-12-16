#include "eds/units.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

namespace eds {
namespace {

std::string trimCopy(std::string_view s) {
  size_t a = 0, b = s.size();
  while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
  while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
  return std::string(s.substr(a, b - a));
}

std::string toLowerAscii(std::string s) {
  for (char& c : s) {
    if (static_cast<unsigned char>(c) < 0x80) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  return s;
}

void replaceAll(std::string& s, const std::string& from, const std::string& to) {
  if (from.empty()) return;
  size_t pos = 0;
  while ((pos = s.find(from, pos)) != std::string::npos) {
    s.replace(pos, from.size(), to);
    pos += to.size();
  }
}

bool endsWith(const std::string& s, const std::string& suf) {
  return s.size() >= suf.size() && s.compare(s.size() - suf.size(), suf.size(), suf) == 0;
}

std::string normalizeUnit(std::string_view raw) {
  std::string s;
  for (char ch : raw) {
    const unsigned char c = static_cast<unsigned char>(ch);
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
    s.push_back(static_cast<char>(std::tolower(c)));
  }
  replaceAll(s, "\xC2\xB5", "u");  // µ
  replaceAll(s, "\xCE\xBC", "u");  // μ
  replaceAll(s, "·", "");
  replaceAll(s, "\xC2\xB7", "");
  replaceAll(s, "*", "");
  replaceAll(s, "^", "");
  if (endsWith(s, "s-1") && s.size() > 3) {
    s = s.substr(0, s.size() - 3) + "/s";
  } else if (endsWith(s, "g-1") && s.size() > 3) {
    s = s.substr(0, s.size() - 3) + "/g";
  } else if (endsWith(s, "cm-2") && s.size() > 5) {
    s = s.substr(0, s.size() - 5) + "/cm2";
  }
  return s;
}

struct UnitDef {
  const char* key;
  Dimension dim;
  const char* family;
  double factor;
  const char* canonical;
};

const UnitDef kUnits[] = {
    // time base s
    {"s", Dimension::Time, "time", 1.0, "s"},
    {"sec", Dimension::Time, "time", 1.0, "s"},
    {"ms", Dimension::Time, "time", 1e-3, "ms"},
    {"min", Dimension::Time, "time", 60.0, "min"},
    {"h", Dimension::Time, "time", 3600.0, "h"},
    {"hr", Dimension::Time, "time", 3600.0, "h"},
    // voltage base V
    {"v", Dimension::Voltage, "voltage", 1.0, "V"},
    {"mv", Dimension::Voltage, "voltage", 1e-3, "mV"},
    // current base A
    {"a", Dimension::Current, "current", 1.0, "A"},
    {"ma", Dimension::Current, "current", 1e-3, "mA"},
    {"ua", Dimension::Current, "current", 1e-6, "uA"},
    // mass base g
    {"g", Dimension::Mass, "mass", 1.0, "g"},
    {"mg", Dimension::Mass, "mass", 1e-3, "mg"},
    {"ug", Dimension::Mass, "mass", 1e-6, "ug"},
    // scan rate base V/s
    {"v/s", Dimension::ScanRate, "scanrate", 1.0, "V/s"},
    {"mv/s", Dimension::ScanRate, "scanrate", 1e-3, "mV/s"},
    // 文件名里的紧凑写法（去斜杠）：20mvs、0.02vs
    {"mvs", Dimension::ScanRate, "scanrate", 1e-3, "mV/s"},
    {"vs", Dimension::ScanRate, "scanrate", 1.0, "V/s"},
    // current density: per mass (base A/g) and per area (base A/cm2), not interchangeable
    {"a/g", Dimension::CurrentDensity, "a/g", 1.0, "A/g"},
    {"ma/g", Dimension::CurrentDensity, "a/g", 1e-3, "mA/g"},
    {"ua/g", Dimension::CurrentDensity, "a/g", 1e-6, "uA/g"},
    {"a/cm2", Dimension::CurrentDensity, "a/cm2", 1.0, "A/cm2"},
    {"ma/cm2", Dimension::CurrentDensity, "a/cm2", 1e-3, "mA/cm2"},
    {"ua/cm2", Dimension::CurrentDensity, "a/cm2", 1e-6, "uA/cm2"},
    // charge base C
    {"c", Dimension::Charge, "charge", 1.0, "C"},
    {"mc", Dimension::Charge, "charge", 1e-3, "mC"},
    {"mah", Dimension::Charge, "charge", 3.6, "mAh"},
    {"ah", Dimension::Charge, "charge", 3600.0, "Ah"},
    // frequency (EIS only; detected to reject unsupported files)
    {"hz", Dimension::Frequency, "frequency", 1.0, "Hz"},
};

const UnitDef* lookupNormalized(const std::string& norm) {
  for (const auto& u : kUnits) {
    if (norm == u.key) return &u;
  }
  return nullptr;
}

bool isMissingToken(const std::string& lower) {
  return lower.empty() || lower == "na" || lower == "n/a" || lower == "nan" || lower == "null" ||
         lower == "none" || lower == "--" || lower == "-";
}

}  // namespace

std::optional<UnitInfo> findUnit(std::string_view unit) {
  const std::string norm = normalizeUnit(unit);
  const UnitDef* u = lookupNormalized(norm);
  if (!u) return std::nullopt;
  UnitInfo info;
  info.dim = u->dim;
  info.family = u->family;
  info.factor = u->factor;
  info.canonical = u->canonical;
  return info;
}

std::optional<double> convertUnit(double value, std::string_view fromUnit, std::string_view toUnit) {
  const auto a = findUnit(fromUnit);
  const auto b = findUnit(toUnit);
  if (!a || !b) return std::nullopt;
  if (a->family != b->family) return std::nullopt;
  return value * a->factor / b->factor;
}

std::optional<double> parseNumber(std::string_view s) {
  std::string t = trimCopy(s);
  if (t.empty()) return std::nullopt;
  const std::string lower = toLowerAscii(t);
  if (isMissingToken(lower)) return std::nullopt;
  // from_chars 不接受前导 '+'
  size_t start = 0;
  if (t[0] == '+') start = 1;
  if (start >= t.size()) return std::nullopt;
  double v = 0.0;
  const char* first = t.data() + start;
  const char* last = t.data() + t.size();
  auto res = std::from_chars(first, last, v);
  if (res.ec != std::errc() || res.ptr != last) return std::nullopt;
  if (!std::isfinite(v)) return std::nullopt;
  return v;
}

NameAndUnit splitNameUnit(std::string_view columnName) {
  std::string s = trimCopy(columnName);
  const size_t open = s.find_last_of("([");
  if (open != std::string::npos) {
    const size_t close = s.find_last_of(")]");
    if (close != std::string::npos && close > open) {
      const std::string inside = trimCopy(std::string_view(s).substr(open + 1, close - open - 1));
      if (inside.size() <= 24 && findUnit(inside)) {
        return {trimCopy(std::string_view(s).substr(0, open)), inside};
      }
    }
  }
  const size_t slash = s.find_last_of('/');
  if (slash != std::string::npos && slash > 0) {
    const std::string unit = trimCopy(std::string_view(s).substr(slash + 1));
    if (unit.size() <= 16 && findUnit(unit)) {
      return {trimCopy(std::string_view(s).substr(0, slash)), unit};
    }
  }
  return {s, ""};
}

ColumnRole matchColumnRole(std::string_view columnName) {
  const NameAndUnit nu = splitNameUnit(columnName);
  // 括号里不是已知单位时，匹配角色前仍去掉括号内容（如 "Time (fortnight)" → "Time"）
  std::string roleName = nu.name;
  if (nu.unit.empty()) {
    const size_t paren = roleName.find_first_of("([");
    if (paren != std::string::npos) roleName = trimCopy(std::string_view(roleName).substr(0, paren));
  }
  const std::string lower = toLowerAscii(roleName);
  // 按空白/下划线/连字符/点 拆 token；若最后一个 token 是单位则去掉
  std::vector<std::string> tokens;
  std::string cur;
  auto flush = [&]() {
    if (!cur.empty()) {
      tokens.push_back(cur);
      cur.clear();
    }
  };
  for (char ch : lower) {
    const unsigned char c = static_cast<unsigned char>(ch);
    if (c == ' ' || c == '\t' || c == '_' || c == '-' || c == '.' || c == '/' || c == ':') {
      flush();
    } else {
      cur.push_back(ch);
    }
  }
  flush();
  if (tokens.size() >= 2 && findUnit(tokens.back())) tokens.pop_back();
  std::string key;
  for (const auto& tk : tokens) key += tk;

  const bool unitIsDensity = !nu.unit.empty() && findUnit(nu.unit) &&
                             findUnit(nu.unit)->dim == Dimension::CurrentDensity;

  if (key == "time" || key == "t" || key == "时间") return ColumnRole::Time;
  if (key == "voltage" || key == "volt" || key == "v" || key == "e" || key == "ewe" ||
      key == "potential" || key == "电压" || key == "电位" ||
      key.find("vsagagcl") != std::string::npos || key.find("vsagagcl") != std::string::npos) {
    return ColumnRole::Voltage;
  }
  if (key == "current" || key == "i" || key == "电流") {
    return unitIsDensity ? ColumnRole::CurrentDensity : ColumnRole::Current;
  }
  if (key == "currentdensity" || key == "密度电流") return ColumnRole::CurrentDensity;
  if (key == "charge" || key == "capacity" || key == "q" || key == "容量") return ColumnRole::Charge;
  if (key == "cycle" || key == "cyclenumber" || key == "cycleno" || key == "圈" || key == "圈数" ||
      key == "循环" || key == "循环圈数") {
    return ColumnRole::Cycle;
  }
  if (key == "frequency" || key == "freq" || key == "f" || key == "频率" ||
      key.rfind("frequency", 0) == 0) {
    return ColumnRole::Frequency;
  }
  return ColumnRole::Unknown;
}

std::optional<Quantity> parseQuantity(std::string_view s) {
  const std::string t = trimCopy(s);
  if (t.empty()) return std::nullopt;
  // 数字前缀：+ - . e/E 数字
  size_t i = 0;
  while (i < t.size()) {
    const char c = t[i];
    if (std::isdigit(static_cast<unsigned char>(c)) || c == '+' || c == '-' || c == '.' || c == 'e' ||
        c == 'E') {
      ++i;
    } else {
      break;
    }
  }
  if (i == 0) return std::nullopt;
  const auto v = parseNumber(std::string_view(t).substr(0, i));
  if (!v) return std::nullopt;
  Quantity q;
  q.value = *v;
  q.unit = trimCopy(std::string_view(t).substr(i));
  return q;
}

const char* dimensionName(Dimension d) {
  switch (d) {
    case Dimension::Time: return "time";
    case Dimension::Voltage: return "voltage";
    case Dimension::Current: return "current";
    case Dimension::Mass: return "mass";
    case Dimension::ScanRate: return "scanRate";
    case Dimension::CurrentDensity: return "currentDensity";
    case Dimension::Charge: return "charge";
    case Dimension::Frequency: return "frequency";
    default: return "unknown";
  }
}

}  // namespace eds
