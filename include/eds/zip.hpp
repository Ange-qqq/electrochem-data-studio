#pragma once

#include <string>
#include <vector>

namespace eds {

// 一个 ZIP 条目（STORE 方式，不压缩）
struct ZipEntry {
  std::string name;  // 相对路径，UTF-8，使用 '/' 分隔
  std::string data;
};

// 标准 CRC-32（IEEE 802.3，多项式 0xEDB88320，初值与结果取反）
unsigned int crc32Of(const std::string& data);

// 把条目打成 ZIP（STORE，UTF-8 文件名标志 0x0800）。
// 失败（条目过多、总大小超 4 GB 等）返回 false 并在 error 里写中文原因。
bool makeZip(const std::vector<ZipEntry>& entries, std::string& out, std::string& error);

}  // namespace eds
