#pragma once

#include <string>
#include <utility>
#include <vector>

namespace eds {

// 最小 JSON 值：只用于生成响应（序列化）。对象保持插入顺序，便于稳定输出与测试。
class Json {
 public:
  enum class Type { Null, Bool, Number, String, Array, Object };

  Json() = default;
  static Json null() { return Json(); }
  static Json boolean(bool b) { Json j; j.type_ = Type::Bool; j.bool_ = b; return j; }
  static Json number(double v) { Json j; j.type_ = Type::Number; j.num_ = v; return j; }
  static Json integer(long long v) { Json j; j.type_ = Type::Number; j.num_ = static_cast<double>(v); j.int_ = v; j.isInt_ = true; return j; }
  static Json str(const std::string& s) { Json j; j.type_ = Type::String; j.str_ = s; return j; }
  static Json array() { Json j; j.type_ = Type::Array; return j; }
  static Json object() { Json j; j.type_ = Type::Object; return j; }

  // 追加数组元素 / 设置对象字段（不存在则追加，存在则替换）
  Json& push(Json v) { arr_.push_back(std::move(v)); return *this; }
  Json& set(const std::string& key, Json v) {
    for (auto& kv : obj_) {
      if (kv.first == key) { kv.second = std::move(v); return *this; }
    }
    obj_.emplace_back(key, std::move(v));
    return *this;
  }
  const Json* find(const std::string& key) const {
    for (const auto& kv : obj_) if (kv.first == key) return &kv.second;
    return nullptr;
  }

  std::string dump() const;
  Type type() const { return type_; }
  bool isNull() const { return type_ == Type::Null; }
  const std::vector<Json>& items() const { return arr_; }
  bool hasInt() const { return isInt_; }
  long long asInt() const { return int_; }
  double asNumber() const { return num_; }
  const std::string& asString() const { return str_; }

 private:
  Type type_ = Type::Null;
  bool bool_ = false;
  double num_ = 0.0;
  long long int_ = 0;
  bool isInt_ = false;
  std::string str_;
  std::vector<Json> arr_;
  std::vector<std::pair<std::string, Json>> obj_;

  void dumpTo(std::string& out) const;
};

// JSON 字符串转义（含引号），结果带双引号
std::string jsonEscape(const std::string& s);

}  // namespace eds
