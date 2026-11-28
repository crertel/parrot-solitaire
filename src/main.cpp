#include "card_art.hpp"
#include "card_designs.hpp"
#include "rules.hpp"

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpedantic"
#endif
#include "raylib.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

extern "C" void rlDrawRenderBatchActive(void);

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <optional>

namespace {
using parrot::Card;
using parrot::Difficulty;
using parrot::Game;
using parrot::Hint;
using parrot::MoveError;

// The felt, the header strip above it, and the deal bar below it.
struct Table {
    const char* name;
    Color felt;
    Color header;
    Color bar;
};
constexpr int kTableCount = 5;
constexpr Table kTables[kTableCount] = {
    {"Green", {11, 92, 52, 255}, {7, 58, 34, 255}, {4, 40, 24, 255}},
    {"Blue", {18, 72, 122, 255}, {11, 46, 82, 255}, {7, 32, 58, 255}},
    {"Burgundy", {112, 26, 44, 255}, {74, 16, 30, 255}, {52, 10, 20, 255}},
    {"Slate", {58, 66, 78, 255}, {38, 44, 54, 255}, {26, 30, 38, 255}},
    {"Purple", {74, 44, 116, 255}, {48, 28, 78, 255}, {34, 18, 56, 255}},
};
constexpr Color kCream{236, 224, 190, 255};
constexpr Color kCreamHot{255, 240, 206, 255};
constexpr Color kInk{28, 34, 30, 255};
constexpr Color kGold{232, 186, 64, 255};
constexpr Color kRed{186, 32, 44, 255};
constexpr Color kBlack{24, 26, 30, 255};
// The four-colour deck gives diamonds and clubs their own ink.
constexpr Color kDiamondBlue{24, 92, 190, 255};
constexpr Color kClubGreen{20, 124, 62, 255};
constexpr Color kPaper{250, 248, 242, 255};

#ifndef PARROT_VERSION
#define PARROT_VERSION "dev"
#endif

// Release version, and the git revision when the build had one.
const char* build_id() {
#ifdef PARROT_REVISION
    return "v" PARROT_VERSION "+" PARROT_REVISION;
#else
    return "v" PARROT_VERSION;
#endif
}

enum class Screen { Title, Play, Options };
enum class GrabKind { None, Button, Stock, Run };
enum class Bird : uint8_t { Grey = 0, Cockatiel, Albino, Parakeet, Quaker, Lovebird };
constexpr int kBirdCount = 6;
// Card backs: the six bird JPEGs, then the drawn designs.
constexpr int kBackCount = kBirdCount + kDesignCount;

enum OptGroup { OptBack = 0, OptTable, OptSuits, OptPrint, OptEffects, OptGroupCount };
struct OptButton {
    Rectangle r{};
    int group = 0;
    int value = 0;
};
constexpr int kOptButtons = kBackCount + kTableCount + 6;

struct Grab {
    GrabKind kind = GrabKind::None;
    int id = 0;
    int index = 0;
    int count = 0;
    Vector2 offset{0, 0};
};

struct Metrics {
    float card_w = 0;
    float card_h = 0;
    float tableau_y = 0;
    float tableau_bottom = 0;
    float col_x[parrot::kColumns]{};
    float col_y[parrot::kColumns][104]{};
    float up_step[parrot::kColumns]{};
    int col_n[parrot::kColumns]{};
    Rectangle stock_hit{};
    Rectangle stock_card{};
    Rectangle deal{};
    Rectangle foundations[8]{};
    Rectangle undo{};
    Rectangle hint{};
    Rectangle newer{};
    Rectangle title_btn[3]{};
    Rectangle seed_box{};
    Rectangle options_btn{};
    OptButton opt[kOptButtons]{};
    Rectangle opt_label[OptGroupCount]{};
    Rectangle opt_preview{};
    Rectangle opt_done{};
    float opt_top = 0;
    Rectangle win_panel{};
    Rectangle win_new{};
    Rectangle win_undo{};
};

// One JSON object per line. The first line deals the game; later lines are
// the actions, including ones the rules refused. Flushed on every line so a
// crash still leaves a replay: deal_new(seed), then each "ok":true action.
// Files land in $XDG_STATE_HOME/parrot-solitaire/, ~/.local/state/parrot-solitaire/,
// or %LOCALAPPDATA%\parrot-solitaire on Windows.
struct GameLog {
    FILE* file = nullptr;

    GameLog() = default;
    GameLog(const GameLog&) = delete;
    GameLog& operator=(const GameLog&) = delete;
    ~GameLog() { close(); }

    void close() {
        if (file == nullptr) return;
        std::fclose(file);
        file = nullptr;
    }

    void begin(const Game& game) {
        close();
        if (std::getenv("PARROT_SMOKE") != nullptr) return;
        char dir[400];
        if (!log_dir(dir, sizeof dir)) return;
        char path[520];
        std::snprintf(path, sizeof path, "%s/%u-%lld.jsonl", dir, game.seed, static_cast<long long>(std::time(nullptr)));
        file = std::fopen(path, "w");
        if (file == nullptr) return;
        std::fprintf(stderr, "game log: %s\n", path);
        std::fprintf(file, "{\"v\":1,\"event\":\"deal\",\"difficulty\":\"%s\",\"seed\":%u}\n", parrot::to_string(game.difficulty),
                     game.seed);
        std::fflush(file);
    }

    void result(const char* event, const char* fields, MoveError error) {
        if (file == nullptr) return;
        if (error == MoveError::Ok) {
            std::fprintf(file, "{\"event\":\"%s\"%s,\"ok\":true}\n", event, fields);
        } else {
            std::fprintf(file, "{\"event\":\"%s\"%s,\"ok\":false,\"error\":\"%s\"}\n", event, fields, parrot::to_string(error));
        }
        std::fflush(file);
    }

