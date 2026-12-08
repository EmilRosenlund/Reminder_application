// json.h - tiny dependency-free JSON reader/writer (UTF-8 on disk, UTF-16 in memory).
#pragma once

#include "core.h"

struct Json {
    enum class Type { Null, Bool, Num, Str, Arr, Obj };

    Type type = Type::Null;
    bool b = false;
    double num = 0.0;
    std::wstring str;
    std::vector<Json> arr;
    std::vector<std::pair<std::wstring, Json>> obj;

    Json() = default;
    static Json MakeObj();
    static Json MakeArr();
    static Json MakeStr(std::wstring v);
    static Json MakeNum(double v);
    static Json MakeBool(bool v);

    void Set(const std::wstring& key, Json value);
    const Json* Get(const std::wstring& key) const;

    std::wstring Str(const std::wstring& key, const std::wstring& def = L"") const;
    double Num(const std::wstring& key, double def = 0.0) const;
    bool Bool(const std::wstring& key, bool def = false) const;

    std::wstring Dump() const;
    static Json Parse(std::wstring_view text, bool* ok = nullptr);
};
