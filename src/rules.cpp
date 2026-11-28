#include "rules.hpp"

#include <algorithm>
#include <cassert>
#include <iterator>
#include <random>
#include <utility>

namespace parrot {
namespace {

void recompute(Game& game) {
    game.won = game.completed.size() == 8;
    game.score = kInitialScore - game.moves + kRunBonus * static_cast<int>(game.completed.size()) - game.undo_count;
}

void remember(Game& game) {
    Snapshot shot;
    shot.columns = game.columns;
    shot.stock = game.stock;
    shot.completed = game.completed;
    shot.moves = game.moves;
    game.history.push_back(std::move(shot));
}

bool completed_suffix(const std::vector<Card>& cards) {
    if (cards.size() < static_cast<std::size_t>(kRunLength)) return false;
    const std::size_t start = cards.size() - static_cast<std::size_t>(kRunLength);
    const Suit suit = cards.back().suit;
    if (!cards.back().face_up || cards.back().rank != 1) return false;
    for (std::size_t i = 0; i < static_cast<std::size_t>(kRunLength); ++i) {
        const Card& card = cards[start + i];
        const auto rank = static_cast<uint8_t>(kRunLength - static_cast<int>(i));
        if (!card.face_up || card.suit != suit || card.rank != rank) return false;
    }
    return true;
}

void clear_column(Game& game, int column) {
    std::vector<Card>& cards = game.columns[static_cast<std::size_t>(column)];
    while (completed_suffix(cards)) {
        game.completed.push_back(cards.back().suit);
        cards.erase(cards.end() - kRunLength, cards.end());
        if (!cards.empty() && !cards.back().face_up) cards.back().face_up = true;
    }
}

bool column_ok(int column) { return column >= 0 && column < kColumns; }

std::vector<Card> make_deck(Difficulty difficulty) {
    std::vector<Card> deck;
    deck.reserve(104);
    uint8_t id = 0;
    auto add = [&](Suit suit, int copies) {
        for (int copy = 0; copy < copies; ++copy) {
            for (int rank = 1; rank <= kRunLength; ++rank) {
                deck.push_back(Card{id, suit, static_cast<uint8_t>(rank), false});
                ++id;
            }
        }
    };
    switch (difficulty) {
    case Difficulty::OneSuit:
        add(Suit::Spades, 8);
        break;
    case Difficulty::TwoSuits:
        add(Suit::Spades, 4);
        add(Suit::Hearts, 4);
        break;
    case Difficulty::FourSuits:
        add(Suit::Spades, 2);
        add(Suit::Hearts, 2);
        add(Suit::Diamonds, 2);
        add(Suit::Clubs, 2);
        break;
    }
    assert(deck.size() == 104);
    return deck;
}

bool would_complete(const std::vector<Card>& dest, const std::vector<Card>& source, int count) {
    std::vector<Card> next = dest;
    next.insert(next.end(), source.end() - count, source.end());
    return completed_suffix(next);
}

bool would_reveal(const std::vector<Card>& source, int count) {
    if (static_cast<int>(source.size()) <= count) return false;
    return !source[source.size() - static_cast<std::size_t>(count) - 1].face_up;
}

bool builds_in_suit(const std::vector<Card>& dest, const Card& bottom) {
    if (dest.empty()) return false;
    return dest.back().suit == bottom.suit && dest.back().rank == bottom.rank + 1;
}

// The run already sits on a card of the destination's rank, so the move only
// swaps which of two equal cards holds it.
bool same_rank_parent(const std::vector<Card>& source, const std::vector<Card>& dest, int count) {
    if (dest.empty() || source.size() <= static_cast<std::size_t>(count)) return false;
    const Card& parent = source[source.size() - static_cast<std::size_t>(count) - 1];
    return parent.face_up && parent.rank == dest.back().rank;
}

// True when the card uncovered by this move can then finish a run or turn a
// card over. A plain build is not enough: that is what makes a hint lift a
// stack off the card it just landed on.
bool freed_card_progresses(const Game& game, int from, int to, int count) {
    const std::vector<Card>& source = game.columns[static_cast<std::size_t>(from)];
    if (source.size() <= static_cast<std::size_t>(count)) return false;
    const std::size_t index = source.size() - static_cast<std::size_t>(count) - 1;
    const Card& freed = source[index];
    if (!freed.face_up) return false;
    const bool reveals = index > 0 && !source[index - 1].face_up;

    for (int dest = 0; dest < kColumns; ++dest) {
        if (dest == from || dest == to) continue;
        const std::vector<Card>& landing = game.columns[static_cast<std::size_t>(dest)];
        if (landing.empty()) {
            if (reveals) return true;
            continue;
        }
        if (landing.back().rank != freed.rank + 1) continue;
        std::vector<Card> one{freed};
        if (would_complete(landing, one, 1) || reveals) return true;
    }
    return false;
}

int hint_priority(const Game& game, int from, int to, int count) {
    const std::vector<Card>& source = game.columns[static_cast<std::size_t>(from)];
    const std::vector<Card>& dest = game.columns[static_cast<std::size_t>(to)];
    const Card& bottom = source[source.size() - static_cast<std::size_t>(count)];
    if (would_complete(dest, source, count)) return 0;
    if (would_reveal(source, count)) return 1;
    const bool sideways = same_rank_parent(source, dest, count);
    if (!dest.empty() && builds_in_suit(dest, bottom) && !sideways) return 2;
    if (!dest.empty() && !sideways) return 3;
    if (freed_card_progresses(game, from, to, count)) return 4;
    return -1;
}

}  // namespace

Game deal_ordered(Difficulty difficulty, uint32_t seed, std::vector<Card> deck) {
    Game game;
    game.difficulty = difficulty;
    game.seed = seed;
    if (deck.size() != 104) {
        recompute(game);
        return game;
    }

    constexpr int heights[kColumns] = {6, 6, 6, 6, 5, 5, 5, 5, 5, 5};
    int next = 0;
    for (int row = 0; row < 6; ++row) {
        for (int column = 0; column < kColumns; ++column) {
            if (row >= heights[column]) continue;
            Card card = deck[static_cast<std::size_t>(next++)];
            card.face_up = row == heights[column] - 1;
            game.columns[static_cast<std::size_t>(column)].push_back(card);
        }
    }
    game.stock.assign(std::make_move_iterator(deck.begin() + next), std::make_move_iterator(deck.end()));
    for (Card& card : game.stock) card.face_up = false;
    recompute(game);
    return game;
}

Game deal_new(Difficulty difficulty, uint32_t seed) {
    std::vector<Card> deck = make_deck(difficulty);
    std::mt19937 rng(seed);
    std::shuffle(deck.begin(), deck.end(), rng);
    return deal_ordered(difficulty, seed, std::move(deck));
}

Game from_layout(Layout layout) {
    Game game;
    game.difficulty = layout.difficulty;
    game.seed = layout.seed;
    game.moves = layout.moves;
    game.columns = std::move(layout.columns);
    game.stock = std::move(layout.stock);
    game.completed = std::move(layout.completed);
    recompute(game);
    return game;
}

int movable_run_length(const std::vector<Card>& column) {
    if (column.empty() || !column.back().face_up) return 0;
    int length = 1;
    for (std::size_t top = column.size() - 1; top > 0; --top) {
        const Card& upper = column[top];
        const Card& lower = column[top - 1];
        if (!lower.face_up || lower.suit != upper.suit || lower.rank != upper.rank + 1) break;
        ++length;
    }
    return length;
}

int deals_remaining(const Game& game) { return static_cast<int>(game.stock.size()) / kDealCount; }

bool can_deal(const Game& game) {
    if (game.won || game.stock.size() < static_cast<std::size_t>(kDealCount)) return false;
    for (const std::vector<Card>& column : game.columns) {
        if (column.empty()) return false;
    }
    return true;
}

bool can_undo(const Game& game) { return !game.history.empty(); }

MoveError try_move(Game& game, int from, int to, int count) {
    if (game.won) return MoveError::GameOver;
    if (!column_ok(from) || !column_ok(to)) return MoveError::BadColumn;
    if (from == to) return MoveError::SameColumn;

    const std::vector<Card>& source = game.columns[static_cast<std::size_t>(from)];
    const std::vector<Card>& dest = game.columns[static_cast<std::size_t>(to)];
    if (source.empty()) return MoveError::EmptySource;
    if (count <= 0 || count > movable_run_length(source)) return MoveError::NotARun;

    const Card& bottom = source[source.size() - static_cast<std::size_t>(count)];
    if (!dest.empty() && dest.back().rank != bottom.rank + 1) return MoveError::RankMismatch;

    remember(game);
    std::vector<Card>& mutable_source = game.columns[static_cast<std::size_t>(from)];
    std::vector<Card>& mutable_dest = game.columns[static_cast<std::size_t>(to)];
    mutable_dest.insert(mutable_dest.end(), mutable_source.end() - count, mutable_source.end());
    mutable_source.erase(mutable_source.end() - count, mutable_source.end());
    if (!mutable_source.empty() && !mutable_source.back().face_up) mutable_source.back().face_up = true;
    clear_column(game, to);
    game.moves += 1;
    recompute(game);
    return MoveError::Ok;
}

MoveError try_deal(Game& game) {
    if (game.won) return MoveError::GameOver;
    if (game.stock.size() < static_cast<std::size_t>(kDealCount)) return MoveError::NoStock;
    for (const std::vector<Card>& column : game.columns) {
        if (column.empty()) return MoveError::EmptyColumnBlocksDeal;
    }

    remember(game);
    for (int column = 0; column < kColumns; ++column) {
        Card card = game.stock.front();
        game.stock.erase(game.stock.begin());
        card.face_up = true;
        game.columns[static_cast<std::size_t>(column)].push_back(card);
    }
    for (int column = 0; column < kColumns; ++column) clear_column(game, column);
    game.moves += 1;
    recompute(game);
    return MoveError::Ok;
}

MoveError try_undo(Game& game) {
    if (game.history.empty()) return MoveError::NothingToUndo;
    Snapshot shot = std::move(game.history.back());
    game.history.pop_back();
    game.columns = std::move(shot.columns);
    game.stock = std::move(shot.stock);
    game.completed = std::move(shot.completed);
    game.moves = shot.moves;
    game.undo_count += 1;
    recompute(game);
    return MoveError::Ok;
}

std::optional<Hint> find_hint(const Game& game, const Hint* except_reverse) {
    if (game.won) return std::nullopt;

    std::optional<Hint> best;
    int best_priority = 5;
    for (int from = 0; from < kColumns; ++from) {
        const std::vector<Card>& source = game.columns[static_cast<std::size_t>(from)];
        const int longest = movable_run_length(source);
        for (int count = longest; count >= 1; --count) {
            const Card& bottom = source[source.size() - static_cast<std::size_t>(count)];
            for (int to = 0; to < kColumns; ++to) {
                if (to == from) continue;
                const std::vector<Card>& dest = game.columns[static_cast<std::size_t>(to)];
                if (!dest.empty() && dest.back().rank != bottom.rank + 1) continue;
                if (except_reverse != nullptr && !except_reverse->deal && from == except_reverse->to && to == except_reverse->from &&
                    count == except_reverse->count) {
                    continue;
                }

                const int priority = hint_priority(game, from, to, count);
                if (priority < 0 || priority >= best_priority) continue;
                best_priority = priority;
                best = Hint{false, from, to, count};
                if (best_priority == 0) return best;
            }
        }
    }
    if (best) return best;
    if (can_deal(game)) return Hint{true, 0, 0, 0};
    return std::nullopt;
}

const char* to_string(MoveError error) {
    switch (error) {
    case MoveError::Ok: return "ok";
    case MoveError::GameOver: return "game over";
    case MoveError::BadColumn: return "bad column";
    case MoveError::SameColumn: return "same column";
    case MoveError::EmptySource: return "empty source";
    case MoveError::NotARun: return "not a run";
    case MoveError::RankMismatch: return "rank mismatch";
    case MoveError::NoStock: return "no stock";
    case MoveError::EmptyColumnBlocksDeal: return "empty column blocks deal";
    case MoveError::NothingToUndo: return "nothing to undo";
    }
    return "unknown";
}

const char* to_string(Suit suit) {
    switch (suit) {
    case Suit::Spades: return "spades";
    case Suit::Hearts: return "hearts";
    case Suit::Diamonds: return "diamonds";
    case Suit::Clubs: return "clubs";
    }
    return "unknown";
}

const char* to_string(Difficulty difficulty) {
    switch (difficulty) {
    case Difficulty::OneSuit: return "one suit";
    case Difficulty::TwoSuits: return "two suits";
    case Difficulty::FourSuits: return "four suits";
    }
    return "unknown";
}

}  // namespace parrot
