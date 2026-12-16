#include "eds/text.hpp"

#include <cstdint>
#include <string>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace eds {
namespace {

void appendUtf8(std::string& out, uint32_t cp) {
  if (cp < 0x80) {
    out.push_back(static_cast<char>(cp));
  } else if (cp < 0x800) {
    out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else if (cp < 0x10000) {
    out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else {
    out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  }
}

bool looksLikeValidUtf8(const std::string& s, size_t start) {
  size_t i = start;
  const size_t n = s.size();
  while (i < n) {
    const unsigned char c = static_cast<unsigned char>(s[i]);
    if (c < 0x80) {
      ++i;
      continue;
    }
    int extra = 0;
    if ((c & 0xE0) == 0xC0) {
      if (c < 0xC2) return false;
      extra = 1;
    } else if ((c & 0xF0) == 0xE0) {
      extra = 2;
    } else if ((c & 0xF8) == 0xF0) {
      if (c > 0xF4) return false;
      extra = 3;
    } else {
      return false;
    }
    if (i + static_cast<size_t>(extra) >= n) return false;
    const unsigned char c1 = static_cast<unsigned char>(s[i + 1]);
    const unsigned char c2 = static_cast<unsigned char>(s[i + 2 < n ? i + 2 : i + 1]);
    // overlong / surrogate / out-of-range checks
    if (extra >= 2) {
      if (c == 0xE0 && c1 < 0xA0) return false;
      if (c == 0xED && c1 >= 0xA0) return false;
      if (c == 0xF0 && c1 < 0x90) return false;
      if (c == 0xF4 && c1 >= 0x90) return false;
    }
    for (int k = 1; k <= extra; ++k) {
      if ((static_cast<unsigned char>(s[i + static_cast<size_t>(k)]) & 0xC0) != 0x80) return false;
    }
    (void)c2;
    i += static_cast<size_t>(extra) + 1;
  }
  return true;
}

std::string utf16ToUtf8(const std::string& bytes, size_t start, bool bigEndian) {
  auto rd = [&](size_t i) -> uint32_t {
    const unsigned char a = static_cast<unsigned char>(bytes[i]);
    const unsigned char b = static_cast<unsigned char>(bytes[i + 1]);
    return bigEndian ? ((static_cast<uint32_t>(a) << 8) | b) : ((static_cast<uint32_t>(b) << 8) | a);
  };
  std::string out;
  for (size_t i = start; i + 1 < bytes.size(); i += 2) {
    uint32_t u = rd(i);
    if (u >= 0xD800 && u <= 0xDBFF && i + 3 < bytes.size()) {
      const uint32_t u2 = rd(i + 2);
      if (u2 >= 0xDC00 && u2 <= 0xDFFF) {
        u = 0x10000 + ((u - 0xD800) << 10) + (u2 - 0xDC00);
        i += 2;
      } else {
        u = 0xFFFD;
      }
    } else if (u >= 0xDC00 && u <= 0xDFFF) {
      u = 0xFFFD;
    }
    appendUtf8(out, u);
  }
  return out;
}

[[maybe_unused]] std::string latin1ToUtf8(const std::string& bytes) {
  std::string out;
  out.reserve(bytes.size() * 2);
  for (unsigned char c : bytes) appendUtf8(out, c);
  return out;
}

#if defined(_WIN32)
bool decodeCodePage(const std::string& bytes, UINT cp, std::string& out) {
  if (bytes.empty()) {
    out.clear();
    return true;
  }
  int need = MultiByteToWideChar(cp, MB_ERR_INVALID_CHARS, bytes.data(),
                                 static_cast<int>(bytes.size()), nullptr, 0);
  if (need <= 0) return false;
  std::wstring w(static_cast<size_t>(need), L'\0');
  if (MultiByteToWideChar(cp, MB_ERR_INVALID_CHARS, bytes.data(),
                          static_cast<int>(bytes.size()), &w[0], need) <= 0) {
    return false;
  }
  int m = WideCharToMultiByte(CP_UTF8, 0, w.data(), need, nullptr, 0, nullptr, nullptr);
  if (m <= 0) return false;
  out.assign(static_cast<size_t>(m), '\0');
  if (WideCharToMultiByte(CP_UTF8, 0, w.data(), need, &out[0], m, nullptr, nullptr) <= 0) {
    return false;
  }
  return true;
}
#endif

}  // namespace

DecodedText decodeToUtf8(const std::string& bytes) {
  DecodedText r;
  if (bytes.empty()) {
    r.error = "文件为空，无法解析";
    return r;
  }
  const auto* p = reinterpret_cast<const unsigned char*>(bytes.data());

  // UTF-16 LE / BE with BOM
  if (bytes.size() >= 2 && p[0] == 0xFF && p[1] == 0xFE) {
    r.encoding = Encoding::Utf16LE;
    r.text = utf16ToUtf8(bytes, 2, false);
    r.ok = true;
    return r;
  }
  if (bytes.size() >= 2 && p[0] == 0xFE && p[1] == 0xFF) {
    r.encoding = Encoding::Utf16BE;
    r.text = utf16ToUtf8(bytes, 2, true);
    r.ok = true;
    return r;
  }
  // UTF-8 with BOM
  size_t start = 0;
  if (bytes.size() >= 3 && p[0] == 0xEF && p[1] == 0xBB && p[2] == 0xBF) start = 3;
  if (looksLikeValidUtf8(bytes, start)) {
    r.encoding = Encoding::Utf8;
    r.text = bytes.substr(start);
    r.ok = true;
    return r;
  }

#if defined(_WIN32)
  // 非法 UTF-8：按中文环境常见编码回退
  if (decodeCodePage(bytes, 54936, r.text)) {  // GB18030
    r.encoding = Encoding::Gb18030;
    r.ok = true;
    return r;
  }
  if (decodeCodePage(bytes, 936, r.text)) {  // GBK
    r.encoding = Encoding::Gb18030;
    r.ok = true;
    return r;
  }
  if (decodeCodePage(bytes, 1252, r.text)) {
    r.encoding = Encoding::Latin1;
    r.ok = true;
    return r;
  }
  r.error = "无法识别文件编码，请另存为 UTF-8 后重试";
  r.encoding = Encoding::Latin1;
  return r;
#else
  r.encoding = Encoding::Latin1;
  r.text = latin1ToUtf8(bytes);
  r.ok = true;
  return r;
#endif
}

}  // namespace eds
