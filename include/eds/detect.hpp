#pragma once

#include <optional>
#include <string>
#include <vector>

#include "eds/parser.hpp"
#include "eds/units.hpp"

namespace eds {

// 第一版支持的测试类型；Eis 只识别、不计算（提示不支持）
enum class TestType { Gcd, Cv, Eis, Unknown };

const char* testTypeName(TestType t);

// 一列的推断结果：解析出的原始单位 + 角色 + 是否按数据推断出来（来自名字还是靠位置）
struct ColumnRoleGuess {
  int index = 0;
  ColumnRole role = ColumnRole::Unknown;
  std::string unit;          // 列名里的单位；空 = 默认单位
  bool unitFromDefault = false;
  bool roleFromName = false; // true = 列名匹配；false = 位置推断或未识别
};

// 一个参数值的来源，用于界面显示"来自 xxx"
struct DetectedParam {
  bool found = false;
  double value = 0.0;
  std::string unit;          // 统一后的单位：mg / mA 或 A/g / mV/s
  std::string source;        // "参数行：mass = 2.0 mg"、"文件名：2mg"、"电流列" 等
};

struct Detection {
  bool ok = false;
  std::string error;

  TestType testType = TestType::Unknown;
  bool testTypeFromName = false;   // true = 文件名 token 判定；false = 列特征推断
  bool testTypeNeedConfirm = false; // 没把握 → 界面要求确认

  std::vector<ColumnRoleGuess> columns;

  // 已识别参数（按优先级填入）；未找到时 found=false，界面高亮
  DetectedParam massMg;      // 质量，mg
  DetectedParam currentMa;   // 电流，mA（abs）
  DetectedParam currentDensityAperG; // 电流密度，A/g（可选，与 currentMa 互斥）
  DetectedParam scanRateMvS; // 扫描速率，mV/s

  std::string sampleName;    // 默认 = 文件名去扩展名
  std::string sampleSource;  // "文件名"

  // 至少见过一次电流列/电流参数，说明电流可自动；否则要手动
  bool hasCurrentColumn = false;
  bool currentFromColumn = false;   // 电流来自数据列（每点电流不同，不需要单值 I）
  bool currentConstant = false;     // 电流为常数时可直接取该值作为 I

  bool hasTimeColumn() const;
  bool hasVoltageColumn() const;
  int findRole(ColumnRole r) const;  // 第一个该角色列的 index，没有返回 -1
  int countRole(ColumnRole r) const;

  std::vector<std::string> hints;     // 灰字来源提示
  std::vector<std::string> warnings;  // 黄字警告（不阻断）
  std::vector<std::string> missing;   // 缺项（阻断计算）：mass / current / scanRate
};

// 只做识别，不计算。fileName 传文件名（不含目录）即可。
Detection detect(const ParsedData& data, const std::string& fileName);

}  // namespace eds
