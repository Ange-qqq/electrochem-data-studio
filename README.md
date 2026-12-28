# 电化学数据工作台 · Electrochemistry Data Studio

本地运行的 C++17 工具：把电化学 **GCD（恒流充放电）/ CV（循环伏安）** 导出的文本数据自动识别、计算，并导出可直接写进论文的**结果、曲线与方法学说明**（中英双语）。数据只在本机处理，不联网、不上传。

![GCD 结果页（中文）](docs/screenshots/screenshot-gcd-zh.png)

![CV 结果页（英文）](docs/screenshots/screenshot-cv-en.png)

> 截图使用的是 `examples/` 里的**模拟数据**，不是实验数据。

## 快速开始

环境：Windows 10/11 x64，现代浏览器（Edge / Chrome / Firefox）。服务端依赖 Winsock2，其它系统需自行移植。

### 方式一：发布包（无需编译）

1. 拿到发布包 `electrochem-data-studio-0.1.0-win64.zip`（由 `scripts/package.ps1` 生成到 `out/`，或从 Gitee / GitHub 的「发行版（Release）」下载）。
2. 解压，双击 `start.bat`，浏览器会自动打开 <http://127.0.0.1:8765/>。
3. 上传 `examples\gcd_demo.csv`，点「开始计算」。

发布包里的 `eds.exe` 已静态链接 C++ 运行库，不依赖 MSYS2。

### 方式二：从源码构建（MSYS2 ucrt64）

```powershell
# 安装工具链（在 MSYS2 终端里执行一次）
pacman -S mingw-w64-ucrt-x86_64-toolchain mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja

# 让脚本找到工具链（例如 D:\MSYS2），然后：
setx MSYS2_ROOT "D:\MSYS2"
scripts\build.bat
start.bat
```

