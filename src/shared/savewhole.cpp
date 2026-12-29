// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#include "savewhole.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wincrypt.h>

#include <cstring>

#pragma comment(lib, "advapi32.lib")

namespace savewhole {
namespace {

template <class T>
T at(const std::vector<uint8_t>& file, uint64_t offset) {
    T value;
    std::memcpy(&value, file.data() + offset, sizeof(value));
    return value;
}

bool md5(HCRYPTPROV provider, const uint8_t* data, size_t size, uint8_t out[16]) {
    HCRYPTHASH hash = 0;
    if (!CryptCreateHash(provider, CALG_MD5, 0, 0, &hash)) return false;
    DWORD n = 16;
    const bool ok = CryptHashData(hash, data, static_cast<DWORD>(size), 0) &&
                    CryptGetHashParam(hash, HP_HASHVAL, out, &n, 0) && n == 16;
    CryptDestroyHash(hash);
    return ok;
}

}  // namespace

bool whole(const std::vector<uint8_t>& file, std::string* why) {
    // The header: "BND4", the number of entries at 0x0C, the size of an entry's header at 0x20; the entries' headers
    // from 0x40: the size (64 bits) at +8, the place of the contents at +0x10.
    constexpr uint64_t kHeader = 0x40, kEntry = 0x20;
    if (file.empty()) return *why = "it is empty", false;
    if (file.size() < kHeader || std::memcmp(file.data(), "BND4", 4) != 0) return *why = "it is not a save file", false;
    const uint32_t entries = at<uint32_t>(file, 0x0C);
    if (entries == 0 || entries > 64 || at<uint64_t>(file, 0x20) != kEntry || file.size() < kHeader + entries * kEntry) {
        return *why = "its list of contents is not the expected one", false;
    }
    HCRYPTPROV provider = 0;
    if (!CryptAcquireContextW(&provider, nullptr, nullptr, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT | CRYPT_SILENT)) {
        return *why = "Windows gave no way to check it (error " + std::to_string(GetLastError()) + ")", false;
    }
    bool ok = true;
    for (uint32_t i = 0; ok && i < entries; ++i) {
        const uint64_t head = kHeader + i * kEntry;
        const uint64_t size = at<uint64_t>(file, head + 8), place = at<uint32_t>(file, head + 0x10);
        if (size <= 16 || place > file.size() || size > file.size() - place) {
            *why = "it is cut short (part " + std::to_string(i + 1) + " of " + std::to_string(entries) + ")";
            ok = false;
            break;
        }
        uint8_t sum[16] = {};
        ok = md5(provider, file.data() + place + 16, static_cast<size_t>(size - 16), sum) &&
             std::memcmp(sum, file.data() + place, 16) == 0;
        if (!ok) *why = "part " + std::to_string(i + 1) + " of " + std::to_string(entries) + " does not match its checksum";
    }
    CryptReleaseContext(provider, 0);
    return ok;
}

}  // namespace savewhole
