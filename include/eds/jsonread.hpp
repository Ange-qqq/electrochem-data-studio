#pragma once

#include <string>
#include <utility>
#include <vector>

namespace eds {

// 只读的 JSON 解析器（用于请求体）；值用联合体 + 下标数组表示，够用即可。
struct JsonValue {
  enum class Kind { Null, Bool, Number, String, Array, Object };

  Kind kind = Kind::Null;
  bool boolVal = false;
  double numVal = 0.0;
  std::string strVal;
  std::vector<JsonValue> arr;
  std::vector<std::pair<std::string, JsonValue>> obj;

  bool isNull() const { return kind == Kind::Null; }
  bool isBool() const { return kind == Kind::Bool; }
  bool isNumber() const { return kind == Kind::Number; }
  bool isString() const { return kind == Kind::String; }
  bool isArray() const { return kind == Kind::Array; }
  bool isObject() const { return kind == Kind::Object; }

  // 对象字段查找；不存在返回 nullptr
  const JsonValue* find(const std::string& key) const {
    if (kind != Kind::Object) return nullptr;
    for (const auto& kv : obj) {
      if (kv.first == key) return &kv.second;
    }
    return nullptr;
  }
  // 便捷取值：存在且类型匹配才赋值
  bool getString(const std::string& key, std::string& out) const {
    const JsonValue* v = find(key);
    if (!v || !v->isString()) return false;
    out = v->strVal;
    return true;
  }
  bool getNumber(const std::string& key, double& out) const {
    const JsonValue* v = find(key);
    if (!v || !v->isNumber()) return false;
    out = v->numVal;
    return true;
  }
  bool getBool(const std::string& key, bool& out) const {
    const JsonValue* v = find(key);
    if (!v || !v->isBool()) return false;
    out = v->boolVal;
    return true;
  }
};

// 解析整个 JSON 文本；失败时 error 给中文原因。只接受一个顶层值（前后可有空白）。
bool parseJson(const std::string& text, JsonValue& out, std::string& error);

}  // namespace eds
