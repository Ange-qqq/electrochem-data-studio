#pragma once

#include <string>
#include <vector>

#include "eds/method.hpp"

namespace eds {

// 一条面向界面的消息：code 是稳定标识（用于中英映射、测试断言），
// zh/en 是两套文案。msg 由调用方按语言选择（见 MsgList 的 pick）。
struct Message {
  std::string code;       // 稳定标识，如 "gcd.mass.nonpositive"
  std::string zh;
  std::string en;
  std::string arg;        // 可选：占位/附加信息（文件名、行号等），原样保留
};

// 消息列表：同时携带中英两套文案（A12：每条报错都有中英两套）。
struct MsgList {
  std::vector<Message> items;
  bool empty() const { return items.empty(); }
  void add(const std::string& code, const std::string& zh, const std::string& en,
           const std::string& arg = "") {
    items.push_back({code, zh, en, arg});
  }
  // 按语言取文案；arg 非空时以 "（arg）" / " (arg)" 附在末尾
  std::vector<std::string> pick(Lang lang) const {
    std::vector<std::string> out;
    out.reserve(items.size());
    for (const auto& m : items) {
      std::string s = lang == Lang::Zh ? m.zh : m.en;
      if (!m.arg.empty()) s += (lang == Lang::Zh ? "（" : " (") + m.arg + (lang == Lang::Zh ? "）" : ")");
      out.push_back(s);
    }
    return out;
  }
};

struct ApiResult {
  bool ok = false;
  std::string errorCode;   // 稳定错误码，见 docs/scope.md 或 api.hpp
  std::string errorZh;
  std::string errorEn;
  std::string message;     // 可读说明（按请求语言）
  std::string json;        // 成功时的响应 JSON
  int httpStatus = 200;
};

// 错误码常量（A12）
namespace errc {
constexpr const char* FileRead = "file.read";           // 文件无法读取
constexpr const char* FileTooLarge = "file.too_large";  // 超过 20 MB
constexpr const char* Encoding = "file.encoding";       // 编码不支持
constexpr const char* Empty = "file.empty";             // 没有可解析的数据行
constexpr const char* Parse = "parse.failed";           // 其他解析错误
constexpr const char* BadJson = "request.bad_json";     // 请求体不是合法 JSON
constexpr const char* BadOption = "request.bad_option"; // 口径选项取值非法
constexpr const char* MissingParam = "request.missing"; // 缺关键参数
constexpr const char* BadColumn = "request.bad_column"; // 列映射非法（越界/缺列）
constexpr const char* TooManyFiles = "request.too_many_files"; // 批量导出超过 50 个文件
constexpr const char* TestType = "request.test_type";   // 测试类型未知或不支持
constexpr const char* NotGcd = "request.not_gcd";       // 不是 GCD 数据
constexpr const char* NotCv = "request.not_cv";         // 不是 CV 数据
constexpr const char* AnalyzeFailed = "analyze.failed"; // 计算失败（无可用循环等）
constexpr const char* NotFound = "http.not_found";      // 未知路由
constexpr const char* Method = "http.method";           // 方法不允许
constexpr const char* Internal = "server.internal";     // 内部错误
}  // namespace errc

}  // namespace eds
