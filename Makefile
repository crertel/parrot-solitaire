CXX ?= c++
CXXFLAGS ?= -std=c++20 -Wall -Wextra -Wpedantic -Werror -O2
BUILD := build
FONT_PATH ?=
PKG_CONFIG ?= pkg-config

ifeq ($(OS),Windows_NT)
  EXE := .exe
else
  EXE :=
endif

RAYLIB_CFLAGS := $(shell $(PKG_CONFIG) --cflags raylib 2>/dev/null)
ifeq ($(STATIC_RAYLIB),1)
  RAYLIB_LIBS := $(shell $(PKG_CONFIG) --libs --static raylib 2>/dev/null)
else
  RAYLIB_LIBS := $(shell $(PKG_CONFIG) --libs raylib 2>/dev/null)
endif

# A Windows release is one exe. -static is required: on MSYS2, -Bstatic
# does not stop the driver from linking libwinpthread dynamically.
# OpenGL, GDI, and WinMM stay system DLLs. export-cards keeps a console;
# the game link adds -mwindows.
# raylib 6.2's pkg-config file does not list the system libraries a static
# build needs, so those are named here.
GAME_LDFLAGS :=
ifeq ($(OS),Windows_NT)
  RAYLIB_LIBS += -static -lopengl32 -lgdi32 -lwinmm -lshell32
  GAME_LDFLAGS += -mwindows
else ifeq ($(STATIC_RAYLIB),1)
  RAYLIB_LIBS += -lGL -lm -lpthread -ldl -lrt -lX11 -lXrandr -lXi -lXinerama -lXcursor -lXext
endif

GAME_CXXFLAGS := $(CXXFLAGS) $(RAYLIB_CFLAGS)
ifneq ($(FONT_PATH),)
  GAME_CXXFLAGS += -DFONT_PATH=\"$(FONT_PATH)\"
endif

# The corner stamp is the release version plus the git revision, when git is available.
PARROT_VERSION := $(shell tr -d '[:space:]' < VERSION)
PARROT_REVISION := $(shell git rev-parse --short=7 HEAD 2>/dev/null)
GAME_CXXFLAGS += -DPARROT_VERSION=\"$(PARROT_VERSION)\"
ifneq ($(PARROT_REVISION),)
  ifneq ($(shell git status --porcelain 2>/dev/null),)
    PARROT_REVISION := $(PARROT_REVISION)-dirty
  endif
  GAME_CXXFLAGS += -DPARROT_REVISION=\"$(PARROT_REVISION)\"
endif

# resources/*.jpg are turned into ExportImageAsCode() headers, then compiled in.
CARD_HEADERS := $(BUILD)/gen/card_grey.h $(BUILD)/gen/card_cockatiel.h $(BUILD)/gen/card_albino.h \
	$(BUILD)/gen/card_parakeet.h $(BUILD)/gen/card_quaker.h $(BUILD)/gen/card_lovebird.h

.PHONY: all test game run smoke clean

all: test game

test: $(BUILD)/rules_test$(EXE)
	$(BUILD)/rules_test$(EXE)

game: $(BUILD)/parrot-solitaire$(EXE)

run: game
	$(BUILD)/parrot-solitaire$(EXE)

smoke: game
	PARROT_SMOKE=1 $(BUILD)/parrot-solitaire$(EXE)

$(BUILD)/rules_test$(EXE): src/rules.cpp src/rules_test.cpp src/rules.hpp
	mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ src/rules.cpp src/rules_test.cpp

$(BUILD)/export-cards$(EXE): src/export_cards.cpp
	mkdir -p $(BUILD)
	$(CXX) $(GAME_CXXFLAGS) -o $@ src/export_cards.cpp $(RAYLIB_LIBS)

$(BUILD)/gen/card_grey.h: resources/card-grey.jpg $(BUILD)/export-cards$(EXE)
	mkdir -p $(BUILD)/gen
	$(BUILD)/export-cards$(EXE) $< $@

$(BUILD)/gen/card_cockatiel.h: resources/card-cockatiel.jpg $(BUILD)/export-cards$(EXE)
	mkdir -p $(BUILD)/gen
	$(BUILD)/export-cards$(EXE) $< $@

$(BUILD)/gen/card_albino.h: resources/card-albino.jpg $(BUILD)/export-cards$(EXE)
	mkdir -p $(BUILD)/gen
	$(BUILD)/export-cards$(EXE) $< $@

$(BUILD)/gen/card_parakeet.h: resources/card-parakeet.jpg $(BUILD)/export-cards$(EXE)
	mkdir -p $(BUILD)/gen
	$(BUILD)/export-cards$(EXE) $< $@

$(BUILD)/gen/card_quaker.h: resources/card-quaker.jpg $(BUILD)/export-cards$(EXE)
	mkdir -p $(BUILD)/gen
	$(BUILD)/export-cards$(EXE) $< $@

$(BUILD)/gen/card_lovebird.h: resources/card-lovebird.jpg $(BUILD)/export-cards$(EXE)
	mkdir -p $(BUILD)/gen
	$(BUILD)/export-cards$(EXE) $< $@

$(BUILD)/card_art.o: src/card_art.cpp src/card_art.hpp $(CARD_HEADERS)
	$(CXX) $(GAME_CXXFLAGS) -I$(BUILD)/gen -c -o $@ src/card_art.cpp

$(BUILD)/parrot-solitaire$(EXE): src/main.cpp src/rules.cpp src/rules.hpp src/card_designs.cpp src/card_designs.hpp $(BUILD)/card_art.o VERSION
	mkdir -p $(BUILD)
	$(CXX) $(GAME_CXXFLAGS) -o $@ src/main.cpp src/rules.cpp src/card_designs.cpp $(BUILD)/card_art.o $(RAYLIB_LIBS) $(GAME_LDFLAGS)

clean:
	rm -rf $(BUILD)
