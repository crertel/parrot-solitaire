#pragma once

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpedantic"
#endif
#include "raylib.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

// Card backs that are drawn by the program instead of read from a JPEG.
constexpr int kDesignCount = 4;

const char* design_name(int index);

// A card back the same size as the embedded ones, corners already rounded.
// The pixels are a heap block: UnloadImage it after the texture is made.
Image make_design_card(int index);
