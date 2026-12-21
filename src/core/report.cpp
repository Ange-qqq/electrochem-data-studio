// 导出模块：自包含 HTML 报告（手写内联 SVG 曲线，无外链）、结果 CSV、批量汇总 CSV。
// 输入是 /api/analyze 的成功响应 JSON，因此报告里的数字与界面、方法学文本完全同源。
#include "eds/report.hpp"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "eds/jsonread.hpp"
#include "eds/version.hpp"

namespace eds {

namespace {

std::string pick(Lang lang, const std::string& zh, const std::string& en) {
  return lang == Lang::En ? en : zh;
}

std::string escHtml(const std::string& s) {
  std::string o;
  o.reserve(s.size() + 16);
  for (char c : s) {
    switch (c) {
      case '&': o += "&amp;"; break;
      case '<': o += "&lt;"; break;
      case '>': o += "&gt;"; break;
      case '"': o += "&quot;"; break;
      case '\'': o += "&#39;"; break;
      default: o.push_back(c);
    }
  }
  return o;
}

std::string escCsv(const std::string& s) {
  bool need = false;
  for (char c : s) {
    if (c == ',' || c == '"' || c == '\n' || c == '\r') {
      need = true;
      break;
    }
  }
  if (!need) return s;
  std::string o = "\"";
  for (char c : s) {
    if (c == '"') o += "\"\"";
    else o.push_back(c);
  }
  o += "\"";
  return o;
}

std::string fmtG(double v) {
  if (!std::isfinite(v)) return "";
  char buf[64];
  std::snprintf(buf, sizeof(buf), "%.6g", v);
  return buf;
}

double numOf(const JsonValue& o, const char* key, double d = 0.0) {
  const JsonValue* v = o.find(key);
  return (v && v->isNumber()) ? v->numVal : d;
}

std::string strOf(const JsonValue& o, const char* key, const std::string& d = "") {
  const JsonValue* v = o.find(key);
  return (v && v->isString()) ? v->strVal : d;
}

const JsonValue* objOf(const JsonValue& o, const char* key) {
  const JsonValue* v = o.find(key);
  return (v && v->isObject()) ? v : nullptr;
}

const JsonValue* arrOf(const JsonValue& o, const char* key) {
  const JsonValue* v = o.find(key);
  return (v && v->isArray()) ? v : nullptr;
}

std::vector<double> numArray(const JsonValue* arr) {
  std::vector<double> out;
  if (!arr) return out;
  out.reserve(arr->arr.size());
  for (const auto& v : arr->arr) out.push_back(v.isNumber() ? v.numVal : NAN);
  return out;
}

std::string msgText(const JsonValue& m, Lang lang) {
  const std::string zh = strOf(m, "zh");
  const std::string en = strOf(m, "en");
  if (lang == Lang::En) return en.empty() ? zh : en;
  return zh.empty() ? en : zh;
}

std::string optionLabel(const std::string& key, Lang lang) {
  if (key == "system") return pick(lang, "电极体系", "Electrode system");
  if (key == "massBasis") return pick(lang, "质量基准", "Mass basis");
  if (key == "deltaV") return pick(lang, "电压窗口 ΔV（GCD）", "Voltage window ΔV (GCD)");
  if (key == "gcdMethod") return pick(lang, "GCD 电容方法", "GCD capacitance method");
  if (key == "energy") return pick(lang, "能量方法", "Energy method");
  if (key == "efficiency") return pick(lang, "展示的效率", "Efficiency shown");
  if (key == "cycleMode") return pick(lang, "多圈处理（GCD）", "Multi-cycle handling (GCD)");
  if (key == "cycleIndex") return pick(lang, "圈序号（GCD）", "Cycle number (GCD)");
  if (key == "basis") return pick(lang, "归一化基准", "Normalization basis");
  return key;
}

std::string optionValueLabel(const std::string& key, const std::string& v, Lang lang) {
  if (key == "system") {
    if (v == "two-electrode") return pick(lang, "两电极（器件）", "two-electrode (device)");
    return pick(lang, "三电极（单电极）", "three-electrode (single electrode)");
  }
  if (key == "massBasis") {
    if (v == "total-mass") return pick(lang, "两电极总质量 m_total", "total mass of both electrodes m_total");
    return pick(lang, "单电极活性物质质量 m_e", "single-electrode active mass m_e");
  }
  if (key == "deltaV") {
    if (v == "no-ir-drop") return pick(lang, "首末电压差，不扣 IR drop", "first-to-last drop, no IR-drop correction");
    if (v == "half-window") return pick(lang, "半窗口（线性 EDLC 近似）", "half window (linear EDLC approximation)");
    return pick(lang, "放电段，扣除 IR drop", "discharge segment, IR drop excluded");
  }
  if (key == "gcdMethod") {
    if (v == "slope-half-window") return pick(lang, "半窗口斜率", "half-window slope");
    return pick(lang, "全段平均 I·Δt/ΔV", "full-segment average I·Δt/ΔV");
  }
  if (key == "energy") {
    if (v == "half-c-dv2") return pick(lang, "½·C·ΔV²（线性 EDLC）", "½·C·ΔV² (linear EDLC)");
    return pick(lang, "积分 ∫V·I dt", "integral ∫V·I dt");
  }
  if (key == "efficiency") {
    if (v == "coulomb") return pick(lang, "仅库仑效率 η_c", "Coulombic η_c only");
    if (v == "energy") return pick(lang, "仅能量效率 η_E", "Energy η_E only");
    return pick(lang, "库仑效率 + 能量效率", "Coulombic + energy");
  }
  if (key == "cycleMode") {
    if (v == "specified") return pick(lang, "指定圈", "specified cycle");
    if (v == "all") return pick(lang, "全部圈", "all cycles");
    return pick(lang, "最后一圈", "last cycle");
  }
  if (key == "basis") {
    if (v == "device") return pick(lang, "器件级", "device level");
    return pick(lang, "材料级（按活性质量）", "material level (per active mass)");
  }
  return v;
}

bool optionIsDefault(const std::string& key, const std::string& v) {
  if (key == "system") return v == "three-electrode";
  if (key == "massBasis") return v == "single-electrode";
  if (key == "deltaV") return v == "exclude-ir-drop";
  if (key == "gcdMethod") return v == "full-average";
  if (key == "energy") return v == "integral";
  if (key == "efficiency") return v == "both";
  if (key == "cycleMode") return v == "last";
  if (key == "cycleIndex") return v == "1";
  if (key == "basis") return v == "material";
  return true;
}

// 手写内联 SVG 折线图（无脚本、无外链）；有效点不足 2 个时返回空串
std::string svgLineChart(const std::vector<double>& xs, const std::vector<double>& ys,
                         const std::string& xLabel, const std::string& yLabel) {
  const size_t n = xs.size() < ys.size() ? xs.size() : ys.size();
  std::vector<std::pair<double, double>> pts;
  pts.reserve(n);
  for (size_t k = 0; k < n; ++k) {
    if (std::isfinite(xs[k]) && std::isfinite(ys[k])) pts.emplace_back(xs[k], ys[k]);
  }
  if (pts.size() < 2) return "";

  double xmin = pts[0].first, xmax = pts[0].first, ymin = pts[0].second, ymax = pts[0].second;
  for (const auto& p : pts) {
    if (p.first < xmin) xmin = p.first;
    if (p.first > xmax) xmax = p.first;
    if (p.second < ymin) ymin = p.second;
    if (p.second > ymax) ymax = p.second;
  }
  if (std::fabs(xmax - xmin) < 1e-12) { xmin -= 0.5; xmax += 0.5; }
  if (std::fabs(ymax - ymin) < 1e-12) { ymin -= 0.5; ymax += 0.5; }

  const double W = 640, H = 260, L = 64, R = 16, T = 14, B = 42;
  const double pw = W - L - R, ph = H - T - B;
  auto px = [&](double x) { return L + (x - xmin) / (xmax - xmin) * pw; };
  auto py = [&](double y) { return T + (1.0 - (y - ymin) / (ymax - ymin)) * ph; };

  std::string s = "<svg viewBox=\"0 0 640 260\" width=\"640\" height=\"260\" role=\"img\" aria-label=\"" +
                  escHtml(xLabel + " / " + yLabel) + "\">";
  const int kTicks = 5;
  for (int i = 0; i <= kTicks; ++i) {
    const double fx = xmin + (xmax - xmin) * i / kTicks;
    const double fy = ymin + (ymax - ymin) * i / kTicks;
    const double x = px(fx), y = py(fy);
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.1f", x);
    s += "<line x1=\"" + std::string(buf) + "\" y1=\"14\" x2=\"" + buf + "\" y2=\"218\" stroke=\"#e5e7eb\" stroke-width=\"1\"/>";
    std::snprintf(buf, sizeof(buf), "%.1f", y);
    s += "<line x1=\"64\" y1=\"" + std::string(buf) + "\" x2=\"624\" y2=\"" + buf + "\" stroke=\"#e5e7eb\" stroke-width=\"1\"/>";
    const std::string tx = fmtG(fx), ty = fmtG(fy);
    std::snprintf(buf, sizeof(buf), "%.1f", px(fx));
    s += "<text x=\"" + std::string(buf) + "\" y=\"236\" font-size=\"11\" fill=\"#4b5563\" text-anchor=\"middle\">" + escHtml(tx) + "</text>";
    std::snprintf(buf, sizeof(buf), "%.1f", py(fy));
    s += "<text x=\"58\" y=\"" + std::string(buf) + "\" font-size=\"11\" fill=\"#4b5563\" text-anchor=\"end\">" + escHtml(ty) + "</text>";
  }
  s += "<rect x=\"64\" y=\"14\" width=\"560\" height=\"204\" fill=\"none\" stroke=\"#9ca3af\" stroke-width=\"1\"/>";
  std::string pl = "<polyline fill=\"none\" stroke=\"#2563eb\" stroke-width=\"1.6\" points=\"";
  for (size_t k = 0; k < pts.size(); ++k) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.2f,%.2f", px(pts[k].first), py(pts[k].second));
    if (k) pl += " ";
    pl += buf;
  }
  pl += "\"/>";
  s += pl;
  s += "<text x=\"344\" y=\"252\" font-size=\"12\" fill=\"#374151\" text-anchor=\"middle\">" + escHtml(xLabel) + "</text>";
  s += "<text x=\"18\" y=\"116\" font-size=\"12\" fill=\"#374151\" text-anchor=\"middle\" transform=\"rotate(-90 18 116)\">" +
       escHtml(yLabel) + "</text>";
  s += "</svg>";
  return s;
}

std::string csvRow(const std::vector<std::string>& cells) {
  std::string out;
  for (size_t i = 0; i < cells.size(); ++i) {
    if (i) out.push_back(',');
    out += escCsv(cells[i]);
  }
  out += "\r\n";
  return out;
}

std::string pctStr(double ratio) { return fmtG(ratio * 100.0); }

const char* kCsvBom = "\xEF\xBB\xBF";

}  // namespace

