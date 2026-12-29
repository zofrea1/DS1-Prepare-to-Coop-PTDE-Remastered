// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

// The games' save files are one kind: a "BND4" archive, whose entries carry the MD5 of their contents in their first 16 bytes
// (Remastered's DRAKS0005: ten characters and one more entry; read in nine saves of three accounts, 2026-12-29).
namespace savewhole {

// Every entry lies inside the file and matches its MD5. An empty, short or torn file does not. `why` says what is wrong.
bool whole(const std::vector<uint8_t>& file, std::string* why);

}  // namespace savewhole
