#include "eds/jsonread.hpp"

#include <cctype>
#include <cmath>
#include <cstdlib>
#include <utility>

namespace eds {

namespace {

// 请求体解析上限：防御性限制（正常请求体远小于此值）
constexpr int kMaxDepth = 64;

class Parser {
 public:
  explicit Parser(const std::string& text) : s_(text) {}

  bool parse(JsonValue& out, std::string& error) {
    skipWs();
    if (!value(out, 0)) {
      error = err_;
      return false;
    }
    skipWs();
    if (i_ != s_.size()) {
      error = "JSON 末尾有多余内容";
      return false;
    }
    return true;
  }

 private:
  const std::string& s_;
  size_t i_ = 0;
  std::string err_;

  bool fail(const std::string& msg) {
    if (err_.empty()) err_ = msg + "（位置 " + std::to_string(i_ + 1) + "）";
    return false;
  }

  void skipWs() {
    while (i_ < s_.size()) {
      const unsigned char c = static_cast<unsigned char>(s_[i_]);
      if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
        ++i_;
      } else {
        break;
      }
    }
  }

  bool value(JsonValue& out, int depth) {
    if (depth > kMaxDepth) return fail("JSON 嵌套过深");
    skipWs();
    if (i_ >= s_.size()) return fail("JSON 不完整");
    const char c = s_[i_];
    if (c == '{') return object(out, depth);
    if (c == '[') return array(out, depth);
    if (c == '"') {
      out.kind = JsonValue::Kind::String;
      return string(out.strVal);
    }
    if (c == 't') return literal("true", out, true);
    if (c == 'f') return literal("false", out, false);
    if (c == 'n') return nullLiteral(out);
    if (c == '-' || (c >= '0' && c <= '9')) return number(out);
    return fail("JSON 非法字符");
  }

  bool literal(const char* word, JsonValue& out, bool b) {
    const size_t n = std::char_traits<char>::length(word);
    if (s_.compare(i_, n, word) != 0) return fail("JSON 非法字面量");
    i_ += n;
    out.kind = JsonValue::Kind::Bool;
    out.boolVal = b;
    return true;
  }

  bool nullLiteral(JsonValue& out) {
    if (s_.compare(i_, 4, "null") != 0) return fail("JSON 非法字面量");
    i_ += 4;
    out.kind = JsonValue::Kind::Null;
    return true;
  }