    static bool log_dir(char* out, std::size_t out_n) {
        namespace fs = std::filesystem;
        const auto set = [](const char* value) { return value != nullptr && value[0] != '\0'; };
        fs::path base;
#if defined(_WIN32)
        if (const char* local = std::getenv("LOCALAPPDATA"); set(local)) base = local;
        else if (const char* profile = std::getenv("USERPROFILE"); set(profile)) base = fs::path(profile) / "AppData" / "Local";
#else
        if (const char* state = std::getenv("XDG_STATE_HOME"); set(state)) base = state;
        else if (const char* home = std::getenv("HOME"); set(home)) base = fs::path(home) / ".local" / "state";
#endif
        if (base.empty()) return false;
        fs::path dir = base / "parrot-solitaire";
        std::error_code error;
        fs::create_directories(dir, error);
        if (error) return false;
        const std::string text = dir.string();
        if (text.size() + 1 > out_n) return false;
        std::snprintf(out, out_n, "%s", text.c_str());
        return true;
    }
};

// Confetti, sparks, and feathers. They are decoration only: nothing in the
// rules or the log knows about them, and the Effects option turns them off.
struct Particle {
    Vector2 pos{0, 0};
    Vector2 vel{0, 0};
    float rot = 0;
    float spin = 0;
    float age = 0;
    float life = 1;
    float size = 6;
    Color color{255, 255, 255, 255};
    int shape = 0; // 0 confetti, 1 spark, 2 feather
};
constexpr int kMaxParticles = 700;
struct Particles {
    Particle items[kMaxParticles]{};
    int n = 0;
    uint32_t rng = 0x9e3779b9u;
    float rain = 0;
};

struct App {
    Screen screen = Screen::Title;
    Game game{};
    Grab grab{};
    std::optional<Hint> hint;
    float elapsed = 0;
    float tip_until = 0;
    float message_until = 0;
    char message[180]{};
    bool owns_font = false;
    Font font{};
    GameLog log{};
    char seed_text[16]{};
    int seed_len = 0;
    bool seed_focus = false;
    bool have_game = false;
    std::optional<Hint> last_move;
    Screen options_from = Screen::Title;
    int back = 0;
    int table = 0;
    bool four_colour = false;
    bool large_print = false;
    bool effects = true;
    Texture2D card_tex[kBackCount]{};
    Particles fx{};
};

const Table& table_of(const App& app) { return kTables[std::clamp(app.table, 0, kTableCount - 1)]; }

// Settings sit beside the game logs, one name=value per line.
void save_settings(const App& app) {
    if (std::getenv("PARROT_SMOKE") != nullptr) return;
    char dir[400];
    if (!GameLog::log_dir(dir, sizeof dir)) return;
    char path[520];
    std::snprintf(path, sizeof path, "%s/settings.txt", dir);
    FILE* file = std::fopen(path, "w");
    if (file == nullptr) return;
    std::fprintf(file, "back=%d\ntable=%d\nfour_colour=%d\nlarge_print=%d\neffects=%d\n", app.back, app.table,
                 app.four_colour ? 1 : 0, app.large_print ? 1 : 0, app.effects ? 1 : 0);
    std::fclose(file);
}

void load_settings(App& app) {
    if (std::getenv("PARROT_SMOKE") != nullptr) return;
    char dir[400];
    if (!GameLog::log_dir(dir, sizeof dir)) return;
    char path[520];
    std::snprintf(path, sizeof path, "%s/settings.txt", dir);
    FILE* file = std::fopen(path, "r");
    if (file == nullptr) return;
    char name[32];
    int value = 0;
    while (std::fscanf(file, " %31[^=\n]=%d", name, &value) == 2) {
        if (std::strcmp(name, "back") == 0 && value >= 0 && value < kBackCount) app.back = value;
        else if (std::strcmp(name, "table") == 0 && value >= 0 && value < kTableCount) app.table = value;
        else if (std::strcmp(name, "four_colour") == 0) app.four_colour = value != 0;
        else if (std::strcmp(name, "large_print") == 0) app.large_print = value != 0;
        else if (std::strcmp(name, "effects") == 0) app.effects = value != 0;
    }
    std::fclose(file);
}

int option_value(const App& app, int group) {
    switch (group) {
    case OptBack: return app.back;
    case OptTable: return app.table;
    case OptSuits: return app.four_colour ? 1 : 0;
    case OptPrint: return app.large_print ? 1 : 0;
    default: return app.effects ? 1 : 0;
    }
}

void set_option(App& app, int group, int value) {
    switch (group) {
    case OptBack: app.back = std::clamp(value, 0, kBackCount - 1); break;
    case OptTable: app.table = std::clamp(value, 0, kTableCount - 1); break;
    case OptSuits: app.four_colour = value != 0; break;
    case OptPrint: app.large_print = value != 0; break;
    default:
        app.effects = value != 0;
        if (!app.effects) app.fx.n = 0;
        break;
    }
    save_settings(app);
}

void say(App& app, const char* text) {
    std::snprintf(app.message, sizeof app.message, "%s", text);
    app.message_until = static_cast<float>(GetTime()) + 4.f;
}

void tri(Vector2 a, Vector2 b, Vector2 c, Color color) {
    DrawTriangle(a, b, c, color);
    DrawTriangle(a, c, b, color);
}

Color suit_color(parrot::Suit suit, bool four_colour) {
    if (four_colour && suit == parrot::Suit::Diamonds) return kDiamondBlue;
    if (four_colour && suit == parrot::Suit::Clubs) return kClubGreen;
    return (suit == parrot::Suit::Hearts || suit == parrot::Suit::Diamonds) ? kRed : kBlack;
}

void draw_suit(parrot::Suit suit, Vector2 c, float size, Color color) {
    float r = size * 0.28f;
    if (suit == parrot::Suit::Hearts) {
        DrawCircleV(Vector2{c.x - r * 0.85f, c.y - r * 0.35f}, r, color);
        DrawCircleV(Vector2{c.x + r * 0.85f, c.y - r * 0.35f}, r, color);
        tri(Vector2{c.x - size * 0.52f, c.y - r * 0.05f}, Vector2{c.x + size * 0.52f, c.y - r * 0.05f},
            Vector2{c.x, c.y + size * 0.52f}, color);
    } else if (suit == parrot::Suit::Diamonds) {
        tri(Vector2{c.x, c.y - size * 0.52f}, Vector2{c.x + size * 0.38f, c.y}, Vector2{c.x, c.y + size * 0.52f}, color);
        tri(Vector2{c.x, c.y - size * 0.52f}, Vector2{c.x, c.y + size * 0.52f}, Vector2{c.x - size * 0.38f, c.y}, color);
    } else if (suit == parrot::Suit::Clubs) {
        DrawCircleV(Vector2{c.x, c.y - r * 0.85f}, r * 0.92f, color);
        DrawCircleV(Vector2{c.x - r * 0.85f, c.y + r * 0.25f}, r * 0.92f, color);
        DrawCircleV(Vector2{c.x + r * 0.85f, c.y + r * 0.25f}, r * 0.92f, color);
        tri(Vector2{c.x - size * 0.12f, c.y + r * 0.2f}, Vector2{c.x + size * 0.12f, c.y + r * 0.2f},
            Vector2{c.x, c.y + size * 0.58f}, color);
    } else {
        tri(Vector2{c.x, c.y - size * 0.58f}, Vector2{c.x + size * 0.46f, c.y + r * 0.15f},
            Vector2{c.x - size * 0.46f, c.y + r * 0.15f}, color);
        DrawCircleV(Vector2{c.x - r * 0.82f, c.y + r * 0.15f}, r, color);
        DrawCircleV(Vector2{c.x + r * 0.82f, c.y + r * 0.15f}, r, color);
        tri(Vector2{c.x - size * 0.11f, c.y + r * 0.35f}, Vector2{c.x + size * 0.11f, c.y + r * 0.35f},
            Vector2{c.x, c.y + size * 0.62f}, color);
    }
}

const char* bird_name(Bird bird);

const char* back_name(int back) {
    if (back >= kBirdCount) return design_name(back - kBirdCount);
    return bird_name(static_cast<Bird>(back));
}

float frand(Particles& fx) {
    fx.rng = fx.rng * 1664525u + 1013904223u;
    return static_cast<float>(fx.rng >> 8) / 16777216.f;
}

constexpr Color kSparkColors[] = {{232, 186, 64, 255}, {255, 240, 206, 255}, {255, 255, 255, 255}};
constexpr Color kPartyColors[] = {
    {214, 46, 52, 255}, {244, 196, 48, 255}, {36, 150, 68, 255}, {42, 104, 196, 255}, {32, 178, 184, 255}, {240, 84, 140, 255},
};

// A burst from one point. `spread` is the launch speed in pixels per second.
void emit(App& app, Vector2 at, int count, const Color* colors, int color_n, float spread, int shape, float size) {
    if (!app.effects) return;
    Particles& fx = app.fx;
    for (int i = 0; i < count && fx.n < kMaxParticles; ++i) {
        Particle& p = fx.items[fx.n++];
        const float angle = frand(fx) * 6.2831853f;
        const float speed = spread * (0.35f + 0.65f * frand(fx));
        p.pos = at;
        p.vel = Vector2{std::cos(angle) * speed, std::sin(angle) * speed - spread * 0.45f};
        p.rot = frand(fx) * 360.f;
        p.spin = (frand(fx) - 0.5f) * 720.f;
        p.age = 0;
        p.life = 0.7f + frand(fx) * 0.9f;
        p.size = size * (0.7f + 0.6f * frand(fx));
        p.color = colors[static_cast<int>(frand(fx) * static_cast<float>(color_n)) % color_n];
        p.shape = shape >= 0 ? shape : (i % 3 == 0 ? 2 : 0);
    }
}

void update_particles(App& app, float dt, int sw, int sh) {
    Particles& fx = app.fx;
    if (!app.effects) {
        fx.n = 0;
        return;
    }
    // A won table keeps raining until the player leaves it.
    if (app.screen == Screen::Play && app.game.won) {
        fx.rain += dt * 45.f;
        while (fx.rain >= 1.f) {
            fx.rain -= 1.f;
            if (fx.n >= kMaxParticles) continue;
            Particle& p = fx.items[fx.n++];
            p.pos = Vector2{frand(fx) * static_cast<float>(sw), -12.f};
            p.vel = Vector2{(frand(fx) - 0.5f) * 120.f, 60.f + frand(fx) * 120.f};
            p.rot = frand(fx) * 360.f;
            p.spin = (frand(fx) - 0.5f) * 540.f;
            p.age = 0;
            p.life = 3.2f;
            p.size = 9.f + frand(fx) * 7.f;
            p.color = kPartyColors[static_cast<int>(frand(fx) * 6.f) % 6];
            p.shape = fx.n % 3 == 0 ? 2 : 0;
        }
    }
    for (int i = 0; i < fx.n;) {
        Particle& p = fx.items[i];
        p.age += dt;
        if (p.age >= p.life || p.pos.y > static_cast<float>(sh) + 40.f) {
            p = fx.items[--fx.n];
            continue;
        }
        const float fall = p.shape == 1 ? 500.f : 380.f;
        p.vel.y += fall * dt;
        p.vel.x *= 1.f - std::min(1.f, 1.4f * dt);
        p.pos.x += p.vel.x * dt;
        p.pos.y += p.vel.y * dt;
        p.rot += p.spin * dt;
        ++i;
    }
}

void draw_particles(const App& app) {
    const Particles& fx = app.fx;
    for (int i = 0; i < fx.n; ++i) {
        const Particle& p = fx.items[i];
        const float left = (p.life - p.age) / (p.life * 0.35f);
        Color color = p.color;
        color.a = static_cast<unsigned char>(std::clamp(left, 0.f, 1.f) * 255.f);
        if (p.shape == 1) {
            DrawCircleV(p.pos, p.size * 0.45f, color);
        } else if (p.shape == 2) {
            // A feather: a long diamond with a pale quill down the middle.
            const float rad = p.rot * 0.01745329f;
            const Vector2 along{std::cos(rad) * p.size * 1.3f, std::sin(rad) * p.size * 1.3f};
            const Vector2 across{-std::sin(rad) * p.size * 0.38f, std::cos(rad) * p.size * 0.38f};
            const Vector2 tip{p.pos.x + along.x, p.pos.y + along.y};
            const Vector2 tail{p.pos.x - along.x, p.pos.y - along.y};
            tri(tip, Vector2{p.pos.x + across.x, p.pos.y + across.y}, tail, color);
            tri(tip, tail, Vector2{p.pos.x - across.x, p.pos.y - across.y}, color);
            DrawLineEx(tip, tail, 1.4f, Color{255, 250, 236, static_cast<unsigned char>(color.a * 3 / 4)});
        } else {
            DrawRectanglePro(Rectangle{p.pos.x, p.pos.y, p.size, p.size * 0.6f}, Vector2{p.size * 0.5f, p.size * 0.3f}, p.rot,
                             color);
        }
    }
}

const char* bird_name(Bird bird) {
    switch (bird) {
    case Bird::Grey: return "Grey";
    case Bird::Cockatiel: return "Cockatiel";
    case Bird::Albino: return "Albino";
    case Bird::Parakeet: return "Parakeet";
    case Bird::Quaker: return "Quaker";
    case Bird::Lovebird: return "Lovebird";
    }
    return "Grey";
}

// One pose, 130 by 120, facing right. The palette and a few marks (crest,
// cheek, bib, wing bars, tail) are what separate the birds at card size.
struct Plumage {
    Color outline{20, 22, 26, 255};
    Color tail_dark{0, 0, 0, 255};
    Color tail_mid{0, 0, 0, 255};
    Color tail_tip{0, 0, 0, 255};
    Color body{0, 0, 0, 255};
    Color belly{0, 0, 0, 255};
    Color wing{0, 0, 0, 255};
    Color head{0, 0, 0, 255};
    Color face{0, 0, 0, 255};
    Color beak{0, 0, 0, 255};
    Color feet{48, 44, 40, 255};
    Color eye{32, 26, 24, 255};
    Color pupil{250, 236, 210, 255};
    float face_r = 11.f;
    float body_rx = 26.f;
    float body_ry = 21.f;
    float cheek_r = 8.5f;
    int tail_kind = 0; // 0 fan, 1 long point, 2 short
    bool has_crest = false;
    Color crest{0, 0, 0, 255};
    bool has_cheek = false;
    Color cheek{0, 0, 0, 255};
    bool has_bib = false;
    Color bib{0, 0, 0, 255};
    bool bars = false;
    bool has_rump = false;
    Color rump{0, 0, 0, 255};
    bool eye_ring = false;
};

Plumage plumage_for(Bird bird) {
    Plumage p;
    switch (bird) {
    case Bird::Grey:
        p.tail_dark = Color{168, 28, 36, 255};
        p.tail_mid = Color{214, 46, 52, 255};
        p.tail_tip = Color{232, 72, 70, 255};
        p.body = Color{132, 134, 140, 255};
        p.belly = Color{196, 196, 200, 255};
        p.wing = Color{62, 64, 70, 255};
        p.head = Color{168, 170, 174, 255};
        p.face = Color{248, 242, 230, 255};
        p.beak = Color{22, 22, 24, 255};
        p.feet = Color{22, 22, 24, 255};
        p.eye = Color{250, 214, 78, 255};
        p.pupil = Color{16, 16, 18, 255};
        break;
    case Bird::Cockatiel:
        p.tail_dark = Color{96, 98, 104, 255};
        p.tail_mid = Color{150, 152, 158, 255};
        p.tail_tip = Color{240, 198, 56, 255};
        p.body = Color{154, 156, 160, 255};
        p.belly = Color{210, 204, 188, 255};
        p.wing = Color{88, 90, 96, 255};
        p.head = Color{244, 196, 48, 255};
        p.face = Color{252, 214, 72, 255};
        p.face_r = 13.f;
        p.beak = Color{54, 46, 42, 255};
        p.feet = Color{72, 66, 60, 255};
        p.tail_kind = 1;
        p.has_crest = true;
        p.crest = Color{252, 206, 48, 255};
        p.has_cheek = true;
        p.cheek = Color{232, 112, 36, 255};
        break;
    case Bird::Albino:
        p.outline = Color{148, 108, 108, 255};
        p.tail_dark = Color{176, 150, 150, 255};
        p.tail_mid = Color{220, 206, 204, 255};
        p.tail_tip = Color{255, 236, 214, 255};
        p.body = Color{252, 248, 246, 255};
        p.belly = Color{255, 252, 250, 255};
        p.wing = Color{196, 176, 176, 255};
        p.head = Color{255, 250, 246, 255};
        p.face = Color{255, 244, 240, 255};
        p.face_r = 13.f;
        p.beak = Color{224, 140, 150, 255};
        p.feet = Color{224, 150, 158, 255};
        p.eye = Color{200, 28, 40, 255};
        p.pupil = Color{80, 8, 16, 255};
        p.tail_kind = 1;
        p.has_crest = true;
        p.crest = Color{255, 214, 186, 255};
        break;
    case Bird::Parakeet:
        p.tail_dark = Color{24, 64, 150, 255};
        p.tail_mid = Color{42, 104, 196, 255};
        p.tail_tip = Color{86, 156, 220, 255};
        p.body = Color{36, 150, 68, 255};
        p.belly = Color{132, 204, 96, 255};
        p.wing = Color{20, 108, 52, 255};
        p.head = Color{244, 206, 48, 255};
        p.face = Color{252, 220, 72, 255};
        p.face_r = 13.f;
        p.beak = Color{214, 158, 64, 255};
        p.feet = Color{196, 140, 72, 255};
        p.tail_kind = 1;
        p.bars = true;
        p.has_cheek = true;
        p.cheek = Color{110, 64, 168, 255};
        break;
    case Bird::Quaker:
        p.tail_dark = Color{20, 100, 48, 255};
        p.tail_mid = Color{36, 140, 64, 255};
        p.tail_tip = Color{64, 170, 86, 255};
        p.body = Color{32, 146, 60, 255};
        p.belly = Color{168, 170, 164, 255};
        p.wing = Color{36, 86, 176, 255};
        p.head = Color{28, 132, 56, 255};
        p.face = Color{186, 188, 180, 255};
        p.face_r = 12.f;
        p.beak = Color{214, 146, 58, 255};
        p.feet = Color{180, 130, 64, 255};
        p.tail_kind = 2;
        p.has_bib = true;
        p.bib = Color{176, 178, 170, 255};
        break;
    case Bird::Lovebird:
        p.tail_dark = Color{24, 110, 52, 255};
        p.tail_mid = Color{36, 140, 64, 255};
        p.tail_tip = Color{48, 110, 186, 255};
        p.body = Color{24, 138, 58, 255};
        p.belly = Color{72, 180, 86, 255};
        p.wing = Color{16, 96, 44, 255};
        p.head = Color{24, 138, 58, 255};
        p.face = Color{236, 118, 92, 255};
        p.face_r = 15.f;
        p.body_rx = 30.f;
        p.body_ry = 24.f;
        p.beak = Color{196, 42, 40, 255};
        p.feet = Color{96, 90, 84, 255};
        p.tail_kind = 2;
        p.has_rump = true;
        p.rump = Color{42, 92, 186, 255};
        p.eye_ring = true;
        break;
    }
    return p;
}

void draw_parrot(float left, float top, float height, bool details, Bird bird) {
    const Plumage bird_colors = plumage_for(bird);
    float s = height / 120.f;
    auto p = [&](float x, float y) { return Vector2{left + x * s, top + y * s}; };
    auto ell = [&](float x, float y, float rx, float ry, Color color) { DrawEllipseV(p(x, y), rx * s, ry * s, color); };
    auto circ = [&](float x, float y, float r, Color color) { DrawCircleV(p(x, y), r * s, color); };

    if (bird_colors.tail_kind == 1) {
        tri(p(70, 68), p(2, 100), p(66, 86), bird_colors.tail_dark);
        tri(p(72, 72), p(10, 112), p(70, 90), bird_colors.tail_mid);
        tri(p(74, 78), p(22, 118), p(76, 94), bird_colors.tail_tip);
    } else if (bird_colors.tail_kind == 2) {
        tri(p(58, 68), p(34, 98), p(66, 88), bird_colors.tail_dark);
        tri(p(62, 72), p(44, 104), p(72, 90), bird_colors.tail_mid);
    } else {
        tri(p(48, 62), p(6, 108), p(42, 96), bird_colors.tail_dark);
        tri(p(54, 64), p(16, 114), p(58, 92), bird_colors.tail_mid);
        tri(p(60, 68), p(34, 116), p(72, 90), bird_colors.tail_tip);
    }

    ell(72, 74, bird_colors.body_rx + 4.f, bird_colors.body_ry + 3.f, bird_colors.outline);
    ell(72, 74, bird_colors.body_rx, bird_colors.body_ry, bird_colors.body);
    ell(78, 84, 14, 10, bird_colors.belly);
    if (bird_colors.has_rump) ell(46, 76, 11, 8, bird_colors.rump);
    ell(62, 76, 14, 12, bird_colors.wing);
    if (bird_colors.bars) {
        const Color bar{24, 26, 28, 255};
        ell(56, 70, 8, 3.2f, bar);
        ell(60, 78, 8, 3.2f, bar);
        ell(64, 86, 7, 2.8f, bar);
    }

    circ(96, 46, 20, bird_colors.outline);
    circ(96, 46, 17, bird_colors.head);
    circ(104, 50, bird_colors.face_r, bird_colors.face);
    if (bird_colors.has_bib) ell(90, 66, 16, 11, bird_colors.bib);
    if (bird_colors.has_cheek) circ(98, 56, bird_colors.cheek_r, bird_colors.cheek);
    if (bird_colors.has_crest) {
        // Swept back, the way a cockatiel carries it. The outline keeps a pale crest visible.
        const Vector2 crest_pts[] = {
            p(78, 32), p(62, 16), p(88, 26),
            p(86, 30), p(76, 2),  p(100, 24),
            p(98, 30), p(98, 6),  p(114, 28),
        };
        float edge = std::max(1.4f, 2.1f * s);
        for (int i = 0; i < 3; ++i) {
            Vector2 a = crest_pts[i * 3];
            Vector2 b = crest_pts[i * 3 + 1];
            Vector2 c = crest_pts[i * 3 + 2];
            tri(a, b, c, bird_colors.crest);
            DrawLineEx(a, b, edge, bird_colors.outline);
            DrawLineEx(b, c, edge, bird_colors.outline);
        }
    }
    tri(p(110, 42), p(128, 50), p(108, 60), bird_colors.beak);
    if (bird_colors.eye_ring) circ(104, 42, 6.4f, Color{248, 244, 236, 255});
    circ(104, 42, bird_colors.eye_ring ? 4.2f : 5.0f, bird_colors.eye);
    circ(105.4f, 41.2f, bird_colors.eye_ring ? 1.7f : 2.1f, bird_colors.pupil);

    if (!details) return;
    float leg = std::max(2.f, 3.2f * s);
    DrawLineEx(p(64, 94), p(58, 112), leg, bird_colors.feet);
    DrawLineEx(p(58, 112), p(46, 112), leg, bird_colors.feet);
    DrawLineEx(p(82, 98), p(90, 112), leg, bird_colors.feet);
    DrawLineEx(p(90, 112), p(102, 112), leg, bird_colors.feet);
    DrawLineEx(p(24, 114), p(112, 114), std::max(3.f, 5.f * s), Color{122, 78, 42, 255});
}

const char* rank_label(int rank) {
    static const char* labels[] = {"?", "A", "2", "3", "4", "5", "6", "7", "8", "9", "10", "J", "Q", "K"};
    if (rank < 1 || rank > 13) return labels[0];
    return labels[rank];
}

struct Pip {
    float x;
    float y;
};

int pip_layout(int rank, Pip* out) {
    switch (rank) {
    case 1:
        out[0] = {0, 0};
        return 1;
    case 2:
        out[0] = {0, -0.72f};
        out[1] = {0, 0.72f};
        return 2;
    case 3:
        out[0] = {0, -0.72f};
        out[1] = {0, 0};
        out[2] = {0, 0.72f};
        return 3;
    case 4:
        out[0] = {-0.55f, -0.55f};
        out[1] = {0.55f, -0.55f};
        out[2] = {-0.55f, 0.55f};
        out[3] = {0.55f, 0.55f};
        return 4;
    case 5:
        out[0] = {-0.55f, -0.58f};
        out[1] = {0.55f, -0.58f};
        out[2] = {0, 0};
        out[3] = {-0.55f, 0.58f};
        out[4] = {0.55f, 0.58f};
        return 5;
    case 6:
        out[0] = {-0.55f, -0.68f};
        out[1] = {0.55f, -0.68f};
        out[2] = {-0.55f, 0};
        out[3] = {0.55f, 0};
        out[4] = {-0.55f, 0.68f};
        out[5] = {0.55f, 0.68f};
        return 6;
    case 7:
        out[0] = {-0.55f, -0.70f};
        out[1] = {0.55f, -0.70f};
        out[2] = {0, -0.32f};
        out[3] = {-0.55f, 0.05f};
        out[4] = {0.55f, 0.05f};
        out[5] = {-0.55f, 0.70f};
        out[6] = {0.55f, 0.70f};
        return 7;
    case 8:
        out[0] = {-0.55f, -0.72f};
        out[1] = {0.55f, -0.72f};
        out[2] = {0, -0.36f};
        out[3] = {-0.55f, -0.08f};
        out[4] = {0.55f, -0.08f};
        out[5] = {0, 0.36f};
        out[6] = {-0.55f, 0.72f};
        out[7] = {0.55f, 0.72f};
        return 8;
    case 9:
        out[0] = {-0.55f, -0.75f};
        out[1] = {0.55f, -0.75f};
        out[2] = {-0.55f, -0.28f};
        out[3] = {0.55f, -0.28f};
        out[4] = {0, 0};
        out[5] = {-0.55f, 0.28f};
        out[6] = {0.55f, 0.28f};
        out[7] = {-0.55f, 0.75f};
        out[8] = {0.55f, 0.75f};
        return 9;
    case 10: {
        int n = 0;
        const float rows[] = {-0.78f, -0.30f, 0.30f, 0.78f};
        for (float y : rows) {
            out[n++] = {-0.55f, y};
            out[n++] = {0.55f, y};
        }
        out[n++] = {0, -0.54f};
        out[n++] = {0, 0.54f};
        return n;
    }
    default:
        return 0;
    }
}

void draw_shadow(Rectangle r, float drop) {
    Rectangle s{r.x + drop * 0.35f, r.y + drop, r.width, r.height};
    DrawRectangleRounded(s, 0.12f, 8, Color{0, 0, 0, 64});
}

void draw_card_texture(Texture2D tex, Rectangle r) {
    DrawTexturePro(tex, Rectangle{0, 0, static_cast<float>(tex.width), static_cast<float>(tex.height)}, r, Vector2{0, 0}, 0.f,
                   WHITE);
}

void draw_card_back(Rectangle r, const App& app) {
    draw_shadow(r, 4);
    Texture2D tex = app.card_tex[app.back];
    if (tex.id != 0) {
        draw_card_texture(tex, r);
        return;
    }
    const Bird bird = static_cast<Bird>(std::min(app.back, kBirdCount - 1));
    DrawRectangleRounded(r, 0.1f, 8, Color{16, 58, 102, 255});
    DrawRectangleRoundedLinesEx(r, 0.1f, 8, 2.f, Color{214, 176, 92, 255});
    Rectangle inner{r.x + 5, r.y + 5, r.width - 10, r.height - 10};
    if (inner.width > 8 && inner.height > 8) {
        DrawRectangleRoundedLinesEx(inner, 0.1f, 8, 1.4f, Color{214, 176, 92, 180});
    }
    float bh = r.height * 0.70f;
    float bw = bh * (130.f / 120.f);
    if (bw > r.width - 14.f) {
        bw = r.width - 14.f;
        bh = bw * (120.f / 130.f);
    }
    draw_parrot(r.x + (r.width - bw) / 2.f, r.y + (r.height - bh) / 2.f + 1.f, bh, false, bird);
}

void draw_centered(Font font, const char* text, Rectangle r, float size, Color color) {
    Vector2 ts = MeasureTextEx(font, text, size, 0);
    DrawTextEx(font, text, Vector2{r.x + (r.width - ts.x) / 2.f, r.y + (r.height - ts.y) / 2.f}, size, 0, color);
}

void draw_card_face(const Card& card, Rectangle r, const App& app, bool top, float peek) {
    const Font font = app.font;
    const bool large = app.large_print;
    draw_shadow(r, top ? 5 : 3);
    DrawRectangleRounded(r, 0.1f, 8, kPaper);
    DrawRectangleRoundedLinesEx(r, 0.1f, 8, 1.6f, Color{32, 36, 40, 255});

    const char* label = rank_label(card.rank);
    Color ink = suit_color(card.suit, app.four_colour);
    float size = large ? std::min(r.height * 0.30f, r.width * 0.44f) : std::min(r.height * 0.22f, r.width * 0.34f);
    if (!top) size = std::min(size, std::max(8.f, peek * (large ? 0.96f : 0.78f)));
    Vector2 ts = MeasureTextEx(font, label, size, 0);
    float suit_s = size * 0.72f;
    while (size > 8.f && ts.x + suit_s + 8.f > r.width * 0.78f) {
        size -= 1.f;
        suit_s = size * 0.72f;
        ts = MeasureTextEx(font, label, size, 0);
    }
    float tx = r.x + 5.f;
    float ty = r.y + std::max(2.f, (top ? 4.f : (peek - ts.y) * 0.5f));
    if (!top) ty = r.y + std::max(1.f, (peek - ts.y) * 0.35f);
    DrawTextEx(font, label, Vector2{tx, ty}, size, 0, ink);
    draw_suit(card.suit, Vector2{tx + ts.x + 4.f + suit_s * 0.5f, ty + ts.y * 0.5f}, suit_s, ink);
    if (!top) return;

    if (large) {
        // Large print trades the pips for one suit mark that reads from across the room.
        draw_suit(card.suit, Vector2{r.x + r.width * 0.5f, r.y + r.height * 0.64f}, r.height * 0.40f, ink);
        return;
    }

    if (card.rank >= 11) {
        const char* face = rank_label(card.rank);
        Rectangle plate{r.x + r.width * 0.22f, r.y + r.height * 0.30f, r.width * 0.56f, r.height * 0.46f};
        DrawRectangleRounded(plate, 0.16f, 6, Color{ink.r, ink.g, ink.b, 28});
        draw_centered(font, face, Rectangle{plate.x, plate.y, plate.width, plate.height * 0.68f}, r.height * 0.28f, ink);
        draw_suit(card.suit, Vector2{plate.x + plate.width / 2.f, plate.y + plate.height * 0.78f}, r.height * 0.12f, ink);
        return;
    }

    Pip pips[10];
    int n = pip_layout(card.rank, pips);
    float pip = r.height * (card.rank >= 8 ? 0.09f : 0.12f);
    float cx = r.x + r.width * 0.52f;
    float cy = r.y + r.height * 0.58f;
    float sx = r.width * 0.26f;
    float sy = r.height * 0.24f;
    for (int i = 0; i < n; ++i) {
        draw_suit(card.suit, Vector2{cx + pips[i].x * sx, cy + pips[i].y * sy}, pip, ink);
    }
}

int visible_count(const App& app, int column) {
    int n = static_cast<int>(app.game.columns[static_cast<std::size_t>(column)].size());
    if (app.grab.kind == GrabKind::Run && app.grab.id == column) n -= app.grab.count;
    return std::max(0, n);
}

Metrics layout_of(const App& app, int sw, int sh) {
    Metrics m;
    float margin = 16.f;
    float top_bar = 70.f;
    float bottom_h = 78.f;
    m.tableau_y = top_bar + 6.f;
    m.tableau_bottom = static_cast<float>(sh) - bottom_h - 8.f;

    float gap = 10.f;
    m.card_w = std::min(104.f, (static_cast<float>(sw) - margin * 2.f - gap * 9.f) / 10.f);
    m.card_h = m.card_w * 1.38f;
    float avail = m.tableau_bottom - m.tableau_y;
    int worst = 1;
    for (int c = 0; c < parrot::kColumns; ++c) worst = std::max(worst, std::max(0, visible_count(app, c) - 1));
    if (m.card_h + static_cast<float>(worst) * 12.f > avail) {
        m.card_h = std::max(72.f, avail - static_cast<float>(worst) * 12.f);
        m.card_w = m.card_h / 1.38f;
    }
    float row = m.card_w * 10.f + gap * 9.f;
    float origin = (static_cast<float>(sw) - row) / 2.f;

    for (int c = 0; c < parrot::kColumns; ++c) {
        m.col_x[c] = origin + static_cast<float>(c) * (m.card_w + gap);
        const auto& cards = app.game.columns[static_cast<std::size_t>(c)];
        int n = visible_count(app, c);
        m.col_n[c] = n;
        int ups = 0;
        int downs = 0;
        for (int i = 0; i < n - 1; ++i) {
            if (cards[static_cast<std::size_t>(i)].face_up) ++ups;
            else ++downs;
        }
        float up = m.card_h * 0.30f;
        float down = m.card_h * 0.15f;
        float natural = m.card_h + static_cast<float>(ups) * up + static_cast<float>(downs) * down;
        if (n > 0 && natural > avail) {
            float gaps = natural - m.card_h;
            float room = std::max(0.f, avail - m.card_h);
            float scale = gaps > 0.f ? room / gaps : 1.f;
            up *= scale;
            down *= scale;
        }
        m.up_step[c] = up;
        float y = m.tableau_y;
        for (int i = 0; i < n; ++i) {
            m.col_y[c][i] = y;
            if (i + 1 < n) y += cards[static_cast<std::size_t>(i)].face_up ? up : down;
        }
    }

    float bw = 96.f;
    float bh = 36.f;
    // The build id sits in the top-right corner of the header. Keep the buttons clear of it.
    float id_w = MeasureTextEx(app.font, build_id(), 16.f, 0).x;
    float bx = static_cast<float>(sw) - margin - id_w - 18.f - (bw * 3.f + 16.f);
    float by = (top_bar - bh) / 2.f;
    m.undo = {bx, by, bw, bh};
    m.hint = {bx + bw + 8.f, by, bw, bh};
    m.newer = {bx + (bw + 8.f) * 2.f, by, bw, bh};

    Vector2 title_size = MeasureTextEx(app.font, "Parrot Solitaire", 28, 0);
    float found_left = 18.f + title_size.x + 16.f;
    float found_right = bx - 14.f;
    float slot_w = std::clamp((found_right - found_left - 7.f * 6.f) / 8.f, 16.f, 42.f);
    float slot_h = slot_w * 1.32f;
    float slots_w = slot_w * 8.f + 6.f * 7.f;
    float slots_x = found_right - slots_w;
    float slots_y = (top_bar - slot_h) / 2.f;
    for (int i = 0; i < 8; ++i) {
        m.foundations[i] = {slots_x + static_cast<float>(i) * (slot_w + 6.f), slots_y, slot_w, slot_h};
    }

    float deal_w = 132.f;
    float back_h = 66.f;
    float back_w = back_h / 1.38f;
    float deal_y = static_cast<float>(sh) - bottom_h + (bottom_h - 46.f) / 2.f;
    m.deal = {static_cast<float>(sw) - margin - deal_w, deal_y, deal_w, 46.f};
    m.stock_card = {m.deal.x - 10.f - back_w, static_cast<float>(sh) - bottom_h + (bottom_h - back_h) / 2.f, back_w, back_h};
    m.stock_hit = {m.stock_card.x - 8.f, static_cast<float>(sh) - bottom_h, static_cast<float>(sw) - margin - (m.stock_card.x - 8.f),
                   bottom_h};

    float tw = 240.f;
    float th = 92.f;
    float total = tw * 3.f + 28.f * 2.f;
    float tx = (static_cast<float>(sw) - total) / 2.f;
    float ty = std::min(static_cast<float>(sh) - th - 36.f, static_cast<float>(sh) * 0.58f);
    for (int i = 0; i < 3; ++i) m.title_btn[i] = {tx + static_cast<float>(i) * (tw + 28.f), ty, tw, th};
    m.seed_box = {(static_cast<float>(sw) - 360.f) / 2.f, ty + th + 22.f, 360.f, 48.f};
    float options_y = m.seed_box.y + m.seed_box.height + 50.f;
    if (options_y + 40.f > static_cast<float>(sh) - 12.f) options_y = static_cast<float>(sh) - 12.f - 40.f;
    m.options_btn = {(static_cast<float>(sw) - 240.f) / 2.f, options_y, 240.f, 40.f};

    // Options: a preview strip, then one labelled row of buttons per setting.
    // Card backs take two rows of five.
    {
        const float width = std::min(static_cast<float>(sw) - margin * 2.f, 980.f);
        const float left = (static_cast<float>(sw) - width) / 2.f;
        const float label_w = 150.f;
        const float gap_x = 8.f;
        const float btn_h = 34.f;
        const float pitch = 44.f;
        const float btn_w = (width - label_w - gap_x * 4.f) / 5.f;
        const float block_h = 64.f + 124.f + 22.f + pitch * 6.f + 14.f + 46.f;
        m.opt_top = std::max(10.f, (static_cast<float>(sh) - block_h) / 2.f);
        m.opt_preview = {left, m.opt_top + 64.f, width, 124.f};
        const float rows_y = m.opt_preview.y + m.opt_preview.height + 22.f;
        int n = 0;
        auto add = [&](int group, int value, int row, int slot) {
            m.opt[n].r = {left + label_w + static_cast<float>(slot) * (btn_w + gap_x), rows_y + static_cast<float>(row) * pitch, btn_w,
                          btn_h};
            m.opt[n].group = group;
            m.opt[n].value = value;
            ++n;
        };
        for (int i = 0; i < kBackCount; ++i) add(OptBack, i, i / 5, i % 5);
        for (int i = 0; i < kTableCount; ++i) add(OptTable, i, 2, i);
        for (int i = 0; i < 2; ++i) add(OptSuits, i, 3, i);
        for (int i = 0; i < 2; ++i) add(OptPrint, i, 4, i);
        add(OptEffects, 1, 5, 0);
        add(OptEffects, 0, 5, 1);
        const int label_row[OptGroupCount] = {0, 2, 3, 4, 5};
        for (int g = 0; g < OptGroupCount; ++g) {
            m.opt_label[g] = {left, rows_y + static_cast<float>(label_row[g]) * pitch, label_w - 14.f, btn_h};
        }
        m.opt_done = {(static_cast<float>(sw) - 220.f) / 2.f, rows_y + pitch * 6.f + 14.f, 220.f, 46.f};
    }

    m.win_panel = {static_cast<float>(sw) / 2.f - 240.f, static_cast<float>(sh) / 2.f - 120.f, 480.f, 240.f};
    m.win_new = {m.win_panel.x + 36.f, m.win_panel.y + 150.f, 190.f, 52.f};
    m.win_undo = {m.win_panel.x + 254.f, m.win_panel.y + 150.f, 190.f, 52.f};
    return m;
}

Rectangle card_rect(const Metrics& m, int column, int index) {
    return Rectangle{m.col_x[column], m.col_y[column][index], m.card_w, m.card_h};
}

int drop_column(float x, const Metrics& m) {
    if (x < m.col_x[0] || x > m.col_x[parrot::kColumns - 1] + m.card_w) return -1;
    float pitch = m.col_x[1] - m.col_x[0];
    if (pitch <= 1.f) return 0;
    int column = static_cast<int>((x - m.col_x[0]) / pitch);
    return std::clamp(column, 0, parrot::kColumns - 1);
}

void start_game(App& app, Difficulty difficulty, uint32_t seed) {
    app.game = parrot::deal_new(difficulty, seed);
    app.screen = Screen::Play;
    app.grab = {};
    app.hint.reset();
    app.elapsed = 0;
    app.message[0] = '\0';
    app.message_until = 0;
    app.tip_until = static_cast<float>(GetTime()) + 8.f;
    app.have_game = true;
    app.seed_focus = false;
    app.last_move.reset();
    app.log.begin(app.game);
}

uint32_t fresh_seed() {
    return static_cast<uint32_t>(std::time(nullptr)) ^ static_cast<uint32_t>(GetTime() * 100000.0);
}

uint32_t chosen_seed(const App& app) {
    if (app.seed_len <= 0) return fresh_seed();
    return static_cast<uint32_t>(std::strtoul(app.seed_text, nullptr, 10));
}

void show_title(App& app) {
    app.screen = Screen::Title;
    app.grab = {};
    app.hint.reset();
    app.seed_focus = false;
    if (!app.have_game) return;
    int n = std::snprintf(app.seed_text, sizeof app.seed_text, "%u", app.game.seed);
    app.seed_len = n > 0 ? n : 0;
}

void show_options(App& app) {
    if (app.screen == Screen::Options) return;
    app.options_from = app.screen;
    app.screen = Screen::Options;
    app.grab = {};
    app.seed_focus = false;
}

void leave_options(App& app) {
    app.screen = app.options_from == Screen::Play && app.have_game ? Screen::Play : Screen::Title;
    app.grab = {};
}

bool append_seed_digit(App& app, int digit) {
    if (digit < 0 || digit > 9 || app.seed_len >= 10) return false;
    char trial[16];
    std::snprintf(trial, sizeof trial, "%s%d", app.seed_text, digit);
    char* end = nullptr;
    unsigned long value = std::strtoul(trial, &end, 10);
    if (end == trial || *end != '\0' || value > 0xfffffffful) return false;
    std::snprintf(app.seed_text, sizeof app.seed_text, "%s", trial);
    app.seed_len = static_cast<int>(std::strlen(trial));
    return true;
}

int pressed_digit() {
    for (int digit = 0; digit <= 9; ++digit) {
        if (IsKeyPressed(KEY_ZERO + digit) || IsKeyPressed(KEY_KP_0 + digit)) return digit;
    }
    return -1;
}

const Hint* hint_avoid(const App& app) {
    if (!app.last_move || app.last_move->deal) return nullptr;
    return &*app.last_move;
}

// Sparks for any move that lands; a burst for a finished run; more for the win.
void celebrate(App& app, const Metrics& m, std::size_t runs_before, Vector2 at) {
    if (!app.effects) return;
    emit(app, at, 12, kSparkColors, 3, 190.f, 1, 7.f);
    const std::size_t runs = app.game.completed.size();
    if (runs <= runs_before) return;
    emit(app, at, 90, kPartyColors, 6, 520.f, -1, 11.f);
    const Rectangle slot = m.foundations[std::min<std::size_t>(runs, 8) - 1];
    emit(app, Vector2{slot.x + slot.width / 2.f, slot.y + slot.height / 2.f}, 36, kSparkColors, 3, 260.f, 1, 8.f);
    if (app.game.won) {
        const float w = static_cast<float>(GetScreenWidth());
        const float h = static_cast<float>(GetScreenHeight());
        emit(app, Vector2{w * 0.25f, h * 0.45f}, 120, kPartyColors, 6, 700.f, -1, 13.f);
        emit(app, Vector2{w * 0.75f, h * 0.45f}, 120, kPartyColors, 6, 700.f, -1, 13.f);
    }
}

void do_undo(App& app) {
    app.grab = {};
    app.hint.reset();
    app.last_move.reset();
    MoveError error = parrot::try_undo(app.game);
    app.log.result("undo", "", error);
    if (error == MoveError::NothingToUndo) say(app, "Nothing to undo.");
}

void do_hint(App& app) {
    app.hint = parrot::find_hint(app.game, hint_avoid(app));
    if (!app.hint) say(app, "No moves left.");
}

void do_deal(App& app) {
    MoveError error = parrot::try_deal(app.game);
    app.log.result("deal", "", error);
    if (error == MoveError::Ok) {
        app.hint.reset();
        app.last_move.reset();
        return;
    }
    if (error == MoveError::EmptyColumnBlocksDeal) say(app, "Fill the empty column before dealing.");
    else if (error == MoveError::NoStock) say(app, "No cards left to deal.");
}

void activate(App& app, int id) {
    if (id >= 0 && id <= 2) {
        Difficulty difficulty = Difficulty::OneSuit;
        if (id == 1) difficulty = Difficulty::TwoSuits;
        if (id == 2) difficulty = Difficulty::FourSuits;
        start_game(app, difficulty, chosen_seed(app));
        return;
    }
    if (id == 10) do_undo(app);
    else if (id == 11) do_hint(app);
    else if (id == 12) show_title(app);
    else if (id == 20) show_options(app);
    else if (id == 21) leave_options(app);
}

Rectangle button_rect(const App& app, const Metrics& m, int id) {
    if (id == 0) return m.title_btn[0];
    if (id == 1) return m.title_btn[1];
    if (id == 2) return m.title_btn[2];
    if (id == 10) return app.game.won ? m.win_undo : m.undo;
    if (id == 11) return m.hint;
    if (id == 20) return m.options_btn;
    if (id == 21) return m.opt_done;
    return app.game.won ? m.win_new : m.newer;
}

void on_press(App& app, const Metrics& m) {
    Vector2 mouse = GetMousePosition();
    app.grab = {};
    if (app.screen == Screen::Title) {
        if (CheckCollisionPointRec(mouse, m.seed_box)) {
            app.seed_focus = true;
            return;
        }
        app.seed_focus = false;
        if (CheckCollisionPointRec(mouse, m.options_btn)) {
            app.grab = Grab{GrabKind::Button, 20, 0, 0, {0, 0}};
            return;
        }
        for (int i = 0; i < 3; ++i) {
            if (CheckCollisionPointRec(mouse, m.title_btn[i])) {
                app.grab.kind = GrabKind::Button;
                app.grab.id = i;
            }
        }
        return;
    }
    if (app.screen == Screen::Options) {
        if (CheckCollisionPointRec(mouse, m.opt_done)) {
            app.grab = Grab{GrabKind::Button, 21, 0, 0, {0, 0}};
            return;
        }
        for (const OptButton& button : m.opt) {
            if (CheckCollisionPointRec(mouse, button.r)) {
                set_option(app, button.group, button.value);
                return;
            }
        }
        return;
    }
    if (app.game.won) {
        if (CheckCollisionPointRec(mouse, m.win_new)) {
            app.grab.kind = GrabKind::Button;
            app.grab.id = 12;
        } else if (CheckCollisionPointRec(mouse, m.win_undo)) {
            app.grab.kind = GrabKind::Button;
            app.grab.id = 10;
        }
        return;
    }
    if (CheckCollisionPointRec(mouse, m.undo)) {
        app.grab = Grab{GrabKind::Button, 10, 0, 0, {0, 0}};
        return;
    }
    if (CheckCollisionPointRec(mouse, m.hint)) {
        app.grab = Grab{GrabKind::Button, 11, 0, 0, {0, 0}};
        return;
    }
    if (CheckCollisionPointRec(mouse, m.newer)) {
        app.grab = Grab{GrabKind::Button, 12, 0, 0, {0, 0}};
        return;
    }
    if (CheckCollisionPointRec(mouse, m.stock_hit)) {
        app.grab.kind = GrabKind::Stock;
        return;
    }

    for (int column = 0; column < parrot::kColumns; ++column) {
        int n = m.col_n[column];
        const auto& cards = app.game.columns[static_cast<std::size_t>(column)];
        for (int i = n - 1; i >= 0; --i) {
            Rectangle full = card_rect(m, column, i);
            Rectangle visible = full;
            if (i + 1 < n) visible.height = std::max(1.f, m.col_y[column][i + 1] - m.col_y[column][i]);
            if (!CheckCollisionPointRec(mouse, visible)) continue;
            int run = parrot::movable_run_length(cards);
            if (i >= n - run) {
                app.grab.kind = GrabKind::Run;
                app.grab.id = column;
                app.grab.index = i;
                app.grab.count = n - i;
                app.grab.offset = Vector2{mouse.x - full.x, mouse.y - full.y};
                app.hint.reset();
            } else if (cards[static_cast<std::size_t>(i)].face_up) {
                // Legal to build, not legal to lift: say why, or it looks like a bug.
                say(app, "Only a same-suit run lifts together. Move the cards on top of it first.");
            }
            return;
        }
    }
}

void on_release(App& app, const Metrics& m) {
    Vector2 mouse = GetMousePosition();
    Grab grab = app.grab;
    app.grab = {};
    if (grab.kind == GrabKind::Button) {
        if (CheckCollisionPointRec(mouse, button_rect(app, m, grab.id))) activate(app, grab.id);
        return;
    }
    if (grab.kind == GrabKind::Stock) {
        if (CheckCollisionPointRec(mouse, m.stock_hit)) do_deal(app);
        return;
    }
    if (grab.kind != GrabKind::Run) return;
    int dest = drop_column(mouse.x, m);
    if (dest < 0 || dest == grab.id) return;
    const std::size_t runs_before = app.game.completed.size();
    const int moved_rank = app.game.columns[static_cast<std::size_t>(grab.id)][static_cast<std::size_t>(grab.index)].rank;
    MoveError error = parrot::try_move(app.game, grab.id, dest, grab.count);
    char fields[64];
    std::snprintf(fields, sizeof fields, ",\"from\":%d,\"to\":%d,\"count\":%d", grab.id, dest, grab.count);
    app.log.result("move", fields, error);
    if (error == MoveError::Ok) {
        app.hint.reset();
        app.last_move = Hint{false, grab.id, dest, grab.count};
        float land_y = m.tableau_y + m.card_h * 0.5f;
        if (m.col_n[dest] > 0) land_y = m.col_y[dest][m.col_n[dest] - 1] + m.card_h * 0.6f;
        celebrate(app, m, runs_before, Vector2{m.col_x[dest] + m.card_w * 0.5f, land_y});
    } else if (error == MoveError::RankMismatch) {
        char text[96];
        if (moved_rank >= 13) std::snprintf(text, sizeof text, "A king goes only on an empty column.");
        else std::snprintf(text, sizeof text, "A %s lands on a %s of any suit, or on an empty column.", rank_label(moved_rank),
                           rank_label(moved_rank + 1));
        say(app, text);
    }
}

bool over_movable_card(const App& app, const Metrics& m, Vector2 mouse) {
    if (app.screen != Screen::Play || app.game.won || app.grab.kind != GrabKind::None) return false;
    for (int column = 0; column < parrot::kColumns; ++column) {
        int n = m.col_n[column];
        if (n <= 0) continue;
        int run = parrot::movable_run_length(app.game.columns[static_cast<std::size_t>(column)]);
        for (int i = n - 1; i >= n - run && i >= 0; --i) {
            Rectangle full = card_rect(m, column, i);
            Rectangle visible = full;
            if (i + 1 < n) visible.height = std::max(1.f, m.col_y[column][i + 1] - m.col_y[column][i]);
            if (CheckCollisionPointRec(mouse, visible)) return true;
        }
    }
    return false;
}

void handle_keys(App& app) {
    if (app.screen == Screen::Title) {
        if (app.seed_focus) {
            if (IsKeyPressed(KEY_BACKSPACE)) {
                if (app.seed_len > 0) app.seed_text[--app.seed_len] = '\0';
                return;
            }
            if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) {
                app.seed_focus = false;
                return;
            }
            int digit = pressed_digit();
            if (digit >= 0) append_seed_digit(app, digit);
            return;
        }
        if (IsKeyPressed(KEY_BACKSPACE)) {
            app.seed_text[0] = '\0';
            app.seed_len = 0;
            return;
        }
        if (IsKeyPressed(KEY_O)) {
            show_options(app);
            return;
        }
        if (IsKeyPressed(KEY_ONE) || IsKeyPressed(KEY_KP_1)) activate(app, 0);
        else if (IsKeyPressed(KEY_TWO) || IsKeyPressed(KEY_KP_2)) activate(app, 1);
        else if (IsKeyPressed(KEY_FOUR) || IsKeyPressed(KEY_KP_4)) activate(app, 2);
        return;
    }
    if (app.screen == Screen::Options) {
        if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER) || IsKeyPressed(KEY_O)) {
            leave_options(app);
        }
        return;
    }
    bool ctrl = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
    if (IsKeyPressed(KEY_O) && app.grab.kind == GrabKind::None) {
        show_options(app);
        return;
    }
    if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_F2)) {
        show_title(app);
        return;
    }
    if ((IsKeyPressed(KEY_Z) && ctrl) || IsKeyPressed(KEY_U)) do_undo(app);
    else if (IsKeyPressed(KEY_H)) do_hint(app);
    else if (IsKeyPressed(KEY_SPACE) && !app.game.won) do_deal(app);
}

