// Turns a card-back JPEG into a raylib ExportImageAsCode() header.
// The game then loads that array the way examples/others/embedded_files_loading.c does.

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpedantic"
#endif
#include "raylib.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {

// Face cards use DrawRectangleRounded with roundness 0.1. Clear the same
// curve so the felt shows at the corners instead of the JPEG's square edge.
void round_card(Image& img) {
    const int w = img.width;
    const int h = img.height;
    if (w < 8 || h < 8 || img.data == nullptr) return;
    auto* px = static_cast<Color*>(img.data);
    const float r = 0.1f * static_cast<float>(std::min(w, h)) / 2.f;
    const float half_w = static_cast<float>(w) / 2.f;
    const float half_h = static_cast<float>(h) / 2.f;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            float dx = std::max(std::abs(x + 0.5f - half_w) - (half_w - r), 0.f);
            float dy = std::max(std::abs(y + 0.5f - half_h) - (half_h - r), 0.f);
            float dist = std::sqrt(dx * dx + dy * dy);
            Color& c = px[static_cast<std::size_t>(y * w + x)];
            if (dist >= r) c.a = 0;
            else if (dist > r - 1.5f) c.a = static_cast<unsigned char>(std::clamp((r - dist) / 1.5f, 0.f, 1.f) * 255.f);
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: export-cards <image> <header.h>\n");
        return 2;
    }
    Image img = LoadImage(argv[1]);
    if (img.data == nullptr) {
        std::fprintf(stderr, "could not read %s\n", argv[1]);
        return 1;
    }
    ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    // Half the source. The title card is about 200px tall, so this stays sharp.
    const int height = img.height / 2;
    const int width = img.width * height / img.height;
    ImageResize(&img, width, height);
    round_card(img);
    const bool ok = ExportImageAsCode(img, argv[2]);
    UnloadImage(img);
    if (!ok) {
        std::fprintf(stderr, "could not write %s\n", argv[2]);
        return 1;
    }
    return 0;
}
