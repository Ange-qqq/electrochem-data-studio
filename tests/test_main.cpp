#include <cmath>
#include <cstdio>
#include <cstring>
#include <cctype>
#include <cstdint>
#include <string>
#include <vector>

#include "eds/analyze.hpp"
#include "eds/method.hpp"
#include "eds/detect.hpp"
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

// ---------------- D3 识别层 ----------------

eds::ParsedData mkData(const std::string& text) { return eds::parseText(text); }

void testDetectGcdFromNameAndParams() {
  const auto data = mkData(
      "mass: 2.0 mg\n"
      "Time (s),Voltage (V),Current (A)\n"
      "0,0,0.001\n1,0.5,0.001\n2,0.8,-0.001\n");
  const eds::Detection d = eds::detect(data, "sample_GCD_10mA.csv");
  expect(d.ok, "detect ok");
  expect(d.testType == eds::TestType::Gcd && d.testTypeFromName, "test type GCD from name");
  expect(!d.testTypeNeedConfirm, "GCD name -> no confirm needed");
  expect(d.massMg.found && near(d.massMg.value, 2.0), "mass from param line = 2.0 mg");
  expect(d.massMg.source.find("参数行") != std::string::npos, "mass source is param line");
  expect(d.hasCurrentColumn && d.currentFromColumn, "current column detected");
  expect(d.sampleName == "sample_GCD_10mA", "sample name = file base name");
  expect(d.missing.empty(), "nothing missing for complete GCD");
  expect(d.findRole(eds::ColumnRole::Time) == 0, "time col index 0");
  expect(d.findRole(eds::ColumnRole::Voltage) == 1, "voltage col index 1");
  expect(d.findRole(eds::ColumnRole::Current) == 2, "current col index 2");
}

void testDetectGcdFromColumnsNoName() {
  const auto data = mkData(
      "time,voltage\n"
      "0,0\n1,0.5\n2,0.8\n");
  const eds::Detection d = eds::detect(data, "mydata.csv");
  expect(d.ok && d.testType == eds::TestType::Gcd && !d.testTypeFromName, "GCD inferred from columns");
  expect(d.testTypeNeedConfirm, "inferred type needs confirm");
  expect(d.missing.size() == 2, "missing mass and current");
  bool hasMass = false, hasCur = false;
  for (const auto& m : d.missing) {
    if (m == "mass") hasMass = true;
    if (m == "current") hasCur = true;
  }
  expect(hasMass && hasCur, "missing mass + current");
}

void testDetectFilenameParams() {
  const auto data = mkData("time,voltage\n0,0\n1,0.5\n2,0.8\n");
  const eds::Detection d = eds::detect(data, "2.0mg_20mvs_GCD.csv");
  expect(d.ok, "detect filename params ok");
  expect(d.massMg.found && near(d.massMg.value, 2.0), "mass from filename 2.0mg");
  expect(d.massMg.source.find("文件名") != std::string::npos, "mass source is filename");
  expect(d.testType == eds::TestType::Gcd, "GCD from filename");
  // scan rate 20mvs is not used for GCD but still detected
  expect(d.scanRateMvS.found && near(d.scanRateMvS.value, 20.0), "scan rate 20 mV/s from filename");
}

void testDetectCv() {
  const auto data = mkData(
      "scan rate: 20 mV/s\n"
      "Voltage (V),Current (A)\n"
      "-0.1,-0.001\n0,0.002\n0.1,-0.001\n");
  const eds::Detection d = eds::detect(data, "sample_CV.csv");
  expect(d.ok, "CV detect ok");
  expect(d.testType == eds::TestType::Cv && d.testTypeFromName, "CV from name");
  expect(d.scanRateMvS.found && near(d.scanRateMvS.value, 20.0), "scan rate from param line");
  expect(d.massMg.found == false, "mass missing for CV");
  expect(d.missing.size() == 1 && d.missing[0] == "mass", "CV missing only mass");
  expect(d.columns.size() == 2 && d.columns[0].role == eds::ColumnRole::Voltage, "CV col0 voltage");
  expect(d.columns[1].role == eds::ColumnRole::Current, "CV col1 current");
}

void testDetectCvScanRateFromName() {
  const auto data = mkData("voltage,current\n0,0.001\n1,0.002\n");
  const eds::Detection d = eds::detect(data, "50mvs_cv.csv");
  expect(d.ok && d.testType == eds::TestType::Cv, "CV from name with scan rate");
  expect(d.scanRateMvS.found && near(d.scanRateMvS.value, 50.0), "scan rate 50 mV/s from name");
}

void testDetectEis() {
  const auto data = mkData("Frequency (Hz),Z' (ohm),Z'' (ohm)\n1000,10,1\n100,20,2\n");
  const eds::Detection d = eds::detect(data, "sample_eis.csv");
  expect(d.ok && d.testType == eds::TestType::Eis, "EIS from name");
  expect(d.findRole(eds::ColumnRole::Frequency) == 0, "freq column detected");
  bool hint = false;
  for (const auto& h : d.hints) {
    if (h.find("不支持") != std::string::npos) hint = true;
  }
  expect(hint, "EIS unsupported hint present");
  expect(d.missing.empty(), "EIS does not block on missing");
}

void testDetectUnsupportedUnit() {
  const auto data = mkData("Time (s),Voltage (V)\n0,0\n1,0.5\n");
  const eds::Detection d = eds::detect(data, "sample_EIS.dat");
  // 文件名 EIS 但列不是频率 → 类型照样 EIS，不会崩
  expect(d.ok && d.testType == eds::TestType::Eis, "EIS from name even if columns lack frequency");
}

