#pragma once

#include <string>
#include <vector>

#include "eds/errors.hpp"
#include "eds/json.hpp"
#include "eds/method.hpp"

namespace eds {

// 请求体上限（JSON 文本字节数，含 base64 膨胀）
constexpr size_t kMaxRequestBytes = 32u * 1024u * 1024u;
// 解码后原始文件上限（scope 2.1：≤ 20 MB）
constexpr size_t kMaxFileBytes = 20u * 1024u * 1024u;
// 曲线抽稀后每列最多点数
constexpr size_t kMaxSeriesPoints = 2000;
// /api/parse 预览行数
constexpr int kPreviewRows = 50;

// 核心层只产出中文文案；这里按模式把它配成 {code, zh, en}（A12）。
Message translateMessage(const std::string& zh);
// 参数来源串（"参数行：mass = 2.0 mg" 等）的中译英
std::string translateSource(const std::string& src);
// 中文消息列表 → JSON 数组 [{code, zh, en}]
Json messagesJson(const std::vector<std::string>& zhList);
// 构造错误响应（HTTP 状态 + 稳定错误码 + 中英两套文案）；json 为响应体，message 按语言取
ApiResult makeError(int status, const char* code, const std::string& zh, const std::string& en, Lang lang);

// POST /api/parse：{fileName, content | contentBase64} → 解析 + 识别结果
ApiResult handleParse(const std::string& body, Lang lang);
// POST /api/analyze：{fileName, content|contentBase64, testType?, columns?, units?, massMg?, currentMa?,
//   currentDensityAperG?, scanRateMvS?, sampleName?, note?, options?} → 计算结果 + 方法学文本
ApiResult handleAnalyze(const std::string& body, Lang lang);

// 批量导出单次最多文件数
constexpr size_t kMaxBatchFiles = 50;

// 文件下载型 API 的结果（/api/report、/api/batch）
struct ApiFile {
  bool ok = false;
  int httpStatus = 200;
  std::string contentType;
  std::string fileName;
  std::string body;
  std::string json;  // !ok 时的 JSON 错误响应
};

// POST /api/report：同 /api/analyze 请求体 + format("html"|"csv") + 可选 lang("zh"|"en")
ApiFile handleReport(const std::string& body, Lang lang);
// POST /api/batch：{files:[每个文件的 analyze 请求体], lang?} → zip（每文件 REPORT.html + result.csv + summary.csv）
ApiFile handleBatch(const std::string& body, Lang lang);

struct StaticResult {
  int status = 200;
  bool ok = true;
  std::string contentType = "text/plain; charset=utf-8";
  std::string content;
  std::string errorCode;
  std::string errorZh;
  std::string errorEn;
};

// 静态文件：GET/HEAD；"/" → index.html；web 目录下没有 index.html 时返回占位说明页
StaticResult handleStatic(const std::string& method, const std::string& urlPath,
                          const std::string& webRoot, Lang lang);
std::string placeholderPage(Lang lang);
std::string contentTypeOf(const std::string& path);

}  // namespace eds