手动构建命令：

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
build\eds_tests.exe
build\eds.exe serve --port 8765 --web web
```

- 不自动开浏览器：设置环境变量 `EDS_NO_BROWSER=1`，或直接运行 `eds.exe serve`。
- 端口被占用时：`start.bat 8766` 或 `build\eds.exe serve --port 8766 --web web`。
- 开发环境（已验证）：MSYS2 ucrt64、GCC 16.2.0、CMake + Ninja；CMake ≥ 3.20，C++17，无第三方库。

## 使用流程

1. **上传**：点击或拖拽文件；支持 `.csv / .tsv / .txt / .dat`，单文件 ≤ 20 MB，数据行 ≤ 1,000,000；批量一次最多 50 个文件。
2. **识别**：自动判断编码（UTF-8 / GBK / GB18030 / UTF-16）、分隔符（逗号 / 制表符 / 分号 / 空白）、注释行、参数行（如 `mass = 2.0 mg`）、表头；给出测试类型、样品名、质量、电流或扫速、列角色与单位，以及识别依据。列映射和单位可在页面上改。
3. **补参数**：「需要你填」只显示缺失项（质量、电流、扫速、列角色、测试类型、指定圈号）。缺项或非法输入时「开始计算」保持禁用。
4. **结果**：指标卡、GCD 的 V–t / I–t 曲线或 CV 的 I–V / V–t 曲线（原生 SVG，离线可用）、逐圈明细表、**口径面板**（改任一项立即按新口径重算）、**方法学说明**（可一键复制）。
5. **导出**：自包含 HTML 报告（离线可开、可打印成 PDF）、CSV、批量 ZIP（每个文件 `REPORT.html` + `result.csv`，根目录 `summary.csv`）。
6. **中英切换**：右上角 EN / 中文；界面、曲线标题、方法学与导出报告文案都切换，选择保存在浏览器本地。

支持的测试类型：GCD、CV 可计算；EIS（交流阻抗）只识别并提示「第一版不支持计算」。电池型材料请报告容量（C/g 或 mAh/g）而不是 F/g，方法学说明中固定带这句话。

## 计算口径（8 项）

默认值即规范口径；非默认选项会在页面、方法学与报告中单独标注具体取值。

| # | 口径 | 页面名称（选项 key） | 默认 | 可选值 |
| --- | --- | --- | --- | --- |
| 1 | 体系 | 电极体系（`system`） | 三电极（`three-electrode`） | 三电极 / 两电极对称器件（`two-electrode`） |
| 2 | 质量口径 | 质量口径（`massBasis`） | 单电极活性物质质量（`single-electrode`） | 单电极 / 两电极总质量（`total-mass`） |
| 3 | ΔV 取法 | 电压窗口 ΔV（`deltaV`） | 扣 IR drop 的放电段压降（`exclude-ir-drop`） | 扣 IR drop / 首尾点不扣（`no-ir-drop`）/ V_max→½V_max（`half-window`） |
| 4 | GCD 电容算法 | GCD 电容算法（`gcdMethod`） | 全程平均（`full-average`） | 全程平均 / 放电斜率（`slope-half-window`） |
| 5 | 效率 | 效率显示（`efficiency`） | 库伦与能量都显示（`both`） | 库伦（`coulomb`）/ 能量（`energy`）/ 两者 |
| 6 | 能量算法 | 能量算法（`energy`） | 放电段积分（`integral`） | 积分 / ½·C·ΔV²（`half-c-dv2`） |
| 7 | 多圈处理 | 多圈处理（`cycleMode`） | 末圈（`last`） | 末圈 / 指定圈号（`specified` + `cycleIndex`）/ 全部圈（`all`） |
| 8 | 归一化基准 | 归一化基准（`basis`） | 材料级（`material`） | 材料级（material-level）/ 器件级（`device`，device-level） |

公式要点（完整推导与出处见 `docs/references.md` 与方法学文本）：

- **GCD**：`C_cell = I·Δt / ΔV`；三电极 `C_e = C_cell / m_e`；两电极单电极质量 `C_e = 2·C_cell / m_e`、总质量 `C_e = 4·C_cell / m_total`；`C_total = C_e / 4`（两电极）。
- `ΔV` 默认取放电段电压范围（首点已扣 IR drop），即 `V_max(扣 IR) − V_min`；`IR drop = 放电首个采样点前电压 − 放电首点电压`。
- 库伦效率 `η_c = Q_d / Q_c`（无容量列用 `Δt_d / Δt_c`）；能量效率 `η_E = E_d / E_c`。
- 能量 `E = ∫V·I dt / (3600·m)`（Wh/kg），功率 `P = E / (t_放电 / 3600)`（W/kg）。
- **CV**：`C = ∫|I|dV / (2·m·v·ΔV)`（F/g），电流取绝对值，ΔV 为扫描电压窗口。
- 质量以 kg 参与计算，单位换算集中在 `src/core/units.cpp`。
- 两电极器件级 ÷3–4 只作提示，不改数值。

参考文献：Stoller & Ruoff, *Energy Environ. Sci.* 2010, 3, 1294；Zhang & Pan, *Adv. Energy Mater.* 2015, 5, 1401401；Laheäär et al., *Electrochem. Commun.* 2015, 60, 21；Mathis et al., *Adv. Energy Mater.* 2019, 9, 1902007。详见 `docs/references.md`。

## HTTP 接口（仅监听 127.0.0.1）

| 方法 | 路径 | 用途 |
| --- | --- | --- |
| POST | `/api/parse` | 解析与识别，返回列、参数、缺失项、识别提示 |
| POST | `/api/analyze` | 计算，返回指标、曲线序列、方法学文本（中英）、非默认口径汇总 |
| POST | `/api/report` | 生成自包含 HTML 或 CSV 报告（`format=html\|csv`） |
| POST | `/api/batch` | 批量计算并打包 ZIP（`files[]`，≤ 50 个） |
| GET | `/` 及静态文件 | 前端页面（`web/`） |

请求体用 JSON，文件内容用 `content`（文本）或 `contentBase64`（base64）；错误响应为 `{ "ok": false, "error": { "code", "zh", "en" } }`，中英双语。完整字段见 `docs/scope.md` 和 `include/eds/api.hpp`（或直接看 `web/app.js` 的 `buildAnalyzeRequest`）。

## 导出内容

- **HTML 报告**：单文件、内联 CSS 与 SVG，无外链、无脚本；包含测试信息、口径表、指标、曲线、逐圈表、方法学说明与警告；随当前界面语言输出中文或英文；浏览器打印即可存为 PDF。
- **CSV**：UTF-8 带 BOM、CRLF，表头带单位；GCD 与 CV 列结构不同；批量里每文件一份 `result.csv`。
- **批量 ZIP**：`NN_<文件名>/REPORT.html`、`NN_<文件名>/result.csv`，根目录 `summary.csv` 列出每个文件成功/失败与关键数值（失败的不会中断其它文件）。

## 测试

```powershell
# C++ 单元测试（含 API、报告、zip 等）
build\eds_tests.exe                      # 期望：OK: 456 checks, 0 failure(s)