void handle_input(App& app, const Metrics& m) {
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) on_press(app, m);
    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) on_release(app, m);
    handle_keys(app);

    Vector2 mouse = GetMousePosition();
    bool hand = false;
    if (app.screen == Screen::Title) {
        for (const Rectangle& button : m.title_btn) hand = hand || CheckCollisionPointRec(mouse, button);
        hand = hand || CheckCollisionPointRec(mouse, m.seed_box);
        hand = hand || CheckCollisionPointRec(mouse, m.options_btn);
    } else if (app.screen == Screen::Options) {
        hand = CheckCollisionPointRec(mouse, m.opt_done);
        for (const OptButton& button : m.opt) hand = hand || CheckCollisionPointRec(mouse, button.r);
    } else if (app.game.won) {
        hand = CheckCollisionPointRec(mouse, m.win_new) ||
               (parrot::can_undo(app.game) && CheckCollisionPointRec(mouse, m.win_undo));
    } else if (app.grab.kind == GrabKind::None) {
        hand = CheckCollisionPointRec(mouse, m.undo) || CheckCollisionPointRec(mouse, m.hint) ||
               CheckCollisionPointRec(mouse, m.newer) || CheckCollisionPointRec(mouse, m.stock_hit) ||
               over_movable_card(app, m, mouse);
    }
    SetMouseCursor(hand ? MOUSE_CURSOR_POINTING_HAND : MOUSE_CURSOR_DEFAULT);
}

