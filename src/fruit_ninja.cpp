#include "game_engine/native_game.h"
#include "game_engine/gpak.h"

#include "game_engine/ticket_service.h"
#include "ff.h"
#include <cstdio>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>

namespace game_engine {
namespace {
constexpr std::uint32_t kGameId = 0x46524E4Au; // FRNJ
constexpr int kWidth = 320;
constexpr int kHeight = 240;
constexpr int kHudHeight = 22;
constexpr int kAssetSourceSize = 64;
constexpr int kSpriteCacheSize = 48;
constexpr int kMaxObjects = 8;
constexpr std::uint32_t kDefaultGameDurationSeconds = 240u;
constexpr std::uint32_t kFruitSpawnFrames = 48u;
constexpr std::uint32_t kBombSpawnFrames = 150u;
constexpr std::uint32_t kComboWindowFrames = 45u;
constexpr std::uint32_t kAssetApple = 1001u;
constexpr std::uint32_t kAssetOrange = 1002u;
constexpr std::uint32_t kAssetWatermelon = 1003u;
constexpr std::uint32_t kAssetBomb = 1004u;
constexpr std::array<std::uint32_t, 4> kAssetIds{
    kAssetApple, kAssetOrange, kAssetWatermelon, kAssetBomb
};
constexpr std::uint8_t kMouseLeft = 1u;

struct GameObject {
    float x = 0, y = 0, vx = 0, vy = 0;
    std::uint8_t type = 0; // 0..2 fruit, 3 bomb
    bool active = false;
};
struct TrailPoint { int x = 0, y = 0; std::uint8_t life = 0; };
struct Particle { float x = 0, y = 0, vx = 0, vy = 0; std::uint16_t color = 0xFFFFu; std::uint8_t life = 0; };

alignas(4) std::array<std::uint16_t, 4 * kSpriteCacheSize * kSpriteCacheSize> asset_pixels{};
std::array<GameObject, kMaxObjects> objects{};
std::array<TrailPoint, 8> trail{};
std::array<Particle, 20> particles{};
std::uint32_t frame = 0, score = 0, combo = 0, last_slice_frame = 0;
std::uint32_t random_state = 0x91E10DA5u;
std::uint32_t spawn_timer = 0, bomb_timer = 0, demo_frame = 0;
int cursor_x = kWidth / 2, cursor_y = kHeight / 2;
int previous_x = cursor_x, previous_y = cursor_y;
bool demo = true, over = false, assets_ready = false;
bool selection_active = false, previous_demo_left = false;
bool start_available = false;
bool settings_open = false, settings_editing = false, settings_save_error = false;
unsigned settings_selected = 0;
std::uint32_t game_duration_seconds = kDefaultGameDurationSeconds;
std::uint32_t ticket_divider = 5u;
bool ticket_payout_started = false;
struct GameSettings { std::uint32_t duration = kDefaultGameDurationSeconds; std::uint32_t divider = 5u; };
GameSettings saved_settings{}, working_settings{};
constexpr char kSettingsPath[] = "0:/GAMES/FRUIT_NINJA.ini";
constexpr char kSettingsTempPath[] = "0:/GAMES/FRUIT_NINJA.tmp";
constexpr char kSettingsBackupPath[] = "0:/GAMES/FRUIT_NINJA.bak";
constexpr std::uint32_t kMinDurationSeconds = 60u, kMaxDurationSeconds = 1800u;
constexpr std::uint32_t kMinTicketDivider = 1u, kMaxTicketDivider = 100u;
constexpr std::uint32_t kStart = 1u << 0, kSetup = 1u << 1, kUp = 1u << 2, kDown = 1u << 3;


void draw_digit(std::uint16_t* line, int y, int x, unsigned digit, std::uint16_t color);
void draw_text_row(std::uint16_t* line, int y, const char* text, int x, int top, std::uint16_t color);
bool remove_settings_file(const char* path) {
    FILINFO info{};
    const FRESULT result = f_stat(path, &info);
    if (result == FR_NO_FILE || result == FR_NO_PATH) return true;
    return result == FR_OK && f_unlink(path) == FR_OK;
}
bool read_game_settings(const char* path, GameSettings& settings) {
    FIL file{};
    if (f_open(&file, path, FA_READ) != FR_OK) return false;
    char data[128]{};
    UINT bytes = 0;
    const FRESULT read_result = f_read(&file, data, sizeof(data) - 1u, &bytes);
    const FRESULT close_result = f_close(&file);
    if (read_result != FR_OK || close_result != FR_OK || bytes >= sizeof(data) - 1u) return false;
    data[bytes] = 0;
    unsigned duration = 0, divider = 0;
    char extra = 0;
    if (std::sscanf(data, "[GAME]\r\nDurationSeconds=%u\r\nTicketDivider=%u\r\n%c",
                    &duration, &divider, &extra) != 2) return false;
    if (duration < kMinDurationSeconds || duration > kMaxDurationSeconds ||
        divider < kMinTicketDivider || divider > kMaxTicketDivider) return false;
    settings.duration = duration;
    settings.divider = divider;
    return true;
}
void load_game_settings() {
    GameSettings candidate{};
    if (read_game_settings(kSettingsPath, candidate)) {
        saved_settings = candidate;
        (void)remove_settings_file(kSettingsTempPath);
        (void)remove_settings_file(kSettingsBackupPath);
    } else if (read_game_settings(kSettingsBackupPath, candidate)) {
        (void)remove_settings_file(kSettingsPath);
        (void)f_rename(kSettingsBackupPath, kSettingsPath);
        saved_settings = candidate;
        (void)remove_settings_file(kSettingsTempPath);
    } else if (read_game_settings(kSettingsTempPath, candidate)) {
        (void)remove_settings_file(kSettingsPath);
        (void)f_rename(kSettingsTempPath, kSettingsPath);
        saved_settings = candidate;
    } else {
        saved_settings = GameSettings{};
    }
    working_settings = saved_settings;
    game_duration_seconds = saved_settings.duration;
    ticket_divider = saved_settings.divider;
}
bool save_game_settings(const GameSettings& settings) {
    char data[96]{};
    const int length = std::snprintf(data, sizeof(data),
        "[GAME]\r\nDurationSeconds=%lu\r\nTicketDivider=%lu\r\n",
        static_cast<unsigned long>(settings.duration),
        static_cast<unsigned long>(settings.divider));
    if (length <= 0 || static_cast<std::size_t>(length) >= sizeof(data)) return false;
    if (!remove_settings_file(kSettingsTempPath)) return false;
    FIL file{};
    if (f_open(&file, kSettingsTempPath, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return false;
    UINT written = 0;
    const FRESULT write_result = f_write(&file, data, static_cast<UINT>(length), &written);
    const FRESULT sync_result = write_result == FR_OK && written == static_cast<UINT>(length)
        ? f_sync(&file) : FR_INT_ERR;
    const FRESULT close_result = f_close(&file);
    if (write_result != FR_OK || sync_result != FR_OK || close_result != FR_OK ||
        written != static_cast<UINT>(length)) return false;
    GameSettings verify{};
    if (!read_game_settings(kSettingsTempPath, verify) ||
        verify.duration != settings.duration || verify.divider != settings.divider) return false;
    FILINFO info{};
    const FRESULT stat_result = f_stat(kSettingsPath, &info);
    const bool had_primary = stat_result == FR_OK;
    if (!had_primary && stat_result != FR_NO_FILE && stat_result != FR_NO_PATH) return false;
    if (!remove_settings_file(kSettingsBackupPath)) return false;
    if (had_primary && f_rename(kSettingsPath, kSettingsBackupPath) != FR_OK) return false;
    if (f_rename(kSettingsTempPath, kSettingsPath) != FR_OK) {
        if (had_primary) (void)f_rename(kSettingsBackupPath, kSettingsPath);
        return false;
    }
    if (!read_game_settings(kSettingsPath, verify) ||
        verify.duration != settings.duration || verify.divider != settings.divider) {
        (void)remove_settings_file(kSettingsPath);
        if (had_primary) (void)f_rename(kSettingsBackupPath, kSettingsPath);
        return false;
    }
    if (had_primary) (void)remove_settings_file(kSettingsBackupPath);
    game_duration_seconds = settings.duration;
    ticket_divider = settings.divider;
    return true;
}
void draw_settings_digit(std::uint16_t* line, int y, int x, unsigned digit, int top, std::uint16_t color) {
    static constexpr std::uint8_t glyphs[10][5] = {
        {7,5,5,5,7},{2,6,2,2,7},{7,1,7,4,7},{7,1,7,1,7},{5,5,7,1,1},
        {7,4,7,1,7},{7,4,7,5,7},{7,1,1,1,1},{7,5,7,5,7},{7,5,7,1,7}
    };
    if (digit > 9u) return;
    const int row = y - top;
    if (row < 0 || row >= 10) return;
    const unsigned source_row = static_cast<unsigned>(row / 2);
    for (int col = 0; col < 3; ++col) {
        if ((glyphs[digit][source_row] & (1u << (2 - col))) == 0) continue;
        for (int sx = 0; sx < 2; ++sx) {
            const int px = x + col * 2 + sx;
            if (px >= 0 && px < kWidth) line[px] = color;
        }
    }
}
void draw_settings_line(std::uint16_t* line, int y) {
    for (int x = 0; x < kWidth; ++x) line[x] = 0x2104u;
    if (y < 32 || y > 220) return;
    for (int x = 24; x <= 296; ++x)
        line[x] = (y == 32 || y == 220 || x == 24 || x == 296) ? 0x7BEFu : 0x2104u;
    draw_text_row(line, y, "GAME SETTINGS", 112, 48, 0x07FFu);
    const char* labels[3] = {"GAME TIME", "TICKET DIVIDER", "SAVE AND EXIT"};
    for (unsigned i = 0; i < 3; ++i) {
        const int top = 88 + static_cast<int>(i) * 34;
        if (i == settings_selected && y >= top - 5 && y <= top + 18)
            for (int x = 36; x < 284; ++x) line[x] = 0x4010u;
        draw_text_row(line, y, labels[i], 48, top, i == settings_selected ? 0x07FFu : 0xFFFFu);
    }
    if (y >= 90 && y < 105) {
        const unsigned minutes = working_settings.duration / 60u;
        draw_settings_digit(line, y, 250, (minutes / 10u) % 10u, 90, 0xFFE0u);
        draw_settings_digit(line, y, 260, minutes % 10u, 90, 0xFFE0u);
    }
    if (y >= 124 && y < 139) {
        draw_settings_digit(line, y, 250, (working_settings.divider / 100u) % 10u, 124, 0xFFE0u);
        draw_settings_digit(line, y, 260, (working_settings.divider / 10u) % 10u, 124, 0xFFE0u);
        draw_settings_digit(line, y, 270, working_settings.divider % 10u, 124, 0xFFE0u);
    }
    draw_text_row(line, y, settings_editing ? "UP DOWN CHANGE ENTER OK" : "UP DOWN SELECT ENTER EDIT",
                  46, 190, 0xFFFFu);
    if (settings_save_error) draw_text_row(line, y, "SAVE ERROR", 132, 174, 0xF800u);
}

std::uint32_t random_next() {
    random_state ^= random_state << 13;
    random_state ^= random_state >> 17;
    random_state ^= random_state << 5;
    return random_state;
}

std::uint32_t mode_duration() { return game_duration_seconds * 60u; }

void reset_round() {
    frame = score = combo = last_slice_frame = 0;
    ticket_payout_started = false;
    spawn_timer = 0;
    bomb_timer = 0;
    over = false;
    for (auto& object : objects) object = {};
    for (auto& point : trail) point = {};
    for (auto& particle : particles) particle = {};
}

void spawn_object(bool bomb) {
    for (auto& object : objects) {
        if (object.active) continue;
        object.active = true;
        object.type = bomb ? 3u : static_cast<std::uint8_t>(random_next() % 3u);
        object.x = static_cast<float>(24u + random_next() % 272u);
        object.y = static_cast<float>(kHeight + 8);
        object.vx = static_cast<float>(static_cast<int>(random_next() % 9u) - 4) * 0.45f;
        object.vy = -static_cast<float>(5u + random_next() % 4u);
        return;
    }
}

bool segment_hits_circle(int x1, int y1, int x2, int y2, float cx, float cy, float radius) {
    const float dx = static_cast<float>(x2 - x1);
    const float dy = static_cast<float>(y2 - y1);
    const float length2 = dx * dx + dy * dy;
    float t = length2 > 0.0f
        ? ((cx - static_cast<float>(x1)) * dx + (cy - static_cast<float>(y1)) * dy) / length2
        : 0.0f;
    t = std::max(0.0f, std::min(1.0f, t));
    const float px = static_cast<float>(x1) + t * dx;
    const float py = static_cast<float>(y1) + t * dy;
    const float ox = cx - px, oy = cy - py;
    return ox * ox + oy * oy <= radius * radius;
}

void emit_slice_burst(const GameObject& object) {
    static constexpr std::uint16_t colors[] = {0xFFE0u, 0x07E0u, 0xFFFFu, 0xFD20u, 0xF800u};
    for (auto& p : particles) {
        if (p.life) continue;
        const std::uint32_t r = random_next();
        p.x = object.x; p.y = object.y;
        p.vx = static_cast<float>(static_cast<int>(r & 15u) - 7) * 0.34f;
        p.vy = -1.2f - static_cast<float>((r >> 8) & 7u) * 0.38f;
        p.color = colors[(r >> 16) % 5u];
        p.life = static_cast<std::uint8_t>(12u + ((r >> 24) & 7u));
    }
}

void slice_objects(int x1, int y1, int x2, int y2) {
    unsigned sliced = 0;
    for (auto& object : objects) {
        if (!object.active || !segment_hits_circle(x1, y1, x2, y2, object.x, object.y, 15.0f))
            continue;
        object.active = false;
        emit_slice_burst(object);
        if (object.type == 3u) {
            combo = 0;
            score = score > 10u ? score - 10u : 0u;
            continue;
        }
        ++sliced;
        ++score;
    }
    if (sliced) {
        if (frame - last_slice_frame <= kComboWindowFrames) ++combo;
        else combo = 1;
        if (combo >= 2u) score += combo * sliced;
        last_slice_frame = frame;
    }
}

bool bind_assets(void* source) {
    assets_ready = false;
    auto* package = static_cast<Gpak*>(source);
    if (!package || !package->valid()) return false;
    std::array<SpriteInfo, kAssetIds.size()> sprites{};
    for (std::size_t i = 0; i < kAssetIds.size(); ++i) {
        if (!package->find_sprite(kAssetIds[i], sprites[i]) ||
            sprites[i].width != kAssetSourceSize ||
            sprites[i].height != kAssetSourceSize ||
            !sprites[i].has_transparency || sprites[i].transparent_color != 0xF81Fu)
            return false;
    }

    // Keep a 48x48 RGB565 cache in SRAM instead of four 64x64 sprites.
    // The source package remains 64x64; downsampling happens once, before DVI scanout.
    std::array<std::uint16_t, kAssetSourceSize> source_row{};
    for (std::size_t i = 0; i < kAssetIds.size(); ++i) {
        auto* destination = asset_pixels.data() + i * kSpriteCacheSize * kSpriteCacheSize;
        for (int y = 0; y < kSpriteCacheSize; ++y) {
            const auto source_y = static_cast<std::uint16_t>(
                y * kAssetSourceSize / kSpriteCacheSize);
            if (!package->read_sprite_row(sprites[i], source_y,
                                          source_row.data(), source_row.size())) {
                assets_ready = false;
                return false;
            }
            for (int x = 0; x < kSpriteCacheSize; ++x) {
                const int source_x = x * kAssetSourceSize / kSpriteCacheSize;
                destination[y * kSpriteCacheSize + x] = source_row[source_x];
            }
        }
    }
    assets_ready = true;
    return true;
}

void start_demo() {
    demo = true;
    demo_frame = 0;
    selection_active = true;
    start_available = false;
    previous_demo_left = false;
    reset_round();
}
void start_play() {
    demo = false;
    selection_active = false;
    previous_demo_left = false;
    previous_x = cursor_x;
    previous_y = cursor_y;
    reset_round();
}
void init() {
    load_game_settings();
    demo = true;
    selection_active = true;
    start_available = false;
    previous_demo_left = false;
    cursor_x = previous_x = kWidth / 2;
    cursor_y = previous_y = kHeight / 2;
    reset_round();
}

void mouse_input(std::int16_t dx, std::int16_t dy, std::uint8_t buttons) {
    previous_x = cursor_x;
    previous_y = cursor_y;
    cursor_x = std::max(2, std::min(kWidth - 3, cursor_x + dx));
    cursor_y = std::max(kHudHeight + 2, std::min(kHeight - 3, cursor_y + dy));
    const bool pressed = (buttons & kMouseLeft) != 0;
    if (settings_open) return;
    if (!demo && !over && pressed) slice_objects(previous_x, previous_y, cursor_x, cursor_y);
    if (pressed) {
        for (std::size_t i = trail.size() - 1; i > 0; --i) trail[i] = trail[i - 1];
        trail[0] = {cursor_x, cursor_y, 7};
    }
}

bool demo_mouse_input(std::int16_t dx, std::int16_t dy, std::uint8_t buttons,
                      bool can_start) {
    if (!demo || settings_open) return false;
    previous_x = cursor_x;
    previous_y = cursor_y;
    cursor_x = std::max(2, std::min(kWidth - 3, cursor_x + dx));
    cursor_y = std::max(kHudHeight + 2, std::min(kHeight - 3, cursor_y + dy));

    const bool pressed = (buttons & kMouseLeft) != 0;
    const bool clicked = pressed && !previous_demo_left;
    previous_demo_left = pressed;

    // Keep the game-owned mode menu visible even before a credit is available.
    // Credit availability only gates START; it must not gate mode selection.
    start_available = can_start;
    selection_active = true;
    if (!clicked) return false;

    return start_available && cursor_x >= 110 && cursor_x <= 210 &&
           cursor_y >= 178 && cursor_y <= 207;
}

void button_input(std::uint32_t events) {
    if (settings_open) {
        if (events & kSetup) {
            working_settings = saved_settings;
            game_duration_seconds = saved_settings.duration;
            ticket_divider = saved_settings.divider;
            settings_open = false;
            settings_editing = false;
            settings_save_error = false;
            return;
        }
        if (events & kStart) {
            if (settings_selected == 2u && !settings_editing) {
                if (save_game_settings(working_settings)) {
                    saved_settings = working_settings;
                    settings_open = false;
                    settings_save_error = false;
                } else settings_save_error = true;
            } else settings_editing = !settings_editing;
            return;
        }
        if (events & (kUp | kDown)) {
            const int direction = (events & kUp) ? 1 : -1;
            if (!settings_editing) {
                settings_selected = direction > 0
                    ? (settings_selected == 0u ? 2u : settings_selected - 1u)
                    : (settings_selected + 1u) % 3u;
            } else if (settings_selected == 0u) {
                if (direction > 0 && working_settings.duration < kMaxDurationSeconds) working_settings.duration += 60u;
                if (direction < 0 && working_settings.duration > kMinDurationSeconds) working_settings.duration -= 60u;
                game_duration_seconds = working_settings.duration;
            } else if (settings_selected == 1u) {
                if (direction > 0 && working_settings.divider < kMaxTicketDivider) ++working_settings.divider;
                if (direction < 0 && working_settings.divider > kMinTicketDivider) --working_settings.divider;
                ticket_divider = working_settings.divider;
            }
        }
        return;
    }
    if (events & kSetup) {
        working_settings = saved_settings;
        settings_selected = 0;
        settings_editing = false;
        settings_save_error = false;
        settings_open = true;
    }
}

void update() {
    if (demo) {
        ++demo_frame;
        if (!selection_active && demo_frame % 90u == 0u) spawn_object(false);
    } else if (!over) {
        ++frame;
        if (frame >= mode_duration()) {
            over = true;
            if (!ticket_payout_started) {
                ticket_payout_started = true;
                game_engine_ticket_service_start(score / ticket_divider);
            }
        }
        if (++spawn_timer >= kFruitSpawnFrames) {
            spawn_timer = 0;
            spawn_object(false);
        }
        if (++bomb_timer >= kBombSpawnFrames) {
            bomb_timer = 0;
            spawn_object(true);
        }
    }

    for (auto& object : objects) {
        if (!object.active) continue;
        object.x += object.vx;
        object.y += object.vy;
        object.vy += 0.16f;
        if (object.y > kHeight + kSpriteCacheSize) {
            object.active = false;
        }
    }
    for (auto& point : trail) if (point.life) --point.life;
    for (auto& p : particles) {
        if (!p.life) continue;
        p.x += p.vx; p.y += p.vy; p.vy += 0.13f; --p.life;
    }
}

void draw_digit(std::uint16_t* line, int y, int x, unsigned digit, std::uint16_t color) {
    static constexpr std::uint8_t glyphs[10][5] = {
        {7,5,5,5,7},{2,6,2,2,7},{7,1,7,4,7},{7,1,7,1,7},{5,5,7,1,1},
        {7,4,7,1,7},{7,4,7,5,7},{7,1,1,1,1},{7,5,7,5,7},{7,5,7,1,7}
    };
    if (digit > 9u || y < 2 || y >= 17) return;
    const int row = (y - 2) / 3;
    const int sub = (y - 2) % 3;
    if (row >= 5 || sub == 2) return;
    for (int col = 0; col < 3; ++col)
        if (glyphs[digit][row] & (1u << (2 - col))) {
            if (x + col * 2 + 1 < kWidth) {
                line[x + col * 2] = color;
                line[x + col * 2 + 1] = color;
            }
        }
}

void draw_text_bar(std::uint16_t* line, int y) {
    if (y < 0 || y >= kHudHeight) return;
    for (int x = 0; x < kWidth; ++x) line[x] = 0x18C3u;
    const std::uint32_t shown = score % 10000u;
    for (unsigned i = 0; i < 4; ++i) {
        const unsigned divisor = i == 0 ? 1000u : i == 1 ? 100u : i == 2 ? 10u : 1u;
        draw_digit(line, y, 8 + static_cast<int>(i) * 9,
                   (shown / divisor) % 10u, 0xFFFFu);
    }
    if (demo || over) return;
    const std::uint32_t seconds_left = frame >= mode_duration() ? 0u :
        (mode_duration() - frame + 59u) / 60u;
    for (unsigned i = 0; i < 2; ++i)
        draw_digit(line, y, 260 + static_cast<int>(i) * 9,
                   (seconds_left / (i == 0 ? 10u : 1u)) % 10u, 0xFFE0u);
}


void draw_text_row(std::uint16_t* line, int y, const char* text,
                   int x, int top, std::uint16_t color) {
    static constexpr std::uint8_t font[26][7] = {
        {14,17,17,31,17,17,17}, {30,17,17,30,17,17,30},
        {14,17,16,16,16,17,14}, {30,17,17,17,17,17,30},
        {31,16,16,30,16,16,31}, {31,16,16,30,16,16,16},
        {14,17,16,23,17,17,15}, {17,17,17,31,17,17,17},
        {14,4,4,4,4,4,14}, {7,2,2,2,18,18,12},
        {17,18,20,24,20,18,17}, {16,16,16,16,16,16,31},
        {17,27,21,21,17,17,17}, {17,25,21,19,17,17,17},
        {14,17,17,17,17,17,14}, {30,17,17,30,16,16,16},
        {14,17,17,17,21,18,13}, {30,17,17,30,20,18,17},
        {15,16,16,14,1,1,30}, {31,4,4,4,4,4,4},
        {17,17,17,17,17,17,14}, {17,17,17,17,17,10,4},
        {17,17,17,21,21,21,10}, {17,17,10,4,10,17,17},
        {17,17,10,4,4,4,4}, {31,1,2,4,8,16,31}
    };
    const int row = y - top;
    if (row < 0 || row >= 7 || !text) return;
    for (int i = 0; text[i]; ++i) {
        const char ch = text[i];
        if (ch == ' ') continue;
        if (ch < 'A' || ch > 'Z') continue;
        const std::uint8_t bits = font[ch - 'A'][row];
        for (int col = 0; col < 5; ++col) {
            const int px = x + i * 6 + col;
            if ((bits & (1u << (4 - col))) && px >= 0 && px < kWidth)
                line[px] = color;
        }
    }
}

void fill_ui_rect(std::uint16_t* line, int y, int left, int right,
                  int top, int bottom, std::uint16_t fill,
                  std::uint16_t border) {
    if (y < top || y > bottom) return;
    for (int x = left; x <= right; ++x)
        if (x >= 0 && x < kWidth)
            line[x] = (y == top || y == bottom || x == left || x == right)
                ? border : fill;
}

void draw_mode_sprite(std::uint16_t* line, int y, unsigned sprite_index,
                      int center_x, int top) {
    if (!assets_ready || sprite_index >= 3) return;
    constexpr int display_size = 48;
    constexpr int display_half = display_size / 2;
    const int local_y = y - top;
    if (local_y < 0 || local_y >= display_size) return;
    const int source_y = local_y * kSpriteCacheSize / display_size;
    const auto* sprite = asset_pixels.data() +
        static_cast<std::size_t>(sprite_index) * kSpriteCacheSize * kSpriteCacheSize +
        static_cast<std::size_t>(source_y) * kSpriteCacheSize;
    const int left = center_x - display_half;
    for (int sx = 0; sx < display_size; ++sx) {
        const int px = left + sx;
        const int source_x = sx * kSpriteCacheSize / display_size;
        const std::uint16_t color = sprite[source_x];
        if (px >= 0 && px < kWidth && color != 0xF81Fu)
            line[px] = color;
    }
}

void draw_arcade_title_line(std::uint16_t* line, int y) {
    const unsigned shade = static_cast<unsigned>(y * 255 / (kHeight - 1));
    const unsigned inv = 255u - shade;
    const std::uint16_t background = static_cast<std::uint16_t>((((5u * inv + 18u * shade) / 255u) << 11) | (((14u * inv + 35u * shade) / 255u) << 5) | ((28u * inv + 31u * shade) / 255u));
    for (int x = 0; x < kWidth; ++x) {
        const unsigned glint = static_cast<unsigned>((x * 3 + y * 5 + demo_frame) & 63);
        line[x] = glint < 3u ? static_cast<std::uint16_t>(background + 0x1082u) : background;
    }

    draw_text_row(line, y, "FRUIT NINJA", 130, 24, 0xFFFFu);
    draw_text_row(line, y, "ARCADE MODE", 127, 43, 0xBDF7u);
    draw_mode_sprite(line, y, 0, 80, 78);
    draw_mode_sprite(line, y, 1, 160, 78);
    draw_mode_sprite(line, y, 2, 240, 78);
    draw_text_row(line, y, "SLICE FRUIT", 130, 143, 0xFFFFu);
    fill_ui_rect(line, y, 110, 210, 178, 207,
                 start_available ? 0x05E0u : 0x7BEFu, 0xFFFFu);
    draw_text_row(line, y, start_available ? "START" : "INSERT CREDIT",
                  start_available ? 145 : 121, 188, 0xFFFFu);
    if (y == cursor_y) {
        for (int x = cursor_x - 4; x <= cursor_x + 4; ++x)
            if (x >= 0 && x < kWidth) line[x] = 0xFFFFu;
    }
    if (y >= cursor_y - 4 && y <= cursor_y + 4 &&
        cursor_x >= 0 && cursor_x < kWidth)
        line[cursor_x] = 0xFFFFu;
}

void draw_line(std::uint16_t* line, std::int16_t row) {
    if (!line || row < 0 || row >= kHeight) return;
    const int y = row;
    if (settings_open) { draw_settings_line(line, y); return; }
    if (demo && selection_active) {
        draw_arcade_title_line(line, y);
        return;
    }
    const unsigned shade = static_cast<unsigned>(y * 255 / (kHeight - 1));
    const unsigned inv = 255u - shade;
    const std::uint16_t sky = static_cast<std::uint16_t>((((12u * inv + 25u * shade) / 255u) << 11) | (((45u * inv + 48u * shade) / 255u) << 5) | ((31u * inv + 31u * shade) / 255u));
    for (int x = 0; x < kWidth; ++x) {
        const unsigned band = static_cast<unsigned>((x + y * 3) & 31);
        line[x] = band < 2u ? static_cast<std::uint16_t>(sky + 0x0841u) : sky;
    }
    if (y >= 184) {
        const unsigned ground = static_cast<unsigned>((y - 184) * 255 / 56);
        const std::uint16_t green = static_cast<std::uint16_t>(0x3666u - (ground * 0x20u / 255u));
        for (int x = 0; x < kWidth; ++x) line[x] = green;
    }
    if (y == 182 || y == 183) for (int x = 0; x < kWidth; ++x) line[x] = 0x57E0u;
    draw_text_bar(line, y);
    if (assets_ready) {
        for (const auto& object : objects) {
            if (!object.active) continue;
            const int sprite_index = object.type;
            constexpr int render_size = 44;
            constexpr int render_half = render_size / 2;
            const int local_y = y - (static_cast<int>(object.y) - render_half);
            if (local_y < 0 || local_y >= render_size) continue;
            const int source_y = local_y * kSpriteCacheSize / render_size;
            const auto* sprite = asset_pixels.data() +
                static_cast<std::size_t>(sprite_index) * kSpriteCacheSize * kSpriteCacheSize +
                static_cast<std::size_t>(source_y) * kSpriteCacheSize;
            const int left = static_cast<int>(object.x) - render_half;
            for (int sx = 0; sx < render_size; ++sx) {
                const int screen_x = left + sx;
                if (screen_x < 0 || screen_x >= kWidth) continue;
                const int source_x = sx * kSpriteCacheSize / render_size;
                std::uint16_t color = sprite[source_x];
                if (color == 0xF81Fu) continue;
                if (sx < 14 && local_y < 14) color = static_cast<std::uint16_t>(color | 0x2104u);
                line[screen_x] = color;
            }
        }
    }
    for (const auto& p : particles) {
        if (!p.life || static_cast<int>(p.y) != y) continue;
        const int radius = p.life > 10 ? 2 : 1;
        for (int x = static_cast<int>(p.x) - radius; x <= static_cast<int>(p.x) + radius; ++x)
            if (x >= 0 && x < kWidth) line[x] = p.color;
    }
    for (const auto& point : trail) {
        if (point.life && y == point.y) {
            for (int x = point.x - 4; x <= point.x + 4; ++x)
                if (x >= 0 && x < kWidth) line[x] = 0xFFFFu;
        }
    }
    if (y == cursor_y)
        for (int x = cursor_x - 4; x <= cursor_x + 4; ++x)
            if (x >= 0 && x < kWidth) line[x] = 0xFFFFu;
    if (y >= cursor_y - 4 && y <= cursor_y + 4 && cursor_x >= 0 && cursor_x < kWidth)
        line[cursor_x] = 0xFFFFu;
}

void draw(std::uint16_t* framebuffer) {
    if (!framebuffer) return;
    for (int y = 0; y < kHeight; ++y)
        draw_line(framebuffer + y * kWidth, static_cast<std::int16_t>(y));
}

bool is_over() { return over; }
bool tickets_done() { return game_engine_ticket_service_is_done(); }
void set_settings(std::uint32_t duration, std::uint32_t divider) {
    if (duration >= kMinDurationSeconds && duration <= kMaxDurationSeconds &&
        divider >= kMinTicketDivider && divider <= kMaxTicketDivider) {
        game_duration_seconds = duration;
        ticket_divider = divider;
    }
}
bool setup_is_open() { return settings_open; }

} // namespace

const NativeGameApi* fruit_ninja_native_game() {
    static const NativeGameApi api{
        kGameId, "FRUIT_NINJA", init, start_demo, start_play,
        is_over, tickets_done, mouse_input, update, draw,
        bind_assets, set_settings, draw_line, button_input, setup_is_open, nullptr,
        demo_mouse_input
    };
    return &api;
}
} // namespace game_engine
