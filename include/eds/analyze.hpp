#pragma once

#include <string>
#include <vector>

namespace eds {

// 计算口径（docs/scope.md 第 3 节 8 项）；默认值即 scope 的默认口径
enum class ElectrodeSystem { ThreeElectrode, TwoElectrode };
enum class MassBasis { SingleElectrodeMass, TotalMass };  // 两电极时的质量口径（用户填的是 m_e 还是 m_total）
enum class DeltaVMode { ExcludeIrDrop, NoIrDrop, HalfWindow };
enum class GcdMethod { FullAverage, SlopeHalfWindow };
enum class EnergyMode { Integral, HalfCSquared };
enum class EfficiencyShow { Both, Coulomb, Energy };  // 报告显示哪些效率（不影响计算值）
enum class CycleMode { Last, Specified, All };
enum class Basis { MaterialLevel, DeviceLevel };

struct CalcOptions {
  ElectrodeSystem system = ElectrodeSystem::ThreeElectrode;
  MassBasis massBasis = MassBasis::SingleElectrodeMass;
  DeltaVMode deltaVMode = DeltaVMode::ExcludeIrDrop;
  GcdMethod gcdMethod = GcdMethod::FullAverage;
  EnergyMode energyMode = EnergyMode::Integral;
  EfficiencyShow efficiency = EfficiencyShow::Both;
  CycleMode cycleMode = CycleMode::Last;
  int cycleIndex = 1;       // CycleMode::Specified 时 1 起始
  Basis basis = Basis::MaterialLevel;
  double massMg = 0.0;      // 用户填的质量：mg（按 massBasis 解释）
  double currentMa = 0.0;   // 没有电流列时的恒定电流（mA，取绝对值）
  double scanRateMvS = 0.0;
};

// 已换算到标准单位：t 秒、v 伏、i 安（充电为正）、q 库仑、cycle 从 1 起
struct GcdSeries {
  std::vector<double> t;
  std::vector<double> v;
  std::vector<double> i;     // 可空 → 用 opt.currentMa
  std::vector<double> q;     // 可空
  std::vector<int> cycle;    // 可空 → 按方向段自动配对分圈
  bool hasCurrent() const { return !i.empty(); }
  bool hasCharge() const { return !q.empty(); }
  bool hasCycle() const { return !cycle.empty(); }
};

struct CvSeries {
  std::vector<double> t;  // 可空
  std::vector<double> v;
  std::vector<double> i;  // 安，带符号
};

// 单位：C 为 F/g；E 为 Wh/kg；P 为 W/kg；t 为 s；ΔV、IR drop 为 V。
// capacitance 恒为单电极比电容 C_e（三电极 = C_cell/m_e；两电极 = 2·C_cell/m_e = 4·C_cell/m_total）。
// capacitanceTotal 仅两电极有意义（= C_e/4 = C_cell/m_total）；三电极时等于 capacitance。
struct GcdCycleResult {
  int index = 0;  // 圈号，1 起始
  double tCharge = 0;
  double tDischarge = 0;
  double chargeIn = 0;    // C
  double chargeOut = 0;   // C
  double etaCoulomb = 0;  // 0..1
  double etaEnergy = 0;   // 0..1
  double irDrop = 0;      // V
  double deltaV = 0;      // V，实际采用的 ΔV
  double capacitance = 0;      // F/g（C_e）
  double capacitanceTotal = 0; // F/g（C_total，仅两电极）
  double energy = 0;      // Wh/kg（放电）
  double power = 0;       // W/kg（平均功率，E / t_放电）
  // ½·C·ΔV² 相对积分法能量的偏差 (eHalf − eIntegral)/eIntegral；未选该算法或无法积分时为负
  double halfCsqDeviation = -1.0;
  double energyCharge = 0;  // Wh/kg（充电段积分，η_E 的分母）
  double energyIntegral = 0; // Wh/kg（放电段积分，总是计算，供对比与报告）
  int pointsCharge = 0;
  int pointsDischarge = 0;
};

struct GcdResult {
  bool ok = false;
  std::vector<std::string> errors;
  std::vector<std::string> warnings;
  std::vector<GcdCycleResult> cycles;  // 全部圈
  GcdCycleResult main;                 // 选中的那圈（全部圈时取末圈）
  int selectedIndex = 0;               // 1 起始；0 = 全部圈
  CalcOptions used;
  int droppedPoints = 0;
};

struct CvResult {
  bool ok = false;
  std::vector<std::string> errors;
  std::vector<std::string> warnings;
  double deltaV = 0;           // V
  double integral = 0;         // ∫|I|dV，A·V
  double capacitance = 0;      // F/g（C_e）
  double capacitanceTotal = 0; // F/g（C_total，仅两电极）
  double scanRateVs = 0;       // V/s
  CalcOptions used;
  int droppedPoints = 0;
};

GcdResult analyzeGcd(const GcdSeries& s, const CalcOptions& opt);
CvResult analyzeCv(const CvSeries& s, const CalcOptions& opt);

// 两电极时的 C_e 系数：三电极 1；两电极 + 单电极质量 2；两电极 + 总质量 4
double capacitanceFactor(const CalcOptions& opt);

}  // namespace eds
