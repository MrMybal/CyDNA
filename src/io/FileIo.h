// CyDNA — Internal: whole files, read and written the same way everywhere.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#pragma once

#include "cydna/core/Status.h"

#include <filesystem>
#include <span>
#include <string_view>
#include <vector>

namespace cydna {

/// Replaces the file in one step: it is written beside, flushed to the disk, then renamed. Whatever happens
/// during the save, the file is the old one or the new one, complete.
Status saveFile(const std::filesystem::path& path, std::span<const cysokl::u8> bytes);
Status saveFile(const std::filesystem::path& path, std::string_view text);

Status loadFile(const std::filesystem::path& path, std::vector<cysokl::u8>& outBytes);

}  // namespace cydna
