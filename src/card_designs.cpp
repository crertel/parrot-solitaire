#include "card_designs.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace {

// Drawn at the JPEGs' size, then halved like export-cards does. The resize
// is what smooths the edges: Image drawing has no antialiasing of its own.
constexpr int kW = 832;
constexpr int kH = 1248;
constexpr float kPi = 3.14159265f;

struct Rng {
    uint32_t state;
    uint32_t next() {
        state = state * 1664525u + 1013904223u;
        return state >> 8;
    }
    int below(int bound) { return static_cast<int>(next() % static_cast<uint32_t>(bound)); }
    float unit() { return static_cast<float>(next()) / 16777216.f; }
    float range(float lo, float hi) { return lo + (hi - lo) * unit(); }
};

void rect(Image& img, float x, float y, float w, float h, Color color) {
    ImageDrawRectangleRec(&img, Rectangle{x, y, w, h}, color);
}

// ImageDrawTriangle fills one winding only, so send both.
void tri(Image& img, Vector2 a, Vector2 b, Vector2 c, Color color) {
    ImageDrawTriangle(&img, a, b, c, color);
    ImageDrawTriangle(&img, a, c, b, color);
}

void disc(Image& img, float x, float y, float r, Color color) {
    ImageDrawCircleV(&img, Vector2{x, y}, static_cast<int>(r), color);
}

// A band of `band` inside a dark keyline, then a thin inner rule.
void frame(Image& img, Color band, Color rule, float width) {
    const Color key{18, 18, 22, 255};
    const float w = static_cast<float>(kW);
    const float h = static_cast<float>(kH);
    const float k = 10.f;
    rect(img, 0, 0, w, k + width, key);
    rect(img, 0, h - k - width, w, k + width, key);
    rect(img, 0, 0, k + width, h, key);
    rect(img, w - k - width, 0, k + width, h, key);
    rect(img, k, k, w - 2 * k, width, band);
    rect(img, k, h - k - width, w - 2 * k, width, band);
    rect(img, k, k, width, h - 2 * k, band);
    rect(img, w - k - width, k, width, h - 2 * k, band);
    const float in = k + width + 14.f;
    const float t = 5.f;
    rect(img, in, in, w - 2 * in, t, rule);
    rect(img, in, h - in - t, w - 2 * in, t, rule);
    rect(img, in, in, t, h - 2 * in, rule);
    rect(img, w - in - t, in, t, h - 2 * in, rule);
}

void confetti(Image& img) {
    const Color cream{246, 236, 208, 255};
    const Color palette[] = {
        {240, 84, 140, 255}, {32, 178, 184, 255}, {248, 204, 56, 255}, {40, 88, 200, 255}, {24, 24, 28, 255},
    };
    ImageClearBackground(&img, cream);
    Rng rng{20261128u};
    const int cols = 5;
    const int rows = 8;
    const float left = 70.f;
    const float top = 70.f;
    const float cw = (static_cast<float>(kW) - 2 * left) / cols;
    const float ch = (static_cast<float>(kH) - 2 * top) / rows;
    for (int row = 0; row < rows; ++row) {
        for (int col = 0; col < cols; ++col) {
            const float cx = left + (static_cast<float>(col) + 0.5f) * cw + rng.range(-14.f, 14.f);
            const float cy = top + (static_cast<float>(row) + 0.5f) * ch + rng.range(-14.f, 14.f);
            const Color color = palette[rng.below(5)];
            const Color other = palette[rng.below(4)];
            switch ((row * 3 + col * 2 + rng.below(2)) % 5) {
            case 0: {
                const float turn = rng.range(0.f, 2.f * kPi);
                const float r = rng.range(40.f, 56.f);
                Vector2 pts[3];
                for (int i = 0; i < 3; ++i) {
                    const float a = turn + static_cast<float>(i) * 2.f * kPi / 3.f;
                    pts[i] = Vector2{cx + std::cos(a) * r, cy + std::sin(a) * r};
                }
                tri(img, pts[0], pts[1], pts[2], color);
                break;
            }
            case 1: {
                // An arch: a ring with its lower half cut away.
                const float r = rng.range(44.f, 56.f);
                disc(img, cx, cy + r * 0.4f, r, color);
                disc(img, cx, cy + r * 0.4f, r * 0.66f, other);
                disc(img, cx, cy + r * 0.4f, r * 0.34f, cream);
                rect(img, cx - r - 2.f, cy + r * 0.4f, 2.f * r + 4.f, r + 4.f, cream);
                break;
            }
            case 2: {
                const float amp = rng.range(12.f, 18.f);
                const float phase = rng.range(0.f, kPi);
                for (float t = -58.f; t <= 58.f; t += 2.f) {
                    disc(img, cx + t, cy + std::sin(t * 0.11f + phase) * amp, 9.f, color);
                }
                break;
            }
            case 3: {
                for (int i = 0; i < 3; ++i) {
                    for (int j = 0; j < 3; ++j) {
                        if ((i + j) % 2 == 1 && rng.below(3) == 0) continue;
                        disc(img, cx - 26.f + static_cast<float>(i) * 26.f, cy - 26.f + static_cast<float>(j) * 26.f, 8.f, color);
                    }
                }
                break;
            }
            default: {
                const float r = rng.range(26.f, 38.f);
                disc(img, cx, cy, r, color);
                disc(img, cx, cy, r * 0.5f, cream);
                break;
            }
            }
        }
    }
    frame(img, Color{240, 84, 140, 255}, Color{24, 24, 28, 255}, 22.f);
}

