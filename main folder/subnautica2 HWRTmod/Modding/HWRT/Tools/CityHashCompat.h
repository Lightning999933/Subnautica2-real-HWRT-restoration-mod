#pragma once
#include <cstdint>
#include <cstring>
using uint8 = std::uint8_t;
using uint32 = std::uint32_t;
using uint64 = std::uint64_t;
#define CORE_API
struct FPlatformMemory {
    static void* Memcpy(void* destination, const void* source, size_t size) { return std::memcpy(destination, source, size); }
};