std::string buildReportHtml(const std::string& analysisJson, Lang lang) {
  JsonValue a;
  std::string perr;
  if (!parseJson(analysisJson, a, perr) || !a.isObject()) return "";
  const std::string testType = strOf(a, "testType");
  const bool gcd = (testType == "GCD");
  const std::string fileName = strOf(a, "fileName");
  const std::string sampleName = strOf(a, "sampleName");
  const JsonValue* options = objOf(a, "options");
  const JsonValue* result = objOf(a, "result");
  const JsonValue* series = objOf(a, "series");
  const JsonValue* method = objOf(a, "method");
  const JsonValue* nonDefault = objOf(a, "nonDefault");

  const std::string title = pick(lang, "电化学数据分析报告", "Electrochemical Data Analysis Report");
  const std::string docLang = lang == Lang::En ? "en" : "zh-CN";
  std::string html;
  html.reserve(16384);
  html += "<!DOCTYPE html>\n<html lang=\"" + docLang + "\">\n<head>\n<meta charset=\"utf-8\">\n"
          "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n<title>" + escHtml(title) +
          "</title>\n<style>\n"
          "body{margin:0;background:#f5f6f8;color:#1f2937;font:14px/1.65 \"Segoe UI\",\"Microsoft YaHei\",\"Noto Sans CJK SC\",sans-serif;}\n"
          "main{max-width:920px;margin:0 auto;padding:28px 20px 48px;}\n"
          "header h1{font-size:24px;margin:0 0 4px;}\n"
          ".sub{color:#6b7280;font-size:13px;margin:0;}\n"
          "section{background:#fff;border:1px solid #e5e7eb;border-radius:10px;padding:16px 20px;margin-top:16px;}\n"
          "h2{font-size:17px;margin:0 0 10px;}\n"
          ".cards{display:grid;grid-template-columns:repeat(auto-fit,minmax(150px,1fr));gap:10px;margin-top:16px;}\n"
          ".card{background:#fff;border:1px solid #e5e7eb;border-radius:8px;padding:10px 12px;}\n"
          ".k{font-size:12px;color:#6b7280;}\n"
          ".v{font-size:20px;font-weight:600;margin-top:2px;}\n"
          ".v span{font-size:12px;font-weight:400;color:#6b7280;margin-left:4px;}\n"
          "table{border-collapse:collapse;width:100%;font-size:13px;}\n"
          "th,td{border:1px solid #e5e7eb;padding:6px 8px;text-align:left;}\n"
          "th{background:#f3f4f6;}\n"
          ".method{white-space:pre-wrap;font-size:13px;line-height:1.75;}\n"
          ".note{color:#6b7280;font-size:12px;margin:8px 0 0;}\n"
          "figure{margin:12px 0 0;text-align:center;}\n"
          "svg{max-width:100%;height:auto;}\n"
          "figcaption{font-size:12px;color:#4b5563;margin-top:4px;}\n"
          ".warn{border-left:4px solid #d97706;background:#fffbeb;padding:8px 12px;margin:6px 0;font-size:13px;}\n"
          "footer{margin-top:18px;color:#9ca3af;font-size:12px;text-align:center;}\n"
          "@page{margin:14mm;}\n"
          "@media print{body{background:#fff;} main{max-width:none;padding:0;} section{border-color:#d1d5db;}}\n"
          "</style>\n</head>\n<body>\n<main>\n<header>\n<h1>" + escHtml(title) + "</h1>\n";

  std::string sub = fileName;
  if (!sampleName.empty()) sub += " · " + pick(lang, "样品：", "Sample: ") + sampleName;
  if (!testType.empty()) sub += " · " + testType;
  html += "<p class=\"sub\">" + escHtml(sub) + "</p>\n</header>\n";

  // ---- 指标卡 ----
  if (result) {
    std::string cards;
    auto card = [&](const std::string& label, double value, const std::string& unit, bool show = true) {
      if (!show) return;
      cards += "<div class=\"card\"><div class=\"k\">" + escHtml(label) + "</div><div class=\"v\">" + escHtml(fmtG(value)) +
               (unit.empty() ? "" : " <span>" + escHtml(unit) + "</span>") + "</div></div>";
    };
    auto cardText = [&](const std::string& label, const std::string& value) {
      cards += "<div class=\"card\"><div class=\"k\">" + escHtml(label) + "</div><div class=\"v\">" + escHtml(value) + "</div></div>";
    };
    const bool twoElectrode = options && strOf(*options, "system") == "two-electrode";
    if (gcd) {
      const JsonValue* mainV = result->find("main");
      if (mainV && mainV->isObject()) {
        const JsonValue& m = *mainV;
        cardText(pick(lang, "代表圈", "Representative cycle"), fmtG(numOf(m, "index")));
        card(pick(lang, "比电容 C_e", "Specific capacitance C_e"), numOf(m, "capacitance"), "F/g");
        card(pick(lang, "总质量比电容 C_total", "Total capacitance C_total"), numOf(m, "capacitanceTotal"), "F/g", twoElectrode);
        card(pick(lang, "能量密度 E", "Energy density E"), numOf(m, "energy"), "Wh/kg");
        card(pick(lang, "功率密度 P", "Power density P"), numOf(m, "power"), "W/kg");
        card(pick(lang, "库仑效率 η_c", "Coulombic efficiency η_c"), numOf(m, "etaCoulomb") * 100.0, "%");
        card(pick(lang, "能量效率 η_E", "Energy efficiency η_E"), numOf(m, "etaEnergy") * 100.0, "%");
        card("IR drop", numOf(m, "irDrop"), "V");
        card(pick(lang, "电压窗口 ΔV", "Voltage window ΔV"), numOf(m, "deltaV"), "V");
        card(pick(lang, "充电时间 t_charge", "Charge time t_charge"), numOf(m, "tCharge"), "s");
        card(pick(lang, "放电时间 t_discharge", "Discharge time t_discharge"), numOf(m, "tDischarge"), "s");
        card(pick(lang, "充电电量 Q_in", "Charge capacity Q_in"), numOf(m, "chargeIn"), "C");
        card(pick(lang, "放电电量 Q_out", "Discharge capacity Q_out"), numOf(m, "chargeOut"), "C");
      }
    } else {
      card(pick(lang, "比电容 C_e", "Specific capacitance C_e"), numOf(*result, "capacitance"), "F/g");
      card(pick(lang, "总质量比电容 C_total", "Total capacitance C_total"), numOf(*result, "capacitanceTotal"), "F/g", twoElectrode);
      card(pick(lang, "电压窗口 ΔV", "Voltage window ΔV"), numOf(*result, "deltaV"), "V");
      card(pick(lang, "扫描速率 v", "Scan rate v"), numOf(*result, "scanRateVs"), "V/s");
      card(pick(lang, "积分 ∫|I|dV", "Integral ∫|I|dV"), numOf(*result, "integral"), "A·V");
      card(pick(lang, "丢弃点数", "Dropped points"), numOf(*result, "droppedPoints"), "");
    }
    if (!cards.empty()) html += "<section class=\"cards\">" + cards + "</section>\n";
  }

  // ---- 方法学 ----
  if (method) {
    std::string mt = pick(lang, strOf(*method, "zh"), strOf(*method, "en"));
    html += "<section>\n<h2>" + escHtml(pick(lang, "方法学说明", "Methods")) + "</h2>\n<div class=\"method\">" +
            escHtml(mt) + "</div>\n</section>\n";
  }

  // ---- 口径选项 ----
  if (options) {
    static const char* kKeys[] = {"system", "massBasis", "deltaV", "gcdMethod", "energy",
                                  "efficiency", "cycleMode", "cycleIndex", "basis"};
    html += "<section>\n<h2>" + escHtml(pick(lang, "口径选项", "Calculation options")) +
            "</h2>\n<table>\n<thead><tr><th>" + escHtml(pick(lang, "口径", "Option")) + "</th><th>" +
            escHtml(pick(lang, "取值", "Value")) + "</th><th>" + escHtml(pick(lang, "状态", "Status")) +
            "</th></tr></thead>\n<tbody>\n";
    for (const char* key : kKeys) {
      std::string v;
      const JsonValue* ov = options->find(key);
      if (ov && ov->isString()) v = ov->strVal;
      else if (ov && ov->isNumber()) v = fmtG(ov->numVal);
      const bool def = optionIsDefault(key, v);
      html += "<tr><td>" + escHtml(optionLabel(key, lang)) + "</td><td>" +
              escHtml(optionValueLabel(key, v, lang)) + "</td><td>" +
              escHtml(def ? pick(lang, "默认", "default") : pick(lang, "非默认", "non-default")) + "</td></tr>\n";
    }
    html += "</tbody>\n</table>\n";
    if (nonDefault) {
      const std::string ndText = pick(lang, strOf(*nonDefault, "zh"), strOf(*nonDefault, "en"));
      if (!ndText.empty()) html += "<p class=\"note\">" + escHtml(ndText) + "</p>\n";
    }
    html += "</section>\n";
  }

  // ---- 曲线（内联 SVG）----
  if (series) {
    const std::vector<double> t = numArray(arrOf(*series, "t"));
    const std::vector<double> v = numArray(arrOf(*series, "v"));
    const std::vector<double> cur = numArray(arrOf(*series, "i"));
    std::string figs;
    auto fig = [&](const std::string& caption, const std::vector<double>& xs, const std::vector<double>& ys,
                   const std::string& xl, const std::string& yl) {
      const std::string svg = svgLineChart(xs, ys, xl, yl);
      if (svg.empty()) return;
      figs += "<figure>" + svg + "<figcaption>" + escHtml(caption) + "</figcaption></figure>\n";
    };
    if (gcd) {
      fig(pick(lang, "电压–时间曲线（V–t）", "Voltage–time curve (V–t)"), t, v, "Time (s)", "Voltage (V)");
      fig(pick(lang, "电流–时间曲线（I–t）", "Current–time curve (I–t)"), t, cur, "Time (s)", "Current (A)");
    } else {
      fig(pick(lang, "电流–电压曲线（I–V）", "Current–voltage curve (I–V)"), v, cur, "Voltage (V)", "Current (A)");
      if (!t.empty()) fig(pick(lang, "电压–时间曲线（V–t）", "Voltage–time curve (V–t)"), t, v, "Time (s)", "Voltage (V)");
    }
    html += "<section>\n<h2>" + escHtml(pick(lang, "曲线", "Curves")) + "</h2>\n";
    html += figs.empty() ? "<p class=\"note\">" + escHtml(pick(lang, "有效数据点不足，无法绘制曲线", "Not enough valid data points to draw a curve")) + "</p>\n"
                         : figs;
    html += "</section>\n";
  }

  // ---- 循环明细（GCD）----
  if (gcd && result) {
    std::vector<const JsonValue*> rows;
    if (const JsonValue* cyc = arrOf(*result, "cycles")) {
      for (const auto& c : cyc->arr) rows.push_back(&c);
    }
    if (rows.empty()) {
      if (const JsonValue* mainV = result->find("main")) {
        if (mainV->isObject()) rows.push_back(mainV);
      }
    }
    if (!rows.empty()) {
      const size_t kMaxRows = 60;
      html += "<section>\n<h2>" + escHtml(pick(lang, "循环明细（共 " + std::to_string(rows.size()) + " 圈）",
                                                       "Per-cycle details (" + std::to_string(rows.size()) + " cycles)")) +
              "</h2>\n<table>\n<thead><tr>";
      const char* headsZh[] = {"循环", "比电容 C_e (F/g)", "总质量比电容 C_total (F/g)", "能量密度 E (Wh/kg)",
                               "功率密度 P (W/kg)", "库仑效率 η_c (%)", "能量效率 η_E (%)", "IR drop (V)", "电压窗口 ΔV (V)"};
      const char* headsEn[] = {"Cycle", "C_e (F/g)", "C_total (F/g)", "E (Wh/kg)", "P (W/kg)",
                               "η_c (%)", "η_E (%)", "IR drop (V)", "ΔV (V)"};
      for (int i = 0; i < 9; ++i) html += std::string("<th>") + escHtml(lang == Lang::En ? headsEn[i] : headsZh[i]) + "</th>";
      html += "</tr></thead>\n<tbody>\n";
      const size_t n = rows.size() < kMaxRows ? rows.size() : kMaxRows;
      for (size_t i = 0; i < n; ++i) {
        const JsonValue& c = *rows[i];
        html += "<tr><td>" + escHtml(fmtG(numOf(c, "index"))) + "</td><td>" + escHtml(fmtG(numOf(c, "capacitance"))) +
                "</td><td>" + escHtml(fmtG(numOf(c, "capacitanceTotal"))) + "</td><td>" + escHtml(fmtG(numOf(c, "energy"))) +
                "</td><td>" + escHtml(fmtG(numOf(c, "power"))) + "</td><td>" + escHtml(pctStr(numOf(c, "etaCoulomb"))) +
                "</td><td>" + escHtml(pctStr(numOf(c, "etaEnergy"))) + "</td><td>" + escHtml(fmtG(numOf(c, "irDrop"))) +
                "</td><td>" + escHtml(fmtG(numOf(c, "deltaV"))) + "</td></tr>\n";
      }
      html += "</tbody>\n</table>\n";
      if (rows.size() > kMaxRows) {
        html += "<p class=\"note\">" + escHtml(pick(lang, "仅显示前 60 圈，完整数据见 result.csv",
                                                    "Showing the first 60 cycles only; the full data is in result.csv")) + "</p>\n";
      }
      html += "</section>\n";
    }
  }

  // ---- 提示与警告 ----
  if (const JsonValue* warns = arrOf(a, "warnings")) {
    if (!warns->arr.empty()) {
      html += "<section>\n<h2>" + escHtml(pick(lang, "提示与警告", "Warnings")) + "</h2>\n";
      for (const auto& w : warns->arr) {
        if (w.isObject()) html += "<div class=\"warn\">" + escHtml(msgText(w, lang)) + "</div>\n";
        else if (w.isString()) html += "<div class=\"warn\">" + escHtml(w.strVal) + "</div>\n";
      }
      html += "</section>\n";
    }
  }

  html += "<footer>" + escHtml(pick(lang, "由 Electrochem Data Studio 生成", "Generated by Electrochem Data Studio")) +
          " v" + escHtml(kVersion) + "</footer>\n</main>\n</body>\n</html>\n";
  return html;
}

