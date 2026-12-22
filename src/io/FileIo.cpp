// CyDNA — Whole files, read and written the same way everywhere.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "FileIo.h"

#include <cysokl/io/FileSystem.h>

#include <fstream>
#include <string>
#include <system_error>

namespace cydna {

Status saveFile(const std::filesystem::path& path, std::span<const cysokl::u8> bytes) {
    std::u8string name;
    try {
        name = path.u8string();
    } catch (const std::system_error&) {
        return Status::IoError;  // a name that is not valid Unicode
    }
    const cysokl::Path target(std::string_view(reinterpret_cast<const char*>(name.data()), name.size()));
    return cysokl::fs::writeFileAtomic(target, {bytes.data(), bytes.size()}).ok() ? Status::Ok : Status::IoError;
}

Status saveFile(const std::filesystem::path& path, std::string_view text) {
    return saveFile(path, std::span(reinterpret_cast<const cysokl::u8*>(text.data()), text.size()));
}

Status loadFile(const std::filesystem::path& path, std::vector<cysokl::u8>& outBytes) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) return Status::IoError;
    const std::streamoff size = f.tellg();
    if (size < 0) return Status::IoError;
    f.seekg(0, std::ios::beg);
    outBytes.resize(static_cast<std::size_t>(size));
    if (size > 0 && !f.read(reinterpret_cast<char*>(outBytes.data()), size)) return Status::IoError;
    return Status::Ok;
}

}  // namespace cydna
