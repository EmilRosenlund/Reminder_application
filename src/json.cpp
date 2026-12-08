#include "json.h"

#include <cstdlib>

namespace {

struct Parser {
    std::wstring_view t;
    size_t i = 0;
    bool ok = true;

    explicit Parser(std::wstring_view text) : t(text) {}

    void Ws() {
        while (i < t.size()) {
            wchar_t c = t[i];
            if (c == L' ' || c == L'\t' || c == L'\r' || c == L'\n') ++i;
            else break;
        }
    }

    bool Peek(wchar_t c) {
        Ws();
        return i < t.size() && t[i] == c;
    }

    bool Eat(wchar_t c) {
        Ws();
        if (i < t.size() && t[i] == c) { ++i; return true; }
        return false;
    }

    void Fail() { ok = false; }

    std::wstring ParseString() {
        std::wstring out;
        if (!Eat(L'"')) { Fail(); return out; }
        while (i < t.size()) {
            wchar_t c = t[i++];
            if (c == L'"') return out;
            if (c != L'\\') { out.push_back(c); continue; }
            if (i >= t.size()) { Fail(); return out; }
            wchar_t e = t[i++];
            switch (e) {
                case L'"': out.push_back(L'"'); break;
                case L'\\': out.push_back(L'\\'); break;
                case L'/': out.push_back(L'/'); break;
                case L'b': out.push_back(L'\b'); break;
                case L'f': out.push_back(L'\f'); break;
                case L'n': out.push_back(L'\n'); break;
                case L'r': out.push_back(L'\r'); break;
                case L't': out.push_back(L'\t'); break;
                case L'u': {
                    if (i + 4 > t.size()) { Fail(); return out; }
                    wchar_t hex[5]{};
                    for (int k = 0; k < 4; ++k) hex[k] = t[i + k];
                    i += 4;
                    out.push_back((wchar_t)wcstoul(hex, nullptr, 16));
                    break;
                }
                default: Fail(); return out;
            }
        }
        Fail();
        return out;
    }

