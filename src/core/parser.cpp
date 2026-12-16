#include "eds/parser.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

#include "eds/text.hpp"
#include "eds/units.hpp"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace eds {
namespace {

constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

std::string trim(std::string_view s) {
  size_t a = 0, b = s.size();
  while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
  while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
  return std::string(s.substr(a, b - a));
}

std::string lower(std::string s) {
  for (char& c : s) {
    if (static_cast<unsigned char>(c) < 0x80) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  return s;
}

bool startsWith(const std::string& s, const std::string& p) {
  return s.size() >= p.size() && s.compare(0, p.size(), p) == 0;
}

std::vector<std::string> splitLines(const std::string& text) {
  std::vector<std::string> lines;
  std::string cur;
  for (size_t i = 0; i < text.size(); ++i) {
    const char c = text[i];
    if (c == '\n') {
      if (!cur.empty() && cur.back() == '\r') cur.pop_back();
      lines.push_back(cur);
      cur.clear();
    } else if (c == '\r') {
      // 孤立 \r 当作换行
      if (i + 1 < text.size() && text[i + 1] == '\n') continue;
      lines.push_back(cur);
      cur.clear();
    } else {
      cur.push_back(c);
    }
  }
  if (!cur.empty()) {
    if (cur.back() == '\r') cur.pop_back();
    lines.push_back(cur);
  }
  return lines;
}

int countDelimiterOutsideQuotes(const std::string& line, char d) {
  int n = 0;
  bool inQuote = false;
  for (char c : line) {
    if (c == '"') inQuote = !inQuote;
    else if (!inQuote && c == d) ++n;
  }
  return n;
}

// 分隔符嗅探：优先 制表符，其次分号，再逗号；都没有时看空白分隔
char sniffDelimiter(const std::vector<std::string>& lines) {
  int tab = 0, semi = 0, comma = 0;
  for (const auto& l : lines) {
    const std::string t = trim(l);
    if (t.empty() || t[0] == '#') continue;
    if (countDelimiterOutsideQuotes(t, '\t') > 0) ++tab;
    if (countDelimiterOutsideQuotes(t, ';') > 0) ++semi;
    if (countDelimiterOutsideQuotes(t, ',') > 0) ++comma;
  }
  if (tab > 0 && tab >= comma) return '\t';
  if (semi > 0 && semi >= comma) return ';';
  if (comma > 0) return ',';
  return ' ';
}

std::vector<std::string> splitLine(const std::string& line, char delim) {
  std::vector<std::string> out;
  if (delim == ' ') {
    // 空白分隔：压缩连续空白，支持引号
    std::string cur;
    bool inQuote = false;
    for (char c : line) {
      if (c == '"') {
        inQuote = !inQuote;
        continue;
      }
      if (!inQuote && (c == ' ' || c == '\t')) {
        if (!cur.empty()) {
          out.push_back(cur);
          cur.clear();
        }
      } else {
        cur.push_back(c);
      }
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
  }
  std::string cur;
  bool inQuote = false;
  for (size_t i = 0; i < line.size(); ++i) {
    const char c = line[i];
    if (c == '"') {
      if (inQuote && i + 2 < line.size() && line[i + 1] == '"' && line[i + 2] == '"') {
        cur.push_back('"');
        i += 2;
      } else {
        inQuote = !inQuote;
      }
    } else if (!inQuote && c == delim) {
      out.push_back(cur);
      cur.clear();
    } else {
      cur.push_back(c);
    }
  }
  out.push_back(cur);
  for (auto& s : out) s = trim(s);
  return out;
}

// 参数行：key sep value，key 是已知参数名；返回 {key,value}
std::optional<ParsedParameter> matchParameter(std::string_view rawLine) {
  std::string t = trim(rawLine);
  if (t.empty()) return std::nullopt;
  // 去掉前导注释符
  while (!t.empty() && (t[0] == '#' || t[0] == '%')) t = trim(std::string_view(t).substr(1));
  if (t.size() > 2 && t[0] == '/' && t[1] == '/') t = trim(std::string_view(t).substr(2));
  if (t.empty()) return std::nullopt;

  static const char* kKeys[] = {"scan rate", "scan rate value", "scanrate", "scan_rate", "scan speed",
                                "sweep rate", "mass", "active mass", "current", "current density",
                                "active material mass", "sweeprate", "mass loading", "loading"};
  std::string keyPart, valPart;
  bool haveSep = false;
  // 先找冒号/等号
  size_t pos = t.find_first_of(":=");
  if (pos != std::string::npos) {
    keyPart = trim(std::string_view(t).substr(0, pos));
    valPart = trim(std::string_view(t).substr(pos + 1));
    haveSep = true;
  } else if (t.find(',') != std::string::npos) {
    // m, 2.0, mg
    auto cells = splitLine(t, ',');
    if (cells.size() >= 2) {
      keyPart = trim(cells[0]);
      for (size_t i = 1; i < cells.size(); ++i) {
        if (!valPart.empty()) valPart += " ";
        valPart += trim(cells[i]);
      }
      haveSep = true;
    }
  } else if (t.find('\t') != std::string::npos) {
    auto cells = splitLine(t, '\t');
    if (cells.size() >= 2) {
      keyPart = trim(cells[0]);
      for (size_t i = 1; i < cells.size(); ++i) {
        if (!valPart.empty()) valPart += " ";
        valPart += trim(cells[i]);
      }
      haveSep = true;
    }
  } else {
    // "mass 2.0 mg"：已知 key + 空格 + 值
    const std::string tl = lower(t);
    for (const char* k : kKeys) {
      const std::string kl = k;
      if (tl.size() > kl.size() + 1 && startsWith(tl, kl) && std::isspace(static_cast<unsigned char>(tl[kl.size()]))) {
        keyPart = trim(std::string_view(t).substr(0, kl.size()));
        valPart = trim(std::string_view(t).substr(kl.size()));
        haveSep = true;
        break;
      }
    }
  }
  if (!haveSep) return std::nullopt;
  const std::string kl = lower(keyPart);
  bool isKnown = false;
  for (const char* k : kKeys) {
    if (kl == k) {
      isKnown = true;
      break;
    }
  }
  if (!isKnown) return std::nullopt;
  // 值必须包含数字，避免把正文说明误当参数
  bool hasDigit = false;
  for (char c : valPart) {
    if (std::isdigit(static_cast<unsigned char>(c))) {
      hasDigit = true;
      break;
    }
  }
  if (!hasDigit) return std::nullopt;
  ParsedParameter p;
  p.key = keyPart;
  p.value = valPart;
  return p;
}

// 表头判断：至少一个单元格不是数值，且不是所有单元格都能解析为数字
bool isHeaderRow(const std::vector<std::string>& cells) {
  bool anyNonNumeric = false;
  for (const auto& c : cells) {
    if (c.empty()) continue;
    if (!parseNumber(c)) {
      anyNonNumeric = true;
      break;
    }
  }
  return anyNonNumeric;
}

std::string readFileBytes(const std::string& utf8Path, bool& ok) {
  ok = false;
#if defined(_WIN32)
  int wlen = MultiByteToWideChar(CP_UTF8, 0, utf8Path.data(), static_cast<int>(utf8Path.size()), nullptr, 0);
  if (wlen <= 0) return {};
  std::wstring wpath(static_cast<size_t>(wlen), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, utf8Path.data(), static_cast<int>(utf8Path.size()), &wpath[0], wlen);
  std::ifstream in(wpath.c_str(), std::ios::binary);
#else
  std::ifstream in(utf8Path, std::ios::binary);
#endif
  if (!in) return {};
  std::string data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  ok = true;
  return data;
}

}  // namespace

ParsedData parseText(const std::string& text) {
  ParsedData out;
  const auto lines = splitLines(text);
  out.stats.totalLines = static_cast<int>(lines.size());
  if (lines.empty()) {
    out.error = "文件为空，无法解析";
    return out;
  }
  const char delim = sniffDelimiter(lines);
  out.delimiter = delim;

  bool headerDone = false;
  bool headerTried = false;
  std::vector<std::vector<std::string>> dataCells;
  std::vector<int> dataLineNo;

  for (size_t i = 0; i < lines.size(); ++i) {
    const int lineNo = static_cast<int>(i) + 1;
    std::string t = trim(lines[i]);
    if (t.empty()) continue;

    // 整行注释
    if (t[0] == '#' || t[0] == '%' || (t.size() > 1 && t[0] == '/' && t[1] == '/')) {
      ++out.stats.commentLines;
      if (auto p = matchParameter(t)) {
        p->line = lineNo;
        out.parameters.push_back(*p);
        ++out.stats.parameterLines;
      }
      continue;
    }
    // 行内注释：先去掉  " #..."（但保留引号内）
    {
      bool inQuote = false;
      for (size_t k = 0; k < t.size(); ++k) {
        if (t[k] == '"') inQuote = !inQuote;
        else if (!inQuote && t[k] == '#' && k > 0 && std::isspace(static_cast<unsigned char>(t[k - 1]))) {
          t = trim(std::string_view(t).substr(0, k));
          break;
        }
      }
    }
    // 非注释行的参数（"mass, 2.0 mg"）
    if (auto p = matchParameter(t)) {
      p->line = lineNo;
      out.parameters.push_back(*p);
      ++out.stats.parameterLines;
      continue;
    }

    auto cells = splitLine(t, delim);
    // 列数太少的杂行（如 "Instrument: CHI760E"）当说明跳过
    if (cells.size() == 1 && !parseNumber(cells[0])) {
      ++out.stats.skippedRows;
      continue;
    }
    // 表头只在第一个数据行之前判断一次；一旦开始收数据就不再判表头
    if (!headerTried) {
      headerTried = true;
      if (isHeaderRow(cells)) {
        // 建列
        for (size_t c = 0; c < cells.size(); ++c) {
          ParsedColumn col;
          col.index = static_cast<int>(c);
          const NameAndUnit nu = splitNameUnit(cells[c]);
          col.name = nu.name.empty() ? ("Column " + std::to_string(c + 1)) : nu.name;
          col.unit = nu.unit;
          out.columns.push_back(col);
        }
        headerDone = true;
        out.hasHeader = true;
        ++out.stats.headerLines;
        continue;
      }
      // 无表头：按第一行数据建列
      for (size_t c = 0; c < cells.size(); ++c) {
        ParsedColumn col;
        col.index = static_cast<int>(c);
        col.name = "Column " + std::to_string(c + 1);
        out.columns.push_back(col);
      }
      out.hasHeader = false;
      out.warnings.push_back("未检测到表头行，列名按位置自动命名，请确认列映射");
      dataCells.push_back(cells);
      dataLineNo.push_back(lineNo);
      continue;
    }
    dataCells.push_back(cells);
    dataLineNo.push_back(lineNo);
  }

  if (!headerDone && out.columns.empty() && dataCells.empty()) {
    out.error = "没有找到数据行（文件可能只有注释或参数行）";
    return out;
  }

  // 统一列数（按最宽表头或数据）
  size_t nCols = out.columns.size();
  for (const auto& r : dataCells) nCols = std::max(nCols, r.size());
  if (out.columns.size() < nCols) {
    for (size_t c = out.columns.size(); c < nCols; ++c) {
      ParsedColumn col;
      col.index = static_cast<int>(c);
      col.name = "Column " + std::to_string(c + 1);
      out.columns.push_back(col);
    }
  }
  for (auto& col : out.columns) col.values.reserve(dataCells.size());

  for (size_t r = 0; r < dataCells.size(); ++r) {
    const auto& cells = dataCells[r];
    // 重复表头、仪器脚注等：超过一半单元格非数值 → 跳过
    int numeric = 0, nonEmpty = 0;
    for (const auto& c : cells) {
      if (c.empty()) continue;
      ++nonEmpty;
      if (parseNumber(c)) ++numeric;
    }
    if (nonEmpty > 0 && numeric * 2 < nonEmpty) {
      ++out.stats.skippedRows;
      continue;
    }
    ParsedRow row;
    row.line = dataLineNo[r];
    row.cells = cells;
    for (size_t c = 0; c < out.columns.size(); ++c) {
      double v = kNaN;
      if (c < cells.size()) {
        if (auto n = parseNumber(cells[c])) v = *n;
        else if (!cells[c].empty()) ++out.stats.badValueCells;
      }
      out.columns[c].values.push_back(v);
    }
    out.rows.push_back(std::move(row));
    ++out.stats.dataRows;
  }

  if (out.stats.dataRows == 0) {
    out.error = "没有可解析的数据行";
    return out;
  }
  out.ok = true;
  return out;
}

ParsedData parseFile(const std::string& utf8Path) {
  ParsedData out;
  bool fileOk = false;
  const std::string bytes = readFileBytes(utf8Path, fileOk);
  if (!fileOk) {
    out.error = "无法打开文件：" + utf8Path;
    return out;
  }
  const DecodedText dec = decodeToUtf8(bytes);
  if (!dec.ok) {
    out.error = dec.error;
    return out;
  }
  out = parseText(dec.text);
  switch (dec.encoding) {
    case Encoding::Utf8: out.encoding = "utf-8"; break;
    case Encoding::Utf16LE: out.encoding = "utf-16le"; break;
    case Encoding::Utf16BE: out.encoding = "utf-16be"; break;
    case Encoding::Gb18030: out.encoding = "gb18030"; break;
    case Encoding::Latin1: out.encoding = "latin1"; break;
  }
  return out;
}

}  // namespace eds