void draw_button(Rectangle r, const char* label, Font font, bool enabled, bool hot) {
    Color bg = !enabled ? Color{168, 176, 164, 255} : hot ? kCreamHot : kCream;
    Color fg = enabled ? kInk : Color{78, 86, 80, 255};
    DrawRectangleRounded(r, 0.28f, 8, bg);
    if (hot && enabled) DrawRectangleRoundedLinesEx(r, 0.28f, 8, 2.f, Color{120, 84, 24, 255});
    draw_centered(font, label, r, 20, fg);
}

bool column_empty_somewhere(const Game& game) {
    for (const auto& column : game.columns) {
        if (column.empty()) return true;
    }
    return false;
}

const char* status_line(const App& app) {
    float now = static_cast<float>(GetTime());
    if (app.message[0] != '\0' && now < app.message_until) return app.message;
    if (app.game.won) return "";
    if (!parrot::find_hint(app.game, hint_avoid(app))) return "No moves left. Undo, or start a new game.";
    if (column_empty_somewhere(app.game) && !app.game.stock.empty()) return "Fill the empty column before dealing.";
    if (now < app.tip_until) return "Drag onto the next rank. Space deals. Ctrl+Z undoes. O is options.";
    return "";
}

void draw_build_id(const Font& font, int sw) {
    const char* label = build_id();
    const float size = 16.f;
    Vector2 ts = MeasureTextEx(font, label, size, 0);
    DrawTextEx(font, label, Vector2{static_cast<float>(sw) - 16.f - ts.x, (70.f - ts.y) / 2.f}, size, 0,
               Color{214, 228, 206, 230});
}

