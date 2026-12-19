#include "eds/analyze.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace eds {
namespace {

struct Point {
  double t = 0.0, v = 0.0, i = 0.0, q = 0.0;
  int cycle = 0;
};

struct Run {
  int dir = 0;          // +1 充电，-1 放电
  size_t begin = 0;     // [begin, end)
  size_t end = 0;
};

std::string num(double v) {
  char buf[64];
  std::snprintf(buf, sizeof(buf), "%.3g", v);
  return std::string(buf);
}

// 线性拟合 y = a + b·x 的斜率；点数不足返回 NaN
double fitSlope(const std::vector<double>& x, const std::vector<double>& y) {
  const double n = static_cast<double>(x.size());
  if (x.size() < 2) return std::nan("");
  double sx = 0, sy = 0, sxx = 0, sxy = 0;
  for (size_t k = 0; k < x.size(); ++k) {
    sx += x[k]; sy += y[k]; sxx += x[k] * x[k]; sxy += x[k] * y[k];
  }
  const double den = n * sxx - sx * sx;
  if (std::fabs(den) < 1e-30) return std::nan("");
  return (n * sxy - sx * sy) / den;
}

// 逐点充放电方向。有电流列时用 ±5%·|I_peak| 死区（允许充放电电流不对称）；
// 否则用 5 点窗口电压趋势。
std::vector<int> directions(const std::vector<Point>& pts, bool hasCurrent, double ipk) {
  std::vector<int> dir(pts.size(), 0);
  if (hasCurrent) {
    const double thr = 0.05 * ipk;
    for (size_t k = 0; k < pts.size(); ++k) {
      if (pts[k].i > thr) dir[k] = 1;
      else if (pts[k].i < -thr) dir[k] = -1;
    }
    return dir;
  }
  const size_t w = 5;
  for (size_t k = 0; k < pts.size(); ++k) {
    const size_t a = (k >= w) ? k - w : 0;
    const size_t b = (k + w < pts.size()) ? k + w : pts.size() - 1;
    if (b <= a) continue;
    const double dv = pts[b].v - pts[a].v;
    if (dv > 1e-12) dir[k] = 1;
    else if (dv < -1e-12) dir[k] = -1;
  }
  return dir;
}

// 把方向序列切成连续段；段尾的 dir==0 点留给下一段。段太短（< minPoints）丢弃。
// 相邻段的 dir==0 过渡点（电流换向那一两个采样）归给前一段尾部或后一段头部：
// 这里统一把段边界处的 0 点并入相邻段（谁近归谁），避免充放电交界丢采样点。
std::vector<Run> runsOf(const std::vector<int>& dir, size_t minPoints) {
  std::vector<Run> runs;
  const size_t n = dir.size();
  size_t k = 0;
  while (k < n) {
    if (dir[k] == 0) { ++k; continue; }
    size_t j = k;
    while (j < n && (dir[j] == dir[k] || dir[j] == 0)) ++j;
    size_t e = j;
    while (e > k && dir[e - 1] == 0) --e;
    if (e - k >= minPoints) {
      Run r{dir[k], k, e};
      // 向前吞并紧邻的前导 0 点（属于上一段尾部，此处扩展头部把它纳入本段）
      runs.push_back(r);
    }
    k = j;
  }
  // 把段之间的 0 点补到前一段尾部（换向采样点）
  for (size_t i = 0; i < runs.size(); ++i) {
    const size_t nextBegin = (i + 1 < runs.size()) ? runs[i + 1].begin : n;
    runs[i].end = nextBegin;
  }
  return runs;
}

double meanCurrent(const std::vector<Point>& pts, size_t a, size_t b, bool columnHasCurrent, double constI) {
  if (!columnHasCurrent) return constI;
  double sum = 0.0;
  int cnt = 0;
  for (size_t k = a; k < b; ++k) {
    const double ai = std::fabs(pts[k].i);
    if (ai > 0) { sum += ai; ++cnt; }
  }
  if (cnt > 0) return sum / cnt;
  return constI;
}

// 积分 ∫ V·|I| dt（焦耳）
double integrateEnergy(const std::vector<Point>& pts, size_t a, size_t b, bool columnHasCurrent, double constI) {
  double sum = 0.0;
  for (size_t k = a + 1; k < b; ++k) {
    const double dt = pts[k].t - pts[k - 1].t;
    if (dt <= 0) continue;
    const double i0 = columnHasCurrent ? std::fabs(pts[k - 1].i) : constI;
    const double i1 = columnHasCurrent ? std::fabs(pts[k].i) : constI;
    const double v0 = pts[k - 1].v, v1 = pts[k].v;
    sum += 0.5 * (v0 * i0 + v1 * i1) * dt;
  }
  return sum;
}

// IR drop：放电段首点相对放电前电压的跌落。preV 取充电段末点（或放电段首点之前的那一点）。
double irDropOf(const std::vector<Point>& pts, const Run& charge, const Run& discharge) {
  double preV = pts[discharge.begin].v;
  if (charge.end > charge.begin) {
    preV = pts[charge.end - 1].v;
  } else if (discharge.begin > 0) {
    preV = pts[discharge.begin - 1].v;
  }
  return std::max(0.0, preV - pts[discharge.begin].v);
}

struct Pair {
  Run charge;
  Run discharge;
};

// 把充放电段按出现顺序配成对（充 → 放）。放 → 充 的段对交换为（充, 放）并置 swapped=true；
// 孤立的放电段（前面没有充电）会配一个空的 charge，调用方按"缺充电段"处理。
struct PairList {
  std::vector<Pair> pairs;
  bool swappedAny = false;
};

PairList pairRuns(const std::vector<Run>& runs) {
  PairList out;
  int i = 0;
  const int n = static_cast<int>(runs.size());
  while (i < n) {
    const Run& a = runs[i];
    if (a.dir > 0) {
      if (i + 1 < n && runs[i + 1].dir < 0) {
        out.pairs.push_back({a, runs[i + 1]});
        i += 2;
      } else {
        // 末尾孤立充电段：没有放电
        ++i;
      }
    } else {
      if (i + 1 < n && runs[i + 1].dir > 0) {
        out.pairs.push_back({runs[i + 1], a});
        out.swappedAny = true;
        i += 2;
      } else {
        // 孤立放电段
        Run empty{1, a.begin, a.begin};
        out.pairs.push_back({empty, a});
        ++i;
      }
    }
  }
  return out;
}

struct CycleOut {
  GcdCycleResult r;
  double eIntegral = 0.0;   // Wh/kg（积分法，放电段）
  double eCharge = 0.0;     // Wh/kg（积分法，充电段）
  bool valid = false;
};

// 单圈：输入一圈的原始点，按充放电段输出结果。
CycleOut computeCycle(const std::vector<Point>& work, int cycleNo, const CalcOptions& opt,
                      double massKg, std::vector<std::string>& warnings) {
  CycleOut out;
  out.r.index = cycleNo;

  bool hasCurrent = false;
  double ipk = 0.0, negSum = 0.0, posSum = 0.0;
  for (const auto& p : work) {
    ipk = std::max(ipk, std::fabs(p.i));
    if (p.i > 0) posSum += p.i; else negSum -= p.i;
  }
  if (posSum > 0 && negSum > 0) hasCurrent = true;
  else if (ipk > 0) warnings.push_back("第 " + std::to_string(cycleNo) + " 圈电流没有正负切换，改用电压趋势判断充放电");

  const std::vector<int> dir = directions(work, hasCurrent, ipk);
  // 有可靠电流列时 2 个同向点即可成段（小样本/稀疏数据常见）；电压趋势噪声大，至少 3 点
  std::vector<Run> runs = runsOf(dir, hasCurrent ? 2 : 3);
  if (runs.empty()) {
    warnings.push_back("第 " + std::to_string(cycleNo) + " 圈没有识别出充放电段");
    return out;
  }

  // 电压趋势分段时，把相邻段边界校正到电压峰（谷）点。
  if (!hasCurrent && runs.size() >= 2) {
    const size_t w = 5;
    for (size_t i = 0; i + 1 < runs.size(); ++i) {
      Run& a = runs[i];
      Run& b = runs[i + 1];
      if (a.end != b.begin) continue;
      const size_t bnd = b.begin;
      const size_t lo = (bnd > w + 1) ? bnd - w - 1 : a.begin;
      const size_t hi = std::min(work.size() - 1, bnd + w);
      size_t best = bnd;
      double bestV = work[best].v;
      for (size_t k = lo; k <= hi; ++k) {
        if ((a.dir > 0 && work[k].v > bestV) || (a.dir < 0 && work[k].v < bestV)) {
          bestV = work[k].v;
          best = k;
        }
      }
      if (best + 1 > a.begin && best + 1 <= b.end) {
        a.end = best + 1;
        b.begin = best + 1;
      }
    }
  }

  // 配对
  std::vector<Pair> pairs;
  std::vector<Run> pending;
  for (size_t i = 0; i < runs.size();) {
    if (runs[i].dir > 0 && i + 1 < runs.size() && runs[i + 1].dir < 0) {
      pairs.push_back({runs[i], runs[i + 1]});
      i += 2;
    } else if (runs[i].dir < 0 && i + 1 < runs.size() && runs[i + 1].dir > 0) {
      // 放 → 充（先放后充）：重排为先充后放并提示
      pairs.push_back({runs[i + 1], runs[i]});
      warnings.push_back("第 " + std::to_string(cycleNo) + " 圈出现放电在前的段，已按先充后放重排");
      i += 2;
    } else if (runs[i].dir > 0) {
      pending.push_back(runs[i]);
      ++i;
    } else {
      // 孤立放电段：若前面有孤立充电段（非连续）就配对，否则把放电前部分当充电
      Run c{1, 0, 0};
      if (!pending.empty()) {
        c = pending.back();
        pending.pop_back();
      } else if (runs[i].begin > 0) {
        c.begin = 0; c.end = runs[i].begin;
      }
      pairs.push_back({c, runs[i]});
      ++i;
    }
  }
  if (pairs.empty()) {
    warnings.push_back("第 " + std::to_string(cycleNo) + " 圈没有可用的充放电对");
    return out;
  }
  if (runs.size() >= 2 && pairs.size() > 1)
    warnings.push_back("第 " + std::to_string(cycleNo) + " 圈含多组充放电段，取最后一组");
  if (runs.size() != pairs.size() * 2 && pairs.size() == 1 && pairs[0].charge.end == 0)
    warnings.push_back("第 " + std::to_string(cycleNo) + " 圈未识别到充电段，效率按缺失处理");

  const Run cr = pairs.back().charge;
  const Run dr = pairs.back().discharge;

  const double constI = std::fabs(opt.currentMa) * 1e-3;
  const double iDischarge = meanCurrent(work, dr.begin, dr.end, hasCurrent, constI);
  if (iDischarge <= 0) {
    warnings.push_back("第 " + std::to_string(cycleNo) + " 圈放电电流为 0，跳过");
    return out;
  }

  out.r.pointsCharge = static_cast<int>(cr.end - cr.begin);
  out.r.pointsDischarge = static_cast<int>(dr.end - dr.begin);
  out.r.tCharge = (cr.end > cr.begin) ? (work[cr.end - 1].t - work[cr.begin].t) : 0.0;
  // 放电时长从第一个放电采样点起算；ΔV 也取同一段（见下），保证 C = I·Δt/ΔV 分子分母同区间
  out.r.tDischarge = work[dr.end - 1].t - work[dr.begin].t;
  if (out.r.tDischarge <= 0) {
    warnings.push_back("第 " + std::to_string(cycleNo) + " 圈放电时长为 0，跳过");
    return out;
  }

  // 库伦效率：有容量列按容量比，否则按时间比
  if (cr.end > cr.begin && cr.end <= work.size()) {
    double qc = work[cr.end - 1].q - work[cr.begin].q;
    double qd = std::fabs(work[dr.end - 1].q - work[dr.begin].q);
    if (qc > 0 && qd > 0) {
      out.r.chargeIn = qc;
      out.r.chargeOut = qd;
      out.r.etaCoulomb = qd / qc;
    }
  }
  if (out.r.etaCoulomb == 0.0) {
    if (out.r.tCharge > 0) out.r.etaCoulomb = out.r.tDischarge / out.r.tCharge;
    else warnings.push_back("第 " + std::to_string(cycleNo) + " 圈充电时长为 0，无法计算库伦效率");
  }

  // IR drop
  out.r.irDrop = irDropOf(work, cr, dr);
  if (out.r.irDrop == 0)
    warnings.push_back("第 " + std::to_string(cycleNo) + " 圈未观察到 IR drop（理想数据或采样未覆盖起始跌落）");

  // 放电段电压范围
  double vmax = work[dr.begin].v, vmin = work[dr.begin].v;
  for (size_t k = dr.begin; k < dr.end; ++k) {
    vmax = std::max(vmax, work[k].v);
    vmin = std::min(vmin, work[k].v);
  }
  const double vspan = vmax - vmin;
  double dV = vspan;
  if (opt.deltaVMode == DeltaVMode::ExcludeIrDrop) {
    // 放电段首点已是跌落之后的电压：ΔV = 放电段电压范围
    dV = vspan;
  } else if (opt.deltaVMode == DeltaVMode::NoIrDrop) {
    // 不扣 IR drop：把起始跌落加回，用放电前最高点 − 放电终点
    dV = vspan + out.r.irDrop;
  } else {
    dV = 0.5 * vspan;
  }
  out.r.deltaV = dV;

  // 电容：C_cell = I·Δt/ΔV；F/g = C_cell / m(g)；massKg 以 kg 计 → ×1e-3
  const double factor = capacitanceFactor(opt);
  double capCell = 0.0;  // F/g，按 C_cell/m（单电极或总质量，F/g）
  if (opt.gcdMethod == GcdMethod::SlopeHalfWindow) {
    // 取 V_max → ½·V_max 段，线性拟合 dV/dt
    const double vStart = vmax;
    const double halfV = vmin + 0.5 * (vStart - vmin);    std::vector<double> tx, vy;
    for (size_t k = dr.begin; k < dr.end; ++k) {
      if (work[k].v <= halfV) break;
      tx.push_back(work[k].t);
      vy.push_back(work[k].v);
    }
    const double slope = fitSlope(tx, vy);
    if (std::isfinite(slope) && std::fabs(slope) > 1e-30) {
      capCell = iDischarge / (massKg * std::fabs(slope)) * 1e-3;
      out.r.capacitance = capCell * factor;
    } else {
      warnings.push_back("第 " + std::to_string(cycleNo) + " 圈斜率法拟合失败，改用全程平均");
      capCell = dV > 0 ? iDischarge * out.r.tDischarge / (massKg * dV) * 1e-3 : 0.0;
      out.r.capacitance = capCell * factor;
    }
  } else {
    capCell = dV > 0 ? iDischarge * out.r.tDischarge / (massKg * dV) * 1e-3 : 0.0;
    out.r.capacitance = capCell * factor;
  }
  if (dV <= 0) warnings.push_back("第 " + std::to_string(cycleNo) + " 圈放电段电压降为 0，无法计算比电容");
  // C_total：C_cell / m_total。两电极时 m_total = 2·m_e（单电极质量输入）或直接 m_total（总质量输入）。
  // 统一为 C_total = C_cell/m_total(kg) × 1e-3 = C_e / 4（两电极）；三电极 = C_cell/m_e = C_e。
  out.r.capacitanceTotal = opt.system == ElectrodeSystem::TwoElectrode ? out.r.capacitance / 4.0 : out.r.capacitance;

  // 能量积分：J → Wh/kg = J / 3600 / m(kg)
  const double eDisJ = integrateEnergy(work, dr.begin, dr.end, hasCurrent, constI);
  const double eChJ = integrateEnergy(work, cr.begin, cr.end, hasCurrent, constI);
  out.eIntegral = eDisJ / 3600.0 / massKg;
  out.eCharge = eChJ / 3600.0 / massKg;
  out.r.energyIntegral = out.eIntegral;
  out.r.energyCharge = out.eCharge;
  if (out.eCharge > 0) out.r.etaEnergy = out.eIntegral / out.eCharge;

  const double eHalf = 0.5 * out.r.capacitance * dV * dV / 3.6;  // Wh/kg（C 为 F/g）
  if (opt.energyMode == EnergyMode::HalfCSquared) {
    out.r.energy = eHalf;
    if (eHalf > 0 && out.eIntegral > 0) {
      const double rel = std::fabs(eHalf - out.eIntegral) / out.eIntegral;
      out.r.halfCsqDeviation = (eHalf - out.eIntegral) / out.eIntegral;
      if (rel > 0.02)
        warnings.push_back("第 " + std::to_string(cycleNo) + " 圈 ½·C·ΔV² 与积分法相差 " +
                           num(rel * 100.0) + "%，曲线非线性，建议改用积分法");
    }
  } else {
    out.r.energy = out.eIntegral;
  }
  if (out.r.energy < 0) out.r.energy = 0.0;
  out.r.power = out.r.tDischarge > 0 ? out.r.energy / (out.r.tDischarge / 3600.0) : 0.0;

  if (opt.system == ElectrodeSystem::TwoElectrode && vmin < -1e-9)
    warnings.push_back("两电极对称器件应在 0 → V_max 窗口内计算，当前数据含负电压，请确认");

  out.valid = true;
  return out;
}

}  // namespace

