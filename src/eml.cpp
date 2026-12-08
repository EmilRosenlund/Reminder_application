#include "eml.h"

#include <fstream>

namespace eml {

namespace {

std::string ReadAll(const std::wstring& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return {};
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

int CharsetToCodePage(const std::string& cs) {
    std::string lower;
    for (char c : cs) lower.push_back((char)tolower((unsigned char)c));
    if (lower == "utf-8" || lower == "utf8") return CP_UTF8;
    if (lower == "utf-16" || lower == "utf16" || lower == "unicode") return 1200;
    if (lower == "us-ascii" || lower == "ascii") return 20127;
    if (lower == "iso-8859-1" || lower == "latin1" || lower == "iso8859-1") return 28591;
    if (lower == "windows-1252" || lower == "cp1252") return 1252;
    return 1252;
}

std::wstring Convert(const std::string& bytes, int cp) {
    if (bytes.empty()) return {};
    int n = ::MultiByteToWideChar((UINT)cp, 0, bytes.data(), (int)bytes.size(), nullptr, 0);
    if (n <= 0 && cp != 1252) {
        cp = 1252;
        n = ::MultiByteToWideChar((UINT)cp, 0, bytes.data(), (int)bytes.size(), nullptr, 0);
    }
    if (n <= 0) return {};
    std::wstring out((size_t)n, L'\0');
    ::MultiByteToWideChar((UINT)cp, 0, bytes.data(), (int)bytes.size(), out.data(), n);
    return out;
}

// Real mailers often label UTF-8 payloads as latin-1/windows-1252. If the bytes
// are valid UTF-8 with at least one multi-byte sequence, prefer UTF-8.
bool LooksLikeUtf8(const std::string& s) {
    bool multi = false;
    size_t i = 0;
    while (i < s.size()) {
        unsigned char c = (unsigned char)s[i];
        if (c < 0x80) {
            ++i;
            continue;
        }
        int extra = 0;
        if ((c & 0xE0) == 0xC0) extra = 1;
        else if ((c & 0xF0) == 0xE0) extra = 2;
        else if ((c & 0xF8) == 0xF0) extra = 3;
        else return false;
        if (i + extra >= s.size()) return false;
        for (int k = 1; k <= extra; ++k) {
            if (((unsigned char)s[i + k] & 0xC0) != 0x80) return false;
        }
        multi = true;
        i += extra + 1;
    }
    return multi;
}

std::string Base64Decode(const std::string& in) {
    static int8_t table[256];
    static bool init = false;
    if (!init) {
        for (int i = 0; i < 256; ++i) table[i] = -1;
        const char* alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        for (int i = 0; i < 64; ++i) table[(unsigned char)alphabet[i]] = (int8_t)i;
        init = true;
    }
    std::string out;
    int val = 0, bits = 0;
    for (unsigned char c : in) {
        if (c == '=') break;
        int8_t d = table[c];
        if (d < 0) continue;
        val = (val << 6) | d;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back((char)((val >> bits) & 0xFF));
        }
    }
    return out;
}

int HexVal(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

std::string QDecode(const std::string& in) {
    std::string out;
    for (size_t i = 0; i < in.size(); ++i) {
        if (in[i] == '_') {
            out.push_back(' ');
        } else if (in[i] == '=' && i + 2 < in.size()) {
            int hi = HexVal(in[i + 1]);
            int lo = HexVal(in[i + 2]);
            if (hi >= 0 && lo >= 0) {
                out.push_back((char)((hi << 4) | lo));
                i += 2;
            } else {
                out.push_back(in[i]);
            }
        } else {
            out.push_back(in[i]);
        }
    }
    return out;
}

std::string WsCollapse(const std::string& s) {
    std::string out;
    bool space = false;
    for (char c : s) {
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            space = true;
            continue;
        }
        if (space && !out.empty()) out.push_back(' ');
        space = false;
        out.push_back(c);
    }
    return out;
}

}  // namespace

std::wstring DecodeHeader(const std::wstring& raw) {
    std::string text = core::WideToUtf8(raw);
    std::string out;
    size_t i = 0;
    while (i < text.size()) {
        // find "=?"
        if (text[i] == '=' && i + 1 < text.size() && text[i + 1] == '?') {
            size_t p1 = text.find('?', i + 2);  // end of charset
            size_t p2 = (p1 == std::string::npos) ? std::string::npos : text.find('?', p1 + 1);
            size_t payloadStart = (p2 == std::string::npos) ? std::string::npos : p2 + 1;
            size_t end = (payloadStart == std::string::npos)
                             ? std::string::npos
                             : text.find("?=", payloadStart);
            if (p1 != std::string::npos && p2 != std::string::npos &&
                payloadStart != std::string::npos && end != std::string::npos) {
                std::string charset = text.substr(i + 2, p1 - (i + 2));
                char enc = text[p1 + 1];
                std::string payload = text.substr(payloadStart, end - payloadStart);
                std::string bytes = (enc == 'Q' || enc == 'q') ? QDecode(payload) : Base64Decode(payload);
                int cp = CharsetToCodePage(charset);
                if ((cp == 28591 || cp == 1252) && LooksLikeUtf8(bytes)) cp = CP_UTF8;
                out += core::WideToUtf8(Convert(bytes, cp));
                i = end + 2;
                continue;
            }
        }
        out.push_back(text[i++]);
    }
    // Header values that are not RFC2047 encoded are usually UTF-8 these days.
    std::wstring wide = Convert(WsCollapse(out), CP_UTF8);
    return core::Trim(wide);
}

std::wstring SenderDisplayName(const std::wstring& fromHeader) {
    std::wstring s = core::Trim(fromHeader);
    if (s.empty()) return L"";
    size_t lt = s.find(L'<');
    if (lt != std::wstring::npos) {
        std::wstring name = core::Trim(s.substr(0, lt));
        // drop surrounding quotes
        if (name.size() >= 2 && name.front() == L'"' && name.back() == L'"')
            name = name.substr(1, name.size() - 2);
        if (!name.empty()) return name;
        size_t gt = s.find(L'>', lt);
        if (gt != std::wstring::npos) return s.substr(lt + 1, gt - lt - 1);
        return s;
    }
    return s;
}

std::wstring SubjectFromFileName(const std::wstring& fileName) {
    std::wstring name = fileName;
    size_t slash = name.find_last_of(L"\\/");
    if (slash != std::wstring::npos) name = name.substr(slash + 1);
    size_t dot = name.find_last_of(L'.');
    if (dot != std::wstring::npos && dot > 0) name = name.substr(0, dot);
    // Strip an Outlook "Subject - RE/" style prefix only when it is part of a saved name.
    return core::Trim(name);
}

Meta ReadEml(const std::wstring& path) {
    Meta meta;
    std::string data = ReadAll(path);
    if (data.empty()) return meta;
    // Strip a UTF-8 BOM: otherwise the first header name would not match.
    if (data.size() >= 3 && (unsigned char)data[0] == 0xEF && (unsigned char)data[1] == 0xBB &&
        (unsigned char)data[2] == 0xBF) {
        data.erase(0, 3);
    }

    // Only the header block matters; stop at the first blank line.
    size_t bodyPos = data.find("\r\n\r\n");
    size_t altPos = data.find("\n\n");
    size_t headerEnd = data.size();
    if (bodyPos != std::string::npos) headerEnd = bodyPos;
    if (altPos != std::string::npos && altPos < headerEnd) headerEnd = altPos;

    std::vector<std::string> lines;
    std::string current;
    for (size_t i = 0; i < headerEnd; ++i) {
        char c = data[i];
        if (c == '\n') {
            lines.push_back(current);
            current.clear();
        } else if (c != '\r') {
            current.push_back(c);
        }
    }
    if (!current.empty()) lines.push_back(current);

    // Unfold continuation lines.
    std::vector<std::string> headers;
    for (const std::string& line : lines) {
        if (!line.empty() && (line[0] == ' ' || line[0] == '\t') && !headers.empty()) {
            headers.back() += " " + line;
        } else if (!line.empty()) {
            headers.push_back(line);
        }
    }

    for (const std::string& h : headers) {
        size_t colon = h.find(':');
        if (colon == std::string::npos) continue;
        std::string name = h.substr(0, colon);
        std::string value = h.substr(colon + 1);
        std::string lower;
        for (char c : name) lower.push_back((char)tolower((unsigned char)c));
        if (lower == "subject" && meta.subject.empty()) {
            meta.subject = DecodeHeader(core::Utf8ToWide(value));
        } else if (lower == "from" && meta.from.empty()) {
            meta.from = DecodeHeader(core::Utf8ToWide(value));
        }
    }

    meta.from = SenderDisplayName(meta.from);
    if (meta.subject.empty()) meta.subject = SubjectFromFileName(path);
    meta.valid = !meta.subject.empty();
    return meta;
}

}  // namespace eml