std::string buildResultCsv(const std::string& analysisJson, Lang lang) {
  JsonValue a;
  std::string perr;
  if (!parseJson(analysisJson, a, perr) || !a.isObject()) return "";
  const std::string testType = strOf(a, "testType");
  const bool gcd = (testType == "GCD");
  const std::string fileName = strOf(a, "fileName");
  const std::string sampleName = strOf(a, "sampleName");
  const JsonValue* result = objOf(a, "result");

  std::string out = kCsvBom;
  if (gcd) {
    const std::vector<std::string> hz = {
        "文件", "样品", "测试类型", "循环", "比电容 C_e (F/g)", "总质量比电容 C_total (F/g)", "能量密度 E (Wh/kg)",
        "功率密度 P (W/kg)", "库仑效率 η_c (%)", "能量效率 η_E (%)", "IR drop (V)", "电压窗口 ΔV (V)",
        "充电时间 t_charge (s)", "放电时间 t_discharge (s)", "充电电量 Q_in (C)", "放电电量 Q_out (C)",
        "充电点数", "放电点数", "充电能量积分 (Wh/kg)", "放电能量积分 (Wh/kg)", "半 C·ΔV² 偏差 (%)"};
    const std::vector<std::string> he = {
        "File", "Sample", "Test type", "Cycle", "C_e (F/g)", "C_total (F/g)", "Energy density E (Wh/kg)",
        "Power density P (W/kg)", "Coulombic efficiency eta_c (%)", "Energy efficiency eta_E (%)", "IR drop (V)",
        "Voltage window dV (V)", "t_charge (s)", "t_discharge (s)", "Q_in (C)", "Q_out (C)",
        "Points charge", "Points discharge", "Energy charge integral (Wh/kg)", "Energy discharge integral (Wh/kg)",
        "Half C*dV^2 deviation (%)"};
    out += csvRow(lang == Lang::En ? he : hz);
    std::vector<const JsonValue*> rows;
    if (result) {
      if (const JsonValue* cyc = arrOf(*result, "cycles")) {
        for (const auto& c : cyc->arr) rows.push_back(&c);
      }
      if (rows.empty()) {
        if (const JsonValue* mainV = result->find("main")) {
          if (mainV->isObject()) rows.push_back(mainV);
        }
      }
    }
    for (const JsonValue* rp : rows) {
      const JsonValue& c = *rp;
      out += csvRow({fileName, sampleName, testType, fmtG(numOf(c, "index")), fmtG(numOf(c, "capacitance")),
                     fmtG(numOf(c, "capacitanceTotal")), fmtG(numOf(c, "energy")), fmtG(numOf(c, "power")),
                     pctStr(numOf(c, "etaCoulomb")), pctStr(numOf(c, "etaEnergy")), fmtG(numOf(c, "irDrop")),
                     fmtG(numOf(c, "deltaV")), fmtG(numOf(c, "tCharge")), fmtG(numOf(c, "tDischarge")),
                     fmtG(numOf(c, "chargeIn")), fmtG(numOf(c, "chargeOut")), fmtG(numOf(c, "pointsCharge")),
                     fmtG(numOf(c, "pointsDischarge")), fmtG(numOf(c, "energyCharge")), fmtG(numOf(c, "energyIntegral")),
                     fmtG(numOf(c, "halfCsqDeviation"))});
    }
  } else {
    const std::vector<std::string> hz = {"文件", "样品", "测试类型", "比电容 C_e (F/g)", "总质量比电容 C_total (F/g)",
                                         "电压窗口 ΔV (V)", "扫描速率 v (V/s)", "积分 ∫|I|dV (A·V)", "丢弃点数"};
    const std::vector<std::string> he = {"File", "Sample", "Test type", "C_e (F/g)", "C_total (F/g)",
                                         "Voltage window dV (V)", "Scan rate v (V/s)", "Integral int|I|dV (A*V)",
                                         "Dropped points"};
    out += csvRow(lang == Lang::En ? he : hz);
    if (result) {
      out += csvRow({fileName, sampleName, testType, fmtG(numOf(*result, "capacitance")),
                     fmtG(numOf(*result, "capacitanceTotal")), fmtG(numOf(*result, "deltaV")),
                     fmtG(numOf(*result, "scanRateVs")), fmtG(numOf(*result, "integral")),
                     fmtG(numOf(*result, "droppedPoints"))});
    }
  }
  return out;
}