    Json ParseValue() {
        Ws();
        Json v;
        if (i >= t.size()) { Fail(); return v; }
        wchar_t c = t[i];
        if (c == L'{') {
            v.type = Json::Type::Obj;
            ++i;
            if (Eat(L'}')) return v;
            for (;;) {
                std::wstring key = ParseString();
                if (!ok) return v;
                if (!Eat(L':')) { Fail(); return v; }
                v.obj.emplace_back(std::move(key), ParseValue());
                if (!ok) return v;
                if (Eat(L',')) continue;
                if (Eat(L'}')) break;
                Fail();
                return v;
            }
            return v;
        }
        if (c == L'[') {
            v.type = Json::Type::Arr;
            ++i;
            if (Eat(L']')) return v;
            for (;;) {
                v.arr.push_back(ParseValue());
                if (!ok) return v;
                if (Eat(L',')) continue;
                if (Eat(L']')) break;
                Fail();
                return v;
            }
            return v;
        }
        if (c == L'"') {
            v.type = Json::Type::Str;
            v.str = ParseString();
            return v;
        }
        if (c == L't' && t.compare(i, 4, L"true") == 0) {
            i += 4; v.type = Json::Type::Bool; v.b = true; return v;
        }
        if (c == L'f' && t.compare(i, 5, L"false") == 0) {
            i += 5; v.type = Json::Type::Bool; v.b = false; return v;
        }
        if (c == L'n' && t.compare(i, 4, L"null") == 0) {
            i += 4; v.type = Json::Type::Null; return v;
        }
        // number
        size_t start = i;
        while (i < t.size()) {
            wchar_t ch = t[i];
            if ((ch >= L'0' && ch <= L'9') || ch == L'-' || ch == L'+' || ch == L'.' ||
                ch == L'e' || ch == L'E') {
                ++i;
            } else {
                break;
            }
        }
        if (i == start) { Fail(); return v; }
        std::wstring numStr(t.substr(start, i - start));
        v.type = Json::Type::Num;
        v.num = wcstod(numStr.c_str(), nullptr);
        return v;
    }
};

void EscapeInto(const std::wstring& s, std::wstring& out) {
    out.push_back(L'"');
    for (wchar_t c : s) {
        switch (c) {
            case L'"': out += L"\\\""; break;
            case L'\\': out += L"\\\\"; break;
            case L'\n': out += L"\\n"; break;
            case L'\r': out += L"\\r"; break;
            case L'\t': out += L"\\t"; break;
            case L'\b': out += L"\\b"; break;
            case L'\f': out += L"\\f"; break;
            default:
                if (c < 0x20) {
                    wchar_t buf[8];
                    swprintf_s(buf, L"\\u%04x", (unsigned)c);
                    out += buf;
                } else {
                    out.push_back(c);
                }
        }
    }
    out.push_back(L'"');
}

void DumpValue(const Json& v, int indent, std::wstring& out) {
    auto pad = [&](int n) { out.append((size_t)n * 2, L' '); };
    switch (v.type) {
        case Json::Type::Null: out += L"null"; break;
        case Json::Type::Bool: out += v.b ? L"true" : L"false"; break;
        case Json::Type::Num: {
            wchar_t buf[64];
            if (v.num == std::floor(v.num) && std::fabs(v.num) < 1e15)
                swprintf_s(buf, L"%lld", (long long)v.num);
            else
                swprintf_s(buf, L"%.6f", v.num);
            out += buf;
            break;
        }
        case Json::Type::Str: EscapeInto(v.str, out); break;
        case Json::Type::Arr: {
            if (v.arr.empty()) { out += L"[]"; break; }
            out += L"[\n";
            for (size_t k = 0; k < v.arr.size(); ++k) {
                pad(indent + 1);
                DumpValue(v.arr[k], indent + 1, out);
                if (k + 1 < v.arr.size()) out += L",";
                out += L"\n";
            }
            pad(indent);
            out += L"]";
            break;
        }
        case Json::Type::Obj: {
            if (v.obj.empty()) { out += L"{}"; break; }
            out += L"{\n";
            for (size_t k = 0; k < v.obj.size(); ++k) {
                pad(indent + 1);
                EscapeInto(v.obj[k].first, out);
                out += L": ";
                DumpValue(v.obj[k].second, indent + 1, out);
                if (k + 1 < v.obj.size()) out += L",";
                out += L"\n";
            }
            pad(indent);
            out += L"}";
            break;
        }
    }
}

}  // namespace

Json Json::MakeObj() { Json j; j.type = Type::Obj; return j; }
Json Json::MakeArr() { Json j; j.type = Type::Arr; return j; }
Json Json::MakeStr(std::wstring v) { Json j; j.type = Type::Str; j.str = std::move(v); return j; }
Json Json::MakeNum(double v) { Json j; j.type = Type::Num; j.num = v; return j; }
Json Json::MakeBool(bool v) { Json j; j.type = Type::Bool; j.b = v; return j; }

void Json::Set(const std::wstring& key, Json value) {
    type = Type::Obj;
    for (auto& kv : obj) {
        if (kv.first == key) { kv.second = std::move(value); return; }
    }
    obj.emplace_back(key, std::move(value));
}

const Json* Json::Get(const std::wstring& key) const {
    if (type != Type::Obj) return nullptr;
    for (const auto& kv : obj)
        if (kv.first == key) return &kv.second;
    return nullptr;
}

std::wstring Json::Str(const std::wstring& key, const std::wstring& def) const {
    const Json* v = Get(key);
    return (v && v->type == Type::Str) ? v->str : def;
}

double Json::Num(const std::wstring& key, double def) const {
    const Json* v = Get(key);
    return (v && v->type == Type::Num) ? v->num : def;
}

bool Json::Bool(const std::wstring& key, bool def) const {
    const Json* v = Get(key);
    return (v && v->type == Type::Bool) ? v->b : def;
}

std::wstring Json::Dump() const {
    std::wstring out;
    DumpValue(*this, 0, out);
    out += L"\n";
    return out;
}

Json Json::Parse(std::wstring_view text, bool* ok) {
    // Strip a UTF-8 BOM if present (converted to U+FEFF by the caller).
    if (!text.empty() && text.front() == 0xFEFF) text.remove_prefix(1);
    Parser p(text);
    Json v = p.ParseValue();
    p.Ws();
    if (p.i != text.size()) p.ok = false;
    if (ok) *ok = p.ok;
    return v;
}
