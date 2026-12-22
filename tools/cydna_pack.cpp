// CyDNA — Command line: checks a .cydnapack, and completes it with what can be computed.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "cydna/CyDNA.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>

using namespace cydna;

namespace {

int run(const std::filesystem::path& in, const std::filesystem::path& out) {
    ArchetypePack pack;
    Status st = loadArchetypePackFile(in, pack);
    if (failed(st)) {
        std::fprintf(stderr, "cannot read the pack: %s\n", toString(st));
        return 1;
    }
    const auto withoutNormals = std::count_if(pack.morphDeltas.begin(), pack.morphDeltas.end(), [](const SparseMorphDelta& m) {
        return !m.vertices.empty() && m.normalDeltas.empty();
    });
    std::printf("%s: %u vertices, %u triangles, %zu joints, %zu morphs, %u facial channels, topology version %u\n",
                pack.packName.c_str(), pack.baseMesh.vertexCount(), pack.baseMesh.triangleCount(), pack.joints.size(),
                pack.morphDeltas.size(), pack.facsChannelCount(), pack.baseMesh.topologyVersion);
    std::printf("morphs without normals: %zu\n", static_cast<std::size_t>(withoutNormals));
    if (out.empty()) return 0;

    st = computeMorphNormalDeltas(pack);
    if (succeeded(st)) st = saveArchetypePackFile(out, pack);
    if (failed(st)) {
        std::fprintf(stderr, "cannot write the pack: %s\n", toString(st));
        return 1;
    }
    std::printf("written with the normals of all the morphs\n");
    return 0;
}

}  // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
    if (argc != 2 && argc != 3) {
        std::fprintf(stderr, "cydna-pack <pack>         checks a pack and tells what it holds\n"
                             "cydna-pack <pack> <new>   also writes it again, with the normals of its morphs\n");
        return 2;
    }
    return run(argv[1], argc == 3 ? std::filesystem::path(argv[2]) : std::filesystem::path());
}
