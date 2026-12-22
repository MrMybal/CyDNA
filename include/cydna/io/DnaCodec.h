// CyDNA — Versioned binary codecs for .cydna documents and .cydnapack archetype packs.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#pragma once

#include "cydna/core/Status.h"
#include "cydna/model/ArchetypePack.h"
#include "cydna/model/DnaDocument.h"

#include <filesystem>
#include <span>
#include <vector>

namespace cydna {

Status encodeDna(const DnaDocument& doc, std::vector<cysokl::u8>& outBytes);
Status decodeDna(std::span<const cysokl::u8> bytes, DnaDocument& outDoc);

/// Saving replaces a file in one step: an interruption leaves the old one, complete. IoError otherwise.
Status saveDnaFile(const std::filesystem::path& path, const DnaDocument& doc);
Status loadDnaFile(const std::filesystem::path& path, DnaDocument& outDoc);

Status encodeArchetypePack(const ArchetypePack& pack, std::vector<cysokl::u8>& outBytes);
Status decodeArchetypePack(std::span<const cysokl::u8> bytes, ArchetypePack& outPack);

Status saveArchetypePackFile(const std::filesystem::path& path, const ArchetypePack& pack);
Status loadArchetypePackFile(const std::filesystem::path& path, ArchetypePack& outPack);

}  // namespace cydna
