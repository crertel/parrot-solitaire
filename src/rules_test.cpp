#include "rules.hpp"

#include <algorithm>
#include <iostream>
#include <string>
#include <vector>

namespace {
using parrot::Card;
using parrot::Difficulty;
using parrot::Game;
using parrot::Hint;
using parrot::Layout;
using parrot::MoveError;
using parrot::Suit;

Card C(Suit suit, int rank, bool face_up = true, uint8_t id = 0) {
    return Card{id, suit, static_cast<uint8_t>(rank), face_up};
}

void occupy(Layout& layout, Suit suit = Suit::Spades) {
    for (std::vector<Card>& column : layout.columns) {
        if (column.empty()) column.push_back(C(suit, 13));
    }
}

struct Check {
    int failed = 0;
    int passed = 0;

    void expect(bool cond, const std::string& message) {
        if (cond) {
            ++passed;
            return;
        }
        std::cerr << "FAIL " << message << "\n";
        ++failed;
    }

    void eq(int got, int want, const std::string& message) {
        if (got == want) {
            ++passed;
            return;
        }
        std::cerr << "FAIL " << message << " got " << got << " want " << want << "\n";
        ++failed;
    }

    void err(MoveError got, MoveError want, const std::string& message) {
        expect(got == want, message + " got " + parrot::to_string(got) + " want " + parrot::to_string(want));
    }
};

bool same_card(const Card& a, const Card& b) {
    return a.id == b.id && a.suit == b.suit && a.rank == b.rank && a.face_up == b.face_up;
}

bool same_table(const Game& a, const Game& b) {
    if (a.score != b.score || a.moves != b.moves || a.undo_count != b.undo_count || a.won != b.won) return false;
    if (a.completed != b.completed || a.history.size() != b.history.size()) return false;
    if (a.stock.size() != b.stock.size()) return false;
    for (std::size_t i = 0; i < a.stock.size(); ++i) {
        if (!same_card(a.stock[i], b.stock[i])) return false;
    }
    for (int column = 0; column < parrot::kColumns; ++column) {
        const auto& left = a.columns[static_cast<std::size_t>(column)];
        const auto& right = b.columns[static_cast<std::size_t>(column)];
        if (left.size() != right.size()) return false;
        for (std::size_t i = 0; i < left.size(); ++i) {
            if (!same_card(left[i], right[i])) return false;
        }
    }
    return true;
}

int cards_on_table(const Game& game) {
    int count = static_cast<int>(game.stock.size()) + static_cast<int>(game.completed.size()) * parrot::kRunLength;
    for (const std::vector<Card>& column : game.columns) count += static_cast<int>(column.size());
    return count;
}

std::vector<Card> every_card(const Game& game) {
    std::vector<Card> cards;
    for (const std::vector<Card>& column : game.columns) cards.insert(cards.end(), column.begin(), column.end());
    cards.insert(cards.end(), game.stock.begin(), game.stock.end());
    return cards;
}

std::vector<Card> descending(Suit suit, int from_rank, int to_rank, bool face_up = true) {
    std::vector<Card> cards;
    for (int rank = from_rank; rank >= to_rank; --rank) cards.push_back(C(suit, rank, face_up));
    return cards;
}

void test_deal_geometry(Check& check) {
    std::vector<Card> deck;
    deck.reserve(104);
    for (int i = 0; i < 104; ++i) deck.push_back(C(Suit::Spades, (i % 13) + 1, true, static_cast<uint8_t>(i)));

    const Game game = parrot::deal_ordered(Difficulty::OneSuit, 7, deck);
    check.eq(game.seed, 7, "seed is kept");
    check.eq(game.score, 500, "opening score");
    check.eq(game.moves, 0, "opening moves");
    check.eq(game.undo_count, 0, "opening undos");
    check.eq(static_cast<int>(game.completed.size()), 0, "nothing completed");
    check.expect(!game.won, "a fresh deal is not won");
    check.eq(parrot::deals_remaining(game), 5, "five deals in the stock");
    check.expect(parrot::can_deal(game), "a full table can deal");

    constexpr int heights[10] = {6, 6, 6, 6, 5, 5, 5, 5, 5, 5};
    int face_down = 0;
    for (int column = 0; column < 10; ++column) {
        const std::vector<Card>& cards = game.columns[static_cast<std::size_t>(column)];
        check.eq(static_cast<int>(cards.size()), heights[column], "column height");
        for (int row = 0; row < heights[column]; ++row) {
            const bool top = row == heights[column] - 1;
            check.expect(cards[static_cast<std::size_t>(row)].face_up == top, "only the top card is face up");
            if (!top) ++face_down;
        }
    }
    check.eq(face_down, 44, "forty-four cards start face down");
    check.eq(static_cast<int>(game.stock.size()), 50, "fifty cards in the stock");
    check.expect(!game.stock.front().face_up, "stock cards are face down");

    // Row by row, left to right. Column 0 takes deck ids 0, 10, 20, 30, 40, 50.
    const std::vector<Card>& first = game.columns[0];
    check.eq(first[0].id, 0, "first column bottom id");
    check.eq(first[5].id, 50, "first column top id");
    check.eq(game.columns[4][0].id, 4, "fifth column bottom id");
    check.eq(game.columns[4][4].id, 44, "fifth column top id");
    check.eq(game.columns[9][4].id, 49, "last column top id");
    check.eq(game.stock.front().id, 54, "first stock card follows the tableau");
}

void test_difficulties(Check& check) {
    const struct {
        Difficulty difficulty;
        int suits;
        int copies;
    } specs[] = {
        {Difficulty::OneSuit, 1, 8},
        {Difficulty::TwoSuits, 2, 4},
        {Difficulty::FourSuits, 4, 2},
    };
    for (const auto& spec : specs) {
        const Game first = parrot::deal_new(spec.difficulty, 1);
        const Game again = parrot::deal_new(spec.difficulty, 1);
        const Game other = parrot::deal_new(spec.difficulty, 2);
        check.eq(cards_on_table(first), 104, "a deal uses two decks");
        check.expect(same_table(first, again), "the same seed deals the same cards");
        check.expect(!same_table(first, other), "a different seed deals different cards");

        int suit_count[4] = {};
        int rank_count[14] = {};
        for (const Card& card : every_card(first)) {
            ++suit_count[static_cast<int>(card.suit)];
            ++rank_count[card.rank];
        }
        int suits_used = 0;
        for (int suit = 0; suit < 4; ++suit) {
            if (suit_count[suit] == 0) continue;
            ++suits_used;
            check.eq(suit_count[suit], spec.copies * 13, "copies of each used suit");
        }
        check.eq(suits_used, spec.suits, parrot::to_string(spec.difficulty));
        if (spec.difficulty == Difficulty::OneSuit) check.eq(suit_count[0], 104, "one suit is all spades");
        if (spec.difficulty == Difficulty::TwoSuits) {
            check.eq(suit_count[0], 52, "two suits include spades");
            check.eq(suit_count[1], 52, "two suits include hearts");
        }
        for (int rank = 1; rank <= 13; ++rank) check.eq(rank_count[rank], 8, "eight of each rank");
    }
}

void test_runs_and_rejections(Check& check) {
    check.eq(parrot::movable_run_length({}), 0, "empty column has no run");
    check.eq(parrot::movable_run_length({C(Suit::Spades, 8, false)}), 0, "a face-down card does not move");
    check.eq(parrot::movable_run_length({C(Suit::Spades, 9), C(Suit::Spades, 8), C(Suit::Spades, 7)}), 3, "same-suit run");
    check.eq(parrot::movable_run_length({C(Suit::Hearts, 9), C(Suit::Spades, 8), C(Suit::Spades, 7)}), 2,
             "a run stops at a suit change");
    check.eq(parrot::movable_run_length({C(Suit::Spades, 9), C(Suit::Spades, 7)}), 1, "a gap breaks the run");
    check.eq(parrot::movable_run_length({C(Suit::Spades, 4, false), C(Suit::Spades, 3), C(Suit::Spades, 2)}), 2,
             "a run stops at a face-down card");

    Layout layout;
    layout.columns[0] = {C(Suit::Hearts, 9), C(Suit::Spades, 8), C(Suit::Hearts, 7, true, 7)};
    layout.columns[1] = {C(Suit::Clubs, 9)};
    layout.columns[2] = {};
    occupy(layout);
    layout.columns[2].clear();
    Game game = parrot::from_layout(std::move(layout));
    const Game untouched = game;

    check.err(parrot::try_move(game, 0, 0, 1), MoveError::SameColumn, "no move onto the same column");
    check.err(parrot::try_move(game, 0, 1, 2), MoveError::NotARun, "mixed suits are not a run");
    check.err(parrot::try_move(game, 0, 1, 0), MoveError::NotARun, "count must be positive");
    check.err(parrot::try_move(game, 0, 11, 1), MoveError::BadColumn, "column index is checked");
    check.err(parrot::try_move(game, 2, 1, 1), MoveError::EmptySource, "an empty column has nothing to move");
    check.err(parrot::try_move(game, 0, 1, 1), MoveError::RankMismatch, "a seven does not land on a nine");
    check.expect(same_table(game, untouched), "a rejected move leaves the table alone");

    check.err(parrot::try_move(game, 0, 2, 1), MoveError::Ok, "any card may fill an empty column");
    check.eq(static_cast<int>(game.columns[2].size()), 1, "the empty column received one card");
    check.eq(game.columns[2][0].id, 7, "the moved card keeps its id");
    check.eq(game.moves, 1, "a transfer costs one move");
    check.eq(game.score, 499, "a transfer costs one point");

    check.err(parrot::try_undo(game), MoveError::Ok, "undo the empty-column fill");
    check.err(parrot::try_move(game, 0, 1, 2), MoveError::NotARun, "still not a run after undo");

    Layout stacked;
    stacked.columns[0] = descending(Suit::Spades, 9, 7);
    stacked.columns[1] = {C(Suit::Hearts, 9)};
    occupy(stacked);
    Game split = parrot::from_layout(std::move(stacked));
    check.err(parrot::try_move(split, 0, 1, 2), MoveError::Ok, "a same-suit pair lands on the next rank, any suit");
    check.eq(static_cast<int>(split.columns[0].size()), 1, "the rest of the run stays behind");
    check.eq(split.columns[0][0].rank, 9, "the nine stays");
    check.eq(split.columns[1].back().rank, 7, "the seven is on top");
}

void test_flip_and_kings(Check& check) {
    Layout layout;
    layout.columns[0] = {C(Suit::Diamonds, 3, false, 3), C(Suit::Hearts, 7), C(Suit::Hearts, 6)};
    layout.columns[1] = {C(Suit::Clubs, 8)};
    layout.columns[2] = {C(Suit::Spades, 13)};
    occupy(layout);
    Game game = parrot::from_layout(std::move(layout));

    check.err(parrot::try_move(game, 2, 1, 1), MoveError::RankMismatch, "a king only sits on an empty column");
    check.err(parrot::try_move(game, 0, 1, 2), MoveError::Ok, "the heart run moves onto the eight");
    check.eq(static_cast<int>(game.columns[0].size()), 1, "one card remains behind the run");
    check.expect(game.columns[0][0].face_up, "the uncovered card turns face up");
    check.eq(game.columns[0][0].id, 3, "it is the card that was face down");
}

void test_complete_run(Check& check) {
    Layout layout;
    layout.columns[0] = descending(Suit::Hearts, 13, 2);
    layout.columns[0].insert(layout.columns[0].begin(), C(Suit::Spades, 9, false, 9));
    layout.columns[1] = {C(Suit::Hearts, 1, true, 1)};
    occupy(layout);
    Game blocked = parrot::from_layout(layout);
    blocked.columns[0][0].face_up = false;
    // Hole in the run: the king, at the bottom of the thirteen, is face down.
    blocked.columns[0][1].face_up = false;
    Game game = blocked;
    check.err(parrot::try_move(game, 1, 0, 1), MoveError::Ok, "the ace still moves onto the two");
    check.eq(static_cast<int>(game.completed.size()), 0, "a face-down card in the run keeps it on the table");
    check.eq(game.score, 499, "the failed run still costs the move");
    check.eq(cards_on_table(game), cards_on_table(blocked), "no cards disappear");

    Game ready = parrot::from_layout(std::move(layout));
    const int ready_cards = cards_on_table(ready);
    check.err(parrot::try_move(ready, 1, 0, 1), MoveError::Ok, "the ace finishes the hearts");
    check.eq(static_cast<int>(ready.completed.size()), 1, "one run leaves");
    check.expect(ready.completed[0] == Suit::Hearts, "the run was hearts");
    check.eq(static_cast<int>(ready.columns[0].size()), 1, "the card under the king remains");
    check.expect(ready.columns[0][0].face_up, "that card turns over");
    check.eq(ready.columns[0][0].id, 9, "it is the buried spade");
    check.expect(ready.columns[1].empty(), "the ace left its column");
    check.eq(ready.moves, 1, "finishing a run is still one move");
    check.eq(ready.score, 599, "the run pays 100 and the move costs 1");
    check.eq(cards_on_table(ready), ready_cards, "removed cards still belong to the game");
    check.expect(!ready.won, "one run is not the game");

    check.err(parrot::try_undo(ready), MoveError::Ok, "undo the finished run");
    check.eq(static_cast<int>(ready.completed.size()), 0, "undo brings the run back");
    check.eq(static_cast<int>(ready.columns[0].size()), 13, "king through two are back, ace not yet");
    check.expect(!ready.columns[0][0].face_up, "the buried card is face down again");
    check.eq(ready.columns[1][0].id, 1, "the ace is back where it was");
    check.eq(ready.moves, 0, "undo rewinds the move counter");
    check.eq(ready.undo_count, 1, "the undo itself is counted");
    check.eq(ready.score, 499, "the undo point stays spent");
}

void test_deal(Check& check) {
    Layout blocked;
    blocked.columns[0] = {};
    occupy(blocked);
    blocked.columns[0].clear();
    for (int i = 0; i < 10; ++i) blocked.stock.push_back(C(Suit::Spades, 1, false, static_cast<uint8_t>(i)));
    Game gap = parrot::from_layout(blocked);
    check.expect(!parrot::can_deal(gap), "an empty column refuses a deal");
    check.err(parrot::try_deal(gap), MoveError::EmptyColumnBlocksDeal, "deal reports the empty column");
    check.eq(static_cast<int>(gap.stock.size()), 10, "a refused deal keeps the stock");

    gap.stock.pop_back();
    check.err(parrot::try_deal(gap), MoveError::NoStock, "a short stock is reported before the empty column");

    Layout full;
    occupy(full);
    for (int i = 0; i < 50; ++i) full.stock.push_back(C(Suit::Clubs, (i % 13) + 1, false, static_cast<uint8_t>(i)));
    Game game = parrot::from_layout(std::move(full));
    check.err(parrot::try_deal(game), MoveError::Ok, "a full table deals");
    check.eq(parrot::deals_remaining(game), 4, "one deal is spent");
    check.eq(game.moves, 1, "a deal costs one move");
    check.eq(game.score, 499, "a deal costs one point");
    for (int column = 0; column < 10; ++column) {
        const Card& dealt = game.columns[static_cast<std::size_t>(column)].back();
        check.eq(dealt.id, column, "deal goes left to right");
        check.expect(dealt.face_up, "dealt cards are face up");
    }
    for (int n = 0; n < 4; ++n) check.err(parrot::try_deal(game), MoveError::Ok, "the rest of the stock deals");
    check.err(parrot::try_deal(game), MoveError::NoStock, "the sixth deal does not exist");
    check.eq(game.moves, 5, "five deals, five moves");
    check.eq(game.score, 495, "five deals cost five points");
    check.eq(static_cast<int>(game.stock.size()), 0, "the stock is empty");

    check.err(parrot::try_undo(game), MoveError::Ok, "undo the last deal");
    check.eq(static_cast<int>(game.stock.size()), 10, "undo puts ten cards back");
    check.eq(game.stock.front().id, 40, "the last deal's first card is on top of the stock again");
    check.eq(game.moves, 4, "undo rewinds one deal");
    check.eq(game.undo_count, 1, "one undo spent");
    check.eq(game.score, 495, "four moves and one undo still cost five points");
}

void test_deal_completes_two_runs(Check& check) {
    Layout layout;
    layout.columns[0] = descending(Suit::Hearts, 13, 2);
    layout.columns[1] = descending(Suit::Spades, 13, 2);
    occupy(layout);
    layout.stock = {C(Suit::Hearts, 1, false, 1), C(Suit::Spades, 1, false, 2)};
    for (int i = 0; i < 8; ++i) layout.stock.push_back(C(Suit::Clubs, 4, false, static_cast<uint8_t>(10 + i)));
    Game game = parrot::from_layout(std::move(layout));
    const int before = cards_on_table(game);

    check.err(parrot::try_deal(game), MoveError::Ok, "the deal finishes two runs");
    check.eq(static_cast<int>(game.completed.size()), 2, "both runs leave");
    check.expect(game.completed[0] == Suit::Hearts, "left column finishes first");
    check.expect(game.completed[1] == Suit::Spades, "the next column finishes second");
    check.expect(game.columns[0].empty() && game.columns[1].empty(), "finished columns are empty");
    check.eq(game.score, 699, "two runs pay 200 and the deal costs 1");
    check.eq(cards_on_table(game), before, "the deal keeps every card");

    check.err(parrot::try_undo(game), MoveError::Ok, "undo the double finish");
    check.eq(static_cast<int>(game.completed.size()), 0, "both runs return");
    check.eq(static_cast<int>(game.columns[0].size()), 12, "hearts king through two return");
    check.eq(game.stock.front().id, 1, "the heart ace is the next stock card again");
    check.eq(game.score, 499, "undoing the deal leaves the undo point");
}

void test_undo_points_stack(Check& check) {
    Layout layout;
    layout.columns[0] = {C(Suit::Spades, 6, true, 6)};
    layout.columns[1] = {C(Suit::Hearts, 7, true, 7)};
    occupy(layout);
    Game game = parrot::from_layout(std::move(layout));

    check.err(parrot::try_undo(game), MoveError::NothingToUndo, "there is nothing to undo yet");
    check.err(parrot::try_move(game, 0, 1, 1), MoveError::Ok, "six onto seven");
    check.eq(game.score, 499, "score after the move");
    check.err(parrot::try_undo(game), MoveError::Ok, "undo the six");
    check.eq(game.moves, 0, "the move counter rewinds");
    check.eq(game.score, 499, "one undo costs one point");
    check.eq(game.columns[0][0].id, 6, "the six is home");
    check.err(parrot::try_undo(game), MoveError::NothingToUndo, "a second undo has nothing left");
    check.eq(game.score, 499, "a refused undo costs nothing more");

    check.err(parrot::try_move(game, 0, 1, 1), MoveError::Ok, "play the six again");
    check.eq(game.score, 498, "the old undo point is still gone");
    check.err(parrot::try_undo(game), MoveError::Ok, "undo again");
    check.eq(game.undo_count, 2, "undos accumulate");
    check.eq(game.score, 498, "two undos from the opening cost two points");
    check.expect(!parrot::can_undo(game), "history is empty");
}

void test_win(Check& check) {
    Layout layout;
    layout.columns[0] = descending(Suit::Spades, 13, 2);
    layout.columns[1] = {C(Suit::Spades, 1, true, 1)};
    for (int i = 0; i < 7; ++i) layout.completed.push_back(Suit::Spades);
    Game game = parrot::from_layout(std::move(layout));
    check.expect(!game.won, "seven runs are not a win");

    check.err(parrot::try_move(game, 1, 0, 1), MoveError::Ok, "the eighth run");
    check.expect(game.won, "eight runs win");
    check.eq(game.score, 1299, "500 - 1 + 800");
    check.err(parrot::try_move(game, 2, 3, 1), MoveError::GameOver, "the finished game rejects a move");
    check.err(parrot::try_deal(game), MoveError::GameOver, "the finished game rejects a deal");
    check.expect(!parrot::find_hint(game).has_value(), "the finished game has no hint");

    check.err(parrot::try_undo(game), MoveError::Ok, "the win can be undone");
    check.expect(!game.won, "undo leaves seven runs");
    check.eq(static_cast<int>(game.completed.size()), 7, "the eighth run returns to the table");
    check.eq(game.score, 1199, "500 + 700 - 1 undo");
}

void test_hints(Check& check) {
    Layout reveal;
    reveal.columns[0] = {C(Suit::Spades, 13, false), C(Suit::Spades, 4)};
    reveal.columns[1] = {C(Suit::Hearts, 5)};
    reveal.columns[2] = {C(Suit::Spades, 9)};
    reveal.columns[3] = {C(Suit::Spades, 8)};
    occupy(reveal);
    Game reveal_game = parrot::from_layout(std::move(reveal));
    const std::optional<Hint> reveal_hint = parrot::find_hint(reveal_game);
    check.expect(reveal_hint.has_value(), "a live table has a hint");
    if (reveal_hint) {
        check.expect(!reveal_hint->deal, "turning a card beats a plain build");
        check.eq(reveal_hint->from, 0, "hint moves the buried column");
        check.eq(reveal_hint->to, 1, "hint lands on the five");
        check.eq(reveal_hint->count, 1, "hint moves the single four");
        check.err(parrot::try_move(reveal_game, reveal_hint->from, reveal_hint->to, reveal_hint->count), MoveError::Ok,
                  "the reveal hint is a legal move");
        check.expect(reveal_game.columns[0][0].face_up, "the hinted move turns the card over");
    }

    Layout finish;
    finish.columns[0] = {C(Suit::Spades, 9, false), C(Suit::Spades, 4)};
    finish.columns[1] = {C(Suit::Hearts, 5)};
    finish.columns[2] = descending(Suit::Hearts, 13, 2);
    finish.columns[3] = {C(Suit::Hearts, 1)};
    occupy(finish);
    Game finish_game = parrot::from_layout(std::move(finish));
    const std::optional<Hint> finish_hint = parrot::find_hint(finish_game);
    check.expect(finish_hint.has_value(), "a finishing move is a hint");
    if (finish_hint) {
        check.eq(finish_hint->from, 3, "hint picks up the ace");
        check.eq(finish_hint->to, 2, "hint drops it on the two");
        check.eq(finish_hint->count, 1, "hint moves the ace alone");
        check.err(parrot::try_move(finish_game, finish_hint->from, finish_hint->to, finish_hint->count), MoveError::Ok,
                  "the finishing hint is a legal move");
        check.eq(static_cast<int>(finish_game.completed.size()), 1, "the hinted ace clears the run");
    }

    Layout quiet;
    occupy(quiet);
    for (int i = 0; i < 10; ++i) quiet.stock.push_back(C(Suit::Clubs, 4, false, static_cast<uint8_t>(i)));
    Game quiet_game = parrot::from_layout(quiet);
    const std::optional<Hint> deal_hint = parrot::find_hint(quiet_game);
    check.expect(deal_hint.has_value() && deal_hint->deal, "with no transfer, the hint is a deal");
    if (deal_hint && deal_hint->deal) check.err(parrot::try_deal(quiet_game), MoveError::Ok, "the deal hint is legal");

    quiet.stock.clear();
    check.expect(!parrot::find_hint(parrot::from_layout(std::move(quiet))).has_value(), "a stuck table has no hint");

    Layout plain;
    plain.columns[0] = {C(Suit::Spades, 8)};
    plain.columns[1] = {C(Suit::Spades, 9)};
    occupy(plain);
    for (int i = 0; i < 10; ++i) plain.stock.push_back(C(Suit::Clubs, 2, false, static_cast<uint8_t>(i)));
    const std::optional<Hint> build_hint = parrot::find_hint(parrot::from_layout(std::move(plain)));
    check.expect(build_hint.has_value() && !build_hint->deal, "a legal build beats dealing");
    if (build_hint) {
        check.eq(build_hint->from, 0, "hint moves the eight");
        check.eq(build_hint->to, 1, "hint builds on the nine");
    }

    Layout twins;
    twins.columns[0] = {C(Suit::Spades, 9), C(Suit::Spades, 8)};
    twins.columns[1] = {C(Suit::Spades, 9)};
    occupy(twins);
    for (int i = 0; i < 10; ++i) twins.stock.push_back(C(Suit::Clubs, 3, false, static_cast<uint8_t>(i + 1)));
    Game twin_game = parrot::from_layout(twins);
    const std::optional<Hint> twin_hint = parrot::find_hint(twin_game);
    check.expect(twin_hint.has_value() && twin_hint->deal, "a stack parked on two equal nines is not a hint");
    check.err(parrot::try_move(twin_game, 0, 1, 1), MoveError::Ok, "the eight can still be moved by hand");
    const std::optional<Hint> after_swap = parrot::find_hint(twin_game);
    check.expect(after_swap.has_value() && after_swap->deal, "the hint does not send the eight back");

    Layout setup;
    setup.columns[0] = {C(Suit::Spades, 13, false), C(Suit::Hearts, 9), C(Suit::Spades, 8)};
    setup.columns[1] = {C(Suit::Spades, 9)};
    setup.columns[2] = {};
    occupy(setup);
    setup.columns[2].clear();
    const std::optional<Hint> setup_hint = parrot::find_hint(parrot::from_layout(setup));
    check.expect(setup_hint.has_value() && !setup_hint->deal, "moving the eight frees the nine");
    if (setup_hint) {
        check.eq(setup_hint->from, 0, "hint takes the eight off the buried nine");
        check.eq(setup_hint->to, 1, "hint parks the eight on the other nine");
        check.eq(setup_hint->count, 1, "hint moves only the eight");
    }

    bool oscillated = false;
    for (uint32_t seed = 1; seed <= 12 && !oscillated; ++seed) {
        Game dealt = parrot::deal_new(Difficulty::OneSuit, seed);
        Hint previous;
        bool have_previous = false;
        for (int step = 0; step < 80 && !dealt.won; ++step) {
            const Hint* avoid = have_previous && !previous.deal ? &previous : nullptr;
            const std::optional<Hint> hint = parrot::find_hint(dealt, avoid);
            if (!hint) break;
            if (!hint->deal && have_previous && !previous.deal && hint->from == previous.to && hint->to == previous.from &&
                hint->count == previous.count) {
                oscillated = true;
                break;
            }
            if (hint->deal) parrot::try_deal(dealt);
            else parrot::try_move(dealt, hint->from, hint->to, hint->count);
            previous = *hint;
            have_previous = true;
        }
    }
    check.expect(!oscillated, "following hints does not swap a stack back and forth");
}

// What the rules promise, written a second way, so a random walk can compare
// try_move against it: the cards lifted must be face up, one suit, and
// descending by one; they land on an empty column or on the next rank up.
// Colour and the destination's suit do not matter.
MoveError expected_move(const Game& game, int from, int to, int count) {
    if (game.won) return MoveError::GameOver;
    if (from == to) return MoveError::SameColumn;
    const std::vector<Card>& source = game.columns[static_cast<std::size_t>(from)];
    const std::vector<Card>& dest = game.columns[static_cast<std::size_t>(to)];
    if (source.empty()) return MoveError::EmptySource;
    if (count <= 0 || count > static_cast<int>(source.size())) return MoveError::NotARun;
    const std::size_t first = source.size() - static_cast<std::size_t>(count);
    for (std::size_t i = first; i < source.size(); ++i) {
        if (!source[i].face_up) return MoveError::NotARun;
        if (i > first && (source[i].suit != source[first].suit || source[i].rank + 1 != source[i - 1].rank)) {
            return MoveError::NotARun;
        }
    }
    if (!dest.empty() && dest.back().rank != source[first].rank + 1) return MoveError::RankMismatch;
    return MoveError::Ok;
}

void test_mixed_suits(Check& check) {
    // Spider builds by rank alone. Red on red, black on black, and red on
    // black are all legal landings; only a lift of several cards asks for one suit.
    const Suit suits[] = {Suit::Spades, Suit::Hearts, Suit::Diamonds, Suit::Clubs};
    for (Suit lower : suits) {
        for (Suit upper : suits) {
            Layout layout;
            layout.difficulty = Difficulty::FourSuits;
            layout.columns[0] = {C(lower, 9), C(upper, 8)};
            layout.columns[1] = {C(lower, 9)};
            layout.columns[2] = {C(upper, 10)};
            occupy(layout);
            Game game = parrot::from_layout(std::move(layout));
            const std::string pair = std::string(parrot::to_string(upper)) + " on " + parrot::to_string(lower);
            check.err(parrot::try_move(game, 0, 1, 1), MoveError::Ok, "an eight lands on a nine: " + pair);
            // Now column 1 is nine, eight. It moves as a pair only when the suits match.
            const MoveError want = lower == upper ? MoveError::Ok : MoveError::NotARun;
            check.err(parrot::try_move(game, 1, 2, 2), want, "a nine-eight pair onto a ten: " + pair);
        }
    }

    // A descending pile of mixed suits is stuck as a pile, but its top card
    // still moves, and each card under it moves once it is the top.
    Layout pile;
    pile.difficulty = Difficulty::FourSuits;
    pile.columns[0] = {C(Suit::Spades, 9), C(Suit::Hearts, 8), C(Suit::Diamonds, 7), C(Suit::Diamonds, 6)};
    pile.columns[1] = {C(Suit::Clubs, 10)};
    pile.columns[2] = {C(Suit::Clubs, 8)};
    pile.columns[3] = {C(Suit::Hearts, 9)};
    occupy(pile);
    Game stuck = parrot::from_layout(std::move(pile));
    check.eq(parrot::movable_run_length(stuck.columns[0]), 2, "only the two diamonds lift together");
    check.err(parrot::try_move(stuck, 0, 1, 4), MoveError::NotARun, "the mixed pile does not move onto the ten");
    check.err(parrot::try_move(stuck, 0, 2, 3), MoveError::NotARun, "nor does its mixed lower part");
    check.err(parrot::try_move(stuck, 0, 2, 2), MoveError::Ok, "the diamond pair moves onto a club eight");
    check.err(parrot::try_move(stuck, 0, 3, 1), MoveError::Ok, "then the heart eight moves onto a heart nine");
    check.err(parrot::try_move(stuck, 0, 1, 1), MoveError::Ok, "then the spade nine moves onto the club ten");

    // A mixed king-to-ace pile is not a finished run.
    Layout almost;
    almost.difficulty = Difficulty::TwoSuits;
    almost.columns[0] = descending(Suit::Spades, 13, 8);
    std::vector<Card> hearts = descending(Suit::Hearts, 7, 2);
    almost.columns[0].insert(almost.columns[0].end(), hearts.begin(), hearts.end());
    almost.columns[1] = {C(Suit::Spades, 1)};
    occupy(almost);
    Game mixed = parrot::from_layout(std::move(almost));
    check.err(parrot::try_move(mixed, 1, 0, 1), MoveError::Ok, "the ace lands on the two");
    check.eq(static_cast<int>(mixed.completed.size()), 0, "a king-to-ace pile of two suits stays on the table");
    check.eq(static_cast<int>(mixed.columns[0].size()), 13, "all thirteen cards are still in the column");

    // Random walks over real deals. Every answer from try_move must match the
    // second statement of the rules above, and no card may be lost or copied.
    const Difficulty levels[] = {Difficulty::TwoSuits, Difficulty::FourSuits};
    for (Difficulty level : levels) {
        int wrong = 0;
        int lost = 0;
        int accepted = 0;
        int refused_run = 0;
        uint32_t state = 12345u + static_cast<uint32_t>(level);
        auto next = [&state](int bound) {
            state = state * 1664525u + 1013904223u;
            return static_cast<int>((state >> 8) % static_cast<uint32_t>(bound));
        };
        for (uint32_t seed = 1; seed <= 40; ++seed) {
            Game game = parrot::deal_new(level, seed);
            for (int step = 0; step < 600 && !game.won; ++step) {
                if (next(60) == 0) {
                    parrot::try_deal(game);
                } else {
                    // Half the tries follow a hint so the table keeps changing; the rest are blind.
                    int from = next(parrot::kColumns);
                    int to = next(parrot::kColumns);
                    const int height = static_cast<int>(game.columns[static_cast<std::size_t>(from)].size());
                    int count = 1 + next(std::max(1, std::min(height, 4)));
                    if (next(2) == 0) {
                        const std::optional<Hint> hint = parrot::find_hint(game);
                        if (hint && !hint->deal) {
                            from = hint->from;
                            to = hint->to;
                            count = hint->count;
                        }
                    }
                    const MoveError want = expected_move(game, from, to, count);
                    const MoveError got = parrot::try_move(game, from, to, count);
                    if (got != want) ++wrong;
                    if (got == MoveError::Ok) ++accepted;
                    if (got == MoveError::NotARun) ++refused_run;
                }
                if (cards_on_table(game) != 104) ++lost;
            }
        }
        const std::string name = parrot::to_string(level);
        check.eq(wrong, 0, name + ": every random move is judged by rank and same-suit lift alone");
        check.eq(lost, 0, name + ": random play keeps 104 cards");
        check.expect(accepted > 500, name + ": the random walk made real moves");
        check.expect(refused_run > 50, name + ": the random walk tried mixed lifts");
    }
}

}  // namespace

int main() {
    Check check;
    test_deal_geometry(check);
    test_difficulties(check);
    test_runs_and_rejections(check);
    test_flip_and_kings(check);
    test_complete_run(check);
    test_deal(check);
    test_deal_completes_two_runs(check);
    test_undo_points_stack(check);
    test_win(check);
    test_hints(check);
    test_mixed_suits(check);

    if (check.failed != 0) {
        std::cerr << check.failed << " failed, " << check.passed << " passed\n";
        return 1;
    }
    std::cout << "ok " << check.passed << "\n";
    return 0;
}
