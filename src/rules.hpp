#pragma once

// Classic Spider Solitaire, the Windows XP / 7 game.
//
// The table is always two decks: 104 cards, ten columns, eight King-to-Ace
// runs to win. Difficulty only changes which suits those cards wear:
//   OneSuit   — eight of each spade rank
//   TwoSuits  — four of each hearts rank and each spades rank
//   FourSuits — two ordinary decks
// The first four columns are dealt 6 cards, the other six are dealt 5.
// Only the top card of each column starts face up. The other 50 cards are
// the stock, dealt ten at a time, and only when every column has a card.
//
// A run may move when it is one suit, descending by one, and face up.
// It lands on a card of the next higher rank of any suit, or on an empty
// column. A finished same-suit King-through-Ace, ace on top, leaves the table.
//
// score = 500 - moves + 100 * completed runs - undos.
// A transfer or a stock deal costs one move. Undo rewinds that action and
// the move counter, then spends one point that later undos do not refund.

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace parrot {

constexpr int kColumns = 10;
constexpr int kRunLength = 13;
constexpr int kDealCount = 10;
constexpr int kInitialScore = 500;
constexpr int kRunBonus = 100;

enum class Suit : uint8_t { Spades = 0, Hearts = 1, Diamonds = 2, Clubs = 3 };

enum class Difficulty : uint8_t { OneSuit, TwoSuits, FourSuits };

enum class MoveError {
    Ok,
    GameOver,
    BadColumn,
    SameColumn,
    EmptySource,
    NotARun,
    RankMismatch,
    NoStock,
    EmptyColumnBlocksDeal,
    NothingToUndo,
};

struct Card {
    uint8_t id = 0;
    Suit suit = Suit::Spades;
    uint8_t rank = 1; // 1 ace … 13 king
    bool face_up = false;
};

struct Snapshot {
    std::array<std::vector<Card>, kColumns> columns{};
    std::vector<Card> stock;
    std::vector<Suit> completed;
    int moves = 0;
};

struct Game {
    Difficulty difficulty = Difficulty::OneSuit;
    uint32_t seed = 0;
    std::array<std::vector<Card>, kColumns> columns{};
    std::vector<Card> stock;     // front card is dealt next, left to right
    std::vector<Suit> completed; // one entry per run removed, in the order they left
    int moves = 0;
    int undo_count = 0;
    int score = kInitialScore;
    bool won = false;
    std::vector<Snapshot> history;
};

struct Layout {
    Difficulty difficulty = Difficulty::OneSuit;
    uint32_t seed = 0;
    int moves = 0;
    std::array<std::vector<Card>, kColumns> columns{};
    std::vector<Card> stock;
    std::vector<Suit> completed;
};

struct Hint {
    bool deal = false;
    int from = 0;
    int to = 0;
    int count = 0;
};

// `deck` must hold 104 cards. They are dealt in order, then the rest form the stock.
Game deal_ordered(Difficulty difficulty, uint32_t seed, std::vector<Card> deck);
Game deal_new(Difficulty difficulty, uint32_t seed);

// Does not remove a run that is already sitting complete.
// A run leaves when its own column receives cards.
Game from_layout(Layout layout);

// Length of the face-up, same-suit, strictly descending run at the top of the column.
int movable_run_length(const std::vector<Card>& column);

int deals_remaining(const Game& game);
bool can_deal(const Game& game);
bool can_undo(const Game& game);

MoveError try_move(Game& game, int from, int to, int count);
MoveError try_deal(Game& game);
MoveError try_undo(Game& game);

// Prefers a move that finishes a run, then one that turns a card over,
// then a same-suit build, then any other build that changes the position,
// then a move that frees a card which can finish a run or turn a card,
// then a stock deal. A stack moved between two cards of the same rank is not
// hinted. When `except_reverse` is a move, that move's exact opposite is
// skipped, so a hint does not send a stack straight back.
std::optional<Hint> find_hint(const Game& game, const Hint* except_reverse = nullptr);

const char* to_string(MoveError error);
const char* to_string(Suit suit);
const char* to_string(Difficulty difficulty);

}  // namespace parrot