// A thick gold band on a dark keyline, so it reads on any felt and against
// the white of a card. The band grows with the cards.
void hint_outline(Rectangle r, float roundness, float thick, Color gold) {
    // The lines are drawn inward from the rectangle given, so start outside
    // the card: the band then sits around it and leaves the rank readable.
    const float out = thick + 1.5f;
    Rectangle key{r.x - out, r.y - out, r.width + 2.f * out, r.height + 2.f * out};
    DrawRectangleRoundedLinesEx(key, roundness, 8, thick + 3.f, Color{30, 20, 4, gold.a});
    Rectangle band{r.x - thick, r.y - thick, r.width + 2.f * thick, r.height + 2.f * thick};
    DrawRectangleRoundedLinesEx(band, roundness, 8, thick, gold);
}

void draw_hint_mark(const Metrics& m, const Game& game, const Hint& hint) {
    Color gold{255, 208, 64, 255};
    gold.a = static_cast<unsigned char>(215 + 40.f * (0.5f + 0.5f * std::sin(static_cast<float>(GetTime()) * 5.f)));
    const float thick = std::max(5.f, m.card_w * 0.065f);
    if (hint.deal) {
        hint_outline(m.stock_hit, 0.12f, thick, gold);
        return;
    }
    int n = static_cast<int>(game.columns[static_cast<std::size_t>(hint.from)].size());
    if (hint.count > 0 && hint.count <= n) {
        int start = n - hint.count;
        float top = m.col_y[hint.from][start];
        float bottom = m.col_y[hint.from][n - 1] + m.card_h;
        hint_outline(Rectangle{m.col_x[hint.from], top, m.card_w, bottom - top}, 0.06f, thick, gold);
    }
    const auto& dest = game.columns[static_cast<std::size_t>(hint.to)];
    if (dest.empty()) {
        hint_outline(Rectangle{m.col_x[hint.to], m.tableau_y, m.card_w, m.card_h}, 0.08f, thick, gold);
    } else {
        hint_outline(card_rect(m, hint.to, static_cast<int>(dest.size()) - 1), 0.08f, thick, gold);
    }
}