void testDetectNoHeaderPositional() {
  const auto data = mkData("0,0\n1,0.5\n2,0.8\n");
  const eds::Detection d = eds::detect(data, "sample.csv");
  expect(d.ok, "no-header detect ok");
  expect(d.columns.size() == 2, "2 columns");
  expect(d.columns[0].role == eds::ColumnRole::Time, "pos col0 -> time");
  expect(d.columns[1].role == eds::ColumnRole::Voltage, "pos col1 -> voltage");
  expect(d.columns[0].unitFromDefault, "default unit flagged");
  bool warn = false;
  for (const auto& w : d.warnings) {
    if (w.find("未检测到表头") != std::string::npos) warn = true;
  }
  expect(warn, "no-header warning");
}

void testDetectParamConflictAndPriority() {
  const auto data = mkData(
      "mass: 2.0 mg\n"
      "mass: 5.0 mg\n"
      "time,voltage\n0,0\n1,0.5\n");
  const eds::Detection d = eds::detect(data, "sample_GCD.csv");
  expect(d.ok && d.massMg.found && near(d.massMg.value, 2.0), "first mass wins");
  bool warned = false;
  for (const auto& w : d.warnings) {
    if (w.find("多个质量参数") != std::string::npos) warned = true;
  }
  expect(warned, "duplicate mass warning");
}

void testDetectParamUnitConversion() {
  const auto data = mkData("mass: 2000 ug\nscan rate: 0.02 V/s\ntime,voltage\n0,0\n1,0.5\n");
  const eds::Detection d = eds::detect(data, "sample_GCD.csv");
  expect(d.ok, "unit conv detect ok");
  expect(d.massMg.found && near(d.massMg.value, 2.0), "2000 ug -> 2 mg");
  expect(d.scanRateMvS.found && near(d.scanRateMvS.value, 20.0), "0.02 V/s -> 20 mV/s");
}

void testDetectConstantCurrentColumn() {
  const auto data = mkData("time,voltage,current\n0,0,0.001\n1,0.5,0.001\n2,0.8,0.001\n");
  const eds::Detection d = eds::detect(data, "sample_GCD.csv");
  expect(d.ok && d.hasCurrentColumn, "has current col");
  expect(d.currentMa.found && near(d.currentMa.value, 1.0), "constant current 1 mA");
  expect(d.currentMa.source.find("电流列") != std::string::npos, "current source is column");
}

void testDetectCurrentDensityColumn() {
  const auto data = mkData("time,voltage,current density (A/g)\n0,0,0.5\n1,0.5,0.5\n");
  const eds::Detection d = eds::detect(data, "sample_GCD.csv");
  expect(d.ok && d.currentDensityAperG.found && near(d.currentDensityAperG.value, 0.5),
         "current density const 0.5 A/g");
  expect(d.findRole(eds::ColumnRole::CurrentDensity) == 2, "density col role");
}

void testDetectCurrentDensityAreaUnitWarns() {
  const auto data = mkData("time,voltage,current density (mA/cm2)\n0,0,1\n1,0.5,1\n");
  const eds::Detection d = eds::detect(data, "sample_GCD.csv");
  expect(d.ok, "area density detect ok");
  bool warned = false;
  for (const auto& w : d.warnings) {
    if (w.find("不能互换") != std::string::npos) warned = true;
  }
  expect(warned, "mA/cm2 warning (not convertible to A/g)");
}

void testDetectUnknownUnitWarns() {
  const auto data = mkData("time (fortnight),voltage\n0,0\n1,0.5\n");
  const eds::Detection d = eds::detect(data, "sample.csv");
  expect(d.ok, "unknown unit detect ok");
  bool warned = false;
  for (const auto& w : d.warnings) {
    if (w.find("无法识别") != std::string::npos) warned = true;
  }
  expect(warned, "unknown unit warning");
}

void testDetectCvNameButGcdColumns() {
  const auto data = mkData("time,voltage\n0,0\n1,0.5\n2,0.8\n");
  const eds::Detection d = eds::detect(data, "sample_cv.csv");
  expect(d.ok && d.testType == eds::TestType::Cv, "name keeps CV");
  bool warned = false;
  for (const auto& w : d.warnings) {
    if (w.find("更像 GCD") != std::string::npos) warned = true;
  }
  expect(warned, "CV name vs GCD columns warning");
}

void testDetectEmptyFails() {
  const auto data = mkData("# only comment\n");
  const eds::Detection d = eds::detect(data, "x.csv");
  expect(!d.ok && !d.error.empty(), "detect fails on bad parse");
}

void testDetectZeroMassBlocks() {
  const auto data = mkData("mass: 0 mg\ntime,voltage\n0,0\n1,0.5\n");
  const eds::Detection d = eds::detect(data, "sample_GCD.csv");
  expect(d.ok, "zero mass handle");
  bool inMissing = false;
  for (const auto& m : d.missing) {
    if (m == "mass") inMissing = true;
  }
  expect(inMissing, "zero mass re-added to missing");
}

void testDetectEisFromFrequencyColumn() {
  const auto data = mkData("Frequency (Hz),Z' (ohm),Z'' (ohm)\n1000,10,1\n100,20,2\n");
  const eds::Detection d = eds::detect(data, "sample.csv");
  expect(d.ok && d.testType == eds::TestType::Eis, "EIS inferred from frequency column");
  expect(!d.testTypeNeedConfirm, "frequency column confirms EIS without asking");
}

void testDetectMassParamBeatsFilename() {
  const auto data = mkData("mass: 2.0 mg\ntime,voltage\n0,0\n1,0.5\n");
  const eds::Detection d = eds::detect(data, "5mg_GCD.csv");
  expect(d.ok && d.massMg.found && near(d.massMg.value, 2.0), "param line mass beats filename mass");
  expect(d.massMg.source.find("参数行") != std::string::npos, "mass source is param line, not filename");
}

