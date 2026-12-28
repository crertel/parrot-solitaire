# Changelog

All notable changes to Parrot Solitaire are documented in this file.

The format is based on Keep a Changelog, and this project uses semantic versioning.

## [Unreleased]

### Added

- An Options screen, opened from the title screen or with O during a game. Choices are saved between runs.
- Four drawn card backs: Confetti, Argyle, Sunburst, and Scales.
- Table colours: green, blue, burgundy, slate, and purple.
- A four-colour deck, with blue diamonds and green clubs, and a large-print card face.
- Particle effects when a card lands, a run is finished, and the table is cleared. Effects can be turned off in Options.
- A message when a card will not lift because the cards on it are not one suit, and when a drop is refused for its rank.
- Tests that two-suit and four-suit games build by rank alone and lift only same-suit runs.

### Changed

- The hint outline is thicker, brighter, and drawn around the card on a dark keyline.

## [0.2.0] - 2026-11-28

### Added

- The version and git revision are shown in the top-right corner and in the window title.

## [0.1.0] - 2026-11-28

### Added

- Classic two-deck Spider Solitaire, with one suit, two suits, and four suits.
- Seeded deals, hints, undo, and a JSONL log of each game.
- Card backs for an African grey, a cockatiel, an albino cockatiel, a parakeet, a quaker, and a lovebird.
- Linux and Windows release builds.

[0.2.0]: https://github.com/crertel/parrot-solitaire/releases/tag/v0.2.0
[0.1.0]: https://github.com/crertel/parrot-solitaire/releases/tag/v0.1.0
