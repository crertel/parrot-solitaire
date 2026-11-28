CXX ?= c++
CXXFLAGS ?= -std=c++20 -Wall -Wextra -Wpedantic -Werror -O2
BUILD := build
FONT_PATH ?=

RAYLIB_CFLAGS := $(shell pkg-config --cflags raylib 2>/dev/null)
RAYLIB_LIBS := $(shell pkg-config --libs raylib 2>/dev/null)

GAME_CXXFLAGS := $(CXXFLAGS) $(RAYLIB_CFLAGS)
ifneq ($(FONT_PATH),)
  GAME_CXXFLAGS += -DFONT_PATH=\"$(FONT_PATH)\"
endif

# resources/*.jpg are turned into ExportImageAsCode() headers, then compiled in.
CARD_HEADERS := $(BUILD)/gen/card_grey.h $(BUILD)/gen/card_cockatiel.h $(BUILD)/gen/card_albino.h \
	$(BUILD)/gen/card_parakeet.h $(BUILD)/gen/card_quaker.h $(BUILD)/gen/card_lovebird.h

.PHONY: all test game run smoke clean

all: test game

test: $(BUILD)/rules_test
	$(BUILD)/rules_test

game: $(BUILD)/parrot-solitaire

run: game
	$(BUILD)/parrot-solitaire

smoke: game
	PARROT_SMOKE=1 $(BUILD)/parrot-solitaire

$(BUILD)/rules_test: src/rules.cpp src/rules_test.cpp src/rules.hpp
	mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ src/rules.cpp src/rules_test.cpp

$(BUILD)/export-cards: src/export_cards.cpp
	mkdir -p $(BUILD)
	$(CXX) $(GAME_CXXFLAGS) -o $@ src/export_cards.cpp $(RAYLIB_LIBS)

$(BUILD)/gen/card_grey.h: resources/card-grey.jpg $(BUILD)/export-cards
	mkdir -p $(BUILD)/gen
	$(BUILD)/export-cards $< $@

$(BUILD)/gen/card_cockatiel.h: resources/card-cockatiel.jpg $(BUILD)/export-cards
	mkdir -p $(BUILD)/gen
	$(BUILD)/export-cards $< $@

$(BUILD)/gen/card_albino.h: resources/card-albino.jpg $(BUILD)/export-cards
	mkdir -p $(BUILD)/gen
	$(BUILD)/export-cards $< $@

$(BUILD)/gen/card_parakeet.h: resources/card-parakeet.jpg $(BUILD)/export-cards
	mkdir -p $(BUILD)/gen
	$(BUILD)/export-cards $< $@

$(BUILD)/gen/card_quaker.h: resources/card-quaker.jpg $(BUILD)/export-cards
	mkdir -p $(BUILD)/gen
	$(BUILD)/export-cards $< $@

$(BUILD)/gen/card_lovebird.h: resources/card-lovebird.jpg $(BUILD)/export-cards
	mkdir -p $(BUILD)/gen
	$(BUILD)/export-cards $< $@

$(BUILD)/card_art.o: src/card_art.cpp src/card_art.hpp $(CARD_HEADERS)
	$(CXX) $(GAME_CXXFLAGS) -I$(BUILD)/gen -c -o $@ src/card_art.cpp

$(BUILD)/parrot-solitaire: src/main.cpp src/rules.cpp src/rules.hpp $(BUILD)/card_art.o
	mkdir -p $(BUILD)
	$(CXX) $(GAME_CXXFLAGS) -o $@ src/main.cpp src/rules.cpp $(BUILD)/card_art.o $(RAYLIB_LIBS)

clean:
	rm -rf $(BUILD)
