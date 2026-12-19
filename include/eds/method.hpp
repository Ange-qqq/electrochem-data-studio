#pragma once

#include <string>
#include <vector>

#include "eds/analyze.hpp"

namespace eds {

enum class Lang { Zh, En };

// 数值格式（docs/scope.md 第 4 节）：3 位有效数字，大数用科学计数；单位文本统一 F/g、Wh/kg、W/kg。
std::string formatNumber(double v);

// 8 项口径里当前生效、且取值不是默认值的项（key 见下）；testType 为 "GCD" 或 "CV"
// key：system / massBasis / deltaV / gcdMethod / efficiency / energy / basis / cycleMode
std::vector<std::string> nonDefaultKeys(const CalcOptions& opt, const std::string& testType);

// 某一项的中英具体描述：name 是选项名，value 是具体取值（如 "两电极对称器件"），
// detail 是该项的规则/公式（如 "C_e = 2·C_cell/m_e；C_total = C_cell/m_total"）。
struct OptionText {
  std::string key;
  std::string name;
  std::string value;
  std::string detail;
};

// 全部生效项（按 scope 第 3 节顺序）的描述；includeInactive=false 时只列对当前测试类型生效的项
std::vector<OptionText> describeOptions(const CalcOptions& opt, const std::string& testType, Lang lang,
                                        bool includeInactive = false);

// 非默认选项的逐项具体内容，中英两套；都选默认时为空串
std::string nonDefaultSummary(const CalcOptions& opt, const std::string& testType, Lang lang);

// 方法学说明所需的输入
struct MethodInfo {
  Lang lang = Lang::Zh;
  std::string testType;   // "GCD" / "CV"
  std::string fileName;
  std::string sampleName; // 样品名原样，不翻译
  std::string note;       // 备注原样，不翻译
  CalcOptions opt;
  bool hasGcd = false;
  GcdCycleResult gcd;
  bool hasCv = false;
  CvResult cv;
  int cycleCount = 0;     // 识别到的总圈数（GCD）
  bool hasChargeColumn = false;  // 库里是否有容量列（决定 η_c 用 Q 还是 t）
};

// 方法学说明：含测试类型、文件、样品名、体系与质量口径、公式及出处、ΔV 取值与是否扣 IR drop、
// 能量算法、效率定义、多圈处理、归一化基准、非默认选项具体内容、结果表与单位、固定提示。
// lang 决定中/英文，样品名与备注原样保留。
std::string methodText(const MethodInfo& in);

}  // namespace eds
