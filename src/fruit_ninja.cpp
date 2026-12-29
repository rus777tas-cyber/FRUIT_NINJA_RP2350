#include "game_engine/native_game.h"
#include "game_engine/gpak.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace game_engine {
namespace {
constexpr std::uint32_t kGameId = 0x46524E4Au; // FRNJ
constexpr int kWidth = 320;
constexpr int kHeight = 240;
constexpr int kHudHeight = 22;
constexpr int kTitleWidth = 160;
constexpr int kTitleHeight = 120;
constexpr int kFruitSize = 64;
constexpr int kFruitHalf = kFruitSize / 2;
constexpr int kMaxObjects = 8;
constexpr std::uint32_t kRoundFrames = 60u * 60u;
constexpr std::uint32_t kFruitSpawnFrames = 48u;
constexpr std::uint32_t kBombSpawnFrames = 150u;
constexpr std::uint32_t kComboWindowFrames = 45u;
constexpr std::uint32_t kAssetApple = 1001u;
constexpr std::uint32_t kAssetOrange = 1002u;
constexpr std::uint32_t kAssetWatermelon = 1003u;
constexpr std::uint32_t kAssetBomb = 1004u;
constexpr std::uint32_t kAssetTitle = 1005u;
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
struct FruitHalf {
    float x = 0, y = 0, vx = 0, vy = 0;
    float cut_dx = 1.0f, cut_dy = 0.0f;
    std::uint8_t type = 0;
    bool upper = false, active = false;
};
struct JuiceParticle {
    float x = 0, y = 0, vx = 0, vy = 0;
    std::uint16_t color = 0;
    std::uint8_t life = 0;
};

alignas(4) std::array<std::uint16_t, 4 * kFruitSize * kFruitSize> asset_pixels{};
alignas(4) std::array<std::uint16_t, kTitleWidth * kTitleHeight> title_pixels{};
std::array<GameObject, kMaxObjects> objects{};
std::array<FruitHalf, 8> halves{};
std::array<JuiceParticle, 20> particles{};
std::array<TrailPoint, 8> trail{};
std::uint32_t frame = 0, score = 0, combo = 0, last_slice_frame = 0;
std::uint32_t random_state = 0x91E10DA5u;
std::uint32_t spawn_timer = 0, bomb_timer = 0, demo_frame = 0;
int cursor_x = kWidth / 2, cursor_y = kHeight / 2;
int previous_x = cursor_x, previous_y = cursor_y;
bool demo = true, over = false, assets_ready = false;

std::uint32_t random_next() {
    random_state ^= random_state << 13;
    random_state ^= random_state >> 17;
    random_state ^= random_state << 5;
    return random_state;
}

void reset_round() {
    frame = score = combo = last_slice_frame = 0;
    spawn_timer = 0;
    bomb_timer = 0;
    over = false;
    for (auto& object : objects) object = {};
    for (auto& half : halves) half = {};
    for (auto& particle : particles) particle = {};
    for (auto& point : trail) point = {};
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

void emit_juice(float x, float y) {
    static constexpr std::uint16_t colors[] = {0xF800u, 0xFFE0u, 0x07E0u, 0xFD20u};
    for (auto& p : particles) {
        if (p.life) continue;
        const std::uint32_t r = random_next();
        p.x = x; p.y = y;
        p.vx = (static_cast<int>(r % 9u) - 4) * 0.65f;
        p.vy = -static_cast<float>(2u + ((r >> 8) % 5u));
        p.color = colors[(r >> 16) % 4u];
        p.life = static_cast<std::uint8_t>(12u + ((r >> 24) % 12u));
    }
}

void split_fruit(const GameObject& object, float cut_dx, float cut_dy) {
    const float cut_length = std::sqrt(cut_dx * cut_dx + cut_dy * cut_dy);
    if (cut_length > 0.001f) {
        cut_dx /= cut_length;
        cut_dy /= cut_length;
    } else {
        cut_dx = 1.0f;
        cut_dy = 0.0f;
    }
    for (unsigned side = 0; side < 2; ++side) {
        for (auto& half : halves) {
            if (half.active) continue;
            half.active = true;
            half.type = object.type;
            half.upper = side == 0;
            half.x = object.x + (side == 0 ? -3.0f : 3.0f);
            half.y = object.y;
            half.vx = object.vx + (side == 0 ? -1.35f : 1.35f);
            half.vy = object.vy - (side == 0 ? 1.0f : 0.2f);
            half.cut_dx = cut_dx;
            half.cut_dy = cut_dy;
            break;
        }
    }
    emit_juice(object.x, object.y);
}

void slice_objects(int x1, int y1, int x2, int y2) {
    unsigned sliced = 0;
    for (auto& object : objects) {
        if (!object.active || !segment_hits_circle(x1, y1, x2, y2, object.x, object.y, 15.0f))
            continue;
        object.active = false;
        if (object.type == 3u) {
            combo = 0;
            score = score > 10u ? score - 10u : 0u;
            emit_juice(object.x, object.y);
            continue;
        }
        split_fruit(object, static_cast<float>(x2 - x1), static_cast<float>(y2 - y1));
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
    SpriteInfo title{};
    if (!package->find_sprite(kAssetTitle, title) ||
        title.width != kTitleWidth || title.height != kTitleHeight ||
        title.has_transparency)
        return false;
    for (std::size_t i = 0; i < kAssetIds.size(); ++i) {
        if (!package->find_sprite(kAssetIds[i], sprites[i]) ||
            sprites[i].width != kFruitSize || sprites[i].height != kFruitSize ||
            !sprites[i].has_transparency || sprites[i].transparent_color != 0xF81Fu)
            return false;
    }
    for (std::size_t i = 0; i < kAssetIds.size(); ++i) {
        if (!package->load_sprite(sprites[i],
                asset_pixels.data() + i * kFruitSize * kFruitSize,
                kFruitSize * kFruitSize)) {
            assets_ready = false;
            return false;
        }
    }
    if (!package->load_sprite(title, title_pixels.data(), title_pixels.size())) {
        assets_ready = false;
        return false;
    }
    assets_ready = true;
    return true;
}

void start_demo() {
    demo = true;
    demo_frame = 0;
    reset_round();
}
void start_play() {
    demo = false;
    reset_round();
}
void init() {
    demo = true;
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
    const bool moved = cursor_x != previous_x || cursor_y != previous_y;
    if (!demo && !over && pressed && moved)
        slice_objects(previous_x, previous_y, cursor_x, cursor_y);
    if (pressed && moved) {
        for (std::size_t i = trail.size() - 1; i > 0; --i) trail[i] = trail[i - 1];
        trail[0] = {cursor_x, cursor_y, 7};
    }
}

void button_input(std::uint32_t events) {
    (void)events;
}

void update() {
    if (demo) {
        ++demo_frame;
        if (demo_frame % 90u == 0u) spawn_object(false);
    } else if (!over) {
        ++frame;
        if (frame >= kRoundFrames) over = true;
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
        if (object.y > kHeight + kFruitSize) {
            object.active = false;
        }
    }
    for (auto& half : halves) {
        if (!half.active) continue;
        half.x += half.vx; half.y += half.vy;
        half.vy += 0.18f;
        if (half.y > kHeight + kFruitSize || half.x < -kFruitSize || half.x > kWidth + kFruitSize)
            half.active = false;
    }
    for (auto& p : particles) {
        if (!p.life) continue;
        p.x += p.vx; p.y += p.vy; p.vy += 0.12f;
        --p.life;
    }
    for (auto& point : trail) if (point.life) --point.life;
}

void draw_digit(std::uint16_t* line, int y, int x, unsigned digit, std::uint16_t color, int top = 2) {
    static constexpr std::uint8_t glyphs[10][5] = {
        {7,5,5,5,7},{2,6,2,2,7},{7,1,7,4,7},{7,1,7,1,7},{5,5,7,1,1},
        {7,4,7,1,7},{7,4,7,5,7},{7,1,1,1,1},{7,5,7,5,7},{7,5,7,1,7}
    };
    if (digit > 9u || y < top || y >= top + 15) return;
    const int row = (y - top) / 3;
    const int sub = (y - top) % 3;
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
    // Fixed Arcade label, rendered as a compact 3x5 pixel font.
    if (y >= 2 && y < 17) {
        static constexpr std::uint8_t arcade[6][5] = {
            {2,5,7,5,5}, {6,5,6,5,5}, {3,4,4,4,3},
            {2,5,7,5,5}, {6,5,5,5,6}, {7,4,6,4,7}
        };
        const int row = (y - 2) / 3;
        if (row < 5 && (y - 2) % 3 != 2) {
            for (int glyph = 0; glyph < 6; ++glyph) {
                for (int col = 0; col < 3; ++col) {
                    if (arcade[glyph][row] & (1u << (2 - col))) {
                        const int x = 132 + glyph * 9 + col * 2;
                        line[x] = line[x + 1] = 0xFFE0u;
                    }
                }
            }
        }
    }
    if (combo > 1u && y >= 2 && y < 17) {
        draw_digit(line, y, 72, (combo / 10u) % 10u, 0xFD20u);
        draw_digit(line, y, 81, combo % 10u, 0xFD20u);
    }
    if (demo || over) return;
    const std::uint32_t seconds_left = frame >= kRoundFrames ? 0u :
        (kRoundFrames - frame + 59u) / 60u;
    for (unsigned i = 0; i < 2; ++i)
        draw_digit(line, y, 260 + static_cast<int>(i) * 9,
                   (seconds_left / (i == 0 ? 10u : 1u)) % 10u, 0xFFE0u);
}

void draw_game_over_overlay(std::uint16_t* line, int y) {
    if (!over || y < 86 || y > 153) return;
    for (int x = 66; x < 254; ++x) line[x] = 0x2104u;
    if (y == 86 || y == 153) {
        for (int x = 66; x < 254; ++x) line[x] = 0xFFE0u;
    }
    if (y >= 96 && y < 111) {
        static constexpr std::uint8_t end_glyphs[3][5] = {
            {7,4,6,4,7}, {5,7,7,7,5}, {6,5,5,5,6}
        };
        const int row = (y - 96) / 3;
        if (row < 5 && (y - 96) % 3 != 2) {
            for (int g = 0; g < 3; ++g)
                for (int col = 0; col < 3; ++col)
                    if (end_glyphs[g][row] & (1u << (2 - col)))
                        line[124 + g * 15 + col * 2] =
                        line[125 + g * 15 + col * 2] = 0xFFFFu;
        }
    }
    for (unsigned i = 0; i < 4; ++i) {
        const unsigned divisor = i == 0 ? 1000u : i == 1 ? 100u : i == 2 ? 10u : 1u;
        draw_digit(line, y, 124 + static_cast<int>(i) * 9,
                   (score / divisor) % 10u, 0xFFE0u, 121);
    }
}

void draw_line(std::uint16_t* line, std::int16_t row) {
    if (!line || row < 0 || row >= kHeight) return;
    const int y = row;
    if (demo && assets_ready) {
        const auto* title_row = title_pixels.data() +
            static_cast<std::size_t>(y / 2) * kTitleWidth;
        for (int x = 0; x < kWidth; ++x)
            line[x] = title_row[x / 2];
        return;
    }
    // Bright tropical sky, soft clouds, warm sun and layered orchard hills.
    const unsigned band = static_cast<unsigned>(std::min(y, 149));
    const unsigned r = 5u + band * 4u / 150u;
    const unsigned g = 19u + band * 19u / 150u;
    const unsigned b = 29u - band * 5u / 150u;
    const std::uint16_t sky = static_cast<std::uint16_t>((r << 11) | (g << 5) | b);
    for (int x = 0; x < kWidth; ++x) {
        std::uint16_t color = sky;
        const int sun_dx = x - 268;
        const int sun_dy = y - 47;
        const int sun_dist2 = sun_dx * sun_dx + sun_dy * sun_dy;
        if (sun_dist2 < 625) color = 0xFFE0u;
        else if (sun_dist2 < 1156 && ((x + y) & 3) != 0) color = 0xFEC0u;

        // Three connected cloud puffs; all geometry stays integer-only.
        const int cloud_centers[3] = {62, 78, 94};
        for (int c = 0; c < 3; ++c) {
            const int dx = std::abs(x - cloud_centers[c]);
            const int dy = std::abs(y - (c == 1 ? 39 : 45));
            const int radius = c == 1 ? 12 : 10;
            if (dx * dx + dy * dy < radius * radius) color = 0xEFFFu;
        }

        const int ridge_a = 137 - std::abs(x - 76) / 5 - std::abs(x - 196) / 11;
        const int ridge_b = 151 - std::abs(x - 245) / 7 - std::abs(x - 28) / 13;
        if (y >= ridge_a) color = 0x1D54u;
        if (y >= ridge_b) color = 0x2D16u;
        if (y >= 184 && y < 204) {
            const int shrub_a = std::abs(x - 30) / 3;
            const int shrub_b = std::abs(x - 286) / 3;
            if (y > 194 - shrub_a || y > 194 - shrub_b) color = 0x1CE5u;
        }
        if (y >= 204) color = (y & 3) == 0 ? 0x2D46u : 0x2CC5u;
        if (y == 203 || y == 204) color = 0x4E69u;
        if (y == kHeight - 2) color = 0x07E0u;
        line[x] = color;
    }
    draw_text_bar(line, y);
    if (assets_ready) {
        for (const auto& object : objects) {
            if (!object.active) continue;
            const int sprite_index = object.type;
            const int local_y = y - (static_cast<int>(object.y) - kFruitHalf);
            if (local_y < 0 || local_y >= kFruitSize) continue;
            const auto* sprite = asset_pixels.data() +
                static_cast<std::size_t>(sprite_index) * kFruitSize * kFruitSize +
                static_cast<std::size_t>(local_y) * kFruitSize;
            const int left = static_cast<int>(object.x) - kFruitHalf;
            for (int sx = 0; sx < kFruitSize; ++sx) {
                const int screen_x = left + sx;
                if (screen_x < 0 || screen_x >= kWidth) continue;
                const std::uint16_t color = sprite[sx];
                if (color == 0xF81Fu) continue;
                line[screen_x] = color;

                // Small specular glint gives fruit sprites depth without extra assets.
                if (object.type < 3u && local_y >= 6 && local_y <= 10 &&
                    sx >= 8 && sx <= 13 && (sx + local_y) % 3 != 0) {
                    line[screen_x] = (sx < 11) ? 0xFFFFu : 0xFFE0u;
                }

                // Procedural fuse and blinking spark on the bomb sprite.
                if (object.type == 3u) {
                    const int fuse_x = 17 + (8 - local_y) / 2;
                    if (local_y >= 1 && local_y <= 8 && sx == fuse_x)
                        line[screen_x] = 0xFD20u;
                    if (local_y <= 3 && sx >= 19 && sx <= 22) {
                        const bool spark_on = ((frame / 6u) & 1u) == 0u;
                        if ((sx == 20 && local_y <= 1) ||
                            (sx == 21 && local_y == 2) ||
                            (sx == 19 && local_y == 2))
                            line[screen_x] = spark_on ? 0xFFFFu : 0xFFE0u;
                    }
                }
            }
        }
    }
    for (const auto& half : halves) {
        if (!half.active || !assets_ready) continue;
        const int half_y = static_cast<int>(half.y) - kFruitHalf;
        const int local_y = y - half_y;
        if (local_y < 0 || local_y >= kFruitSize) continue;
        const auto* sprite = asset_pixels.data() +
            static_cast<std::size_t>(half.type) * kFruitSize * kFruitSize +
            static_cast<std::size_t>(local_y) * kFruitSize;
        const int left = static_cast<int>(half.x) - kFruitHalf;
        for (int sx = 0; sx < kFruitSize; ++sx) {
            const int screen_x = left + sx;
            if (screen_x < 0 || screen_x >= kWidth) continue;
            const float cut_side = half.cut_dx * static_cast<float>(local_y - kFruitHalf) -
                                   half.cut_dy * static_cast<float>(sx - kFruitHalf);
            if ((half.upper && cut_side > 0.0f) || (!half.upper && cut_side < 0.0f)) continue;
            const float edge = std::abs(cut_side);
            const std::uint16_t source = sprite[sx];
            if (source == 0xF81Fu) continue;

            // The cut plane exposes fruit flesh instead of a generic white stripe.
            if (edge < 0.8f) {
                line[screen_x] = 0x7BEFu;
            } else if (edge < 2.8f) {
                std::uint16_t flesh = 0xFFB2u; // apple flesh
                if (half.type == 1u) {
                    flesh = ((sx + local_y) & 2) ? 0xFD20u : 0xFEA0u;
                } else if (half.type == 2u) {
                    flesh = ((sx + local_y) % 5 == 0) ? 0xF800u : 0xF986u;
                    const bool seed = ((sx == 11 && local_y == 13) ||
                                       (sx == 19 && local_y == 17) ||
                                       (sx == 15 && local_y == 21));
                    if (seed) flesh = 0x2104u;
                } else {
                    const bool seed = ((sx == 14 && local_y == 13) ||
                                       (sx == 18 && local_y == 18));
                    if (seed) flesh = 0x8200u;
                }
                line[screen_x] = flesh;
            } else {
                line[screen_x] = source;
            }
        }
    }
    for (const auto& p : particles) {
        if (p.life && static_cast<int>(p.y) == y) {
            const int px = static_cast<int>(p.x);
            if (px >= 0 && px < kWidth) line[px] = p.color;
            if (px > 0 && px + 1 < kWidth) line[px - 1] = line[px + 1] = p.color;
        }
    }
    for (std::size_t i = 0; i + 1 < trail.size(); ++i) {
        const auto& a = trail[i];
        const auto& b = trail[i + 1];
        if (!a.life || !b.life) continue;
        const int min_y = std::min(a.y, b.y);
        const int max_y = std::max(a.y, b.y);
        if (y < min_y || y > max_y) continue;
        const int dy = b.y - a.y;
        const float t = dy == 0 ? 0.0f : static_cast<float>(y - a.y) / static_cast<float>(dy);
        const int trail_x = static_cast<int>(a.x + t * static_cast<float>(b.x - a.x));
        const unsigned life = std::min(a.life, b.life);
        const int width = 1 + static_cast<int>(std::min(3u, life / 2u));
        const std::uint16_t glow = life > 4u ? 0x07FFu : 0x051Fu;
        for (int dx = -width; dx <= width; ++dx) {
            const int px = trail_x + dx;
            if (px < 0 || px >= kWidth) continue;
            line[px] = dx == 0 ? 0xFFFFu : glow;
        }
    }
    for (const auto& point : trail) {
        if (point.life && y == point.y && point.x >= 0 && point.x < kWidth)
            line[point.x] = 0xFFFFu;
    }
    if (y == cursor_y)
        for (int x = cursor_x - 4; x <= cursor_x + 4; ++x)
            if (x >= 0 && x < kWidth) line[x] = 0xFFFFu;
    if (y >= cursor_y - 4 && y <= cursor_y + 4 && cursor_x >= 0 && cursor_x < kWidth)
        line[cursor_x] = 0xFFFFu;
    draw_game_over_overlay(line, y);
}

void draw(std::uint16_t* framebuffer) {
    if (!framebuffer) return;
    for (int y = 0; y < kHeight; ++y)
        draw_line(framebuffer + y * kWidth, static_cast<std::int16_t>(y));
}

bool is_over() { return over; }
bool tickets_done() { return true; }
void set_settings(std::uint32_t, std::uint32_t) {}

} // namespace

const NativeGameApi* fruit_ninja_native_game() {
    static const NativeGameApi api{
        kGameId, "FRUIT_NINJA", init, start_demo, start_play,
        is_over, tickets_done, mouse_input, update, draw,
        bind_assets, set_settings, draw_line, button_input, nullptr, nullptr
    };
    return &api;
}
} // namespace game_engine
