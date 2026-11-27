#include "Hash/CityHash.h"
#include <cstring>
extern "C" __declspec(dllexport) uint64 HashName(const char* name) {
    return CityHash64WithSeed(name, static_cast<uint32>(std::strlen(name)), 0);
}
