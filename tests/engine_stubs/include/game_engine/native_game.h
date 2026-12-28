#pragma once
#include <cstdint>
namespace game_engine {
struct NativeGameApi {
 std::uint32_t game_id;
 const char* name;
 void (*init)();
 void (*start_demo)();
 void (*start_play)();
 bool (*is_over)();
 bool (*tickets_done)();
 void (*mouse_input)(std::int16_t,std::int16_t,std::uint8_t);
 void (*update)();
 void (*draw)(std::uint16_t* framebuffer);
 bool (*bind_assets)(void* asset_package);
 void (*set_settings)(std::uint32_t duration_seconds,std::uint32_t ticket_divider);
 void (*draw_line)(std::uint16_t* line, std::int16_t y) = nullptr;
 void (*button_input)(std::uint32_t events) = nullptr;
 bool (*setup_is_open)() = nullptr;
 bool (*bind_audio_directory)(const char* directory) = nullptr;
};
const NativeGameApi* find_native_game(std::uint32_t game_id);
}