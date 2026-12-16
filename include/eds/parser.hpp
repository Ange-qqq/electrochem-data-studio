#pragma once

#include <string>
#include <vector>

namespace eds {

struct ParsedRow {
  int line = 0;                 // 1 起始的原始行号
  std::vector<std::string> cells;
};

struct ParsedColumn {
  int index = 0;
  std::string name;             // 表头原名（无表头时为 "Column N"）
  std::string unit;             // 从列名/表头抽取的单位（已原文保留，未换算）
  std::vector<double> values;   // 与 ParsedData::rows 等长；缺失/非数值为 NaN
};

struct ParsedParameter {
  std::string key;
  std::string value;
  int line = 0;
};

struct ParseStats {
  int totalLines = 0;
  int commentLines = 0;
  int parameterLines = 0;
  int headerLines = 0;
  int dataRows = 0;
  int skippedRows = 0;     // 全空或纯文本行
  int badValueCells = 0;   // 数值列里解析失败/缺失的单元格
};

struct ParsedData {
  bool ok = false;
  std::string error;
  std::string encoding;         // utf-8 / gb18030 / utf-16le / utf-16be / latin1
  char delimiter = ',';         // ',' '\t' ';' ' '
  bool hasHeader = false;
  std::vector<ParsedParameter> parameters;
  std::vector<ParsedColumn> columns;
  std::vector<ParsedRow> rows;  // 原始单元格（已去首尾空白），便于展示与调试
  ParseStats stats;
  std::vector<std::string> warnings;
};

// 解析已解码为 UTF-8 的文本内容
ParsedData parseText(const std::string& text);

// 读取文件 → 解码 → 解析（文件路径 UTF-8，Windows 下用宽字符打开）
ParsedData parseFile(const std::string& utf8Path);

}  // namespace eds