# 浏览器端到端测试（需要先在 8799 端口起服务）
build\eds.exe serve --port 8799 --web web
node tests\web\browser-test.mjs          # D7 前端：53 项
node tests\web\browser-test-d8.mjs       # D8 结果页：35 项
node tests\web\browser-test-d9.mjs       # D9 导出：29 项
```

浏览器测试使用无头 Edge + CDP（Node 22+，内置 WebSocket / fetch）。Edge 路径可用环境变量 `EDS_EDGE` 覆盖；页面地址可用 `EDS_TEST_URL` 覆盖。每项检查都按「先植入 bug 验证检查器会失败，再还原通过」的流程做过有效性验证，记录在 `CHECKS.md`。

## 项目结构

```text
electrochem-data-studio/
├─ CMakeLists.txt          CMake 工程（纯 C++17，无第三方库）
├─ start.bat               启动本地服务并打开浏览器（发布包/源码目录通用）
├─ README.md  LICENSE  CHECKS.md
├─ web/                    前端静态文件（原生 HTML/CSS/JS）
│  ├─ index.html
│  ├─ app.js               上传、识别展示、缺项表单、结果页、口径面板、导出、批量、i18n
│  └─ style.css
├─ src/
│  ├─ core/                解析、识别、计算、口径、方法学、JSON、报告、zip、API
│  │  ├─ text.cpp units.cpp parser.cpp detect.cpp analyze.cpp
│  │  ├─ method.cpp json.cpp jsonread.cpp report.cpp zip.cpp
│  │  └─ api.cpp version.cpp
│  ├─ cli/main.cpp         命令行入口（--version / serve）
│  └─ server/server.cpp    本地 HTTP 服务（Winsock2，仅回环地址）
├─ include/eds/            对应头文件（13 个）
├─ tests/
│  ├─ test_main.cpp        C++ 单元测试（456 项检查）
│  └─ web/                 浏览器 E2E（browser-test*.mjs + fixtures）
├─ examples/               模拟示例数据 + README（生成脚本见 scripts/）
├─ scripts/
│  ├─ build.bat            MSYS2 下配置 + 构建 + 跑单元测试
│  ├─ package.ps1          生成 out/electrochem-data-studio-<版本>-win64.zip
│  └─ make-examples.mjs    重新生成 examples/ 的模拟数据
├─ docs/
│  ├─ scope.md             需求、口径表、验收标准、排期
│  ├─ references.md        文献与出处
│  ├─ demo-script.md       3–4 分钟录屏脚本
│  └─ screenshots/         README 截图
└─ out/                    打包产物（不入库）
```

## 已知限制

- 服务端仅支持 Windows（`src/server/server.cpp` 用 Winsock2）；前端页面本身是纯静态文件。
- 第一版不支持 EIS 计算、Ragone 图、数据库、仪器二进制格式；输入按常见的文本导出（CSV/TSV/分隔文本）解析。
- 数值计算只针对 GCD / CV 的常规流程；特殊测试协议（多段恒流、恒功率等）可能提示警告或不可用，请看页面的警告信息。
- 两电极器件级 ÷3–4 只作文字提示，不自动修改数值；归一化基准（material / device）只改变标注口径。
- 不自动打开浏览器（由 `start.bat` 负责）；无账户、无云端存储，全部数据只在本机内存与浏览器中处理。
- `examples/` 中的全部数据均为**模拟数据**，只用于演示与检验，不是实测结果。

## 更多文档

- 需求、口径与验收标准：`docs/scope.md`
- 文献：`docs/references.md`
- 示例数据与预期值：`examples/README.md`
- 演示录屏脚本：`docs/demo-script.md`
- 检查台账（每种检查靠什么 bug 验证）：`CHECKS.md`

## 许可

MIT License，Copyright (c) 2026 Angel。见 `LICENSE`。
