// CyDNA — Status codes (no exceptions on hot paths).
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#pragma once

#include <cysokl/types/Primitives.h>

namespace cydna {

enum class Status : cysokl::u32 {
    Ok = 0,
    InvalidArgument,
    OutOfMemory,
    CapacityExceeded,
    CorruptData,
    VersionMismatch,
    NotFound,
    Unsupported,
    IoError,
    NotConverged,
    TopologyMismatch,
};

constexpr bool succeeded(Status s) noexcept { return s == Status::Ok; }
constexpr bool failed(Status s) noexcept { return s != Status::Ok; }

constexpr const char* toString(Status s) noexcept {
    switch (s) {
        case Status::Ok: return "Ok";
        case Status::InvalidArgument: return "InvalidArgument";
        case Status::OutOfMemory: return "OutOfMemory";
        case Status::CapacityExceeded: return "CapacityExceeded";
        case Status::CorruptData: return "CorruptData";
        case Status::VersionMismatch: return "VersionMismatch";
        case Status::NotFound: return "NotFound";
        case Status::Unsupported: return "Unsupported";
        case Status::IoError: return "IoError";
        case Status::NotConverged: return "NotConverged";
        case Status::TopologyMismatch: return "TopologyMismatch";
    }
    return "Unknown";
}

}  // namespace cydna
