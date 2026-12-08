// Manual harness: checks .eml header parsing without touching the UI.
#include "../src/core.h"
#include "../src/eml.h"

#include <cstdio>
#include <fstream>

namespace {

void WriteEml(const std::wstring& path, const std::string& body) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    f.write(body.data(), (std::streamsize)body.size());
}

void Print(const char* label, const std::wstring& value) {
    std::printf("%-10s %s\n", label, core::WideToUtf8(value).c_str());
}

}  // namespace

int main() {
    ::SetConsoleOutputCP(CP_UTF8);

    const std::wstring p1 = L"C:\\Users\\emilr\\AppData\\Local\\Temp\\opencode\\t1.eml";
    WriteEml(p1,
             "From: \"Andersen, Jonas\" <jonas.andersen@company.com>\r\n"
             "Subject: =?utf-8?Q?Q4_Budget_=C3=A6ndringer_=E2=80=93_sign-off?=\r\n"
             "Date: Thu, 3 Dec 2026 09:15:00 +0100\r\n"
             "MIME-Version: 1.0\r\n"
             "Content-Type: text/plain; charset=utf-8\r\n"
             "\r\n"
             "Hello\r\n");

    const std::wstring p2 = L"C:\\Users\\emilr\\AppData\\Local\\Temp\\opencode\\t2.eml";
    WriteEml(p2,
             "From: finance@company.com\r\n"
             "Subject: This is a long subject that was\r\n"
             " folded across two header lines\r\n"
             "Received: from example\r\n"
             "\r\n"
             "body\r\n");

    const std::wstring p3 = L"C:\\Users\\emilr\\AppData\\Local\\Temp\\opencode\\t3.eml";
    WriteEml(p3,
             "From: =?iso-8859-1?B?SsO4cmdlbg==?= <j@x.dk>\r\n"
             "Subject: =?utf-8?B?TcO4ZGUgb20gw6ZkcmlnZQ==?=\r\n"
             "\r\n");

    for (const auto& p : {p1, p2, p3}) {
        eml::Meta m = eml::ReadEml(p);
        Print("subject:", m.subject);
        Print("from:", m.from);
        Print("valid:", m.valid ? L"yes" : L"no");
        std::printf("----\n");
    }

    Print("filename:", eml::SubjectFromFileName(L"C:\\temp\\Budget sign-off.msg"));
    Print("sender:", eml::SenderDisplayName(L"Jane Doe <jane@example.com>"));
    Print("sender2:", eml::SenderDisplayName(L"plain@example.com"));
    return 0;
}