void draw_play(const App& app, const Metrics& m, int sw, int sh) {
    const Table& table = table_of(app);
    ClearBackground(table.felt);
    DrawRectangle(0, 0, sw, 70, table.header);
    DrawRectangle(0, sh - 78, sw, 78, table.bar);

    DrawTextEx(app.font, "Parrot Solitaire", Vector2{18, 10}, 28, 0, kCream);
    const char* diff = parrot::to_string(app.game.difficulty);
    Color header = Color{190, 214, 186, 255};
    DrawTextEx(app.font, diff, Vector2{20, 40}, 16, 0, header);
    char seed_label[40];
    std::snprintf(seed_label, sizeof seed_label, "seed  %u", app.game.seed);
    float seed_x = 20.f + MeasureTextEx(app.font, diff, 16, 0).x + 18.f;
    if (seed_x + MeasureTextEx(app.font, seed_label, 16, 0).x < m.foundations[0].x - 8.f) {
        DrawTextEx(app.font, seed_label, Vector2{seed_x, 40}, 16, 0, header);
    }

    Vector2 mouse = GetMousePosition();
    bool undo_on = parrot::can_undo(app.game);
    draw_button(m.undo, "Undo", app.font, undo_on, undo_on && CheckCollisionPointRec(mouse, m.undo));
    draw_button(m.hint, "Hint", app.font, true, CheckCollisionPointRec(mouse, m.hint));
    draw_button(m.newer, "New", app.font, true, CheckCollisionPointRec(mouse, m.newer));

    for (int i = 0; i < 8; ++i) {
        Rectangle slot = m.foundations[i];
        if (i >= static_cast<int>(app.game.completed.size())) {
            DrawRectangleRoundedLinesEx(slot, 0.16f, 6, 1.6f, Color{186, 214, 186, 120});
            continue;
        }
        DrawRectangleRounded(slot, 0.16f, 6, kPaper);
        parrot::Suit suit = app.game.completed[static_cast<std::size_t>(i)];
        draw_suit(suit, Vector2{slot.x + slot.width / 2.f, slot.y + slot.height / 2.f}, slot.height * 0.62f,
                  suit_color(suit, app.four_colour));
    }

    for (int column = 0; column < parrot::kColumns; ++column) {
        const auto& cards = app.game.columns[static_cast<std::size_t>(column)];
        int n = std::min(m.col_n[column], static_cast<int>(cards.size()));
        if (n == 0) {
            DrawRectangleRoundedLinesEx(Rectangle{m.col_x[column], m.tableau_y, m.card_w, m.card_h}, 0.1f, 8, 1.6f,
                                        Color{186, 214, 186, 110});
            continue;
        }
        for (int i = 0; i < n; ++i) {
            Rectangle r = card_rect(m, column, i);
            bool top = i + 1 == n;
            float peek = top ? m.card_h : m.col_y[column][i + 1] - m.col_y[column][i];
            if (cards[static_cast<std::size_t>(i)].face_up) draw_card_face(cards[static_cast<std::size_t>(i)], r, app, top, peek);
            else draw_card_back(r, app);
        }
    }

    int deals = parrot::deals_remaining(app.game);
    bool can = parrot::can_deal(app.game);
    if (deals > 0) {
        int layers = std::min(deals, 5);
        for (int i = layers - 1; i >= 0; --i) {
            Rectangle back = m.stock_card;
            back.x -= static_cast<float>(i) * 3.f;
            back.y -= static_cast<float>(i) * 2.f;
            draw_card_back(back, app);
        }
    }
    char deal_text[32];
    if (deals > 0) std::snprintf(deal_text, sizeof deal_text, "Deal   %d", deals);
    else std::snprintf(deal_text, sizeof deal_text, "Dealt");
    bool deal_hot = can && CheckCollisionPointRec(mouse, m.stock_hit);
    draw_button(m.deal, deal_text, app.font, can, deal_hot);

    char score[40];
    char moves[40];
    char clock[24];
    int seconds = static_cast<int>(app.elapsed);
    std::snprintf(score, sizeof score, "Score  %d", app.game.score);
    std::snprintf(moves, sizeof moves, "Moves  %d", app.game.moves);
    std::snprintf(clock, sizeof clock, "%d:%02d", seconds / 60, seconds % 60);
    float text_y = m.stock_hit.y + (m.stock_hit.height - 22.f) / 2.f;
    float x = 18.f;
    auto place = [&](const char* text) {
        DrawTextEx(app.font, text, Vector2{x, text_y}, 22, 0, kCream);
        x += MeasureTextEx(app.font, text, 22, 0).x + 28.f;
    };
    place(score);
    place(moves);
    place(clock);
    const char* line = status_line(app);
    if (line[0] != '\0' && x + 40.f < m.stock_hit.x) {
        // Shrink a long line rather than run it under the stock.
        const float room = m.stock_hit.x - x - 12.f;
        float size = 18.f;
        while (size > 11.f && MeasureTextEx(app.font, line, size, 0).x > room) size -= 1.f;
        DrawTextEx(app.font, line, Vector2{x, text_y + 2.f + (18.f - size) / 2.f}, size, 0, Color{255, 228, 170, 255});
    }

    if (app.hint && app.grab.kind != GrabKind::Run) draw_hint_mark(m, app.game, *app.hint);

    if (app.grab.kind == GrabKind::Run) {
        Vector2 mouse_now = GetMousePosition();
        float x = mouse_now.x - app.grab.offset.x;
        float y = mouse_now.y - app.grab.offset.y;
        float step = std::max(16.f, m.up_step[app.grab.id]);
        const auto& cards = app.game.columns[static_cast<std::size_t>(app.grab.id)];
        for (int i = 0; i < app.grab.count; ++i) {
            const Card& card = cards[static_cast<std::size_t>(app.grab.index + i)];
            Rectangle r{x, y + static_cast<float>(i) * step, m.card_w, m.card_h};
            bool top = i + 1 == app.grab.count;
            draw_card_face(card, r, app, top, step);
        }
    }

    draw_particles(app);

    if (app.game.won) {
        DrawRectangleRounded(m.win_panel, 0.08f, 8, Color{248, 244, 232, 245});
        draw_centered(app.font, "You cleared the table.", Rectangle{m.win_panel.x, m.win_panel.y + 28, m.win_panel.width, 40},
                      30, kInk);
        char summary[80];
        std::snprintf(summary, sizeof summary, "Score %d    Moves %d    %d:%02d", app.game.score, app.game.moves, seconds / 60,
                      seconds % 60);
        draw_centered(app.font, summary, Rectangle{m.win_panel.x, m.win_panel.y + 72, m.win_panel.width, 28}, 20,
                      Color{60, 64, 60, 255});
        char seed_line[40];
        std::snprintf(seed_line, sizeof seed_line, "Seed %u", app.game.seed);
        draw_centered(app.font, seed_line, Rectangle{m.win_panel.x, m.win_panel.y + 104, m.win_panel.width, 24}, 18,
                      Color{80, 72, 56, 255});
        draw_button(m.win_new, "New game", app.font, true, CheckCollisionPointRec(mouse, m.win_new));
        draw_button(m.win_undo, "Undo", app.font, undo_on, undo_on && CheckCollisionPointRec(mouse, m.win_undo));
    }
    draw_build_id(app.font, sw);
}

