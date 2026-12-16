# 参考文献与核对记录（docs/references.md）

> 用途：工具内所有计算口径的出处。每条给出 DOI、期刊信息、核对日期与核对方式。
> 核对日期：2026-12-16。核对方式：Crossref API 查元数据；全文/摘要来自开放获取版本或出版商摘要页（见各条"核对范围"）。

## 1. 核心文献（三篇）

### 1.1 Stoller & Ruoff, 2010
- **题名**：Best practice methods for determining an electrode material's performance for ultracapacitors
- **期刊**：Energy & Environmental Science, 2010, 3, 1294
- **DOI**：10.1039/c0ee00074d（元数据经 Crossref 核对）
- **开放全文**：arXiv:1005.0805（v2，已读原文）
- **核对范围**：全文。以下引用句来自 arXiv 版本。

关键段落（原文引文）：

1. 比电容（两电极池换算到单电极）：
   > "Csp (F/g) = 4 * C / m … where C is the measured capacitance for the two-electrode cell and m is the total mass of the active material in both electrodes."
2. 恒流放电求电容：
   > "C = I / (dV/dt)" —— 由恒流放电曲线的斜率求 C。
   > 取自放电段 Vmax 到 ½Vmax 两点：dV/dt = (Vmax − ½Vmax)/(T2 − T1)；理由是 "Most ultracapacitors will be operated in the range of Vmax to approximately ½ Vmax"。
3. 两电极与三电极的差别：
   > "the three-electrode cell yields values approximately double those of the two electrode cell"
4. 内阻：放电曲线起始段的电压跌落来自内阻（"the initial portion of a discharge curve exhibits an IR drop due to internal resistance"），ESR = ΔV/ΔI。
5. 测试建议：两电极测试池容量 ≥ 0.25 F；活性物质约 10 mg 以上；极片厚度 > 15 µm；充放电时间 5–60 s；CV 扫速 ≥ 20–40 mV/s；能量/功率密度应在完整器件上下文报告。

> 口径提示：Stoller & Ruoff 的 4× 是按"两电极总质量 m"定义的；与 Zhang & Pan 按"单电极质量 m"的 4× 写法不同，引用时须说明质量口径，否则会重复乘 4。

### 1.2 Laheäär, Przygocki, Abbas & Béguin, 2015
- **题名**：Appropriate methods for evaluating the efficiency and capacitive behavior of different types of supercapacitors
- **期刊**：Electrochemistry Communications, 2015, 60, 21–25
- **DOI**：10.1016/j.elecom.2015.07.022（元数据经 Crossref 核对）
- **核对范围**：出版商摘要页可读（Highlights 与 Abstract）；全文在付费墙后，未能取得原文全篇。
- **引用纠错**：此前把本文记作 "Electrochem. Commun. 17 (2012) 63" 是错的；Electrochem. Commun. 17 (2012) 63–66 是另一篇（石墨烯/贵金属纳米结构方向）。本工具口径以本文（2015, 60, 21–25）为准。

关键段落（摘要/Highlights）：

1. 效率须用能量比而非库伦比：
   > "Efficiency is evaluated from energy ratio instead of coulombic ratio"
   > "Non-ideal capacitive behavior is accurately estimated from energy density"
   > "Calculation methods must be adapted accordingly to the charge storage mechanisms"
2. 摘要结论：库伦效率 90% 的氧化还原型超电容实际能量效率约 50%；即使典型 EDLC，能量效率也比库伦效率低 5–10%。
3. 定义：循环效率 = "ratio of energy delivered by a capacitor to the energy supplied to it during a specified cycle"；理想 EDLC 时能量效率等于库伦效率（放电/充电时间比）。引言指出：对非线性曲线，用时间比估计效率会高估。
4. 计算式（Calculation 节片段）：C_GC/GD = I·Δt/ΔU，"ΔU is the change in cell potential (V) corrected from the ohmic drop"；单电极比电容 C_el,GD = 2 C_GD / m_el（m_el 为两电极总质量）。
5. 结论句："whatever the type of capacitor storage mechanism, data recovered from integration provides the most reliable set of capacitor characteristics."

