#pragma once

#include <string>
#include <vector>

#include "eds/method.hpp"

namespace eds {

// 由 /api/analyze 的成功响应 JSON（完整文本）生成导出文件。
// analysisJson 必须是 handleAnalyze 成功返回的 r.json；解析失败时返回空串。
std::string buildReportHtml(const std::string& analysisJson, Lang lang);
std::string buildResultCsv(const std::string& analysisJson, Lang lang);

// 批量导出的汇总表：每个文件一行；analysisJson 为空表示该文件失败，以 errorMessage 填备注。
struct BatchSummaryRow {
  std::string fileName;
  std::string analysisJson;
  std::string errorMessage;
};

std::string buildSummaryCsv(const std::vector<BatchSummaryRow>& rows, Lang lang);

}  // namespace eds
