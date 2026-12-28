# 检查台账

三列：检查项 | 靠什么 bug 验证过 | 覆盖的代码 / 日期。
"靠什么 bug 验证过"写着"待植入"的行表示检查器还没被证明有效；改了它覆盖的代码就划掉重验。

| 检查项 | 靠什么 bug 验证过 | 覆盖的代码 / 日期 |
| --- | --- | --- |
| 构建、测试可运行（版本字符串一致） | 待植入（D1 骨架） | src/core/version.cpp, tests/test_main.cpp / 2026-12-16 |
| 解析器：分隔符、编码、注释行、参数行、表头、列别名、单位换算 | 植入 5 个 bug（换算乘除反、表头恒假、BOM 起始位错、半数边界、voltage 别名删）→ 抓 13 项失败；还原后 90/90 通过 | src/core/text.cpp, src/core/units.cpp, src/core/parser.cpp, tests/test_main.cpp / 2026-12-16 |
| 识别层：测试类型、列推断、参数自动填入、缺失提示 | 植入 5 个 bug（CV 类型判成 GCD、文件名质量来源写错、EIS 频率列还要求确认、恒定电流列被忽略、文件名电流 ×1000）→ 抓 10 项失败；还原后 157/157 通过 | src/core/detect.cpp, src/core/units.cpp, tests/test_main.cpp / 2026-12-16 |
| 计算核心：GCD 电容、CV 积分、效率、IR drop、E/P | 植入 5 个 bug（两电极系数 2→1、NoIrDrop 少加 IR drop、库伦效率取倒数、CV 少除 2、功率漏除 3600）→ 抓 8 项失败；还原后 219/219 通过 | src/core/analyze.cpp, tests/test_main.cpp / 2026-12-17 |
| 口径 8 项：公式、非默认标注、方法学文本（中英） | 植入 5 个 bug（删 system/massBasis 非默认键、数值格式 %.2g、非默认节不输出、只选库伦时仍输出 η_E、CV 当 GCD 处理）→ 各抓 1–4 项失败；还原后 270/270 通过 | src/core/method.cpp, src/core/analyze.cpp, tests/test_main.cpp / 2026-12-19 |
| API：/api/parse、/api/analyze 与错误码 | 植入 6 个 bug（system 电极映射反、deltaV 模式映射反、`..` 路径检查恒假、20 MB 上限关闭、base64 校验恒真、静态路径 canonical 检查关闭）→ 抓 6 项失败（另 2 个被其他检查吸收）；还原后 387/387 通过 | src/core/api.cpp, src/core/json.cpp, src/core/jsonread.cpp, src/server/server.cpp, include/eds/api.hpp, tests/test_main.cpp / 2026-12-19 |
| 前端 D7：上传/拖拽、识别展示、缺项表单、列选择、结果基础卡、i18n | 植入 6 个 bug（去掉时间列必填、请求不带 units、扩展名报错丢参数、不标无效质量、不持久化语言、去掉 EIS 特判）→ 分别抓 2+异常/2/1/3/5/1 项失败；还原后 51/51 通过 | web/index.html, web/app.js, web/style.css / 2026-12-21 |
| 前端 D8：结果页指标卡、GCD/CV 曲线（SVG）、口径面板、方法学复制 | 植入 5 个 bug（默认徽标判断反向、复制文本多一个空格、曲线 path 元素改名、cycleIndex 行恒显示、方法学文本恒中文）→ 抓 9 项失败；另单点植入 1 个 bug（去掉 finiteCount 保护，恒定电流 GCD 冒出幽灵 I–t 占位图）→ 抓 1 项；还原后 D8 35/35、D7 回归 51/51 通过 | web/index.html, web/app.js, web/style.css, tests/web/browser-test-d8.mjs, tests/web/browser-test.mjs / 2026-12-21 |
| 导出：HTML 自包含、CSV、批量 zip | 植入 5 个 bug（zip UTF-8 标志清零、CSV BOM 去掉、批量数上限 +10、Content-Disposition 文件名写死 download.bin、前端批量上限 50→60）→ C++ 4 项失败 + 浏览器测试分别在下载文件名与 >50 校验处失败；还原后 C++ 449/449、D9 浏览器 29/29、D7 51/51、D8 35/35 通过 | include/eds/report.hpp, include/eds/zip.hpp, src/core/report.cpp, src/core/zip.cpp, src/core/api.cpp, src/server/server.cpp, web/app.js, web/index.html, web/style.css, tests/web/browser-test-d9.mjs, tests/test_main.cpp / 2026-12-21 |
| 错误路径、示例数据、边界回归 | 植入 2 个 bug（电流密度列换回 mg→kg 少乘 1000、删掉参数行恒定密度 fallback）→ 抓 3 项 C++ 失败；还原后 456/456 通过；示例数据经 API 实测（gcd_demo C=52.6316/E=6.59722/P=237.5、cv_demo C=5、缺参 missing=[mass,current]）；D7 浏览器新增 2 项（电流密度参数行只问 mass、填后 C=50）→ 53/53；发布 zip 解压后最小 PATH 冒烟 18/18（GET /、analyze、report html/csv、batch zip、缺参报错） | src/core/api.cpp, web/app.js, tests/test_main.cpp, tests/web/browser-test.mjs, scripts/package.ps1, start.bat, examples/, README.md / 2026-12-28 |