double capacitanceFactor(const CalcOptions& opt) {
  if (opt.system == ElectrodeSystem::ThreeElectrode) return 1.0;
  return opt.massBasis == MassBasis::SingleElectrodeMass ? 2.0 : 4.0;
}

GcdResult analyzeGcd(const GcdSeries& s, const CalcOptions& optIn) {
  GcdResult res;
  res.used = optIn;
  const size_t n = std::min({s.t.size(), s.v.size()});
  if (n == 0) { res.errors.push_back("没有数据点"); return res; }
  if (!(optIn.massMg > 0)) res.errors.push_back("质量必须大于 0");
  if (!s.hasCurrent() && !(std::fabs(optIn.currentMa) > 0)) res.errors.push_back("缺少电流：请提供电流列或恒定电流");
  if (!res.errors.empty()) return res;

  std::vector<Point> pts;
  pts.reserve(n);
  int dropped = 0;
  for (size_t k = 0; k < n; ++k) {
    Point p;
    p.t = s.t[k]; p.v = s.v[k];
    p.i = s.hasCurrent() && k < s.i.size() ? s.i[k] : 0.0;
    p.q = s.hasCharge() && k < s.q.size() ? s.q[k] : 0.0;
    p.cycle = s.hasCycle() && k < s.cycle.size() ? s.cycle[k] : 0;
    if (!std::isfinite(p.t) || !std::isfinite(p.v)) { ++dropped; continue; }
    pts.push_back(p);
  }
  res.droppedPoints = dropped;
  if (pts.size() < 3) { res.errors.push_back("有效数据点不足（少于 3 个）"); return res; }
  if (!s.hasCycle() && pts.size() < 50) res.warnings.push_back("GCD 数据点少于 50，结果可能不稳定");

  bool timeReordered = false;
  for (size_t k = 1; k < pts.size(); ++k)
    if (pts[k].t < pts[k - 1].t) { timeReordered = true; break; }
  std::stable_sort(pts.begin(), pts.end(), [](const Point& a, const Point& b) { return a.t < b.t; });
  if (timeReordered) res.warnings.push_back("时间列乱序，已按时间升序重排后再计算");

  // 输入质量按口径解释：两电极 + 总质量 → m_e = m_total/2，分母用 m_total 时先用总质量换算
  const double massKg = optIn.massMg * 1e-3 * 1e-3;  // 用户填的质量（mg→kg），即 massBasis 所指的质量

  // 分圈：有圈号列按圈；否则按充放电段自动切圈
  struct Group { std::vector<Point> pts; int cycle; };
  std::vector<Group> groups;
  if (s.hasCycle()) {
    std::vector<Point> cur;
    int curCycle = pts[0].cycle;
    for (const auto& p : pts) {
      if (p.cycle != curCycle && !cur.empty()) { groups.push_back({cur, curCycle}); cur.clear(); curCycle = p.cycle; }
      cur.push_back(p);
    }
    if (!cur.empty()) groups.push_back({cur, curCycle});
  } else {
    std::vector<Point> work = pts;
    bool hasCurrent = s.hasCurrent();
    if (hasCurrent) {
      bool anyNeg = false, anyPos = false;
      for (const auto& p : work) { if (p.i < 0) anyNeg = true; if (p.i > 0) anyPos = true; }
      if (!(anyNeg && anyPos)) { hasCurrent = false; res.warnings.push_back("电流列没有正负切换，改用电压趋势判断充放电"); }
    }
    double ipk = 0.0;
    for (const auto& p : work) ipk = std::max(ipk, std::fabs(p.i));
    const std::vector<int> dir = directions(work, hasCurrent, ipk);
    std::vector<Run> runs = runsOf(dir, hasCurrent ? 2 : 3);
    // 电压趋势分段时，把相邻段边界校正到电压峰（谷）点
    if (!hasCurrent && runs.size() >= 2) {
      const size_t w = 5;
      for (size_t i = 0; i + 1 < runs.size(); ++i) {
        Run& a = runs[i];
        Run& b = runs[i + 1];
        if (a.end != b.begin) continue;
        const size_t bnd = b.begin;
        const size_t lo = (bnd > w + 1) ? bnd - w - 1 : a.begin;
        const size_t hi = std::min(work.size() - 1, bnd + w);
        size_t best = bnd;
        double bestV = work[best].v;
        for (size_t k = lo; k <= hi; ++k) {
          if ((a.dir > 0 && work[k].v > bestV) || (a.dir < 0 && work[k].v < bestV)) { bestV = work[k].v; best = k; }
        }
        if (best + 1 > a.begin && best + 1 <= b.end) { a.end = best + 1; b.begin = best + 1; }
      }
    }
    const PairList pl = pairRuns(runs);
    if (pl.swappedAny) res.warnings.push_back("检测到放电在前的段，已按先充后放重排");
    int cycleNo = 0;
    for (const auto& pr : pl.pairs) {
      ++cycleNo;
      // 按"先充后放"拼接本圈的点，兼容放→充重排后的非连续区间
      std::vector<Point> grp;
      grp.reserve((pr.charge.end - pr.charge.begin) + (pr.discharge.end - pr.discharge.begin));
      for (size_t k = pr.charge.begin; k < pr.charge.end; ++k) grp.push_back(work[k]);
      for (size_t k = pr.discharge.begin; k < pr.discharge.end; ++k) grp.push_back(work[k]);
      if (!grp.empty()) groups.push_back({grp, cycleNo});
    }
    if (groups.empty()) { res.errors.push_back("没有识别出充放电段"); return res; }
    if (groups.size() > 1) res.warnings.push_back("未提供循环号列，按充放电峰谷自动识别为 " + std::to_string(groups.size()) + " 圈");
  }

  std::vector<CycleOut> outs;
  for (auto& g : groups) {
    const int cycleNo = s.hasCycle() ? std::max(1, g.cycle) : g.cycle;
    CycleOut co = computeCycle(g.pts, cycleNo, optIn, massKg, res.warnings);
    if (co.valid) outs.push_back(co);
  }

  for (const auto& co : outs) res.cycles.push_back(co.r);
  if (outs.empty()) { res.errors.push_back("没有可用的充放电循环"); return res; }

  // 选主结果
  int pick = static_cast<int>(outs.size()) - 1;
  if (optIn.cycleMode == CycleMode::All) {
    pick = static_cast<int>(outs.size()) - 1;
    res.selectedIndex = 0;
  } else if (optIn.cycleMode == CycleMode::Specified) {
    pick = -1;
    for (size_t k = 0; k < outs.size(); ++k)
      if (outs[k].r.index == optIn.cycleIndex) { pick = static_cast<int>(k); break; }
    if (pick < 0) {
      pick = static_cast<int>(outs.size()) - 1;
      res.warnings.push_back("指定圈号 " + std::to_string(optIn.cycleIndex) + " 不存在，已取末圈");
    }
    res.selectedIndex = outs[pick].r.index;
  } else {
    res.selectedIndex = outs[pick].r.index;
  }

  res.main = outs[pick].r;

  // 采样过稀：相邻点间隔 > 放电时长 2%
  {
    double maxGap = 0.0;
    for (const auto& g : groups)
      for (size_t k = 1; k < g.pts.size(); ++k)
        maxGap = std::max(maxGap, g.pts[k].t - g.pts[k - 1].t);
    if (res.main.tDischarge > 0 && maxGap > 0.02 * res.main.tDischarge)
      res.warnings.push_back("采样较稀（相邻点间隔超过放电时长的 2%），IR drop 估计误差较大");
  }
  if (optIn.basis == Basis::DeviceLevel)
    res.warnings.push_back("当前按 material-level（单电极活性物质）归一化；器件级通常再除以 3~4，工具不自动换算");

  res.ok = true;
  return res;
}

