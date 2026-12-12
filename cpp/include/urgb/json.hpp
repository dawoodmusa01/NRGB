#pragma once
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace urgb {

// Minimal dependency-free JSON value, parser and serializer.
// Enough for config/profile/database files; rejects malformed input.
class Json {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };
    using Array = std::vector<Json>;
    using Object = std::map<std::string, Json>;

    Json() = default;
    Json(bool v) : type_(Type::Bool), bool_(v) {}
    Json(double v) : type_(Type::Number), number_(v) {}
    Json(int v) : type_(Type::Number), number_(v) {}
    Json(const char* v) : type_(Type::String), string_(v) {}
    Json(std::string v) : type_(Type::String), string_(std::move(v)) {}
    Json(Array v) : type_(Type::Array), array_(std::move(v)) {}
    Json(Object v) : type_(Type::Object), object_(std::move(v)) {}

    Type type() const { return type_; }
    bool isObject() const { return type_ == Type::Object; }
    bool isArray() const { return type_ == Type::Array; }
    bool asBool(bool fallback = false) const { return type_ == Type::Bool ? bool_ : fallback; }
    double asNumber(double fallback = 0) const { return type_ == Type::Number ? number_ : fallback; }
    const std::string& asString() const {
        static const std::string empty;
        return type_ == Type::String ? string_ : empty;
    }
    const Array& asArray() const {
        static const Array empty;
        return type_ == Type::Array ? array_ : empty;
    }
    const Object& asObject() const {
        static const Object empty;
        return type_ == Type::Object ? object_ : empty;
    }
    const Json* find(const std::string& key) const {
        if (type_ != Type::Object) return nullptr;
        auto it = object_.find(key);
        return it == object_.end() ? nullptr : &it->second;
    }
    std::string dump(int indent = -1) const;
    static bool parse(const std::string& text, Json& out, std::string& error);

private:
    Type type_ = Type::Null;
    bool bool_ = false;
    double number_ = 0;
    std::string string_;
    Array array_;
    Object object_;
    void dumpTo(std::string& out, int indent, int depth) const;
};

} // namespace urgb
