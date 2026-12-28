#pragma once
#include <cstdint>
namespace game_engine {
struct Reader {
    void* context = nullptr;
    std::uint32_t size = 0;
    bool (*read_at)(void*, std::uint32_t, void*, std::uint32_t) = nullptr;
    bool valid() const { return context != nullptr && read_at != nullptr; }
};
}