void testDetectCurrentColumnBeatsParam() {
  const auto data = mkData("current: 5 mA\ntime,voltage,current\n0,0,0.001\n1,0.5,0.002\n");
  const eds::Detection d = eds::detect(data, "sample_GCD.csv");
  expect(d.ok && d.currentFromColumn, "varying current column used");
  expect(!d.currentMa.found, "param current not used when column varies");
}

void testDetectCurrentFromFilename() {
  const auto data = mkData("time,voltage\n0,0\n1,0.5\n");
  const eds::Detection d = eds::detect(data, "10mA_GCD.csv");
  expect(d.ok && d.currentMa.found && near(d.currentMa.value, 10.0), "10mA from filename -> 10 mA");
  expect(d.currentMa.source.find("文件名") != std::string::npos, "current source is filename");
}

// ===== D4：计算核心 =====

struct GcdSpec {
  double massMg = 2.0;
  double currentMa = 1.0;
  double vMax = 1.0, vMin = 0.0;
};

// 构造理想恒流 GCD：充 t=0..100 从 vMin 线性升到 vMax；放 t=100..200 从 vMax 线性降到 vMin。
eds::GcdSeries makeIdealGcd(double massMg_unused, double currentMa, int nCharge = 200, int nDischarge = 200) {
  (void)massMg_unused;
  eds::GcdSeries s;
  for (int k = 0; k <= nCharge; ++k) {
    const double frac = static_cast<double>(k) / nCharge;
    s.t.push_back(100.0 * frac);
    s.v.push_back(frac);
    s.i.push_back(currentMa * 1e-3);
  }
  // 放电段从 t=100、V=1 开始（与充电终点同点），保证 Δt 与 ΔV 不丢采样间隔
  for (int k = 0; k <= nDischarge; ++k) {
    const double frac = static_cast<double>(k) / nDischarge;
    s.t.push_back(100.0 + 100.0 * frac);
    s.v.push_back(1.0 - frac);
    s.i.push_back(-currentMa * 1e-3);
  }
  return s;
}

eds::CalcOptions defaultOpt(double massMg, double currentMa) {
  eds::CalcOptions o;
  o.massMg = massMg;
  o.currentMa = currentMa;
  return o;
}

// A1：理想恒流 GCD 的手算对照
// m = 2 mg, I = 1 mA, 充 100 s (0→1 V), 放 100 s (1→0 V)
// C = 1 mA·100 s / (2 mg · 1 V) = 50 F/g；E = ∫V I dt /(3600 m) = (0.5·1 V·1 mA·100 s)/3.6/2e-6 kg = 6.944 Wh/kg
void testGcdIdealCase() {
  const auto s = makeIdealGcd(2.0, 1.0);
  const auto r = eds::analyzeGcd(s, defaultOpt(2.0, 1.0));
  expect(r.ok, "GCD ideal ok");
  if (!r.ok) return;
  expect(near(r.main.capacitance, 50.0, 1e-6), "GCD C = I*t/(m*dV) = 50 F/g (got " + std::to_string(r.main.capacitance) + ")");
  expect(near(r.main.deltaV, 1.0, 1e-9), "GCD dV = 1.0 V");
  expect(near(r.main.tCharge, 100.0, 1e-9) && near(r.main.tDischarge, 100.0, 1e-9), "charge/discharge t = 100 s");
  expect(near(r.main.etaCoulomb, 1.0, 1e-9), "coulomb efficiency = 100%");
  expect(near(r.main.irDrop, 0.0, 1e-9), "IR drop = 0 for ideal step");
  // 能量：∫0^100 (1 - t/100)·0.001 dt = 0.05 J ；0.05 J = 5e-6 kg → ×0.001/3.6 → Wh/kg
  const double e = 0.05 / 3600.0 / 2e-6;
  expect(near(r.main.energy, e, 1e-6), "energy = ∫V I dt/(3.6m) = " + std::to_string(e));
  expect(near(r.main.power, e / (100.0 / 3600.0), 1e-6), "power = E/t_discharge");
  expect(near(r.main.etaEnergy, 1.0, 1e-9), "energy efficiency = 100% (symmetric)");
}

// 两电极：C_e = 2·C_cell/m_e；C_total = C_cell/m_total = C_e/4（m_total = 2 m_e）
void testGcdTwoElectrode() {
  const auto s = makeIdealGcd(2.0, 1.0);
  eds::CalcOptions o = defaultOpt(2.0, 1.0);  // 输入为单电极质量 m_e
  o.system = eds::ElectrodeSystem::TwoElectrode;
  const auto r = eds::analyzeGcd(s, o);
  expect(r.ok, "two-electrode ok");
  expect(near(r.main.capacitance, 100.0, 1e-6), "two-electrode single-mass C_e = 2*C_cell = 100 F/g");
  expect(near(r.main.capacitanceTotal, 25.0, 1e-6), "C_total = C_cell/m_total = 25 F/g (got " + std::to_string(r.main.capacitanceTotal) + ")");
  // 总质量输入：m_total = 4 mg（= 2·m_e）→ C_cell/m_total = 25，C_e = 4·C_cell/m_total = 100，C_total = 25
  eds::CalcOptions o2 = defaultOpt(4.0, 1.0);
  o2.system = eds::ElectrodeSystem::TwoElectrode;
  o2.massBasis = eds::MassBasis::TotalMass;
  const auto r2 = eds::analyzeGcd(s, o2);
  expect(r2.ok && near(r2.main.capacitance, 100.0, 1e-6), "two-electrode total-mass C_e = 4*C_cell/m_total = 100 F/g");
  expect(near(r2.main.capacitanceTotal, 25.0, 1e-6), "total-mass C_total = C_cell/m_total = 25 F/g");
}

