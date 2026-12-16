#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace eds {

enum class Dimension { Time, Voltage, Current, Mass, ScanRate, CurrentDensity, Charge, Frequency, Unknown };

enum class ColumnRole { Time, Voltage, Current, CurrentDensity, Charge, Cycle, Frequency, Unknown };

struct UnitInfo {
  Dimension dim = Dimension::Unknown;
  std::string family;     // 同 family 才能互换（A/g 与 A/cm2 不互通）
  double factor = 1.0;    // 相对 family 基准单位
  std::string canonical;  // 显示用标准写法
};

// 归一化单位拼写（小写、去空白、µ/μ→u、s-1→/s 等）后查表
std::optional<UnitInfo> findUnit(std::string_view unit);

// 同维度、同 family 的单位换算；失败返回 nullopt
std::optional<double> convertUnit(double value, std::string_view fromUnit, std::string_view toUnit);

// 解析数值：允许前导 +/-、科学计数法；空/NA/NaN/-- 等返回 nullopt
std::optional<double> parseNumber(std::string_view s);

// 拆分“列名称”和括号/斜杠后缀里的单位，如 "Time (s)" → {"Time","s"}；
// 括号里不是已知单位时不拆（如 "Voltage (V vs. Ag/AgCl)" 原样保留）
struct NameAndUnit {
  std::string name;
  std::string unit;
};
NameAndUnit splitNameUnit(std::string_view columnName);

// 列名 → 角色（time / voltage / current / current density / charge / cycle / frequency）
ColumnRole matchColumnRole(std::string_view columnName);

// 解析 "2.0 mg"、"20 mV/s"、"1 A g-1" 这类带单位的量
struct Quantity {
  double value = 0.0;
  std::string unit;
};
std::optional<Quantity> parseQuantity(std::string_view s);

const char* dimensionName(Dimension d);

}  // namespace eds
