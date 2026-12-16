#pragma once

#include <string>

namespace eds {

enum class Encoding { Utf8, Utf16LE, Utf16BE, Gb18030, Latin1 };

struct DecodedText {
  bool ok = false;
  std::string text;  // always UTF-8 when ok
  Encoding encoding = Encoding::Utf8;
  std::string error;  // 中文错误说明（非空当 ok=false）
};

// 把原始字节解码为 UTF-8：识别 BOM（UTF-8 / UTF-16 LE / BE）、校验 UTF-8，
// Windows 下非法 UTF-8 依次回退 GB18030 → GBK(936) → 系统 ANSI。
DecodedText decodeToUtf8(const std::string& bytes);

}  // namespace eds
