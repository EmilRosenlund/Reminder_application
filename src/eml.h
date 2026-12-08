// eml.h - local-only .eml header parsing (subject / sender). No network, no MIME library.
#pragma once

#include "core.h"

namespace eml {

struct Meta {
    std::wstring subject;
    std::wstring from;
    bool valid = false;
};

Meta ReadEml(const std::wstring& path);

// Decodes RFC 2047 encoded words (=?utf-8?B?...?= / =?iso-8859-1?Q?...?=).
std::wstring DecodeHeader(const std::wstring& raw);

// Turns "Jane Doe <jane@example.com>" into "Jane Doe".
std::wstring SenderDisplayName(const std::wstring& fromHeader);

// Subject from a cached .msg filename (Outlook provides the subject as the virtual filename).
std::wstring SubjectFromFileName(const std::wstring& fileName);

}  // namespace eml