// ΔV 三种取法：扣 IR（默认） vs 不扣 vs 半窗口
void testGcdDeltaVOptions() {
  eds::GcdSeries s;
  // 充电到 1 V，放电首点 0.8 V（IR drop 0.2 V），线性降到 0 V，放 100 s
  s.t = {0, 50, 100, 100, 150, 200};
  s.v = {0, 0.5, 1.0, 0.8, 0.4, 0.0};
  s.i = {1e-3, 1e-3, 1e-3, -1e-3, -1e-3, -1e-3};
  // 简化：直接 4 点线性，手算 ΔV
  eds::GcdSeries simple;
  simple.t = {0, 100, 150, 200, 250};
  simple.v = {0, 1, 0.8, 0.4, 0};  // 放：t=150 0.8 V → t=250 0 V，IR = 0.2 V
  simple.i = {1e-3, 1e-3, -1e-3, -1e-3, -1e-3};
  auto o = defaultOpt(2.0, 1.0);
  const auto r = eds::analyzeGcd(simple, o);
  expect(r.ok, "deltaV simple ok");
  expect(near(r.main.irDrop, 0.2, 1e-9), "IR drop = 0.2 V (got " + std::to_string(r.main.irDrop) + ")");
  expect(near(r.main.deltaV, 0.8, 1e-9), "ExcludeIrDrop: dV = 0.8 V");
  // C = I*t/(m*dV) = 1 mA·100 s /(2 mg·0.8 V) = 62.5 F/g
  expect(near(r.main.capacitance, 62.5, 1e-6), "C with exclude-IR dV=0.8 → 62.5 F/g");

  auto o2 = o; o2.deltaVMode = eds::DeltaVMode::NoIrDrop;
  const auto r2 = eds::analyzeGcd(simple, o2);
  expect(near(r2.main.deltaV, 1.0, 1e-9), "NoIrDrop: dV = 1.0 V");
  expect(near(r2.main.capacitance, 50.0, 1e-6), "C with dV=1.0 → 50 F/g");

  auto o3 = o; o3.deltaVMode = eds::DeltaVMode::HalfWindow;
  const auto r3 = eds::analyzeGcd(simple, o3);
  expect(near(r3.main.deltaV, 0.4, 1e-9), "HalfWindow: dV = 0.5*vspan = 0.4 V");
  expect(near(r3.main.capacitance, 125.0, 1e-6), "C with dV=0.4 → 125 F/g");
}

// 库伦效率：不对称充放电时间；容量列优先
void testGcdEfficiency() {
  // 连续采样：充电 t=0..100（v 0→1，同向），放电从 t=100（v=1）起 t=100..180 降到 0 → t_c=100, t_d=80, η=0.8
  eds::GcdSeries s;
  s.t = {0, 50, 100, 100, 140, 180};
  s.v = {0, 0.5, 1.0, 1.0, 0.5, 0.0};
  s.i = {1e-3, 1e-3, 1e-3, -1e-3, -1e-3, -1e-3};
  const auto r = eds::analyzeGcd(s, defaultOpt(2.0, 1.0));
  expect(r.ok && near(r.main.etaCoulomb, 0.8, 1e-6), "etaCoulomb = t_d/t_c = 0.8 (got " + std::to_string(r.main.etaCoulomb) + ")");
  expect(near(r.main.tCharge, 100.0, 1e-9) && near(r.main.tDischarge, 80.0, 1e-9), "t_c=100, t_d=80");
  // η_E = E_d/E_c：放 80 s 积分 0.5·1V·1mA·80s，充 100 s 积分 0.5·1V·1mA·100s → 0.8
  expect(near(r.main.etaEnergy, 0.8, 1e-6), "etaEnergy = E_d/E_c = 0.8 (got " + std::to_string(r.main.etaEnergy) + ")");
  // 有容量列：Q_c = 1.2（t=0→100 充电段），Q_d = 0.9（t=100 放电首点 1.2 → t=180 末点 0.3）→ η = Qd/Qc = 0.75
  eds::GcdSeries s2 = s;
  s2.q = {0, 0.6, 1.2, 1.2, 0.75, 0.3};
  const auto r2 = eds::analyzeGcd(s2, defaultOpt(2.0, 1.0));
  expect(r2.ok && near(r2.main.etaCoulomb, 0.9 / 1.2, 1e-6), "etaCoulomb from charge column = Qd/Qc = 0.75 (got " + std::to_string(r2.main.etaCoulomb) + ")");
  expect(near(r2.main.chargeIn, 1.2, 1e-9) && near(r2.main.chargeOut, 0.9, 1e-9), "chargeIn/Out recorded (got " + std::to_string(r2.main.chargeIn) + "/" + std::to_string(r2.main.chargeOut) + ")");
}

// CV：∫|I|dV/(2 m v ΔV)
void testCvIntegral() {
  // 三角形扫描：v 0→1→0，i 恒 +1 mA（正向扫描）与 -1 mA（反向）？简化：
  // 线性 v: 0→1 (i=+1mA)，1→0 (i=-1mA)，每段 100 步；|I| = 1 mA 恒定 → ∫|I|dV = 1mA × 2V = 2e-3 A·V
  eds::CvSeries s;
  for (int k = 0; k <= 100; ++k) { s.v.push_back(k / 100.0); s.i.push_back(1e-3); }
  for (int k = 1; k <= 100; ++k) { s.v.push_back(1.0 - k / 100.0); s.i.push_back(-1e-3); }
  eds::CalcOptions o; o.massMg = 2.0; o.scanRateMvS = 100.0;  // v = 0.1 V/s
  const auto r = eds::analyzeCv(s, o);
  expect(r.ok, "CV ok");
  // C = I /(m·v)（矩形 CV 的双电层电流）：1 mA /(2 mg × 0.1 V/s) = 5 F/g
  // 公式 ∫|I|dV /(2 m v ΔV) = 2e-3/(2·2e-6·0.1·1) = 5
  expect(near(r.capacitance, 5.0, 1e-6), "CV C = ∫|I|dV/(2mvΔV) = 5 F/g (got " + std::to_string(r.capacitance) + ")");
  expect(near(r.deltaV, 1.0, 1e-9) && near(r.integral, 2e-3, 1e-12), "CV dV=1, integral=2e-3 A·V");
  // 点少警告
  eds::CvSeries small;
  for (int k = 0; k < 10; ++k) { small.v.push_back(k / 10.0); small.i.push_back(1e-3); }
  const auto r2 = eds::analyzeCv(small, o);
  expect(r2.ok && !r2.warnings.empty(), "CV few points warns");
}

