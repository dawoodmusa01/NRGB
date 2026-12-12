#include "urgb/json.hpp"
#include <cctype>
#include <cmath>
#include <cstdio>

namespace urgb {
namespace {
struct Parser {
    const char* p;
    const char* end;
    std::string& error;
    void ws() { while (p < end && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) ++p; }
    bool fail(const char* msg) { error = msg; return false; }
    bool value(Json& out) {
        ws();
        if (p >= end) return fail("unexpected end");
        switch (*p) {
            case '{': return object(out);
            case '[': return array(out);
            case '"': { std::string s; if (!string(s)) return false; out = Json(std::move(s)); return true; }
            case 't': return literal("true", Json(true), out);
            case 'f': return literal("false", Json(false), out);
            case 'n': return literal("null", Json(), out);
            default: return number(out);
        }
    }
    bool literal(const char* word, Json v, Json& out) {
        size_t n = std::string(word).size();
        if (static_cast<size_t>(end - p) < n || std::string(p, p + n) != word) return fail("bad literal");
        p += n; out = std::move(v); return true;
    }
    bool number(Json& out) {
        const char* start = p;
        if (p < end && *p == '-') ++p;
        bool any = false;
        while (p < end && (std::isdigit((unsigned char)*p) || *p == '.' || *p == 'e' || *p == 'E' || *p == '+' || *p == '-')) { ++p; any = true; }
        if (!any) return fail("bad number");
        try { out = Json(std::stod(std::string(start, p))); } catch (...) { return fail("bad number"); }
        return true;
    }
    bool string(std::string& out) {
        if (*p != '"') return fail("expected string");
        ++p;
        while (p < end && *p != '"') {
            if (*p == '\\') {
                ++p;
                if (p >= end) return fail("bad escape");
                switch (*p) {
                    case 'n': out += '\n'; break;
                    case 't': out += '\t'; break;
                    case 'r': out += '\r'; break;
                    case 'b': out += '\b'; break;
                    case 'f': out += '\f'; break;
                    case '/': out += '/'; break;
                    case '\\': out += '\\'; break;
                    case '"': out += '"'; break;
                    case 'u': {
                        if (end - p < 5) return fail("bad unicode escape");
                        unsigned cp = 0;
                        for (int i = 1; i <= 4; ++i) {
                            char c = p[i]; cp <<= 4;
                            if (c >= '0' && c <= '9') cp += c - '0';
                            else if (c >= 'a' && c <= 'f') cp += 10 + c - 'a';
                            else if (c >= 'A' && c <= 'F') cp += 10 + c - 'A';
                            else return fail("bad unicode escape");
                        }
                        p += 4;
                        if (cp < 0x80) out += (char)cp;
                        else if (cp < 0x800) { out += (char)(0xC0 | (cp >> 6)); out += (char)(0x80 | (cp & 0x3F)); }
                        else { out += (char)(0xE0 | (cp >> 12)); out += (char)(0x80 | ((cp >> 6) & 0x3F)); out += (char)(0x80 | (cp & 0x3F)); }
                        break;
                    }
                    default: return fail("bad escape");
                }
                ++p;
            } else { out += *p; ++p; }
        }
        if (p >= end) return fail("unterminated string");
        ++p; return true;
    }
    bool array(Json& out) {
        ++p; Json::Array arr; ws();
        if (p < end && *p == ']') { ++p; out = Json(std::move(arr)); return true; }
        while (true) {
            Json v; if (!value(v)) return false;
            arr.push_back(std::move(v)); ws();
            if (p < end && *p == ',') { ++p; continue; }
            if (p < end && *p == ']') { ++p; break; }
            return fail("expected , or ]");
        }
        out = Json(std::move(arr)); return true;
    }
    bool object(Json& out) {
        ++p; Json::Object obj; ws();
        if (p < end && *p == '}') { ++p; out = Json(std::move(obj)); return true; }
        while (true) {
            ws(); std::string key;
            if (p >= end || *p != '"' || !string(key)) return fail("expected object key");
            ws();
            if (p >= end || *p != ':') return fail("expected :");
            ++p; Json v; if (!value(v)) return false;
            obj[std::move(key)] = std::move(v); ws();
            if (p < end && *p == ',') { ++p; continue; }
            if (p < end && *p == '}') { ++p; break; }
            return fail("expected , or }");
        }
        out = Json(std::move(obj)); return true;
    }
};
std::string escape(const std::string& s) {
    std::string out = "\"";
    for (char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\t': out += "\\t"; break;
            case '\r': out += "\\r"; break;
            default:
                if ((unsigned char)c < 0x20) { char buf[8]; std::snprintf(buf, sizeof buf, "\\u%04x", c); out += buf; }
                else out += c;
        }
    }
    return out + "\"";
}
} // namespace

bool Json::parse(const std::string& text, Json& out, std::string& error) {
    Parser parser{text.data(), text.data() + text.size(), error};
    if (!parser.value(out)) return false;
    parser.ws();
    if (parser.p != parser.end) { error = "trailing data"; return false; }
    return true;
}

void Json::dumpTo(std::string& out, int indent, int depth) const {
    auto pad = [&](int d) { if (indent >= 0) out.append(d * indent, ' '); };
    switch (type_) {
        case Type::Null: out += "null"; break;
        case Type::Bool: out += bool_ ? "true" : "false"; break;
        case Type::Number: {
            if (std::isfinite(number_) && number_ == std::floor(number_) && std::abs(number_) < 1e15)
                out += std::to_string((long long)number_);
            else { char buf[40]; std::snprintf(buf, sizeof buf, "%.10g", number_); out += buf; }
            break;
        }
        case Type::String: out += escape(string_); break;
        case Type::Array: {
            out += "[";
            for (size_t i = 0; i < array_.size(); ++i) {
                if (i) out += ",";
                if (indent >= 0) { out += "\n"; pad(depth + 1); }
                array_[i].dumpTo(out, indent, depth + 1);
            }
            if (indent >= 0 && !array_.empty()) { out += "\n"; pad(depth); }
            out += "]";
            break;
        }
        case Type::Object: {
            out += "{";
            bool first = true;
            for (const auto& [k, v] : object_) {
                if (!first) out += ",";
                first = false;
                if (indent >= 0) { out += "\n"; pad(depth + 1); }
                out += escape(k);
                out += indent >= 0 ? ": " : ":";
                v.dumpTo(out, indent, depth + 1);
            }
            if (indent >= 0 && !object_.empty()) { out += "\n"; pad(depth); }
            out += "}";
            break;
        }
    }
}

std::string Json::dump(int indent) const {
    std::string out;
    dumpTo(out, indent, 0);
    return out;
}
} // namespace urgb
