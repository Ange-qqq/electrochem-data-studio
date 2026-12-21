// 最小 ZIP 写入器：只用 STORE（不压缩），不依赖第三方库。
// 结构：本地文件头 + 数据，随后是中央目录，最后是 EOCD。
#include "eds/zip.hpp"

#include <cstdint>

namespace eds {

namespace {

void putU16(std::string& out, unsigned int v) {
  out.push_back(static_cast<char>(v & 0xFFu));
  out.push_back(static_cast<char>((v >> 8) & 0xFFu));
}

void putU32(std::string& out, unsigned long long v) {
  out.push_back(static_cast<char>(v & 0xFFull));
  out.push_back(static_cast<char>((v >> 8) & 0xFFull));
  out.push_back(static_cast<char>((v >> 16) & 0xFFull));
  out.push_back(static_cast<char>((v >> 24) & 0xFFull));
}

// 固定时间戳 2025-01-01 00:00:00（DOS 格式），避免输出随时间变化、便于测试
const unsigned int kDosTime = 0;
const unsigned int kDosDate = (45u << 9) | (1u << 5) | 1u;  // 2025-01-01
const unsigned int kUtf8Flag = 0x0800u;
const unsigned int kVersion = 20u;

}  // namespace

unsigned int crc32Of(const std::string& data) {
  static unsigned int table[256];
  static bool ready = false;
  if (!ready) {
    for (unsigned int i = 0; i < 256; ++i) {
      unsigned int c = i;
      for (int k = 0; k < 8; ++k) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
      table[i] = c;
    }
    ready = true;
  }
  unsigned int crc = 0xFFFFFFFFu;
  for (unsigned char ch : data) crc = table[(crc ^ ch) & 0xFFu] ^ (crc >> 8);
  return crc ^ 0xFFFFFFFFu;
}

bool makeZip(const std::vector<ZipEntry>& entries, std::string& out, std::string& error) {
  out.clear();
  error.clear();
  if (entries.size() > 0xFFFFu) {
    error = "ZIP 条目数量超过 65535";
    return false;
  }
  unsigned long long total = 0;
  for (const auto& e : entries) total += e.data.size();
  if (total > 0xFFFFFFFFull) {
    error = "ZIP 总大小超过 4 GB";
    return false;
  }

  std::string body;       // 本地文件头 + 数据
  std::string central;    // 中央目录
  body.reserve(static_cast<size_t>(total) + entries.size() * 64 + 16);
  for (const auto& e : entries) {
    if (e.data.size() > 0xFFFFFFFFull || e.name.size() > 0xFFFFu) {
      error = "ZIP 条目过大：" + e.name;
      return false;
    }
    const unsigned long long offset = body.size();
    const unsigned int crc = crc32Of(e.data);
    const unsigned int size = static_cast<unsigned int>(e.data.size());

    // 本地文件头
    putU32(body, 0x04034b50u);
    putU16(body, kVersion);
    putU16(body, kUtf8Flag);
    putU16(body, 0);  // STORE
    putU16(body, kDosTime);
    putU16(body, kDosDate);
    putU32(body, crc);
    putU32(body, size);
    putU32(body, size);
    putU16(body, static_cast<unsigned int>(e.name.size()));
    putU16(body, 0);
    body += e.name;
    body += e.data;

    // 中央目录记录
    putU32(central, 0x02014b50u);
    putU16(central, kVersion);
    putU16(central, kVersion);
    putU16(central, kUtf8Flag);
    putU16(central, 0);
    putU16(central, kDosTime);
    putU16(central, kDosDate);
    putU32(central, crc);
    putU32(central, size);
    putU32(central, size);
    putU16(central, static_cast<unsigned int>(e.name.size()));
    putU16(central, 0);  // extra
    putU16(central, 0);  // comment
    putU16(central, 0);  // disk start
    putU16(central, 0);  // internal attrs
    putU32(central, 0);  // external attrs
    putU32(central, offset);
    central += e.name;
  }
  if (body.size() > 0xFFFFFFFFull || central.size() > 0xFFFFFFFFull) {
    error = "ZIP 超过 4 GB";
    return false;
  }
  const unsigned long long cdOffset = body.size();
  const unsigned long long cdSize = central.size();
  const unsigned int count = static_cast<unsigned int>(entries.size());

  out.reserve(body.size() + central.size() + 22);
  out = body;
  out += central;
  // EOCD
  putU32(out, 0x06054b50u);
  putU16(out, 0);
  putU16(out, 0);
  putU16(out, count);
  putU16(out, count);
  putU32(out, cdSize);
  putU32(out, cdOffset);
  putU16(out, 0);
  return true;
}

}  // namespace eds