void draw_title(const App& app, const Metrics& m, int sw) {
    ClearBackground(table_of(app).felt);
    float buttons_top = m.title_btn[0].y;
    Texture2D hero = app.card_tex[app.back];
    float aspect = (hero.id != 0 && hero.height > 0) ? static_cast<float>(hero.width) / static_cast<float>(hero.height)
                                                      : (130.f / 120.f);
    float ph = std::min(200.f, std::max(120.f, buttons_top - 210.f));
    float pw = ph * aspect;
    float parrot_y = std::max(16.f, buttons_top - ph - 168.f);
    if (hero.id != 0) {
        Rectangle card{(static_cast<float>(sw) - pw) / 2.f, parrot_y, pw, ph};
        draw_shadow(card, 6);
        draw_card_texture(hero, card);
    } else {
        draw_parrot((static_cast<float>(sw) - pw) / 2.f, parrot_y, ph, true, static_cast<Bird>(std::min(app.back, kBirdCount - 1)));
    }

    float y = parrot_y + ph + 6.f;
    const char* title = "Parrot Solitaire";
    Vector2 ts = MeasureTextEx(app.font, title, 48, 0);
    DrawTextEx(app.font, title, Vector2{(static_cast<float>(sw) - ts.x) / 2.f, y}, 48, 0, kCream);
    y += 62.f;
    const char* lines[] = {
        "Build down by rank. A stack moves only when it is the same suit.",
        "Eight kings down to aces clears the table.",
    };
    for (const char* line : lines) {
        Vector2 ls = MeasureTextEx(app.font, line, 22, 0);
        DrawTextEx(app.font, line, Vector2{(static_cast<float>(sw) - ls.x) / 2.f, y}, 22, 0, Color{214, 228, 206, 255});
        y += 30.f;
    }

    Vector2 mouse = GetMousePosition();
    const char* names[] = {"1    One suit", "2    Two suits", "4    Four suits"};
    const char* blurbs[] = {"Easiest", "Harder", "Classic"};
    for (int i = 0; i < 3; ++i) {
        Rectangle r = m.title_btn[i];
        bool hot = CheckCollisionPointRec(mouse, r);
        DrawRectangleRounded(r, 0.16f, 8, hot ? kCreamHot : kCream);
        if (hot) DrawRectangleRoundedLinesEx(r, 0.16f, 8, 2.f, Color{120, 84, 24, 255});
        draw_centered(app.font, names[i], Rectangle{r.x, r.y + 14, r.width, 36}, 26, kInk);
        draw_centered(app.font, blurbs[i], Rectangle{r.x, r.y + 52, r.width, 24}, 18, Color{80, 72, 56, 255});
    }

    Rectangle box = m.seed_box;
    DrawRectangleRounded(box, 0.18f, 8, app.seed_focus ? kCreamHot : kCream);
    DrawRectangleRoundedLinesEx(box, 0.18f, 8, app.seed_focus ? 3.f : 1.6f, app.seed_focus ? kGold : Color{90, 78, 48, 255});
    draw_centered(app.font, "Seed", Rectangle{box.x + 8, box.y, 70, box.height}, 20, Color{80, 72, 56, 255});
    const char* shown = app.seed_len > 0 ? app.seed_text : "random";
    Color value = app.seed_len > 0 ? kInk : Color{120, 112, 96, 255};
    draw_centered(app.font, shown, Rectangle{box.x + 78, box.y, box.width - 96, box.height}, 24, value);
    const char* caption = app.seed_focus ? "Type the seed. Esc leaves the box. Backspace deletes a digit."
                                          : "Blank deals a random game. Backspace clears a seed. Keys 1, 2, and 4 start.";
    Vector2 cap = MeasureTextEx(app.font, caption, 16, 0);
    float cap_y = box.y + box.height + 8.f;
    if (cap_y + 18.f < m.options_btn.y) {
        DrawTextEx(app.font, caption, Vector2{(static_cast<float>(sw) - cap.x) / 2.f, cap_y}, 16, 0, Color{214, 228, 206, 255});
    }
    draw_button(m.options_btn, "O    Options", app.font, true, CheckCollisionPointRec(mouse, m.options_btn));
    draw_build_id(app.font, sw);
}

