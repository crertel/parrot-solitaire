#include "card_art.hpp"

#include "card_grey.h"
#include "card_cockatiel.h"
#include "card_albino.h"
#include "card_parakeet.h"
#include "card_quaker.h"
#include "card_lovebird.h"

// The arrays live in the executable. LoadTextureFromImage copies them to the
// GPU. Do not UnloadImage: that memory is not a heap block.
Image embedded_card(int index) {
    switch (index) {
    case 0: return {CARD_GREY_DATA, CARD_GREY_WIDTH, CARD_GREY_HEIGHT, 1, CARD_GREY_FORMAT};
    case 1: return {CARD_COCKATIEL_DATA, CARD_COCKATIEL_WIDTH, CARD_COCKATIEL_HEIGHT, 1, CARD_COCKATIEL_FORMAT};
    case 2: return {CARD_ALBINO_DATA, CARD_ALBINO_WIDTH, CARD_ALBINO_HEIGHT, 1, CARD_ALBINO_FORMAT};
    case 3: return {CARD_PARAKEET_DATA, CARD_PARAKEET_WIDTH, CARD_PARAKEET_HEIGHT, 1, CARD_PARAKEET_FORMAT};
    case 4: return {CARD_QUAKER_DATA, CARD_QUAKER_WIDTH, CARD_QUAKER_HEIGHT, 1, CARD_QUAKER_FORMAT};
    case 5: return {CARD_LOVEBIRD_DATA, CARD_LOVEBIRD_WIDTH, CARD_LOVEBIRD_HEIGHT, 1, CARD_LOVEBIRD_FORMAT};
    default: return {};
    }
}