CvResult analyzeCv(const CvSeries& s, const CalcOptions& optIn) {
  CvResult res;
  res.used = optIn;
  const size_t n = std::min({s.v.size(), s.i.size()});
  if (n == 0) { res.errors.push_back("没有数据点"); return res; }
  if (!(optIn.massMg > 0)) res.errors.push_back("质量必须大于 0");
  if (!(optIn.scanRateMvS > 0)) res.errors.push_back("扫描速率必须大于 0");
  if (!res.errors.empty()) return res;

  std::vector<Point> pts;
  pts.reserve(n);
  int dropped = 0;
  for (size_t k = 0; k < n; ++k) {
    Point p;
    p.v = s.v[k]; p.i = s.i[k];
    p.t = s.t.size() == n ? s.t[k] : static_cast<double>(k);
    if (!std::isfinite(p.v) || !std::isfinite(p.i)) { ++dropped; continue; }
    pts.push_back(p);
  }
  res.droppedPoints = dropped;
  if (pts.size() < 3) { res.errors.push_back("有效数据点不足（少于 3 个）"); return res; }

  double vmax = pts[0].v, vmin = pts[0].v;
  for (const auto& p : pts) { vmax = std::max(vmax, p.v); vmin = std::min(vmin, p.v); }
  const double dV = vmax - vmin;
  if (!(dV > 0)) { res.errors.push_back("电压窗口为 0"); return res; }
  res.deltaV = dV;

  double integral = 0.0;
  for (size_t k = 1; k < pts.size(); ++k) {
    const double dv = std::fabs(pts[k].v - pts[k - 1].v);
    integral += 0.5 * (std::fabs(pts[k].i) + std::fabs(pts[k - 1].i)) * dv;
  }
  res.integral = integral;
  const double massKg = optIn.massMg * 1e-3 * 1e-3;
  const double vVs = optIn.scanRateMvS * 1e-3;
  res.scanRateVs = vVs;
  const double factor = capacitanceFactor(optIn);
  res.capacitance = integral / (2.0 * massKg * vVs * dV) * 1e-3 * factor;
  res.capacitanceTotal = optIn.system == ElectrodeSystem::TwoElectrode ? res.capacitance / 4.0 : res.capacitance;

  if (pts.size() < 200) res.warnings.push_back("CV 数据点少于 200，积分误差可能较大");
  res.warnings.push_back("CV 比电容按 ∫|I|dV / (2·m·v·ΔV) 计算，与 GCD 结果不混用");
  res.ok = true;
  return res;
}

}  // namespace eds
