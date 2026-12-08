// store.h - JSON persistence for AppState + the local email cache.
#pragma once

#include "core.h"
#include "model.h"

namespace store {

std::wstring DataDir();
std::wstring EmailDir();
std::wstring StatePath();

AppState Load();
void     Save(const AppState& state);

// Copies an on-disk email into the cache and returns the new path.
std::wstring CacheEmailFile(const std::wstring& sourcePath);
// Writes raw bytes (Outlook virtual file / FileContents stream) into the cache.
std::wstring CacheEmailBytes(const std::wstring& originalName, const std::vector<uint8_t>& bytes);

// Deletes a cached email that is no longer referenced.
void RemoveCachedEmail(const std::wstring& path);

}  // namespace store