// 理想线性 EDLC：½·C·ΔV² 与积分一致（差异 < 2%）
void testEnergyHalfC() {
  const auto s = makeIdealGcd(2.0, 1.0);
  auto o = defaultOpt(2.0, 1.0);
  o.energyMode = eds::EnergyMode::HalfCSquared;
  const auto r = eds::analyzeGcd(s, o);
  expect(r.ok, "HalfC ok");
  // C=50 F/g, dV=1 → ½·50·1/3.6 = 6.9444 Wh/kg
  expect(near(r.main.energy, 50.0 * 0.5 / 3.6, 1e-6), "HalfC energy = ½CΔV²/3.6 = 6.944 Wh/kg");
  // 理想线性曲线不应触发“非线性/积分法”告警（IR=0 等提示不受此约束）
  bool nonlinWarn = false;
  for (const auto& w : r.warnings) if (w.find("非线性") != std::string::npos || w.find("积分法") != std::string::npos) nonlinWarn = true;
  expect(!nonlinWarn, "linear EDLC: no nonlinearity warning");
  // 非线性：放电先陡后缓 → 提示
  eds::GcdSeries nl;
  nl.i = {1e-3, 1e-3, -1e-3, -1e-3, -1e-3, -1e-3};
  nl.t = {0, 50, 100, 120, 150, 200};
  nl.v = {0, 1, 1, 0.6, 0.3, 0};
  const auto r2 = eds::analyzeGcd(nl, o);
  bool found = false;
  for (const auto& w : r2.warnings) if (w.find("½") != std::string::npos || w.find("积分法") != std::string::npos) found = true;
  expect(found, "nonlinear curve warns HalfC differs from integral");
}

// 多圈：末圈默认、指定圈、全部圈；指定圈不存在回退末圈
void testGcdMultiCycle() {
  eds::GcdSeries s;
  // 两圈：第 1 圈充 50 s / 放 50 s → C = 25；第 2 圈充 50 s / 放 80 s → C = 40（ΔV 均为 1 V）
  for (int cyc = 1; cyc <= 2; ++cyc) {
    for (int k = 0; k <= 50; ++k) { s.t.push_back(cyc * 1000 + k); s.v.push_back(k / 50.0); s.i.push_back(1e-3); s.cycle.push_back(cyc); }
    const int nd = cyc == 1 ? 50 : 80;
    for (int k = 1; k <= nd; ++k) { s.t.push_back(cyc * 1000 + 50 + k); s.v.push_back(1.0 - static_cast<double>(k) / nd); s.i.push_back(-1e-3); s.cycle.push_back(cyc); }
  }
  const auto r = eds::analyzeGcd(s, defaultOpt(2.0, 1.0));
  expect(r.ok && r.cycles.size() == 2, "multi-cycle: 2 cycles");
  expect(near(r.main.capacitance, 40.0, 1e-6), "default = last cycle C = 40 F/g (got " + std::to_string(r.main.capacitance) + ")");
  expect(r.cycles[0].index == 1 && near(r.cycles[0].capacitance, 25.0, 1e-6), "cycle 1 C = 25 F/g (got " + std::to_string(r.cycles[0].capacitance) + ")");
  auto o1 = defaultOpt(2.0, 1.0); o1.cycleMode = eds::CycleMode::Specified; o1.cycleIndex = 1;
  const auto r1 = eds::analyzeGcd(s, o1);
  expect(near(r1.main.capacitance, 25.0, 1e-6) && r1.selectedIndex == 1, "Specified cycle 1 → 25 F/g");
  auto o99 = defaultOpt(2.0, 1.0); o99.cycleMode = eds::CycleMode::Specified; o99.cycleIndex = 99;
  const auto r99 = eds::analyzeGcd(s, o99);
  expect(r99.ok && near(r99.main.capacitance, 40.0, 1e-6) && !r99.warnings.empty(), "missing cycle falls back to last + warns");
  auto oall = defaultOpt(2.0, 1.0); oall.cycleMode = eds::CycleMode::All;
  const auto rall = eds::analyzeGcd(s, oall);
  expect(rall.ok && rall.selectedIndex == 0 && rall.cycles.size() == 2, "All cycles: selectedIndex 0, 2 rows");
}

// 乱序时间：重排后结果不变并提示；非法点跳过并计数
void testGcdDisorderAndSkip() {
  eds::GcdSeries s = makeIdealGcd(2.0, 1.0);
  const auto base = eds::analyzeGcd(s, defaultOpt(2.0, 1.0));
  // 打乱部分点
  std::swap(s.t[3], s.t[10]);
  std::swap(s.v[3], s.v[10]);
  std::swap(s.i[3], s.i[10]);
  const auto r = eds::analyzeGcd(s, defaultOpt(2.0, 1.0));
  expect(r.ok && near(r.main.capacitance, base.main.capacitance, 1e-6), "shuffled times: same C after reorder");
  bool reorderWarn = false;
  for (const auto& w : r.warnings) if (w.find("乱序") != std::string::npos) reorderWarn = true;
  expect(reorderWarn, "shuffled times warns reorder");
  // NaN 点
  s.v[5] = std::nan("");
  const auto r2 = eds::analyzeGcd(s, defaultOpt(2.0, 1.0));
  expect(r2.ok && r2.droppedPoints == 1, "NaN point dropped and counted");
}