const char* option_label(int group, int value) {
    switch (group) {
    case OptBack: return back_name(value);
    case OptTable: return kTables[value].name;
    case OptSuits: return value != 0 ? "Four colours" : "Red and black";
    case OptPrint: return value != 0 ? "Large" : "Standard";
    default: return value != 0 ? "On" : "Off";
    }
}

void draw_options(const App& app, const Metrics& m, int sw) {
    const Table& table = table_of(app);
    ClearBackground(table.felt);
    const char* title = "Options";
    Vector2 ts = MeasureTextEx(app.font, title, 40, 0);
    DrawTextEx(app.font, title, Vector2{(static_cast<float>(sw) - ts.x) / 2.f, m.opt_top + 8.f}, 40, 0, kCream);

    // The preview is the real drawing code: the chosen back, then one card of each suit.
    const Rectangle strip = m.opt_preview;
    const float ch = strip.height;
    const float cw = ch / 1.38f;
    const float gap = 14.f;
    float x = strip.x + (strip.width - (cw * 5.f + gap * 4.f)) / 2.f;
    draw_card_back(Rectangle{x, strip.y, cw, ch}, app);
    const Card samples[4] = {
        Card{0, parrot::Suit::Spades, 1, true},
        Card{0, parrot::Suit::Hearts, 10, true},
        Card{0, parrot::Suit::Diamonds, 12, true},
        Card{0, parrot::Suit::Clubs, 7, true},
    };
    for (const Card& card : samples) {
        x += cw + gap;
        draw_card_face(card, Rectangle{x, strip.y, cw, ch}, app, true, ch);
    }

    const char* labels[OptGroupCount] = {"Card back", "Table", "Suit colours", "Print", "Effects"};
    for (int g = 0; g < OptGroupCount; ++g) {
        Rectangle r = m.opt_label[g];
        Vector2 ls = MeasureTextEx(app.font, labels[g], 20, 0);
        DrawTextEx(app.font, labels[g], Vector2{r.x + r.width - ls.x, r.y + (r.height - ls.y) / 2.f}, 20, 0,
                   Color{236, 240, 228, 255});
    }

    Vector2 mouse = GetMousePosition();
    for (const OptButton& button : m.opt) {
        const Rectangle r = button.r;
        const bool selected = option_value(app, button.group) == button.value;
        const bool hot = CheckCollisionPointRec(mouse, r);
        if (button.group == OptTable) {
            // A table button is a swatch of its own felt.
            DrawRectangleRounded(r, 0.28f, 8, kTables[button.value].felt);
            DrawRectangleRoundedLinesEx(r, 0.28f, 8, selected ? 4.f : 1.6f, selected || hot ? kGold : Color{236, 224, 190, 200});
            draw_centered(app.font, option_label(button.group, button.value), r, 17, kCream);
            continue;
        }
        DrawRectangleRounded(r, 0.28f, 8, selected || hot ? kCreamHot : kCream);
        if (selected || hot) DrawRectangleRoundedLinesEx(r, 0.28f, 8, selected ? 4.f : 2.f, kGold);
        draw_centered(app.font, option_label(button.group, button.value), r, 17, kInk);
    }

    draw_button(m.opt_done, "Done", app.font, true, CheckCollisionPointRec(mouse, m.opt_done));
    const char* note = "Particles play when a card lands, a run is finished, and the table is cleared.";
    Vector2 ns = MeasureTextEx(app.font, note, 15, 0);
    DrawTextEx(app.font, note, Vector2{(static_cast<float>(sw) - ns.x) / 2.f, m.opt_done.y + m.opt_done.height + 10.f}, 15, 0,
               Color{226, 232, 220, 220});
    draw_build_id(app.font, sw);
}

bool layout_ok(const Metrics& m, const Game& game, int sw, int sh, const char** why) {
    if (m.card_w < 48.f) {
        *why = "cards are too narrow";
        return false;
    }
    if (!(m.tableau_bottom > m.tableau_y + m.card_h)) {
        *why = "the tableau has no room";
        return false;
    }
    for (int c = 0; c < parrot::kColumns; ++c) {
        if (m.col_x[c] < 0 || m.col_x[c] + m.card_w > static_cast<float>(sw) + 1.f) {
            *why = "a column is off the window";
            return false;
        }
        if (m.col_n[c] <= 0 || !game.columns[static_cast<std::size_t>(c)].back().face_up) {
            *why = "a column is missing its face-up card";
            return false;
        }
        float bottom = m.col_y[c][m.col_n[c] - 1] + m.card_h;
        if (bottom > m.tableau_bottom + 1.f) {
            *why = "a column runs into the deal bar";
            return false;
        }
    }
    if (m.stock_hit.x < 0 || m.stock_hit.y + m.stock_hit.height > static_cast<float>(sh) + 1.f) {
        *why = "the deal button is off the window";
        return false;
    }
    if (m.foundations[7].x + m.foundations[7].width > m.undo.x) {
        *why = "the finished-suit slots overlap Undo";
        return false;
    }
    return true;
}

Font load_ui_font() {
    // Releases ship LiberationSans-Bold.ttf next to the executable.
    char beside[520];
    std::snprintf(beside, sizeof beside, "%sLiberationSans-Bold.ttf", GetApplicationDirectory());
    const char* paths[] = {
        beside,
#ifdef FONT_PATH
        FONT_PATH,
#endif
        "/run/current-system/sw/share/fonts/truetype/ComicMono-Bold.ttf",
        nullptr,
    };
    for (int i = 0; paths[i] != nullptr; ++i) {
        if (!FileExists(paths[i])) continue;
        Font font = LoadFontEx(paths[i], 96, nullptr, 0);
        if (font.glyphCount > 0) {
            SetTextureFilter(font.texture, TEXTURE_FILTER_BILINEAR);
            return font;
        }
    }
    return GetFontDefault();
}

bool load_card_art(App& app) {
    bool ok = true;
    for (int i = 0; i < kBackCount; ++i) {
        // Same as the embedded_files_loading example: a bird's pixels are a
        // static array in the binary, so that Image must not be unloaded.
        // A drawn design is a heap image and is freed once it is on the GPU.
        const bool drawn = i >= kBirdCount;
        Image img = drawn ? make_design_card(i - kBirdCount) : embedded_card(i);
        if (img.data == nullptr) {
            std::fprintf(stderr, "card art %d is missing\n", i);
            ok = false;
            continue;
        }
        Texture2D tex = LoadTextureFromImage(img);
        if (drawn) UnloadImage(img);
        if (tex.id == 0) {
            std::fprintf(stderr, "card art %d failed to upload\n", i);
            ok = false;
            continue;
        }
        GenTextureMipmaps(&tex);
        SetTextureFilter(tex, TEXTURE_FILTER_TRILINEAR);
        app.card_tex[i] = tex;
    }
    return ok;
}

void unload_card_art(App& app) {
    for (Texture2D& tex : app.card_tex) {
        if (tex.id != 0) UnloadTexture(tex);
        tex = {};
    }
}

}  // namespace

int main() {
    unsigned int flags = FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT | FLAG_MSAA_4X_HINT;
    SetConfigFlags(flags);
    char window_title[96];
    std::snprintf(window_title, sizeof window_title, "Parrot Solitaire  %s", build_id());
    InitWindow(1280, 800, window_title);
    SetWindowMinSize(1024, 700);
    SetTargetFPS(60);
    SetExitKey(KEY_NULL);

    // App carries the particle pool; keep it off the stack.
    static App app;
    load_settings(app);
    app.font = load_ui_font();
    app.owns_font = app.font.texture.id != GetFontDefault().texture.id;
    const bool cards_loaded = load_card_art(app);
    if (!cards_loaded) std::fprintf(stderr, "card art failed to load\n");

    const bool smoke = std::getenv("PARROT_SMOKE") != nullptr;
    int smoke_phase = smoke ? 1 : 0;
    int smoke_status = 0;

    while (!WindowShouldClose()) {
        int sw = GetScreenWidth();
        int sh = GetScreenHeight();
        if (sw < 200 || sh < 200) {
            BeginDrawing();
            ClearBackground(table_of(app).felt);
            EndDrawing();
            continue;
        }

        if (app.screen == Screen::Play && !app.game.won) app.elapsed += GetFrameTime();

        // The click is tested against the layout on screen. Undo, a deal, or a
        // move then changes the column heights, so the frame is measured again
        // before it is drawn. Drawing the old heights reads off the end of a
        // column that undo just shortened.
        Metrics m = layout_of(app, sw, sh);
        if (!smoke) handle_input(app, m);
        m = layout_of(app, sw, sh);
        update_particles(app, GetFrameTime(), sw, sh);

        BeginDrawing();
        if (app.screen == Screen::Title) draw_title(app, m, sw);
        else if (app.screen == Screen::Options) draw_options(app, m, sw);
        else draw_play(app, m, sw, sh);

        if (smoke_phase != 0) {
            rlDrawRenderBatchActive();
            if (smoke_phase == 1) {
                TakeScreenshot("/tmp/parrot-title.png");
                draw_options(app, m, sw);
                rlDrawRenderBatchActive();
                TakeScreenshot("/tmp/parrot-options.png");
            }
            else if (smoke_phase == 2) TakeScreenshot("/tmp/parrot-table.png");
            else if (smoke_phase == 3) {
                TakeScreenshot("/tmp/parrot-moved.png");
                Metrics before_undo = m;
                do_undo(app);
                draw_play(app, before_undo, sw, sh);
                m = layout_of(app, sw, sh);
                draw_play(app, m, sw, sh);
                rlDrawRenderBatchActive();
                TakeScreenshot("/tmp/parrot-undo.png");
                std::fprintf(stderr, "smoke undo drawn\n");
            }
        }
        EndDrawing();

        if (smoke_phase == 1) {
            start_game(app, Difficulty::OneSuit, 1);
            smoke_phase = 2;
        } else if (smoke_phase == 2) {
            const char* why = "";
            if (!layout_ok(m, app.game, sw, sh, &why)) {
                std::fprintf(stderr, "smoke FAIL %s\n", why);
                smoke_status = 1;
                break;
            }
            std::fprintf(stderr, "smoke layout ok\n");
            if (auto hint = parrot::find_hint(app.game)) {
                if (hint->deal) do_deal(app);
                else parrot::try_move(app.game, hint->from, hint->to, hint->count);
            }
            smoke_phase = 3;
        } else if (smoke_phase == 3) {
            std::fprintf(stderr, "smoke screenshots written\n");
            if (app.game.moves != 0 || app.game.undo_count != 1) {
                std::fprintf(stderr, "smoke FAIL undo left moves %d undos %d\n", app.game.moves, app.game.undo_count);
                smoke_status = 1;
            }
            break;
        }
    }

    unload_card_art(app);
    if (app.owns_font) UnloadFont(app.font);
    CloseWindow();
    if (!cards_loaded) return 1;
    return smoke_status;
}
