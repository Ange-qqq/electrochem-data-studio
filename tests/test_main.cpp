#include <cmath>
#include <cstdio>
#include <cstring>
#include <cctype>
#include <cstdint>
#include <string>
#include <vector>

#include "eds/parser.hpp"
#include "eds/text.hpp"
#include "eds/units.hpp"
#include "eds/version.hpp"

namespace {

int g_failures = 0;
int g_checks = 0;

void expect(bool ok, const std::string& what) {
  ++g_checks;
  if (ok) {
    std::printf("PASS  %s\n", what.c_str());
  } else {
    std::printf("FAIL  %s\n", what.c_str());
    ++g_failures;
  }
}

bool near(double a, double b, double tol = 1e-9) { return std::fabs(a - b) <= tol; }

// 构造 UTF-16 LE 字节
std::string utf16le(const std::vector<uint16_t>& units) {
  std::string out;
  for (uint16_t u : units) {
    out.push_back(static_cast<char>(u & 0xFF));
    out.push_back(static_cast<char>((u >> 8) & 0xFF));
  }
  return out;
}

void testVersion() {
  expect(std::strcmp(eds::version(), eds::kVersion) == 0, "version() matches kVersion");
}

void testUnits() {
  auto u = eds::findUnit("s");
  expect(u && u->dim == eds::Dimension::Time && near(u->factor, 1.0), "unit s");
  u = eds::findUnit("mV");
  expect(u && u->dim == eds::Dimension::Voltage && near(u->factor, 1e-3), "unit mV");
  u = eds::findUnit("minutes");  // 不支持
  expect(!u, "unknown unit 'minutes' rejected");
  u = eds::findUnit("mA/cm2");
  expect(u && u->dim == eds::Dimension::CurrentDensity && u->family == "a/cm2", "unit mA/cm2");
  u = eds::findUnit("µA");
  expect(u && u->dim == eds::Dimension::Current && near(u->factor, 1e-6), "unit µA micro sign");
  u = eds::findUnit("μA");  // U+03BC
  expect(u && u->dim == eds::Dimension::Current, "unit μA greek mu");
  u = eds::findUnit("mV s-1");
  expect(u && u->dim == eds::Dimension::ScanRate, "unit mV s-1 normalized to mV/s");

  auto c = eds::convertUnit(1.0, "min", "s");
  expect(c && near(*c, 60.0), "convert 1 min -> 60 s");
  c = eds::convertUnit(500.0, "mV", "V");
  expect(c && near(*c, 0.5), "convert 500 mV -> 0.5 V");
  c = eds::convertUnit(2.0, "A/g", "mA/g");
  expect(c && near(*c, 2000.0), "convert 2 A/g -> 2000 mA/g");
  c = eds::convertUnit(1.0, "A/g", "mA/cm2");
  expect(!c, "A/g cannot convert to mA/cm2");
  c = eds::convertUnit(1.0, "g", "V");
  expect(!c, "g cannot convert to V");
}

void testNumber() {
  expect(eds::parseNumber("1").has_value(), "parse '1'");
  expect(eds::parseNumber("  -1.5e-3 ").has_value() && near(*eds::parseNumber("  -1.5e-3 "), -1.5e-3), "parse -1.5e-3");
  expect(eds::parseNumber("+2.5").has_value() && near(*eds::parseNumber("+2.5"), 2.5), "parse +2.5");
  expect(!eds::parseNumber("").has_value(), "empty rejected");
  expect(!eds::parseNumber("NA").has_value(), "NA rejected");
  expect(!eds::parseNumber("NaN").has_value(), "NaN rejected");
  expect(!eds::parseNumber("--").has_value(), "-- rejected");
  expect(!eds::parseNumber("1,2").has_value(), "comma decimal rejected");
  expect(!eds::parseNumber("abc").has_value(), "abc rejected");
  expect(!eds::parseNumber("1 2").has_value(), "inner space rejected");
}

void testColumnRole() {
  expect(eds::matchColumnRole("Time (s)") == eds::ColumnRole::Time, "role Time (s)");
  expect(eds::matchColumnRole("t/s") == eds::ColumnRole::Time, "role t/s");
  expect(eds::matchColumnRole("Voltage_V") == eds::ColumnRole::Voltage, "role Voltage_V");
  expect(eds::matchColumnRole("E vs. Ag/AgCl (V)") == eds::ColumnRole::Voltage, "role E vs. Ag/AgCl (V)");
  expect(eds::matchColumnRole("Current (A)") == eds::ColumnRole::Current, "role Current (A)");
  expect(eds::matchColumnRole("Current density (A/g)") == eds::ColumnRole::CurrentDensity,
         "role Current density (A/g)");
  expect(eds::matchColumnRole("i (mA)") == eds::ColumnRole::Current, "role i (mA)");
  expect(eds::matchColumnRole("Capacity (mAh)") == eds::ColumnRole::Charge, "role Capacity (mAh)");
  expect(eds::matchColumnRole("Cycle number") == eds::ColumnRole::Cycle, "role Cycle number");
  expect(eds::matchColumnRole("Frequency (Hz)") == eds::ColumnRole::Frequency, "role Frequency (Hz)");
  expect(eds::matchColumnRole("时间 (s)") == eds::ColumnRole::Time, "role 时间 (s)");
  expect(eds::matchColumnRole("电压 (V)") == eds::ColumnRole::Voltage, "role 电压 (V)");
  expect(eds::matchColumnRole("weird") == eds::ColumnRole::Unknown, "role weird unknown");

  const auto nu = eds::splitNameUnit("Time (s)");
  expect(nu.name == "Time" && nu.unit == "s", "split Time (s)");
  const auto nu2 = eds::splitNameUnit("Voltage (V vs. Ag/AgCl)");
  expect(nu2.unit.empty() && nu2.name == "Voltage (V vs. Ag/AgCl)", "non-unit parentheses kept");
}

void testQuantity() {
  auto q = eds::parseQuantity("2.0 mg");
  expect(q && near(q->value, 2.0) && q->unit == "mg", "quantity 2.0 mg");
  q = eds::parseQuantity("20 mV/s");
  expect(q && near(q->value, 20.0) && q->unit == "mV/s", "quantity 20 mV/s");
  q = eds::parseQuantity("1e-2 A");
  expect(q && near(q->value, 1e-2) && q->unit == "A", "quantity 1e-2 A");
  expect(!eds::parseQuantity("mg").has_value(), "quantity without number rejected");
}

void testDecode() {
  // UTF-8 BOM
  std::string bom = "\xEF\xBB\xBF" "time,voltage\n0,0\n1,0.5\n";
  auto d = eds::decodeToUtf8(bom);
  expect(d.ok && d.encoding == eds::Encoding::Utf8 && d.text.compare(0, 4, "time") == 0, "decode utf-8 BOM stripped");

  // UTF-8 中文
  std::string cn = "时间,电压\n0,0\n1,0.5\n";
  d = eds::decodeToUtf8(cn);
  expect(d.ok && d.text == cn, "decode utf-8 Chinese preserved");

  // UTF-16 LE with BOM: "a,b\n1,2\n"
  std::string u16 = std::string("\xFF\xFE", 2) + utf16le({u'a', u',', u'b', u'\n', u'1', u',', u'2', u'\n'});
  d = eds::decodeToUtf8(u16);
  expect(d.ok && d.encoding == eds::Encoding::Utf16LE && d.text == "a,b\n1,2\n", "decode utf-16le");

  // 空输入
  d = eds::decodeToUtf8("");
  expect(!d.ok && !d.error.empty(), "decode empty rejected");

  // 非法 UTF-8 0xFF 0xFE 以外的孤字节会被 Windows 回退解码；至少不能崩溃且非空
  d = eds::decodeToUtf8(std::string("\x80\x80", 2));
  expect(d.ok || !d.error.empty(), "decode invalid bytes gives result or error");
}

void testParseCsv() {
  const std::string text =
      "# comment line\n"
      "scan rate: 20 mV/s\n"
      "mass, 2.0, mg\n"
      "Time (s),Voltage (V),Current (A)\n"
      "0,0.0,0.001\n"
      "1,0.5,0.001\n"
      "2,0.8,0.001\n"
      "bad row here\n"
      "3,0.7,-0.001\n";
  const eds::ParsedData d = eds::parseText(text);
  expect(d.ok, "csv parse ok");
  expect(d.delimiter == ',', "csv delimiter ','");
  expect(d.parameters.size() == 2, "two parameter lines");
  expect(d.hasHeader, "csv has header");
  expect(d.columns.size() == 3, "3 columns");
  expect(d.columns[0].name == "Time" && d.columns[0].unit == "s", "col0 name/unit");
  expect(d.columns[1].name == "Voltage" && d.columns[1].unit == "V", "col1 name/unit");
  expect(d.columns[2].name == "Current" && d.columns[2].unit == "A", "col2 name/unit");
  expect(d.stats.dataRows == 4, "4 data rows (bad row skipped)");
  expect(d.stats.skippedRows == 1, "1 skipped non-data row");
  expect(d.columns[0].values.size() == 4, "values aligned with rows");
  expect(near(d.columns[1].values[1], 0.5), "value row 1 col 1");
  expect(d.warnings.empty(), "no warnings for clean csv");
}

void testParseTabNoHeader() {
  const std::string text = "0\t0.0\n1\t0.5\n2\t0.8\n";
  const eds::ParsedData d = eds::parseText(text);
  expect(d.ok, "tsv parse ok");
  expect(d.delimiter == '\t', "tsv delimiter tab");
  expect(!d.hasHeader, "tsv no header");
  expect(d.columns.size() == 2, "tsv 2 columns");
  expect(d.columns[0].name == "Column 1", "auto column name");
  expect(d.stats.dataRows == 3, "tsv 3 rows");
  expect(!d.warnings.empty(), "no-header warning present");
}

void testParseSpace() {
  const std::string text = "time voltage current\n0 0.0 0.001\n1 0.5 0.001\n2 0.8 0.001\n";
  const eds::ParsedData d = eds::parseText(text);
  expect(d.ok, "space parse ok");
  expect(d.delimiter == ' ', "space delimiter");
  expect(d.columns.size() == 3, "space 3 columns");
}

void testParseSemicolonAndQuotes() {
  const std::string text = "time;voltage\r\n0;0.0\r\n1;\"0.5\"\r\n";
  const eds::ParsedData d = eds::parseText(text);
  expect(d.ok && d.delimiter == ';', "semicolon delimiter");
  expect(d.stats.dataRows == 2, "semicolon 2 rows");
  expect(near(d.columns[1].values[1], 0.5), "quoted number parsed");
}

void testMissingValues() {
  const std::string text = "time,voltage\n0,0.0\n1,NA\n2,--\n3,0.8\n";
  const eds::ParsedData d = eds::parseText(text);
  expect(d.ok, "missing values parse ok");
  expect(d.stats.dataRows == 4, "4 rows kept (with NaN cells)");
  expect(std::isnan(d.columns[1].values[1]), "NA -> NaN");
  expect(std::isnan(d.columns[1].values[2]), "-- -> NaN");
  expect(d.stats.badValueCells >= 2, "bad/missing cells counted");
}

void testBadColumnCount() {
  const std::string text = "time,voltage\n0,0.0\n1,0.5,extra\n2\n";
  const eds::ParsedData d = eds::parseText(text);
  expect(d.ok && d.columns.size() == 3, "extra cell widens columns");
  expect(d.stats.dataRows == 3, "3 rows with ragged cells");
  expect(std::isnan(d.columns[1].values[2]), "missing cell in short row -> NaN");
}

void testEmptyAndOnlyComments() {
  auto d = eds::parseText("");
  expect(!d.ok && !d.error.empty(), "empty text rejected");
  d = eds::parseText("# a\n# b\n");
  expect(!d.ok && !d.error.empty(), "only comments rejected");
  d = eds::parseText("mass: 2.0 mg\nscan rate: 10 mV/s\n");
  expect(!d.ok && !d.error.empty(), "only parameters rejected");
}

void testInlineComment() {
  const std::string text = "time,voltage\n0,0.0 # start\n1,0.5\n";
  const eds::ParsedData d = eds::parseText(text);
  expect(d.ok && d.stats.dataRows == 2, "inline comment stripped");
  expect(near(d.columns[1].values[0], 0.0), "inline comment leaves numeric cell");
}

void testParamForms() {
  const std::string text =
      "mass = 1.5 mg\n"
      "current: 2 mA\n"
      "scan_rate = 50 mV/s\n"
      "mass loading: 3 mg\n"
      "mass 4.0 mg\n"
      "instrument: CHI760E\n";
  const eds::ParsedData d = eds::parseText("time,voltage\n0,0\n1,1\n" + text);
  expect(d.ok, "param forms parse ok");
  int massCount = 0, rateCount = 0, curCount = 0;
  for (const auto& p : d.parameters) {
    std::string k = p.key;
    for (char& c : k) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (k.find("mass") != std::string::npos) ++massCount;
    if (k.find("scan") != std::string::npos) ++rateCount;
    if (k.find("current") != std::string::npos) ++curCount;
  }
  expect(massCount == 3, "three mass params recognized");
  expect(rateCount == 1, "one scan rate param recognized");
  expect(curCount == 1, "one current param recognized");
}

}  // namespace

int main() {
  testVersion();
  testUnits();
  testNumber();
  testColumnRole();
  testQuantity();
  testDecode();
  testParseCsv();
  testParseTabNoHeader();
  testParseSpace();
  testParseSemicolonAndQuotes();
  testMissingValues();
  testBadColumnCount();
  testEmptyAndOnlyComments();
  testInlineComment();
  testParamForms();
  std::printf("%s: %d checks, %d failure(s)\n", g_failures == 0 ? "OK" : "FAILED", g_checks, g_failures);
  return g_failures == 0 ? 0 : 1;
}