// 当前方向相反（文件从放电开始）：仍能算且提示重排；无电流列用电压趋势；恒定电流列
void testGcdDirectionsAndConstCurrent() {
  // 电流列全为正（只给幅值）：电压趋势分段仍可算
  eds::GcdSeries s = makeIdealGcd(2.0, 1.0);
  for (auto& i : s.i) i = std::fabs(i);
  const auto r = eds::analyzeGcd(s, defaultOpt(2.0, 1.0));
  expect(r.ok && near(r.main.capacitance, 50.0, 1e-5), "constant-sign current: voltage trend fallback C = 50 F/g (got " + std::to_string(r.main.capacitance) + ")");
  // 没有电流列：用恒定电流 opt
  eds::GcdSeries s2 = makeIdealGcd(2.0, 1.0);
  s2.i.clear();
  const auto r2 = eds::analyzeGcd(s2, defaultOpt(2.0, 1.0));
  expect(r2.ok && near(r2.main.capacitance, 50.0, 1e-5), "no current column: constant current opt C = 50 F/g");
  // 先放后充（从 1 V 降到 0 再充回）→ 重排
  eds::GcdSeries s3;
  for (int k = 0; k <= 100; ++k) { s3.t.push_back(k); s3.v.push_back(1.0 - k / 100.0); s3.i.push_back(-1e-3); }
  for (int k = 1; k <= 100; ++k) { s3.t.push_back(100 + k); s3.v.push_back(k / 100.0); s3.i.push_back(1e-3); }
  const auto r3 = eds::analyzeGcd(s3, defaultOpt(2.0, 1.0));
  expect(r3.ok && near(r3.main.capacitance, 50.0, 1e-5), "discharge-first reordered C = 50 F/g");
  bool swapWarn = false;
  for (const auto& w : r3.warnings) if (w.find("重排") != std::string::npos) swapWarn = true;
  expect(swapWarn, "discharge-first warns reorder");
}

// 阻断错误：质量 ≤ 0、缺电流、空数据、电压窗口为 0（CV）
void testGcdCvErrors() {
  const auto s = makeIdealGcd(2.0, 1.0);
  expect(!eds::analyzeGcd(s, defaultOpt(0.0, 1.0)).ok, "mass = 0 → error");
  expect(!eds::analyzeGcd(s, defaultOpt(-1.0, 1.0)).ok, "negative mass → error");
  auto noI = s; noI.i.clear();
  expect(!eds::analyzeGcd(noI, defaultOpt(2.0, 0.0)).ok, "no current column and no opt current → error");
  eds::GcdSeries empty;
  expect(!eds::analyzeGcd(empty, defaultOpt(2.0, 1.0)).ok, "empty GCD → error");
  eds::CvSeries cv; cv.v = {0.5, 0.5, 0.5}; cv.i = {1e-3, 1e-3, 1e-3};
  eds::CalcOptions o; o.massMg = 2.0; o.scanRateMvS = 50.0;
  expect(!eds::analyzeCv(cv, o).ok, "CV zero voltage window → error");
  auto o2 = o; o2.massMg = 0;
  eds::CvSeries cv2; cv2.v = {0, 1}; cv2.i = {1e-3, 1e-3};
  expect(!eds::analyzeCv(cv2, o2).ok, "CV mass 0 → error");
  auto o3 = o; o3.scanRateMvS = 0;
  expect(!eds::analyzeCv(cv2, o3).ok, "CV scan rate 0 → error");
}

// 口径 8 项联动：SlopeHalfWindow 在线性放电上等于全程平均；DeviceLevel 仅提示；两电极 CV 换算
void testMethodSwitches() {
  const auto s = makeIdealGcd(2.0, 1.0);
  auto o = defaultOpt(2.0, 1.0);
  o.gcdMethod = eds::GcdMethod::SlopeHalfWindow;
  const auto r = eds::analyzeGcd(s, o);
  expect(r.ok && near(r.main.capacitance, 50.0, 1e-3), "slope-half-window on linear discharge ≈ 50 F/g (got " + std::to_string(r.main.capacitance) + ")");
  auto ob = defaultOpt(2.0, 1.0); ob.basis = eds::Basis::DeviceLevel;
  const auto rb = eds::analyzeGcd(s, ob);
  expect(rb.ok && near(rb.main.capacitance, 50.0, 1e-9), "DeviceLevel does not alter numbers");
  bool hint = false;
  for (const auto& w : rb.warnings) if (w.find("3~4") != std::string::npos) hint = true;
  expect(hint, "DeviceLevel adds ÷3~4 hint");
  expect(near(eds::capacitanceFactor(ob), 1.0, 1e-12), "three-electrode factor = 1");
  eds::CalcOptions ot; ot.system = eds::ElectrodeSystem::TwoElectrode;
  expect(near(eds::capacitanceFactor(ot), 2.0, 1e-12), "two-electrode + single mass factor = 2");
  ot.massBasis = eds::MassBasis::TotalMass;
  expect(near(eds::capacitanceFactor(ot), 4.0, 1e-12), "two-electrode + total mass factor = 4");
  // 两电极 CV
  eds::CvSeries cv;
  for (int k = 0; k <= 100; ++k) { cv.v.push_back(k / 100.0); cv.i.push_back(1e-3); }
  for (int k = 1; k <= 100; ++k) { cv.v.push_back(1.0 - k / 100.0); cv.i.push_back(-1e-3); }
  eds::CalcOptions oc; oc.massMg = 2.0; oc.scanRateMvS = 100.0; oc.system = eds::ElectrodeSystem::TwoElectrode;
  const auto rc = eds::analyzeCv(cv, oc);
  expect(rc.ok && near(rc.capacitance, 10.0, 1e-6) && near(rc.capacitanceTotal, 2.5, 1e-6), "two-electrode CV C_e=10, C_total=2.5");
}