std::string buildSummaryCsv(const std::vector<BatchSummaryRow>& rows, Lang lang) {
  std::string out = kCsvBom;
  const std::vector<std::string> hz = {"序号", "文件", "状态", "测试类型", "样品", "代表圈", "比电容 C_e (F/g)",
                                       "总质量比电容 C_total (F/g)", "能量密度 E (Wh/kg)", "功率密度 P (W/kg)",
                                       "库仑效率 η_c (%)", "能量效率 η_E (%)", "IR drop (V)", "电压窗口 ΔV (V)", "备注"};
  const std::vector<std::string> he = {"No.", "File", "Status", "Test type", "Sample", "Cycle", "C_e (F/g)",
                                       "C_total (F/g)", "Energy density E (Wh/kg)", "Power density P (W/kg)",
                                       "Coulombic efficiency eta_c (%)", "Energy efficiency eta_E (%)", "IR drop (V)",
                                       "Voltage window dV (V)", "Message"};
  out += csvRow(lang == Lang::En ? he : hz);
  for (size_t i = 0; i < rows.size(); ++i) {
    const BatchSummaryRow& row = rows[i];
    const std::string no = std::to_string(i + 1);
    if (row.analysisJson.empty()) {
      out += csvRow({no, row.fileName, "ERROR", "", "", "", "", "", "", "", "", "", "", "", row.errorMessage});
      continue;
    }
    JsonValue a;
    std::string perr;
    if (!parseJson(row.analysisJson, a, perr) || !a.isObject()) {
      out += csvRow({no, row.fileName, "ERROR", "", "", "", "", "", "", "", "", "", "", "", perr.empty() ? "invalid analysis JSON" : perr});
      continue;
    }
    const std::string testType = strOf(a, "testType");
    const std::string sampleName = strOf(a, "sampleName");
    const JsonValue* result = objOf(a, "result");
    if (!result) {
      out += csvRow({no, row.fileName, "ERROR", testType, sampleName, "", "", "", "", "", "", "", "", "", "missing result"});
      continue;
    }
    if (testType == "GCD") {
      const JsonValue* mainV = result->find("main");
      const JsonValue m = (mainV && mainV->isObject()) ? *mainV : JsonValue();
      out += csvRow({no, row.fileName, "OK", testType, sampleName, fmtG(numOf(m, "index")),
                     fmtG(numOf(m, "capacitance")), fmtG(numOf(m, "capacitanceTotal")), fmtG(numOf(m, "energy")),
                     fmtG(numOf(m, "power")), pctStr(numOf(m, "etaCoulomb")), pctStr(numOf(m, "etaEnergy")),
                     fmtG(numOf(m, "irDrop")), fmtG(numOf(m, "deltaV")), ""});
    } else {
      out += csvRow({no, row.fileName, "OK", testType, sampleName, "", fmtG(numOf(*result, "capacitance")),
                     fmtG(numOf(*result, "capacitanceTotal")), "", "", "", "", "",
                     fmtG(numOf(*result, "deltaV")), ""});
    }
  }
  return out;
}

}  // namespace eds