> 本工具据此：GCD 比电容 ΔV 取放电段扣 IR drop；能量密度按放电曲线积分；同时输出库伦效率与能量效率，并提示非线性体系两者不等。

### 1.3 Mathis, Kurra, Wang, Pinto, Simon & Gogotsi, 2019
- **题名**：Energy Storage Data Reporting in Perspective—Guidelines for Interpreting the Performance of Electrochemical Energy Storage Systems
- **期刊**：Advanced Energy Materials, 2019, 9, 1902007
- **DOI**：10.1002/aenm.201902007（元数据经 Crossref 核对）
- **核对范围**：OSTI 作者稿（OCR 质量一般，公式与句子可读）。已读。
- **相关补充**：Zhang & Pan, Supercapacitors Performance Evaluation, Adv. Energy Mater. 2015, 5, 1401401, DOI 10.1002/aenm.201401401（eScholarship 全文已读）；Gogotsi & Simon, Science 2011, 334, 917–918, DOI 10.1126/science.1213003（仅摘要与检索片段，全文付费墙）。

关键要点：

1. 电池型材料不应报告比电容（F/g），应报告容量（C/g 或 mAh/g）；电容/赝电容材料沿放电（或充电）电位窗积分求 C。
2. 非理想曲线不能用 dV/dt 斜率法；同时报告库伦效率（充放电电量比）与能量效率（输出/输入能量）。
3. 两电极对称器件只应在 0 → 最大正电压窗口内工作，不应跨 0 V 计算能量密度。
4. Ragone 比较：商业器件活性炭仅约总重 1/3，材料级数值需除以 3–4 才接近器件级；实验极片比商业薄约 10 倍；Ragone 图必须注明 material-level 还是 device-level。
5. Zhang & Pan 2015 补充：能量对非线性体系（如赝电容/混合）必须用 E = ∫V·I dt / (3600·Π) 积分，线性 EDLC 才可用 E = ½C_T V²/(3600·Π)；P_max = V0²/(4ΠR_ES)；τ = R_ES·C_T；推荐同时报告 C_T、C_S 与 Π（质量口径）。

## 2. 各公式与出处对应表

| 工具内公式/选项 | 采用的文献 | 说明 |
| --- | --- | --- |
| GCD 比电容 `C = I·Δt/(m·ΔV)`，ΔV 扣 IR drop | Laheäär 2015；Zhang & Pan 2015 Eq.(6)；Stoller & Ruoff 2010 Eq.(2) | 恒流放电段，ΔV 为放电段实际压降 |
| 两电极/三电极换算（×2 或 ×4） | Stoller & Ruoff 2010；Zhang & Pan 2015 Eq.(10)–(13) | 按质量口径选择，报告里注明 |
| CV 比电容 `C = ∫|I|dV/(2·m·v·ΔV)` | Zhang & Pan 2015 Eq.(3) | 单独标注，不与 GCD 混用 |
| 能量密度 `E = ∫V·I dt/(3.6m)`（放电段） | Zhang & Pan 2015 Eq.(30)(31)；Laheäär 2015；Mathis 2019 | 非线性体系必须积分；线性 EDLC 可用 ½CV² |
| 功率密度 `P = E/Δt` | Laheäär 2015；Zhang & Pan 2015 | 单位 W/kg |
| 库伦效率 `η = t_放电/t_充电`（或容量比） | Laheäär 2015；Mathis 2019 | 非理想体系不等同能量效率 |
| 能量效率 `EE = E_放电/E_充电` | Laheäär 2015；Mathis 2019 | 本工具同时输出 |
| IR drop | Stoller & Ruoff 2010；Zhang & Pan 2015 | 放电起始跌落；采样过稀标误差 |
| 器件级换算系数（÷3~4） | Mathis 2019 | 报告提示用，不自动修改数值 |

## 3. 待后续核对
- Gogotsi & Simon 2011 全文（Science 付费墙；HAL 版本被反爬拦截）——目前只引摘要与检索片段，正文中标注"仅摘要"。
- Laheäär 2015 全文（ScienceDirect 付费墙）——目前引摘要/Highlights 与检索片段。