// D5 口径 8 项：非默认标识、数值格式、中英方法学文本
void testMethodLayer() {
  // 数值格式：3 位有效数字，大数科学计数
  expect(eds::formatNumber(50.0) == "50", "format 50 → 50 (got " + eds::formatNumber(50.0) + ")");
  expect(eds::formatNumber(62.5) == "62.5", "format 62.5 → 62.5");
  expect(eds::formatNumber(3.14159) == "3.14", "format 3.14159 → 3.14 (got " + eds::formatNumber(3.14159) + ")");
  expect(eds::formatNumber(12345678.0) == "1.23e+07", "format 12345678 → 1.23e+07 (got " + eds::formatNumber(12345678.0) + ")");
  expect(eds::formatNumber(0.0001234) == "0.000123", "format 0.0001234 → 0.000123 (got " + eds::formatNumber(0.0001234) + ")");

  eds::CalcOptions d;
  expect(eds::nonDefaultKeys(d, "GCD").empty(), "default options → no non-default keys");
  expect(eds::nonDefaultSummary(d, "GCD", eds::Lang::Zh).empty(), "default options → empty non-default summary");

  // A3：任一非默认选项生效时，文本含具体内容
  eds::CalcOptions o = d;
  o.system = eds::ElectrodeSystem::TwoElectrode;
  o.massBasis = eds::MassBasis::TotalMass;
  o.deltaVMode = eds::DeltaVMode::NoIrDrop;
  auto keys = eds::nonDefaultKeys(o, "GCD");
  expect(keys.size() == 3, "3 non-default keys for system+massBasis+deltaV (got " + std::to_string(keys.size()) + ")");
  const std::string zh = eds::nonDefaultSummary(o, "GCD", eds::Lang::Zh);
  expect(zh.find("两电极对称器件") != std::string::npos, "zh summary has 两电极对称器件");
  expect(zh.find("两电极总质量 m_total") != std::string::npos, "zh summary has 两电极总质量 m_total");
  expect(zh.find("首尾点，不扣 IR drop") != std::string::npos, "zh summary has 首尾点，不扣 IR drop");
  expect(zh.find("4·C_cell/m_total") != std::string::npos, "zh summary carries the formula detail");
  const std::string en = eds::nonDefaultSummary(o, "GCD", eds::Lang::En);
  expect(en.find("Two-electrode symmetric cell") != std::string::npos, "en summary has Two-electrode symmetric cell");
  expect(en.find("Total cell mass m_total") != std::string::npos, "en summary has Total cell mass m_total");
  expect(en.find("First-to-last point, no IR-drop correction") != std::string::npos, "en summary has First-to-last point");
  expect(zh.find("非默认设置") == std::string::npos, "summary is not the placeholder 非默认设置");

  // 只改体系：massBasis 默认不列出
  eds::CalcOptions o1 = d;
  o1.system = eds::ElectrodeSystem::TwoElectrode;
  const auto k1 = eds::nonDefaultKeys(o1, "GCD");
  expect(k1.size() == 1 && k1[0] == "system", "only system non-default → 1 key");
  // 三电极下 massBasis 不算非默认（三电极只用 m_e）
  eds::CalcOptions o2 = d;
  o2.massBasis = eds::MassBasis::TotalMass;
  expect(eds::nonDefaultKeys(o2, "GCD").empty(), "three-electrode ignores massBasis");
  // CV 不列 GCD 专属项
  eds::CalcOptions o3 = d;
  o3.deltaVMode = eds::DeltaVMode::HalfWindow;
  o3.energyMode = eds::EnergyMode::HalfCSquared;
  o3.cycleMode = eds::CycleMode::All;
  o3.gcdMethod = eds::GcdMethod::SlopeHalfWindow;
  expect(eds::nonDefaultKeys(o3, "CV").empty(), "CV ignores GCD-only non-default options");
  expect(eds::nonDefaultKeys(o3, "GCD").size() == 4, "GCD lists 4 non-default options");

  // 方法学文本：中英两套；默认选项也写清公式与 ΔV 取值
  eds::GcdSeries s = makeIdealGcd(2.0, 1.0);
  o.deltaVMode = eds::DeltaVMode::ExcludeIrDrop;
  o.massBasis = eds::MassBasis::SingleElectrodeMass;
  o.massMg = 2.0;
  o.currentMa = 1.0;
  const auto r = eds::analyzeGcd(s, o);
  expect(r.ok, "GCD for method text ok");
  eds::MethodInfo mi;
  mi.testType = "GCD";
  mi.fileName = "gcd_2mg_1mA.csv";
  mi.sampleName = "样品A-NiCo";
  mi.note = "备注原文";
  mi.opt = o;
  mi.hasGcd = true;
  mi.gcd = r.main;
  mi.cycleCount = static_cast<int>(r.cycles.size());
  mi.hasChargeColumn = false;
  const std::string zt = eds::methodText(mi);
  expect(zt.find("样品A-NiCo") != std::string::npos, "zh text keeps sample name verbatim");
  expect(zt.find("备注原文") != std::string::npos, "zh text keeps note verbatim");
  expect(zt.find("gcd_2mg_1mA.csv") != std::string::npos, "zh text has file name");
  expect(zt.find("C_cell = I·Δt/ΔV") != std::string::npos, "zh text has C formula");
  expect(zt.find("C_e = 2·C_cell/m_e") != std::string::npos, "zh text has two-electrode conversion");
  expect(zt.find("扣除起始 IR drop") != std::string::npos, "zh text states ΔV excludes IR drop");
  expect(zt.find("放电段积分") != std::string::npos, "zh text has integral energy");
  expect(zt.find("非默认口径") != std::string::npos, "zh text has non-default section");
  expect(zt.find("两电极对称器件") != std::string::npos, "zh text names the non-default system value");
  expect(zt.find("Stoller & Ruoff") != std::string::npos, "zh text cites Stoller 2010");
  expect(zt.find("电池型材料") != std::string::npos, "zh text has battery-type note");
  expect(zt.find("C_e：") != std::string::npos && zt.find("100") != std::string::npos, "zh text has C_e result 100");
  expect(zt.find("F/g") != std::string::npos && zt.find("Wh/kg") != std::string::npos && zt.find("W/kg") != std::string::npos,
         "zh text units F/g, Wh/kg, W/kg");
  expect(zt.find("C_total：") != std::string::npos, "zh text has C_total for two-electrode");

  mi.lang = eds::Lang::En;
  const std::string et = eds::methodText(mi);
  expect(et.find("# Methods") != std::string::npos, "en text heading");
  expect(et.find("样品A-NiCo") != std::string::npos, "en text keeps sample name verbatim");
  expect(et.find("C_e = 2·C_cell/m_e") != std::string::npos, "en text has conversion formula");
  expect(et.find("excluding the initial IR drop") != std::string::npos, "en text states ΔV excludes IR drop");
  expect(et.find("Non-default settings") != std::string::npos, "en text has non-default section");
  expect(et.find("Two-electrode symmetric cell") != std::string::npos, "en text names the non-default value");
  expect(et.find("方法学") == std::string::npos && et.find("样品：") == std::string::npos, "en text has no Chinese template");
  expect(et.find("Wh/kg") != std::string::npos, "en text has units Wh/kg");

  // 效率只选库伦：结果表不列 η_E；只选能量：不列 η_c
  eds::CalcOptions oe = d;
  oe.efficiency = eds::EfficiencyShow::Coulomb;
  mi.lang = eds::Lang::Zh;
  mi.opt = oe;
  const std::string ct = eds::methodText(mi);
  expect(ct.find("η_c：") != std::string::npos && ct.find("η_E：") == std::string::npos, "coulomb-only hides η_E result row");
  oe.efficiency = eds::EfficiencyShow::Energy;
  mi.opt = oe;
  const std::string et2 = eds::methodText(mi);
  expect(et2.find("η_c：") == std::string::npos && et2.find("η_E：") != std::string::npos, "energy-only hides η_c result row");

  // CV 文本：用 CV 积分公式，不出现 GCD 的 ΔV/能量行
  eds::CvSeries cv;
  for (int k = 0; k <= 100; ++k) { cv.v.push_back(k / 100.0); cv.i.push_back(1e-3); }
  for (int k = 1; k <= 100; ++k) { cv.v.push_back(1.0 - k / 100.0); cv.i.push_back(-1e-3); }
  eds::CalcOptions oc;
  oc.massMg = 2.0; oc.scanRateMvS = 100.0;
  const auto rc = eds::analyzeCv(cv, oc);
  expect(rc.ok, "CV for method text ok");
  eds::MethodInfo mc;
  mc.lang = eds::Lang::Zh;
  mc.testType = "CV";
  mc.fileName = "cv_100.csv";
  mc.sampleName = "S1";
  mc.opt = oc;
  mc.hasCv = true;
  mc.cv = rc;
  const std::string cvText = eds::methodText(mc);
  expect(cvText.find("∫|I|dV/(2·m·v·ΔV)") != std::string::npos, "CV text has CV formula");
  expect(cvText.find("GDC 电容") == std::string::npos, "CV text has no GCD capacitance row");
  expect(cvText.find("能量密度 E：") == std::string::npos, "CV text has no energy row");
  expect(cvText.find("CV 比电容 C_e：") != std::string::npos, "CV text has CV C_e result");
  expect(cvText.find("10") != std::string::npos, "CV result C_e = 10 F/g in text");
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
  testDetectGcdFromNameAndParams();
  testDetectGcdFromColumnsNoName();
  testDetectFilenameParams();
  testDetectCv();
  testDetectCvScanRateFromName();
  testDetectEis();
  testDetectUnsupportedUnit();
  testDetectNoHeaderPositional();
  testDetectParamConflictAndPriority();
  testDetectParamUnitConversion();
  testDetectConstantCurrentColumn();
  testDetectCurrentDensityColumn();
  testDetectCurrentDensityAreaUnitWarns();
  testDetectUnknownUnitWarns();
  testDetectCvNameButGcdColumns();
  testDetectEmptyFails();
  testDetectZeroMassBlocks();
  testDetectEisFromFrequencyColumn();
  testDetectMassParamBeatsFilename();
  testDetectCurrentColumnBeatsParam();
  testDetectCurrentFromFilename();
  testGcdIdealCase();
  testGcdTwoElectrode();
  testGcdDeltaVOptions();
  testGcdEfficiency();
  testCvIntegral();
  testEnergyHalfC();
  testGcdMultiCycle();
  testGcdDisorderAndSkip();
  testGcdDirectionsAndConstCurrent();
  testGcdCvErrors();
  testMethodSwitches();
  testMethodLayer();
  std::printf("%s: %d checks, %d failure(s)\n", g_failures == 0 ? "OK" : "FAILED", g_checks, g_failures);
  return g_failures == 0 ? 0 : 1;
}