void argyle(Image& img) {
    const Color navy{20, 40, 88, 255};
    const Color blue{44, 84, 156, 255};
    const Color red{176, 40, 58, 255};
    const Color gold{226, 186, 92, 255};
    ImageClearBackground(&img, navy);
    const float dx = 104.f;
    const float dy = 156.f;
    for (int row = -1; row <= kH / static_cast<int>(dy) + 1; ++row) {
        for (int col = -1; col <= kW / static_cast<int>(dx) + 1; ++col) {
            if ((row + col) % 2 != 0) continue;
            const float cx = static_cast<float>(col) * dx;
            const float cy = static_cast<float>(row) * dy;
            const Color fill = ((row - col) / 2) % 2 == 0 ? blue : red;
            tri(img, Vector2{cx, cy - dy}, Vector2{cx + dx, cy}, Vector2{cx, cy + dy}, fill);
            tri(img, Vector2{cx, cy - dy}, Vector2{cx, cy + dy}, Vector2{cx - dx, cy}, fill);
        }
    }
    // Stitch lines through the middle of every diamond, both ways.
    const float slope = dy / dx;
    for (int i = -12; i <= 20; ++i) {
        const float x0 = static_cast<float>(i) * 2.f * dx + dx;
        const float run = static_cast<float>(kH) / slope;
        ImageDrawLineEx(&img, Vector2{x0, 0}, Vector2{x0 + run, static_cast<float>(kH)}, 4, gold);
        ImageDrawLineEx(&img, Vector2{x0, 0}, Vector2{x0 - run, static_cast<float>(kH)}, 4, gold);
    }
    frame(img, gold, gold, 16.f);
}

void sunburst(Image& img) {
    const Color warm{240, 150, 48, 255};
    const Color light{252, 212, 96, 255};
    ImageClearBackground(&img, light);
    const Vector2 c{static_cast<float>(kW) / 2.f, static_cast<float>(kH) / 2.f};
    const float far = 1600.f;
    const int rays = 28;
    for (int i = 0; i < rays; i += 2) {
        const float a = static_cast<float>(i) * 2.f * kPi / rays;
        const float b = static_cast<float>(i + 1) * 2.f * kPi / rays;
        tri(img, c, Vector2{c.x + std::cos(a) * far, c.y + std::sin(a) * far},
            Vector2{c.x + std::cos(b) * far, c.y + std::sin(b) * far}, warm);
    }
    disc(img, c.x, c.y, 150.f, Color{96, 36, 28, 255});
    disc(img, c.x, c.y, 136.f, Color{204, 52, 48, 255});
    disc(img, c.x, c.y, 96.f, Color{252, 228, 150, 255});
    disc(img, c.x, c.y, 60.f, Color{204, 52, 48, 255});
    frame(img, Color{252, 240, 212, 255}, Color{96, 36, 28, 255}, 24.f);
}

void scales(Image& img) {
    const Color deep{14, 86, 104, 255};
    const Color sea{30, 132, 148, 255};
    const Color foam{214, 236, 228, 255};
    ImageClearBackground(&img, deep);
    const float r = 78.f;
    const float step_y = r * 0.5f;
    // Top to bottom, so each row covers the lower half of the row above.
    for (int row = -1; static_cast<float>(row) * step_y < static_cast<float>(kH) + r; ++row) {
        const float y = static_cast<float>(row) * step_y;
        const float shift = row % 2 == 0 ? 0.f : r;
        for (float x = shift - r; x < static_cast<float>(kW) + r; x += 2.f * r) {
            disc(img, x, y, r, foam);
            disc(img, x, y, r - 7.f, sea);
            disc(img, x, y, r - 26.f, foam);
            disc(img, x, y, r - 32.f, deep);
            disc(img, x, y, r - 52.f, foam);
            disc(img, x, y, r - 58.f, sea);
        }
    }
    frame(img, foam, deep, 20.f);
}

// The same corner curve export-cards cuts into the JPEG backs.
void round_card(Image& img) {
    const int w = img.width;
    const int h = img.height;
    auto* px = static_cast<Color*>(img.data);
    const float r = 0.1f * static_cast<float>(std::min(w, h)) / 2.f;
    const float half_w = static_cast<float>(w) / 2.f;
    const float half_h = static_cast<float>(h) / 2.f;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const float dx = std::max(std::abs(static_cast<float>(x) + 0.5f - half_w) - (half_w - r), 0.f);
            const float dy = std::max(std::abs(static_cast<float>(y) + 0.5f - half_h) - (half_h - r), 0.f);
            const float dist = std::sqrt(dx * dx + dy * dy);
            Color& c = px[static_cast<std::size_t>(y * w + x)];
            if (dist >= r) c.a = 0;
            else if (dist > r - 1.5f) c.a = static_cast<unsigned char>(std::clamp((r - dist) / 1.5f, 0.f, 1.f) * 255.f);
        }
    }
}

}  // namespace

const char* design_name(int index) {
    switch (index) {
    case 0: return "Confetti";
    case 1: return "Argyle";
    case 2: return "Sunburst";
    case 3: return "Scales";
    default: return "";
    }
}

Image make_design_card(int index) {
    if (index < 0 || index >= kDesignCount) return {};
    Image img = GenImageColor(kW, kH, BLANK);
    if (img.data == nullptr) return img;
    ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    switch (index) {
    case 0: confetti(img); break;
    case 1: argyle(img); break;
    case 2: sunburst(img); break;
    default: scales(img); break;
    }
    ImageResize(&img, kW / 2, kH / 2);
    round_card(img);
    return img;
}