  bool number(JsonValue& out) {
    const size_t start = i_;
    if (i_ < s_.size() && s_[i_] == '-') ++i_;
    if (i_ >= s_.size()) return fail("JSON 数字不完整");
    if (s_[i_] == '0') {
      ++i_;
      if (i_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[i_])))
        return fail("JSON 数字有前导零");
    } else if (std::isdigit(static_cast<unsigned char>(s_[i_]))) {
      while (i_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[i_]))) ++i_;
    } else {
      return fail("JSON 数字不完整");
    }
    if (i_ < s_.size() && s_[i_] == '.') {
      ++i_;
      if (i_ >= s_.size() || !std::isdigit(static_cast<unsigned char>(s_[i_])))
        return fail("JSON 数字小数部分不完整");
      while (i_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[i_]))) ++i_;
    }
    if (i_ < s_.size() && (s_[i_] == 'e' || s_[i_] == 'E')) {
      ++i_;
      if (i_ < s_.size() && (s_[i_] == '+' || s_[i_] == '-')) ++i_;
      if (i_ >= s_.size() || !std::isdigit(static_cast<unsigned char>(s_[i_])))
        return fail("JSON 数字指数部分不完整");
      while (i_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[i_]))) ++i_;
    }
    const std::string lit = s_.substr(start, i_ - start);
    char* end = nullptr;
    const double v = std::strtod(lit.c_str(), &end);
    if (end != lit.c_str() + lit.size() || !std::isfinite(v))
      return fail("JSON 数字超出范围");
    out.kind = JsonValue::Kind::Number;
    out.numVal = v;
    return true;
  }

  static void appendUtf8(std::string& out, unsigned long cp) {
    if (cp <= 0x7F) {
      out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FF) {
      out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
      out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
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

  bool hex4(unsigned long& out) {
    if (i_ + 4 > s_.size()) return fail("JSON 转义不完整");
    unsigned long v = 0;
    for (int k = 0; k < 4; ++k) {
      const char c = s_[i_++];
      v <<= 4;
      if (c >= '0' && c <= '9') v |= static_cast<unsigned long>(c - '0');
      else if (c >= 'a' && c <= 'f') v |= static_cast<unsigned long>(c - 'a' + 10);
      else if (c >= 'A' && c <= 'F') v |= static_cast<unsigned long>(c - 'A' + 10);
      else return fail("JSON 含非法转义");
    }
    out = v;
    return true;
  }

  bool string(std::string& out) {
    if (s_[i_] != '"') return fail("JSON 缺少引号");
    ++i_;
    out.clear();
    while (i_ < s_.size()) {
      const unsigned char c = static_cast<unsigned char>(s_[i_++]);
      if (c == '"') return true;
      if (c < 0x20) return fail("JSON 字符串含未转义控制字符");
      if (c != '\\') {
        out.push_back(static_cast<char>(c));
        continue;
      }
      if (i_ >= s_.size()) return fail("JSON 转义不完整");
      const char e = s_[i_++];
      switch (e) {
        case '"': out.push_back('"'); break;
        case '\\': out.push_back('\\'); break;
        case '/': out.push_back('/'); break;
        case 'b': out.push_back('\b'); break;
        case 'f': out.push_back('\f'); break;
        case 'n': out.push_back('\n'); break;
        case 'r': out.push_back('\r'); break;
        case 't': out.push_back('\t'); break;
        case 'u': {
          unsigned long cp = 0;
          if (!hex4(cp)) return false;
          if (cp >= 0xD800 && cp <= 0xDBFF) {
            // 高代理：后面必须跟 \uDC00–\uDFFF
            if (i_ + 2 > s_.size() || s_[i_] != '\\' || s_[i_ + 1] != 'u')
              return fail("JSON 含孤立代理项");
            i_ += 2;
            unsigned long lo = 0;
            if (!hex4(lo)) return false;
            if (lo < 0xDC00 || lo > 0xDFFF) return fail("JSON 含非法代理对");
            cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
          } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
            return fail("JSON 含孤立代理项");
          }
          appendUtf8(out, cp);
          break;
        }
        default:
          return fail("JSON 含非法转义");
      }
    }
    return fail("JSON 字符串未闭合");
  }

  bool array(JsonValue& out, int depth) {
    ++i_;  // '['
    out.kind = JsonValue::Kind::Array;
    out.arr.clear();
    skipWs();
    if (i_ < s_.size() && s_[i_] == ']') {
      ++i_;
      return true;
    }
    for (;;) {
      JsonValue item;
      if (!value(item, depth + 1)) return false;
      out.arr.push_back(std::move(item));
      skipWs();
      if (i_ >= s_.size()) return fail("JSON 数组未闭合");
      if (s_[i_] == ',') {
        ++i_;
        continue;
      }
      if (s_[i_] == ']') {
        ++i_;
        return true;
      }
      return fail("JSON 数组缺少逗号或右括号");
    }
  }

  bool object(JsonValue& out, int depth) {
    ++i_;  // '{'
    out.kind = JsonValue::Kind::Object;
    out.obj.clear();
    skipWs();
    if (i_ < s_.size() && s_[i_] == '}') {
      ++i_;
      return true;
    }
    for (;;) {
      skipWs();
      if (i_ >= s_.size() || s_[i_] != '"') return fail("JSON 对象的键必须是字符串");
      std::string key;
      if (!string(key)) return false;
      skipWs();
      if (i_ >= s_.size() || s_[i_] != ':') return fail("JSON 对象缺少冒号");
      ++i_;
      JsonValue val;
      if (!value(val, depth + 1)) return false;
      // 重复键：保留第一个（与常见 JSON.parse 的后者覆盖实现不同，这里显式保留第一个更安全）
      bool dup = false;
      for (const auto& kv : out.obj) {
        if (kv.first == key) { dup = true; break; }
      }
      if (!dup) out.obj.emplace_back(std::move(key), std::move(val));
      skipWs();
      if (i_ >= s_.size()) return fail("JSON 对象未闭合");
      if (s_[i_] == ',') {
        ++i_;
        continue;
      }
      if (s_[i_] == '}') {
        ++i_;
        return true;
      }
      return fail("JSON 对象缺少逗号或右括号");
    }
  }
};

}  // namespace

bool parseJson(const std::string& text, JsonValue& out, std::string& error) {
  error.clear();
  Parser p(text);
  return p.parse(out, error);
}

}  // namespace eds
