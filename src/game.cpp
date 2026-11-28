// game.cpp
#include "game.h"
#include <cstdarg>
#include <cstdlib>
#include <cstring>

const int Game::kHotbar[9] = {B_REGOLITH, B_ROCK, B_ICE, B_CRYSTAL, B_METAL, B_LAMP, B_O2GEN, B_GLASS, B_STRUT};

static const char* blockName(uint8_t b) { return blockDef(b).name; }

// 0.3.7 crafting: every recipe is a short ingredient list, checked and consumed in one step.
struct CraftIn { uint8_t b; uint8_t n; };
struct CraftRec { uint8_t out; uint8_t outN; CraftIn in[3]; int inN; };
static const CraftRec kRecipes[] = {
    /* 0 */ {B_TABLE,  1, {{B_COPPER, 3}, {B_ROCK,    2}, {0, 0}}, 2},   // the table itself, so you can build more
    /* 1 */ {B_STRUT,  2, {{B_METAL,  3}, {0, 0},      {0, 0}}, 1},
    /* 2 */ {B_CHEST,  1, {{B_COPPER, 4}, {B_METAL,   2}, {0, 0}}, 2},
    /* 3 */ {B_LAMP,   2, {{B_CRYSTAL,2}, {B_METAL,   1}, {0, 0}}, 2},
    /* 4 */ {B_GLASS,  2, {{B_SAND,   3}, {B_CRYSTAL, 1}, {0, 0}}, 2},
    /* 5 */ {B_O2GEN,   1, {{B_CRYSTAL,3}, {B_METAL,   3}, {B_LAMP, 1}}, 3},
};
static const int kRecipeCount = (int)(sizeof(kRecipes) / sizeof(kRecipes[0]));

static int blockStrId(uint8_t b) {
    switch (b) {
        case B_ROCK:    return S_B_ROCK;
        case B_REGOLITH:return S_B_REGOLITH;
        case B_ICE:     return S_B_ICE;
        case B_CRYSTAL: return S_B_CRYSTAL;
        case B_METAL:   return S_B_METAL;
        case B_GLASS:   return S_B_GLASS;
        case B_O2GEN:   return S_B_O2GEN;
        case B_LAMP:    return S_B_LAMP;
        case B_STRUT:   return S_B_STRUT;
        case B_COPPER:  return S_B_COPPER;
        case B_MOSS:    return S_B_MOSS;
        case B_SAND:    return S_B_SAND;
        case B_CHEST:   return S_B_CHEST;
        case B_TABLE:   return S_B_TABLE;
        default:        return S_B_AIR;
    }
}

void Game::init(int w, int h, const char* saveDir, bool touch) {
    w_ = w; h_ = h; dir_ = saveDir ? saveDir : "."; touchUi = touch;
    world.generate(1u);
    for (int i = 0; i < B_COUNT; ++i) inv[i] = 0;
    inv[B_REGOLITH] = 32;
    inv[B_METAL] = 16;
    inv[B_LAMP] = 4;
    inv[B_O2GEN] = 1;
    inv[B_CHEST] = 2;
    loadPrefs();
    loadChests();
    for (int i = 0; i < 9; ++i) hotbar_[i] = (uint8_t)kHotbar[i];
    spawn();
    std::string sp2 = dir_ + "/world.sisl";
    FILE* sf = fopen(sp2.c_str(), "rb");
    if (sf) { hasSave_ = true; fclose(sf); }
    audio_.init();
    audio_.setMusicVol(volMusic_);
    audio_.setSfxVol(volSfx_);
    audio_.setStepVol(volStep_);
    screen_ = SC_SPLASH;        // logo fades in, then the title screen
    splashT_ = 0.0f;
    audio_.splash();
    layout();
}

void Game::loadPrefs() {
    std::string p = dir_ + "/prefs.txt";
    FILE* f = fopen(p.c_str(), "r");
    if (!f) return;
    char line[128];
    for (int i = 0; i < LE_COUNT; ++i) { lox_[i] = 0; loy_[i] = 0; }
    while (fgets(line, sizeof line, f)) {
        char key[32] = {0};
        if (sscanf(line, "lay %31s", key) == 1) {
            int idx = atoi(key);
            float dx = 0, dy = 0;
            char* c1 = strchr(line, ' ');
            char* c2 = c1 ? strchr(c1 + 1, ' ') : nullptr;
            char* c3 = c2 ? strchr(c2 + 1, ' ') : nullptr;
            if (idx >= 0 && idx < LE_COUNT && c2 && c3) {
                dx = (float)atof(c2 + 1);
                dy = (float)atof(c3 + 1);
                lox_[idx] = clampf(dx, -400.0f, 400.0f);
                loy_[idx] = clampf(dy, -400.0f, 400.0f);
            }
            continue;
        }
        int v = 0;
        if (sscanf(line, "%31s %d", key, &v) == 2) {
            std::string k(key);
            if (k == "lang") lang = (v == 1) ? LANG_ZH : LANG_EN;
            else if (k == "sens") sens_ = clampf(v / 100.0f, 0.4f, 2.2f);
            else if (k == "volmus") volMusic_ = clampf(v / 100.0f, 0, 1);
            else if (k == "volsfx") volSfx_ = clampf(v / 100.0f, 0, 1);
            else if (k == "volstep") volStep_ = clampf(v / 100.0f, 0, 1);
        }
    }
    fclose(f);
}

void Game::savePrefs() {
    std::string p = dir_ + "/prefs.txt";
    FILE* f = fopen(p.c_str(), "w");
    if (!f) return;
    fprintf(f, "lang %d\n", lang == LANG_ZH ? 1 : 0);
    fprintf(f, "sens %d\n", (int)(sens_ * 100.0f + 0.5f));
    fprintf(f, "volmus %d\n", (int)(volMusic_ * 100.0f + 0.5f));
    fprintf(f, "volsfx %d\n", (int)(volSfx_ * 100.0f + 0.5f));
    fprintf(f, "volstep %d\n", (int)(volStep_ * 100.0f + 0.5f));
    for (int i = 0; i < LE_COUNT; ++i)
        fprintf(f, "lay %d %.3f %.3f\n", i, lox_[i], loy_[i]);
    fclose(f);
}

void Game::sayId(int strId) { toastId = strId; toastT = 2.6f; }

void Game::spawn() {
    V3 p; world.findSpawn(p);
    spawnPt_ = p;
    camPos = v3(p.x, p.y + 0.1f, p.z);
    vy_ = 0; fallV_ = 0; hp = 100; o2 = 100; dead = false;
    yaw = 0.55f; pitch = -0.16f; swayY = swayP = 0;
}

V3 Game::forward() const {
    float cp = cosf(pitch);
    return norm(v3(sinf(yaw) * cp, sinf(pitch), -cosf(yaw) * cp));
}

bool Game::blockedAt(float x, float y, float z) const {
    return world.solid((int)floorf(x), (int)floorf(y), (int)floorf(z));
}

// ---------------------------------------------------------------- layout
void Game::layout() {
    btns_.clear();
    float u = h_ / 720.0f;
    float right = w_ - 22 * u;
    auto add = [&](float x, float y, float ww, float hh, int id, const char* label) {
        Btn b; b.x = x; b.y = y; b.w = ww; b.h = hh; b.id = id; b.label = label ? label : ""; btns_.push_back(b);
    };

    // ---- settings sheet geometry (shared by draw + hit test, both screens use it)
    setPw_ = 520 * u; setPh_ = 396 * u;
    setPx_ = (w_ - setPw_) * 0.5f; setPy_ = (h_ - setPh_) * 0.5f;
    setLayW_ = 150 * u; setLayH_ = 52 * u;
    setLayX_ = setPx_ + 28 * u; setLayY_ = setPy_ + setPh_ - setLayH_ - 26 * u;
    setTrackX_ = setPx_ + 56 * u; setTrackY_ = setPy_ + 96 * u; setTrackW_ = setPw_ - 112 * u;
    setTrackGap_ = 54 * u;
    setBackW_ = 180 * u; setBackH_ = 52 * u;
    setBackX_ = setPx_ + setPw_ - setBackW_ - 28 * u; setBackY_ = setPy_ + setPh_ - setBackH_ - 26 * u;

    if (screen_ == SC_MENU) {
        // title screen: one wide column of chunky buttons, Minecraft style
        float bw = 380 * u, bh = 64 * u, gap = 15 * u;
        float bx = (w_ - bw) * 0.5f;
        float by = h_ * 0.44f;
        add(bx, by, bw, bh, BTN_CONTINUE, T(lang, S_CONTINUE));
        add(bx, by + bh + gap, bw, bh, BTN_SAVES, T(lang, S_SAVES));
        add(bx, by + 2 * (bh + gap), bw, bh, BTN_MENU_SET, T(lang, S_SETTINGS));
        float lwm = 58 * u, lhm = 50 * u;
        add(w_ - lwm - 22 * u, 22 * u, lwm, lhm, BTN_LANG, (lang == LANG_ZH) ? "EN" : "\xE4\xB8\xAD");

        if (savesOpen_) {
            btns_.clear();                          // the save panel owns the screen while it is up
            float pw = 420 * u, phh = 380 * u;
            float px = (w_ - pw) * 0.5f, py = (h_ - phh) * 0.5f;
            float rw = pw - 64 * u, rh = 58 * u;
            float rx = px + 32 * u;
            float ry = py + 78 * u;
            add(rx, ry, rw, rh, BTN_W_SAVE, T(lang, S_SAVE_W));
            add(rx, ry + rh + 14 * u, rw, rh, BTN_W_LOAD, T(lang, S_LOAD_W));
            add(rx, ry + 2 * (rh + 14 * u), rw, rh, BTN_W_NEW, T(lang, S_NEW_W));
            add(rx, py + phh - rh - 28 * u, rw, rh, BTN_MENU_BACK, T(lang, S_BACK));
        }
        return;
    }

    // ---- in-game: bag, options and the pause button, top-right (language lives on the title screen only)
    float lw = 58 * u, lh = 54 * u;
    add(right - lw + lox_[LE_BAG] * u, 22 * u + loy_[LE_BAG] * u, lw, lh, BTN_BAG, "");
    if (!layoutEdit_) {                          // during layout editing these two are in the way
        add(right - lw - lh - 8 * u, 22 * u, lh, lh, BTN_SET, "");
        add(right - lw - 2 * lh - 16 * u, 22 * u, lh, lh, BTN_PAUSE, "");
    }

    // ---- action column (right, thumb reach)
    float bw = 112 * u, gapV = 12 * u, bottom = 26 * u;
    float yPlace = h_ - bottom - bw;
    float yMine = yPlace - gapV - bw;
    float yJump = yMine - gapV - 96 * u;
    add(right - bw + lox_[LE_JUMP] * u, yJump + loy_[LE_JUMP] * u, bw, 96 * u, BTN_JUMP, T(lang, S_JUMP));
    add(right - bw + lox_[LE_MINE] * u, yMine + loy_[LE_MINE] * u, bw, bw, BTN_MINE, T(lang, S_MINE));
    add(right - bw + lox_[LE_PLACE] * u, yPlace + loy_[LE_PLACE] * u, bw, bw, BTN_PLACE, T(lang, S_PLACE));

    // ---- round free joystick (left)
    joyR_ = 104 * u;
    joyOX_ = 30 * u + joyR_ + lox_[LE_JOY] * u;
    joyOY_ = h_ - 30 * u - joyR_ + loy_[LE_JOY] * u;
    joyKnob_ = 42 * u;

    // ---- hotbar: nine slots in one chunky strip
    float hs = 58 * u, hg = 4 * u;
    float total = 9 * hs + 8 * hg;
    float x0 = (w_ - total) * 0.5f;
    float y0 = h_ - 28 * u - hs;
    for (int i = 0; i < 9; ++i) add(x0 + i * (hs + hg), y0, hs, hs, BTN_SLOT_BASE + i, "");

    if (layoutEdit_) {
        // one row at the top-left: keep the whole right cluster free for dragging
        float hy = 14 * u, hh = 48 * u;
        add(16 * u, hy, 118 * u, hh, BTN_LAY_SAVE, T(lang, S_LAY_SAVE));
        add(16 * u + 126 * u, hy, 118 * u, hh, BTN_LAY_RESET, T(lang, S_LAY_RESET));
        add(16 * u + 252 * u, hy, 118 * u, hh, BTN_LAY_DONE, T(lang, S_CLOSE));
    }

    if (craftOpen_) {
        btns_.clear();
        float pw = 700 * u, phh = 520 * u;
        float px = (w_ - pw) * 0.5f, py = (h_ - phh) * 0.5f;
        craftPx_ = px; craftPy_ = py; craftPw_ = pw; craftPh_ = phh;
        for (int i = 0; i < kRecipeCount; ++i)
            add(px + 22 * u, py + 96 * u + i * 60 * u, 330 * u, 52 * u, BTN_RECIPE_BASE + i, "");
        add(px + 388 * u, py + phh - 92 * u, 250 * u, 56 * u, BTN_CRAFT_MAKE, T(lang, S_MAKE));
        add(px + pw - 146 * u, py + 14 * u, 130 * u, 46 * u, BTN_CRAFT_CLOSE, T(lang, S_BACK));
    } else if (chestOpen_) {
        btns_.clear();
        float cw = 64 * u, cg = 10 * u;
        float pw = 5 * cw + 4 * cg + 56 * u;
        float phh = 3 * cw + 2 * cg + 226 * u;
        float px = (w_ - (pw * 2 + 18 * u)) * 0.5f, py = (h_ - phh) * 0.5f;
        chestPx_ = px; chestPy_ = py; chestPw_ = pw; chestPh_ = phh; bagPx_ = px + pw + 18 * u;
        for (int i = 0; i < 15; ++i) {
            float gx = chestPx_ + 28 * u + (i % 5) * (cw + cg);
            float gy = py + 92 * u + (i / 5) * (cw + cg);
            add(gx, gy, cw, cw, BTN_CHEST_BASE + i, "");
            add(gx + pw + 18 * u, gy, cw, cw, BTN_INV_BASE + i, "");
        }
        add((w_ - 180 * u) * 0.5f, py + phh - 66 * u, 180 * u, 48 * u, BTN_CHEST_CLOSE, T(lang, S_CLOSE));
    } else if (invOpen_) {
        btns_.clear();
        float cw = 64 * u, cg = 10 * u;
        const int COLS = 5, ROWS = 3;
        float gridW = COLS * cw + (COLS - 1) * cg;
        float gridH = ROWS * cw + (ROWS - 1) * cg;
        float hs = 50 * u, hg = 6 * u;
        float hotW = 9 * hs + 8 * hg;
        invPw_ = std::max(gridW, hotW) + 56 * u;
        invPh_ = 92 * u + gridH + 46 * u + hs + 76 * u;
        invPx_ = (w_ - invPw_) * 0.5f; invPy_ = (h_ - invPh_) * 0.5f;
        invGridX_ = invPx_ + (invPw_ - gridW) * 0.5f;
        invGridY_ = invPy_ + 92 * u;
        invHotX_ = invPx_ + (invPw_ - hotW) * 0.5f;
        invHotY_ = invGridY_ + gridH + 46 * u;
        invHotS_ = hs; invHotG_ = hg;
        for (int i = 0; i < COLS * ROWS; ++i)
            add(invGridX_ + (i % COLS) * (cw + cg), invGridY_ + (i / COLS) * (cw + cg), cw, cw, BTN_INV_BASE + i, "");
        for (int i = 0; i < 9; ++i)
            add(invHotX_ + i * (hs + hg), invHotY_, hs, hs, BTN_BAGHOT_BASE + i, "");
        add((w_ - 180 * u) * 0.5f, invPy_ + invPh_ - 62 * u, 180 * u, 50 * u, BTN_INV_CLOSE, T(lang, S_BACK));
    }
}

// ---------------------------------------------------------------- input
void Game::onDown(int id, float x, float y) {
    float u = h_ / 720.0f;
    if (screen_ == SC_SPLASH) {                            // tap the logo to skip it
        splashT_ = 99.0f;
        return;
    }
    if (screen_ == SC_INTRO) {                             // tap the intro to jump to the title
        introT_ = 99.0f;
        return;
    }
    if (settingsOpen_) {
        // four faders: camera sensitivity, space melody, effects, footsteps
        for (int i = 0; i < 4; ++i) {
            float ty = setTrackY_ + (float)i * setTrackGap_;
            if (x >= setTrackX_ - 40 * u && x <= setTrackX_ + setTrackW_ + 40 * u &&
                y >= ty - 32 * u && y <= ty + 32 * u) {
                for (Ptr& p : ptrs_) if (p.id == id) { p.role = 4; p.btn = 10 + i; p.px = x; p.py = y; }
                setPtr_ = id;
                float t = clampf((x - setTrackX_) / std::max(1.0f, setTrackW_), 0, 1);
                if (i == 0) sens_ = clampf(0.4f + t * 1.8f, 0.4f, 2.2f);
                else if (i == 1) { volMusic_ = t; audio_.setMusicVol(t); }
                else if (i == 2) { volSfx_ = t; audio_.setSfxVol(t); }
                else { volStep_ = t; audio_.setStepVol(t); }
                return;
            }
        }
        if (x >= setLayX_ && x <= setLayX_ + setLayW_ && y >= setLayY_ && y <= setLayY_ + setLayH_) {
            settingsOpen_ = false;
            savePrefs();
            layoutEdit_ = true;
            screen_ = SC_PLAY;
            audio_.click();
            layout();
            return;
        }
        if (x >= setBackX_ && x <= setBackX_ + setBackW_ && y >= setBackY_ && y <= setBackY_ + setBackH_) {
            settingsOpen_ = false;
            savePrefs();
            audio_.click();
            return;
        }
        if (!(x >= setPx_ && x <= setPx_ + setPw_ && y >= setPy_ && y <= setPy_ + setPh_)) {
            settingsOpen_ = false;
            savePrefs();
            return;
        }
        return;                                  // taps on the sheet body do nothing else
    }

    if (layoutEdit_) {
        for (const Btn& b : btns_) {
            if (x < b.x || x > b.x + b.w || y < b.y || y > b.y + b.h) continue;
            if (b.id == BTN_LAY_SAVE) { savePrefs(); sayId(S_LAYOUT_SAVED); audio_.click(); return; }
            if (b.id == BTN_LAY_RESET) {
                for (int i = 0; i < LE_COUNT; ++i) { lox_[i] = 0; loy_[i] = 0; }
                audio_.click();
                layout();
                return;
            }
            if (b.id == BTN_LAY_DONE) {
                savePrefs();
                layoutEdit_ = false;
                dragElem_ = -1;
                audio_.click();
                layout();
                return;
            }
            int elem = -1;
            if (b.id == BTN_JUMP) elem = LE_JUMP;
            else if (b.id == BTN_MINE) elem = LE_MINE;
            else if (b.id == BTN_PLACE) elem = LE_PLACE;
            else if (b.id == BTN_BAG) elem = LE_BAG;
            if (elem >= 0) {
                for (Ptr& p : ptrs_) if (p.id == id) { p.role = 8; p.btn = elem; p.px = x; p.py = y; }
                dragElem_ = elem; dragPx_ = x; dragPy_ = y;
                audio_.click();
                return;
            }
            return;
        }
        float jdx = x - joyOX_, jdy = y - joyOY_;
        if (jdx * jdx + jdy * jdy < (joyR_ * 1.04f) * (joyR_ * 1.04f)) {
            for (Ptr& p : ptrs_) if (p.id == id) { p.role = 8; p.btn = LE_JOY; p.px = x; p.py = y; }
            dragElem_ = LE_JOY; dragPx_ = x; dragPy_ = y;
            return;
        }
        return;                                  // editing owns every touch: no digging, no looking
    }

    if (craftOpen_) {
        for (const Btn& b : btns_) {
            if (x < b.x || x > b.x + b.w || y < b.y || y > b.y + b.h) continue;
            if (b.id == BTN_CRAFT_CLOSE) { craftOpen_ = false; audio_.click(); layout(); return; }
            if (b.id == BTN_CRAFT_MAKE) { makeCraft(craftSel_); return; }
            if (b.id >= BTN_RECIPE_BASE) { craftSel_ = b.id - BTN_RECIPE_BASE; audio_.click(); return; }
        }
        return;
    }

    if (chestOpen_) {
        for (const Btn& b : btns_) {
            if (x < b.x || x > b.x + b.w || y < b.y || y > b.y + b.h) continue;
            if (b.id == BTN_CHEST_CLOSE) { chestOpen_ = false; chestIdx_ = -1; audio_.click(); layout(); return; }
            if (b.id >= BTN_CHEST_BASE && chestIdx_ >= 0 && chestIdx_ < (int)chests_.size()) {
                int i = b.id - BTN_CHEST_BASE;
                uint8_t blk = (uint8_t)(i + 1);
                if (blk < B_COUNT) {
                    ChestBox& c = chests_[chestIdx_];
                    if (c.cnt[blk] > 0 && inv[blk] < 255) { c.cnt[blk]--; inv[blk]++; audio_.click(); saveChests(); }
                }
                return;
            }
            if (b.id >= BTN_INV_BASE) {
                int i = b.id - BTN_INV_BASE;
                uint8_t blk = (uint8_t)(i + 1);
                if (blk < B_COUNT && chestIdx_ >= 0 && chestIdx_ < (int)chests_.size()) {
                    ChestBox& c = chests_[chestIdx_];
                    if (inv[blk] > 0 && c.cnt[blk] < 255) { inv[blk]--; c.cnt[blk]++; audio_.click(); saveChests(); }
                }
                return;
            }
        }
        return;
    }

    if (invOpen_) {
        for (const Btn& b : btns_) {
            if (x < b.x || x > b.x + b.w || y < b.y || y > b.y + b.h) continue;
            if (b.id == BTN_INV_CLOSE) {
                bagDragPtr_ = -1; bagDragged_ = false;
                invOpen_ = false; audio_.click(); layout(); return;
            }
            if (b.id >= BTN_INV_BASE && b.id < BTN_BAGHOT_BASE) {
                int idx = b.id - BTN_INV_BASE;
                if (idx >= 0 && idx < 15 && idx + 1 < B_COUNT && inv[(uint8_t)(idx + 1)] > 0) {
                    // 0.3.8: pick the stack up - it follows the finger until it is dropped
                    bagDragPtr_ = id; bagDragFrom_ = -1; bagDragged_ = false;
                    bagDragBlk_ = (uint8_t)(idx + 1);
                    bagDragX_ = x; bagDragY_ = y;
                    for (Ptr& p : ptrs_) if (p.id == id) { p.role = 9; p.px = x; p.py = y; }
                    audio_.click();
                }
                return;
            }
            if (b.id >= BTN_BAGHOT_BASE && b.id < BTN_BAGHOT_BASE + 9) {
                int slot = b.id - BTN_BAGHOT_BASE;
                sel = slot;                                   // tapping a hotbar slot selects it
                if (hotbar_[slot] != 0) {
                    bagDragPtr_ = id; bagDragFrom_ = slot; bagDragged_ = false;
                    bagDragBlk_ = hotbar_[slot];
                    bagDragX_ = x; bagDragY_ = y;
                    for (Ptr& p : ptrs_) if (p.id == id) { p.role = 9; p.px = x; p.py = y; }
                }
                audio_.click();
                layout();
                return;
            }
        }
        return;
    }

    if (screen_ == SC_MENU) {
        for (const Btn& b : btns_) {
            if (x < b.x || x > b.x + b.w || y < b.y || y > b.y + b.h) continue;
            audio_.click();
            switch (b.id) {
                case BTN_LANG: lang = (lang == LANG_ZH) ? LANG_EN : LANG_ZH; savePrefs(); layout(); return;
                case BTN_CONTINUE: startGame(true); return;
                case BTN_SAVES: savesOpen_ = true; layout(); return;
                case BTN_MENU_SET: settingsOpen_ = true; return;
                case BTN_W_SAVE: saveWorld(); sayId(S_SAVED); return;
                case BTN_W_LOAD: startGame(true); return;
                case BTN_W_NEW: startGame(false); return;
                case BTN_MENU_BACK: savesOpen_ = false; layout(); return;
            }
        }
        for (Ptr& p : ptrs_) if (p.id == id) { p.role = 0; }
        return;                                  // the title screen has no camera drag
    }

    if (dead) { respawn(); return; }
    for (const Btn& b : btns_) {
        if (x >= b.x && x <= b.x + b.w && y >= b.y && y <= b.y + b.h) {
            if (b.id >= BTN_SLOT_BASE && b.id < BTN_INV_BASE) { sel = b.id - BTN_SLOT_BASE; audio_.click(); return; }
            switch (b.id) {
                case BTN_JUMP: jumpHeld_ = true; break;
                case BTN_MINE: mineHeld_ = true; break;
                case BTN_PLACE: placeTap_ = true; placeHeld_ = true; break;
                case BTN_FWD: mvF_ = true; break;
                case BTN_BACK: mvB_ = true; break;
                case BTN_LEFT: mvL_ = true; break;
                case BTN_RIGHT: mvR_ = true; break;
                case BTN_BAG: invOpen_ = true; audio_.click(); layout(); return;
                case BTN_SET: settingsOpen_ = !settingsOpen_; if (!settingsOpen_) savePrefs(); audio_.click(); return;
                case BTN_PAUSE: saveWorld(); screen_ = SC_MENU; layout();
                    ptrs_.clear(); joyX_ = joyY_ = 0; joyPtr_ = -1;
                    mineHeld_ = placeHeld_ = jumpHeld_ = false;
                    audio_.click();
                    return;
            }
            // remember which pointer pressed the button
            for (Ptr& p : ptrs_) if (p.id == id) { p.role = 3; p.btn = b.id; }
            return;
        }
    }
    // round joystick: grab anywhere inside the disc, stick centres itself and follows the thumb
    float jdx = x - joyOX_, jdy = y - joyOY_;
    if (jdx * jdx + jdy * jdy < (joyR_ * 1.04f) * (joyR_ * 1.04f) && joyPtr_ < 0) {
        for (Ptr& p : ptrs_) if (p.id == id) { p.role = 1; p.ox = joyOX_; p.oy = joyOY_; p.px = x; p.py = y; }
        joyPtr_ = id; joyX_ = 0; joyY_ = 0;
        return;
    }
    // anything that is not a button is free camera space: a second finger can drag while MINE is held
    for (Ptr& p : ptrs_) if (p.id == id) { p.role = 2; p.px = x; p.py = y; p.ox = x; p.oy = y; }
    if (lookPtr_ < 0) lookPtr_ = id;
}

void Game::onMove(int id, float x, float y) {
    bool found = false;
    for (const Ptr& p : ptrs_) if (p.id == id) found = true;
    if (!found) { onDown(id, x, y); return; }      // pointer we never saw go down: adopt it
    for (Ptr& p : ptrs_) {
        if (p.id != id) continue;
        if (p.role == 2) {
            float dx = x - p.px, dy = y - p.py;
            // drag right => view turns right, drag down => view looks down (same as the finger)
            yaw += dx / (float)w_ * 2.55f * sens_;
            pitch -= dy / (float)h_ * 1.95f * sens_;
            pitch = clampf(pitch, -1.45f, 1.45f);
            if (fabsf(x - p.ox) > w_ * 0.012f || fabsf(y - p.oy) > h_ * 0.02f) p.dragged = true;
            p.px = x; p.py = y;
        } else if (p.role == 3) {
            // press 挖 then slide the same thumb: the button stays held and the view turns with it
            float ox2 = x - p.ox, oy2 = y - p.oy;
            if (ox2 * ox2 + oy2 * oy2 > (24.0f * (h_ / 720.0f)) * (24.0f * (h_ / 720.0f))) {
                p.px = p.ox; p.py = p.oy;          // start turning from where the press began
                p.role = 2; p.dragged = true;
                if (lookPtr_ < 0) lookPtr_ = p.id;
            }
        } else if (p.role == 1) {
            float dx = x - joyOX_, dy = y - joyOY_;
            float l = sqrtf(dx * dx + dy * dy);
            if (l > joyR_) { dx = dx / l * joyR_; dy = dy / l * joyR_; }
            joyX_ = dx / joyR_; joyY_ = dy / joyR_;
            p.px = x; p.py = y;
        } else if (p.role == 4) {
            float t = clampf((x - setTrackX_) / std::max(1.0f, setTrackW_), 0, 1);
            if (p.btn == 10) sens_ = clampf(0.4f + t * 1.8f, 0.4f, 2.2f);
            else if (p.btn == 11) { volMusic_ = t; audio_.setMusicVol(t); }
            else if (p.btn == 12) { volSfx_ = t; audio_.setSfxVol(t); }
            else if (p.btn == 13) { volStep_ = t; audio_.setStepVol(t); }
            p.px = x; p.py = y;
        } else if (p.role == 9) {
            bagDragX_ = x; bagDragY_ = y;
            float u = h_ / 720.0f;
            if (fabsf(x - p.ox) > 14.0f * u || fabsf(y - p.oy) > 14.0f * u) bagDragged_ = true;
        } else if (p.role == 8) {
            float u = h_ / 720.0f;
            int e = p.btn;
            if (e >= 0 && e < LE_COUNT) {
                lox_[e] += (x - dragPx_) / std::max(1.0f, u);
                loy_[e] += (y - dragPy_) / std::max(1.0f, u);
                lox_[e] = clampf(lox_[e], -520.0f, 520.0f);
                loy_[e] = clampf(loy_[e], -520.0f, 520.0f);
                dragPx_ = x; dragPy_ = y;
                layout();
            }
        }
        p.px = x; p.py = y;
        (void)x; (void)y;
    }
}

static const Btn* hitBtn(const std::vector<Btn>& bs, float x, float y) {
    for (const Btn& b : bs) if (x >= b.x && x <= b.x + b.w && y >= b.y && y <= b.y + b.h) return &b;
    return nullptr;
}

void Game::onUp(int id, float x, float y) {
    for (Ptr& p : ptrs_) {
        if (p.id != id) continue;

        if (p.role == 9 && bagDragPtr_ == id) {          // drop the carried stack
            const Btn* b = hitBtn(btns_, x, y);
            if (b && b->id >= BTN_BAGHOT_BASE && b->id < BTN_BAGHOT_BASE + 9) {
                int slot = b->id - BTN_BAGHOT_BASE;
                if (bagDragFrom_ >= 0 && bagDragFrom_ != slot) {   // hotbar -> hotbar: swap them
                    uint8_t t = hotbar_[slot];
                    hotbar_[slot] = hotbar_[bagDragFrom_];
                    hotbar_[bagDragFrom_] = t;
                    audio_.click();
                } else if (bagDragFrom_ < 0) {
                    hotbar_[slot] = bagDragBlk_;      // pack -> hotbar slot
                    sayId(S_HOTBAR_SET);
                    audio_.click();
                }
                sel = slot;
            } else if (!bagDragged_ && bagDragFrom_ < 0) {
                hotbar_[sel] = bagDragBlk_;           // a plain tap still fills the selected slot
                sayId(S_HOTBAR_SET);
                audio_.click();
            }
            bagDragPtr_ = -1; bagDragFrom_ = -1; bagDragged_ = false;
            layout();
        }

        if (p.role == 2 && lookPtr_ == p.id) lookPtr_ = -1;
        if (p.role == 1 && joyPtr_ == p.id) { joyPtr_ = -1; joyX_ = 0; joyY_ = 0; }
        if (p.role == 4 && setPtr_ == p.id) { setPtr_ = -1; savePrefs(); }
        if (p.role == 8) { dragElem_ = -1; savePrefs(); }
        if (p.btn == BTN_JUMP) jumpHeld_ = false;
        if (p.btn == BTN_MINE) mineHeld_ = false;
        if (p.btn == BTN_PLACE) placeHeld_ = false;
        if (p.btn == BTN_FWD) mvF_ = false;
        if (p.btn == BTN_BACK) mvB_ = false;
        if (p.btn == BTN_LEFT) mvL_ = false;
        if (p.btn == BTN_RIGHT) mvR_ = false;
        p.role = 0; p.btn = -1;
    }
}

// ---------------------------------------------------------------- update
void Game::update(const InputFrame& in, float dt) {
    if (in.width != w_ || in.height != h_) { w_ = in.width; h_ = in.height; layout(); }
    dt = clampf(dt, 0.0f, 0.08f);
    bootT += dt;

    clockT_ += dt;
    // slow drift of the whole starfield / ringed planet: the station feels like it is turning
    skySpin += dt * 0.0085f;
    // gentle breathing sway so the view is never perfectly frozen
    swayY = sinf(clockT_ * 0.104f) * 0.0042f;
    swayP = sinf(clockT_ * 0.161f + 1.3f) * 0.0028f;
    if (toastT > 0) toastT -= dt;
    if (flashT_ > 0) flashT_ -= dt;
    if (placeAnim_ > 0) placeAnim_ = std::max(0.0f, placeAnim_ - dt * 2.6f);
    if (hurtT_ > 0) hurtT_ -= dt;
    if (placeCooldown_ > 0) placeCooldown_ -= dt;
    fps = fps * 0.9f + (1.0f / std::max(dt, 1e-4f)) * 0.1f;

    // touch bookkeeping
    for (const TouchEvent& e : in.touches) {
        float x = e.x * w_, y = e.y * h_;
        if (e.type == 3) {                 // ACTION_CANCEL: drop every pointer, never leave a held button
            ptrs_.clear();
            mineHeld_ = false; placeHeld_ = false; jumpHeld_ = false;
            lookPtr_ = -1; joyPtr_ = -1; setPtr_ = -1;
            joyX_ = 0; joyY_ = 0;
            continue;
        }
        if (e.type == 0) {
            Ptr p; p.id = e.id; p.down = true; p.px = x; p.py = y; p.ox = x; p.oy = y; p.t = 0;
            ptrs_.push_back(p);
            onDown(e.id, x, y);
        } else if (e.type == 1) {
            onMove(e.id, x, y);
        } else {
            onUp(e.id, x, y);
            for (size_t i = 0; i < ptrs_.size(); ++i) if (ptrs_[i].id == e.id) { ptrs_.erase(ptrs_.begin() + i); break; }
        }
    }

    if (screen_ == SC_SPLASH) {
        splashT_ += dt;
        if (splashT_ > 4.0f) { screen_ = SC_INTRO; introT_ = 0; splashT_ = 0; audio_.splash(); }
        return;
    }

    if (screen_ == SC_INTRO) {          // 0.3.7: three lines drift past the island before the title
        introT_ += dt;
        menuT_ += dt;
        updateParts(dt);
        if (introT_ > 8.4f) { screen_ = SC_MENU; introT_ = 0; }
        return;
    }

    if (screen_ == SC_MENU) {
        // title screen: no physics, no mining, no autosave - just the turning sky
        menuT_ += dt;
        updateParts(dt);
        updateDrops(dt);
        for (Ptr& p : ptrs_) p.t += dt;
        return;
    }

    V3 fwd = forward();
    aim = world.raycast(eye(), fwd, 5.6f);

    // mining is a button-only action now; a second finger is free to drag the camera meanwhile
    bool mining = mineHeld_ && !chestOpen_ && !invOpen_ && !craftOpen_;

    if (!freeCam && !dead) {
        physics(dt);
        survival(dt);
        if (placeHeld_ && !chestOpen_ && !invOpen_ && !craftOpen_) tryPlace();
        placeTap_ = false;
        if (mining) tryMine(dt); else mineProgress_ *= 0.80f;
        stepLift_ *= 0.86f;
        if (stepLift_ < 0.004f) stepLift_ = 0.0f;
        updateParts(dt);
        updateDrops(dt);
    } else {
        if (freeCam) { /* photo mode: camera driven from outside */ }
        mineProgress_ = 0;
    }

    // autosave: the island quietly persists, there is no editor UI any more
    autosaveT_ += dt;
    if (autosaveT_ > 15.0f && !freeCam && screen_ == SC_PLAY) {
        autosaveT_ = 0;
        std::string p = dir_ + "/world.sisl";
        world.save(p.c_str());
    }

    if (freeCam) return;
    if (camPos.y < -24) { respawn(); sayId(S_VOID); }
    for (Ptr& p : ptrs_) p.t += dt;
}

void Game::physics(float dt) {
    const float hw = 0.30f, ht = 1.76f;
    float speed = 4.6f * (o2 < 10 ? 0.55f : 1.0f);
    V3 flat = norm(v3(sinf(yaw), 0, -cosf(yaw)));
    V3 right = v3(cosf(yaw), 0, sinf(yaw));
    // analog stick: dead zone, then a slight ease so small pushes creep and big pushes run
    float jx = joyX_, jy = -joyY_;
    float jl = sqrtf(jx * jx + jy * jy);
    const float dz0 = 0.13f;
    if (jl < dz0) { jx = 0; jy = 0; jl = 0; }
    else { float k = (jl - dz0) / (1.0f - dz0); if (k > 1.0f) k = 1.0f; k = k * k * (3.0f - 2.0f * k); jx *= k / jl; jy *= k / jl; jl = k; }
    float fwd = jy, str = jx;
    V3 wish = flat * fwd + right * str;
    if (len(wish) < 0.02f) { wish = v3(0, 0, 0); jl = 0; }
    walkSpd_ = walkSpd_ * 0.86f + jl * 0.14f;

    if (jumpHeld_) { if (onGround_) { vy_ = 5.15f; onGround_ = false; } }
    vy_ -= 6.2f * dt;
    if (vy_ < -26) vy_ = -26;
    if (vy_ < -3.0f) fallV_ = std::max(fallV_, -vy_);

    bool ground0 = onGround_;      // grounded state from the frame start, used by the step-up test
    auto boxHits = [&](float px, float py, float pz) {
        int x0 = (int)floorf(px - hw), x1 = (int)floorf(px + hw);
        int y0 = (int)floorf(py + 0.001f), y1 = (int)floorf(py + ht - 0.02f);
        int z0 = (int)floorf(pz - hw), z1 = (int)floorf(pz + hw);
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x)
                for (int z = z0; z <= z1; ++z)
                    if (world.solid(x, y, z)) return true;
        return false;
    };
    auto tryMove = [&](float dx, float dy, float dz) {
        // sub-stepped axes: one frame of a fast fall can never tunnel through a one-block floor,
        // and each axis resolves on its own so the player slides along a wall instead of sticking
        float m = std::max(fabsf(dx), std::max(fabsf(dy), fabsf(dz)));
        int steps = (int)ceilf(m / 0.30f);
        if (steps < 1) steps = 1;
        if (steps > 24) steps = 24;
        float sx = dx / steps, sy = dy / steps, sz = dz / steps;
        bool blockedH = false;
        for (int k = 0; k < steps; ++k) {
            if (sx != 0) { if (boxHits(camPos.x + sx, camPos.y, camPos.z)) { sx = 0; blockedH = true; } else camPos.x += sx; }
            if (sz != 0) { if (boxHits(camPos.x, camPos.y, camPos.z + sz)) { sz = 0; blockedH = true; } else camPos.z += sz; }
            if (sy != 0) {
                if (boxHits(camPos.x, camPos.y + sy, camPos.z)) {
                    if (sy < 0) {
                        camPos.y = (float)((int)floorf(camPos.y + sy) + 1);
                        onGround_ = true;
                        if (fallV_ > 8.5f && !wasGround_) { hp -= (fallV_ - 8.5f) * 5.0f; hurtT_ = 0.35f; fallV_ = 0; }
                    } else {
                        camPos.y = (float)((int)floorf(camPos.y + ht + sy)) - ht - 0.01f;
                    }
                    vy_ = 0; sy = 0;
                } else camPos.y += sy;
            }
        }
        // auto step-up: a knee-high ledge is walked over instead of stopping the player dead.
        // Only when the ledge really is ahead: brushing a wall while sliding past it used to fire
        // this too and popped the player up a block (the "walk sideways and it jumps" bug).
        float push = sqrtf(dx * dx + dz * dz);
        if (blockedH && ground0 && push > 0.012f) {
            float nx2 = camPos.x + dx, nz2 = camPos.z + dz;
            bool ahead_blocked = boxHits(nx2, camPos.y, nz2);     // the destination itself is solid
            if (ahead_blocked) {
                float ty = (float)floorf(camPos.y + 0.02f) + 1.02f;
                bool headroom = !boxHits(nx2, ty, nz2);
                // and the thing to climb has to be one block tall, not a wall
                bool oneStep = !boxHits(nx2, ty + 1.0f, nz2);
                if (ty - camPos.y < 1.06f && headroom && oneStep) {
                    camPos.x = nx2; camPos.z = nz2;
                    stepLift_ += ty - camPos.y;
                    camPos.y = ty; vy_ = 0; onGround_ = true;
                }
            }
        }
        camPos.x = clampf(camPos.x, 0.4f, WSX - 0.4f);
        camPos.z = clampf(camPos.z, 0.4f, WSZ - 0.4f);
    };

    onGround_ = false;
    // resting on a block: cancel gravity so the camera does not sink a couple of centimetres
    // and get snapped back every few frames (that read as the character vibrating on the spot)
    {
        int fy = (int)floorf(camPos.y - 0.02f);
        int ax = (int)floorf(camPos.x - hw + 0.06f), bx = (int)floorf(camPos.x + hw - 0.06f);
        int az = (int)floorf(camPos.z - hw + 0.06f), bz = (int)floorf(camPos.z + hw - 0.06f);
        bool support = world.solid(ax, fy, az) || world.solid(bx, fy, az) ||
                       world.solid(ax, fy, bz) || world.solid(bx, fy, bz);
        if (support && vy_ <= 0.0f) {
            vy_ = 0.0f;
            camPos.y = (float)fy + 1.0f;
            onGround_ = true;
        }
    }
    tryMove(wish.x * speed * dt, vy_ * dt, wish.z * speed * dt);
    if (!onGround_) fallV_ = std::max(fallV_, -vy_);
    if (onGround_) {
        bobT_ += dt * len(wish) * 3.2f;
        fallV_ = 0;
        stepAcc_ += dt * len(wish) * speed;
        if (stepAcc_ > 1.05f) {                 // ~1 m per step, alternating feet
            stepAcc_ = 0;
            stepLeft_ = !stepLeft_;
            audio_.step(stepLeft_);
        }
    } else {
        stepAcc_ = 0;
    }
    wasGround_ = onGround_;
}

void Game::survival(float dt) {
    // O2 field from generators
    bool nearO2 = false;
    int px = (int)floorf(camPos.x), py = (int)floorf(camPos.y), pz = (int)floorf(camPos.z);
    for (int dx = -8; dx <= 8 && !nearO2; ++dx)
        for (int dy = -8; dy <= 8 && !nearO2; ++dy)
            for (int dz = -8; dz <= 8 && !nearO2; ++dz) {
                int x = px + dx, y = py + dy, z = pz + dz;
                if (world.get(x, y, z) == B_O2GEN && dx * dx + dy * dy + dz * dz < 72) nearO2 = true;
            }
    if (nearO2) { o2 += 6.0f * dt; hp += 1.2f * dt; }
    else { o2 -= 0.62f * dt; }

    o2 = clampf(o2, 0, 100);
    if (o2 <= 0) { hp -= 8.0f * dt; hurtT_ = 0.2f; }
    hp = clampf(hp, 0, 100);
    if (o2 < 30) o2WarnT_ += dt; else o2WarnT_ = 0;
    if (hp <= 0) { dead = true; sayId(S_DEAD); }
}

void Game::drawDrops(Renderer& r) {
    float time = clockT_;
    for (const Drop& d : drops_) {
        if (d.p.y < -4.0f) continue;
        int tile = blockDef(d.blk).top;
        float bob = 0.12f + 0.05f * sinf(d.t * 2.0f + d.spin);
        float s = 0.32f;
        r.drawBlockItem(vp_, v3(d.p.x, d.p.y + bob, d.p.z), s, tile, d.spin, time);
    }
}

void Game::updateDrops(float dt) {
    const float gravity = 9.0f;
    V3 pc = v3(camPos.x, camPos.y + 0.85f, camPos.z);
    for (size_t i = 0; i < drops_.size();) {
        Drop& d = drops_[i];
        d.t += dt;
        d.spin += dt * 1.1f;
        if (!d.rest) {
            d.vy -= gravity * dt;
            if (d.vy < -16.0f) d.vy = -16.0f;
            d.p.y += d.vy * dt;
            if (d.vy <= 0.0f) {
                int bx = (int)floorf(d.p.x), bz = (int)floorf(d.p.z);
                int by = (int)floorf(d.p.y - 0.21f);
                if (by >= 0 && by < WSY && world.solid(bx, by, bz)) {
                    d.p.y = (float)(by + 1) + 0.22f;
                    d.vy = 0.0f;
                    d.rest = true;
                }
            }
            if (d.p.y < -8.0f) { drops_.erase(drops_.begin() + i); continue; }
        }
        // pickup: walk within 1.5 m, no button needed
        if (d.t > 0.30f) {
            float dx = d.p.x - pc.x, dy = d.p.y - pc.y, dz = d.p.z - pc.z;
            if (dx * dx + dy * dy + dz * dz < 1.5f * 1.5f) {
                uint8_t b = d.blk;
                if (b > 0 && b < B_COUNT) inv[b] = std::min(255, inv[b] + 1);
                audio_.pickup();
                drops_.erase(drops_.begin() + i);
                continue;
            }
        }
        ++i;
    }
}

void Game::tryMine(float dt) {
    if (!aim.hit) return;
    uint8_t b = world.get(aim.x, aim.y, aim.z);
    if (b == B_AIR) return;
    if (lastHitX_ != aim.x || lastHitY_ != aim.y || lastHitZ_ != aim.z) { mineProgress_ = 0; lastHitX_ = aim.x; lastHitY_ = aim.y; lastHitZ_ = aim.z; }
    mineProgress_ += dt * 1.7f / std::max(0.12f, blockDef(b).hardness);
    if (mineProgress_ >= 1.0f) {
        world.set(aim.x, aim.y, aim.z, B_AIR);
        world.markDirtyAround(aim.x, aim.y, aim.z);
        burstParts(aim.x, aim.y, aim.z, b);
        audio_.blockBreak(blockDef(b).hardness);
        // the block becomes a physical item on the ground; the player has to go and get it
        {
            uint32_t seed = (uint32_t)(aim.x * 73856093 ^ aim.y * 19349663 ^ aim.z * 83492791) + (uint32_t)(clockT_ * 1000.0f);
            auto frand = [&]() { seed = seed * 1664525u + 1013904223u; return (float)((seed >> 8) & 0xffff) / 65535.0f; };
            Drop d;
            d.p = v3((float)aim.x + 0.5f + (frand() - 0.5f) * 0.30f,
                     (float)aim.y + 0.62f,
                     (float)aim.z + 0.5f + (frand() - 0.5f) * 0.30f);
            d.blk = b;
            d.vy = 1.35f + frand() * 0.85f;
            d.spin = frand() * 6.28f;
            d.t = 0.0f;
            if (drops_.size() < 96) drops_.push_back(d);
        }
        if (b == B_CHEST) {                 // the chest breaks open: everything inside spills out
            for (int i = 0; i < (int)chests_.size(); ++i) {
                ChestBox& c = chests_[i];
                if (c.x != aim.x || c.y != aim.y || c.z != aim.z) continue;
                for (int k = 1; k < B_COUNT; ++k) {
                    for (int q = 0; q < c.cnt[k] && drops_.size() < 96; ++q) {
                        Drop dd;
                        dd.p = v3((float)aim.x + 0.5f + ((q % 3) - 1) * 0.28f,
                                  (float)aim.y + 0.7f,
                                  (float)aim.z + 0.5f + ((q / 3) % 3 - 1) * 0.28f);
                        dd.blk = (uint8_t)k;
                        dd.vy = 1.6f;
                        dd.spin = 0.3f * q;
                        drops_.push_back(dd);
                    }
                    c.cnt[k] = 0;
                }
                chests_.erase(chests_.begin() + i);
                if (chestIdx_ == i) { chestIdx_ = -1; chestOpen_ = false; }
                saveChests();
                break;
            }
        }
        mineProgress_ = 0;
        flashT_ = 0.08f;
    }
}

void Game::tryPlace() {
    if (!aim.hit || placeCooldown_ > 0) return;
    if (world.get(aim.x, aim.y, aim.z) == B_TABLE) {   // aim at a table + press place = open crafting
        openTableAt(aim.x, aim.y, aim.z);
        placeCooldown_ = 0.20f;
        audio_.click();
        return;
    }
    if (world.get(aim.x, aim.y, aim.z) == B_CHEST) {   // aim at a chest + press place = open it
        openChestAt(aim.x, aim.y, aim.z);
        placeCooldown_ = 0.20f;
        audio_.click();
        return;
    }
    int tx = aim.x + aim.nx, ty = aim.y + aim.ny, tz = aim.z + aim.nz;
    if (tx < 0 || ty < 0 || tz < 0 || tx >= WSX || ty >= WSY || tz >= WSZ) return;
    if (world.solid(tx, ty, tz)) return;
    uint8_t b = (uint8_t)hotbar_[sel];
    if (inv[b] <= 0) { sayId(S_NO_BLOCKS); return; }
    // don't place inside the player
    if (tx >= camPos.x - 0.35f && tx <= camPos.x + 0.35f && tz >= camPos.z - 0.35f && tz <= camPos.z + 0.35f && ty >= camPos.y - 0.1f && ty <= camPos.y + 1.76f) return;
    world.set(tx, ty, tz, b);
    world.markDirtyAround(tx, ty, tz);
    audio_.place();
    inv[b]--;
    placeCooldown_ = 0.16f;
    placeAnim_ = 1.0f;                 // full down-swing of the arm
    flashT_ = 0.1f;
}

void Game::respawn() {
    spawn();
}

// ---------------------------------------------------------------- render
void Game::render(Renderer& r, float time) {
    layout();
    if (screen_ == SC_SPLASH) {                 // cold boot: black, then the logo
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        r.setViewport(w_, h_);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        drawSplash(r);
        return;
    }
    V3 eyeP, fwd, upv;
    if (screen_ == SC_MENU || screen_ == SC_INTRO) {
        // title screen backdrop: a slow orbit around the island
        float a = 2.35f + menuT_ * 0.045f;
        V3 c = v3(32.0f, 33.5f, 32.0f);
        eyeP = c + v3(cosf(a) * 46.0f, 17.0f + 2.4f * sinf(menuT_ * 0.11f), sinf(a) * 46.0f);
        fwd = norm(c + v3(0.0f, 18.0f, 0.0f) - eyeP);  // aim above the island so it sits low
        upv = norm(cross(norm(cross(fwd, v3(0, 1, 0))), fwd));
    } else {
        float bobPh = bobT_ * 2.2f;
        float bobY = sinf(bobPh * 2.0f) * 0.040f * walkSpd_;
        float bobX = sinf(bobPh) * 0.026f * walkSpd_;
        eyeP = eye();
        eyeP.y += bobY - stepLift_;
        eyeP.x += cosf(yaw) * bobX; eyeP.z += sinf(yaw) * bobX;
        float vy_aw = yaw + swayY, vp_itch = pitch + swayP;
        fwd = v3(sinf(vy_aw) * cosf(vp_itch), sinf(vp_itch), -cosf(vy_aw) * cosf(vp_itch));
        // roll-free basis: right = fwd x worldUp, up = right x fwd
        upv = norm(cross(norm(cross(fwd, v3(0, 1, 0))), fwd));
    }
    M4 view = m4LookAt(eyeP, eyeP + fwd, upv);
    float aspect = (float)w_ / std::max(1, h_);
    M4 proj = m4Persp(74.0f, aspect, 0.05f, 520.0f);
    M4 vp = m4Mul(proj, view);
    M4 invVP = m4Invert(vp);
    vp_ = vp;

    r.setViewport(w_, h_);
    if (hideSky) glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    r.syncWorld(world);
    r.drawWorld(vp, eyeP, time);
    if (!hideSky) r.drawSky(invVP, eyeP, time, skySpin);   // after the world: depth kills covered pixels
    if (screen_ == SC_PLAY) {
        float mp = (previewMineProgress >= 0.0f) ? previewMineProgress : mineProgress_;
        if (aim.hit && !dead) {
            r.drawHighlight(aim.x, aim.y, aim.z, vp, mp, aim.nx, aim.ny, aim.nz);
            if (mp > 0.02f) r.drawCrack(aim.x, aim.y, aim.z, vp, mp, aim.nx, aim.ny, aim.nz);
        }
    }
    if (!hideHud) drawDrops(r);
    if (!hideHud && screen_ == SC_PLAY && !dead) {
        float sw = mineHeld_ ? (0.5f + 0.5f * sinf(bobT_ * 15.0f)) : 0.0f;
            if (placeAnim_ > 0.0f) {
                float a = 1.0f - placeAnim_;
                sw = std::max(sw, 0.55f + 0.45f * sinf(a * 3.14159f));
            }
        r.drawArm(vp, eyeP, fwd, upv, sw, bobT_, clampf(walkSpd_, 0.0f, 1.0f));
    }
    if (!hideHud) {
        if (screen_ == SC_INTRO) drawIntro(r);
        else if (screen_ == SC_MENU) drawMenu(r);
        else drawHud(r);      // the pack / layout sheets are painted inside the same ui batch
    }
}

static void textCenter(Renderer& r, float cx, float y, float px, const std::string& s, float cr, float cg, float cb, float ca) {
    r.uiTextAuto(cx - r.uiTextAutoWidth(px, s) * 0.5f, y, px, s, cr, cg, cb, ca);
}

// centre with the minecraft-style hard drop shadow
static void textCenterS(Renderer& r, float cx, float y, float px, const std::string& s, float cr, float cg, float cb, float ca, float u) {
    float th = r.uiTextAutoHeight(px), tw = r.uiTextAutoWidth(px, s);
    float x = cx - tw * 0.5f;
    r.uiTextAuto(x + 1.3f * u, y + 1.3f * u, px, s, 0.06f, 0.06f, 0.08f, 0.85f * ca);
    r.uiTextAuto(x, y, px, s, cr, cg, cb, ca);
}

// ---------------------------------------------------------------- minecraft-ish widgets
static void mcPanel(Renderer& r, float x, float y, float w, float h, float u) {
    const float t = 2.0f * u;
    r.uiRect(x + 4 * u, y + 4 * u, w, h, 0.0f, 0.0f, 0.0f, 0.40f);
    r.uiRect(x, y, w, h, 0.06f, 0.07f, 0.08f, 1.0f);
    r.uiRect(x + t, y + t, w - 2 * t, h - 2 * t, 0.16f, 0.17f, 0.19f, 1.0f);
    r.uiRect(x + t, y + t, w - 2 * t, t, 0.34f, 0.35f, 0.37f, 1.0f);
    r.uiRect(x + t, y + t, t, h - 2 * t, 0.27f, 0.28f, 0.30f, 1.0f);
    r.uiRect(x + t, y + h - 2 * t, w - 2 * t, t, 0.09f, 0.10f, 0.11f, 1.0f);
    r.uiRect(x + w - 2 * t, y + t, t, h - 2 * t, 0.11f, 0.12f, 0.13f, 1.0f);
}

static void mcButton(Renderer& r, float x, float y, float w, float h, float u, bool pressed, const std::string& label, float px) {
    const float bd = 2.5f * u, t = 2.2f * u;
    float base = pressed ? 0.40f : 0.54f;
    r.uiRect(x, y, w, h, 0.11f, 0.11f, 0.12f, 1.0f);
    r.uiRect(x + bd, y + bd, w - 2 * bd, h - 2 * bd, base, base + 0.02f, base + 0.03f, 1.0f);
    r.uiRect(x + bd, y + bd, w - 2 * bd, t, base + 0.24f, base + 0.25f, base + 0.26f, 1.0f);
    r.uiRect(x + bd, y + bd, t, h - 2 * bd, base + 0.17f, base + 0.18f, base + 0.19f, 1.0f);
    r.uiRect(x + bd, y + h - bd - t, w - 2 * bd, t, base - 0.20f, base - 0.19f, base - 0.18f, 1.0f);
    r.uiRect(x + w - bd - t, y + bd, t, h - 2 * bd, base - 0.13f, base - 0.12f, base - 0.11f, 1.0f);
    float th = r.uiTextAutoHeight(px), tw = r.uiTextAutoWidth(px, label);
    float lx = x + (w - tw) * 0.5f, ly = y + (h - th) * 0.5f + (pressed ? 1.2f * u : 0.0f);
    r.uiTextAuto(lx + 1.3f * u, ly + 1.3f * u, px, label, 0.08f, 0.08f, 0.09f, 0.9f);
    r.uiTextAuto(lx, ly, px, label, 0.96f, 0.97f, 0.97f, 1.0f);
}

static void mcSlot(Renderer& r, float x, float y, float s, float u, bool on) {
    float bw = 1.5f * u;
    r.uiRect(x, y, s, s, 0.07f, 0.08f, 0.09f, 1.0f);
    r.uiRect(x + bw, y + bw, s - 2 * bw, s - 2 * bw, 0.20f, 0.21f, 0.22f, 1.0f);
    r.uiRect(x + bw, y + bw, s - 2 * bw, bw, 0.11f, 0.12f, 0.13f, 1.0f);
    r.uiRect(x + bw, y + s - 2 * bw, s - 2 * bw, bw, 0.38f, 0.39f, 0.40f, 1.0f);
    if (on) {
        r.uiRect(x, y, s, 3.0f * u, 1.0f, 1.0f, 1.0f, 1.0f);
        r.uiRect(x, y + s - 3.0f * u, s, 3.0f * u, 1.0f, 1.0f, 1.0f, 1.0f);
        r.uiRect(x, y, 3.0f * u, s, 1.0f, 1.0f, 1.0f, 1.0f);
        r.uiRect(x + s - 3.0f * u, y, 3.0f * u, s, 1.0f, 1.0f, 1.0f, 1.0f);
    }
}

// one inventory cell: MC-style isometric block icon, count in the corner, nothing at all when empty
static void itemCell(Renderer& r, float x, float y, float s, float u, uint8_t blk, int cnt) {
    if (blk == 0 || blk >= B_COUNT || cnt <= 0) return;
    float pad = 5 * u;
    r.uiIcon(x + pad, y + pad, s - 2 * pad, s - 2 * pad, 32 + (int)blk, 1.0f, 1.0f, 1.0f, 1.0f);
    if (cnt > 1) {
        char cb[16];
        snprintf(cb, sizeof(cb), "%d", cnt);
        float tx = x + s - 3.0f * u - r.uiTextWidth(1.7f * u, cb);
        float ty = y + s - 16.0f * u;
        r.uiText(tx + 1.2f * u, ty + 1.2f * u, 1.7f * u, cb, 0.05f, 0.05f, 0.07f, 0.95f);
        r.uiText(tx, ty, 1.7f * u, cb, 1.0f, 1.0f, 1.0f, 1.0f);
    }
}

// shards: little screen-space squares so they read like minecraft block particles
void Game::drawParts(Renderer& r) {
    if (parts_.empty()) return;
    float u = h_ / 720.0f;
    V3 ey = eye();
    for (const Part& p : parts_) {
        float cw = vp_.m[3] * p.p.x + vp_.m[7] * p.p.y + vp_.m[11] * p.p.z + vp_.m[15];
        if (cw < 0.06f) continue;
        float nx = (vp_.m[0] * p.p.x + vp_.m[4] * p.p.y + vp_.m[8] * p.p.z + vp_.m[12]) / cw;
        float ny = (vp_.m[1] * p.p.x + vp_.m[5] * p.p.y + vp_.m[9] * p.p.z + vp_.m[13]) / cw;
        if (nx < -1.3f || nx > 1.3f || ny < -1.3f || ny > 1.3f) continue;
        float sx = (nx * 0.5f + 0.5f) * (float)w_;
        float sy = (1.0f - (ny * 0.5f + 0.5f)) * (float)h_;
        float dist = len(p.p - ey);
        float sz = clampf(p.size * (float)h_ * 1.15f / std::max(0.6f, dist), 2.5f * u, 16.0f * u);
        float t = clampf(p.life / std::max(0.05f, p.maxLife), 0.0f, 1.0f);
        float al = 0.15f + 0.85f * t;
        // dark sliver + lit top face: cheap two-tone cube so it reads as debris, not a dot
        r.uiRect(sx - sz * 0.5f - 1.0f * u, sy - sz * 0.5f - 1.0f * u, sz + 2 * u, sz + 2 * u, 0.06f, 0.06f, 0.07f, al * 0.55f);
        r.uiRect(sx - sz * 0.5f, sy - sz * 0.5f, sz, sz, p.r * 0.72f, p.g * 0.72f, p.b * 0.72f, al);
        r.uiRect(sx - sz * 0.5f, sy - sz * 0.5f, sz, sz * 0.42f, p.r + 0.10f, p.g + 0.10f, p.b + 0.10f, al);
    }
}

static void blockShardColor(uint8_t b, float& r, float& g, float& bl) {
    switch (b) {
        case B_ROCK:     r = 0.46f; g = 0.44f; bl = 0.56f; break;
        case B_REGOLITH: r = 0.83f; g = 0.80f; bl = 0.84f; break;
        case B_ICE:      r = 0.66f; g = 0.84f; bl = 1.00f; break;
        case B_CRYSTAL:  r = 0.40f; g = 0.90f; bl = 0.95f; break;
        case B_METAL:    r = 0.62f; g = 0.66f; bl = 0.72f; break;
        case B_GLASS:    r = 0.62f; g = 0.78f; bl = 0.84f; break;
        case B_LAMP:     r = 1.00f; g = 0.90f; bl = 0.62f; break;
        case B_O2GEN:    r = 0.45f; g = 0.92f; bl = 0.92f; break;
        case B_STRUT:    r = 0.34f; g = 0.36f; bl = 0.40f; break;
        default:         r = 0.70f; g = 0.70f; bl = 0.72f; break;
    }
}

void Game::burstParts(int x, int y, int z, uint8_t blk) {
    static uint32_t seed = 0x9E3779B9u;
    float cr, cg, cb;
    blockShardColor(blk, cr, cg, cb);
    int n = 15;
    for (int i = 0; i < n; ++i) {
        seed = seed * 1103515245u + 12345u;
        float rx = (float)((seed >> 8) & 1023) / 511.5f - 1.0f;
        seed = seed * 1103515245u + 12345u;
        float ry = (float)((seed >> 8) & 1023) / 511.5f - 1.0f;
        seed = seed * 1103515245u + 12345u;
        float rz = (float)((seed >> 8) & 1023) / 511.5f - 1.0f;
        Part q;
        q.p = v3(x + 0.5f + rx * 0.55f, y + 0.5f + ry * 0.55f, z + 0.5f + rz * 0.55f);
        q.v = v3(rx * 2.6f, 1.1f + fabsf(ry) * 2.4f, rz * 2.6f);
        q.life = q.maxLife = 0.55f + 0.45f * fabsf(ry);
        q.size = 0.075f + 0.045f * fabsf(rz);
        float tint = 0.80f + 0.35f * fabsf(rx);
        q.r = clampf(cr * tint, 0, 1); q.g = clampf(cg * tint, 0, 1); q.b = clampf(cb * tint, 0, 1);
        parts_.push_back(q);
    }
    if (parts_.size() > 260) parts_.erase(parts_.begin(), parts_.begin() + (parts_.size() - 260));
}

void Game::updateParts(float dt) {
    for (size_t i = 0; i < parts_.size();) {
        Part& p = parts_[i];
        p.life -= dt;
        if (p.life <= 0) { parts_.erase(parts_.begin() + i); continue; }
        p.v.y -= 5.4f * dt;
        p.p += p.v * dt;
        int bx = (int)floorf(p.p.x), by = (int)floorf(p.p.y), bz = (int)floorf(p.p.z);
        if (world.solid(bx, by, bz)) {                       // bounce off the island instead of sinking
            p.p.y = (float)by + 1.02f;
            p.v.y = fabsf(p.v.y) * 0.32f;
            p.v.x *= 0.6f; p.v.z *= 0.6f;
        }
        ++i;
    }
}

// ---------------------------------------------------------------- title screen
void Game::drawMenu(Renderer& r) {
    r.uiBegin(w_, h_);
    float u = h_ / 720.0f;
    float cx = w_ * 0.5f;

    // darken the orbit backdrop a touch so the panel text stays readable
    r.uiRect(0, 0, (float)w_, (float)h_, 0.02f, 0.03f, 0.05f, 0.72f);

    textCenterS(r, cx, h_ * 0.15f, 7.5f * u, T(lang, S_TITLE), 0.98f, 0.99f, 1.0f, 1.0f, u);
    textCenterS(r, cx, h_ * 0.15f + 84 * u, 2.0f * u, "S T A R I S L E   C O.", 0.70f, 0.78f, 0.88f, 1.0f, u);

    for (const Btn& b : btns_) {
        if (b.id >= BTN_SLOT_BASE) continue;
        if (b.id == BTN_LANG) {
            mcButton(r, b.x, b.y, b.w, b.h, u, false, b.label, 1.9f * u);
            continue;
        }
        mcButton(r, b.x, b.y, b.w, b.h, u, false, b.label, 2.5f * u);
    }

    if (!savesOpen_) {
        // tell the player what 继续游戏 will do when there is nothing saved yet
        if (!hasSave_) {
            float px = 1.9f * u;
            std::string t = T(lang, S_NO_SAVE_YET);
            float tw = r.uiTextWidth(px, t.c_str());
            float ty = h_ - 92 * u;
            r.uiRect(cx - tw * 0.5f - 14 * u, ty - 6 * u, tw + 28 * u, 30 * u, 0.05f, 0.05f, 0.07f, 0.55f);
            textCenterS(r, cx, ty, px, t, 0.86f, 0.80f, 0.62f, 0.95f, u);
        }
        // plain build tag bottom-right, minecraft style; the play hint has no place on a menu
        r.uiText(w_ - 14 * u - r.uiTextWidth(1.6f * u, "STARISLE  v0.3.8"), h_ - 34 * u, 1.6f * u,
                 "STARISLE  v0.3.8", 0.05f, 0.05f, 0.06f, 0.9f);
        r.uiText(w_ - 16 * u - r.uiTextWidth(1.6f * u, "STARISLE  v0.3.8"), h_ - 36 * u, 1.6f * u,
                 "STARISLE  v0.3.8", 0.62f, 0.66f, 0.72f, 0.9f);
    }

    if (savesOpen_) {
        float pw = 420 * u, phh = 380 * u;
        float px = (w_ - pw) * 0.5f, py = (h_ - phh) * 0.5f;
        mcPanel(r, px, py, pw, phh, u);
        textCenter(r, w_ * 0.5f, py + 24 * u, 3.0f * u, T(lang, S_SAVES), 0.95f, 0.96f, 0.97f, 1.0f);
        // a small sep line, minecraft panels love those
        r.uiRect(px + 24 * u, py + 62 * u, pw - 48 * u, 2.0f * u, 0.36f, 0.37f, 0.39f, 1.0f);
        for (const Btn& b : btns_) {
            if (b.id == BTN_W_SAVE || b.id == BTN_W_LOAD || b.id == BTN_W_NEW || b.id == BTN_MENU_BACK)
                mcButton(r, b.x, b.y, b.w, b.h, u, false, b.label, 2.2f * u);
        }
    }

    if (settingsOpen_) drawSettingsSheet(r);
    r.uiEnd();
}

// ---------------------------------------------------------------- settings sheet (both screens)
void Game::drawSettingsSheet(Renderer& r) {
    float u = h_ / 720.0f;
    r.uiRect(0, 0, (float)w_, (float)h_, 0.0f, 0.0f, 0.0f, 0.45f);
    mcPanel(r, setPx_, setPy_, setPw_, setPh_, u);
    drawSettingsBody(r, u);
}

void Game::drawSettingsBody(Renderer& r, float u) {
    textCenter(r, setPx_ + setPw_ * 0.5f, setPy_ + 20 * u, 2.9f * u, T(lang, S_SETTINGS), 0.95f, 0.96f, 0.97f, 1.0f);
    r.uiRect(setPx_ + 28 * u, setPy_ + 58 * u, setPw_ - 56 * u, 2.0f * u, 0.42f, 0.43f, 0.45f, 1.0f);

    const char* labels[4] = { T(lang, S_SENS), T(lang, S_MUSIC), T(lang, S_SFX), T(lang, S_STEP_VOL) };
    float vals[4] = { (sens_ - 0.4f) / 1.8f, volMusic_, volSfx_, volStep_ };
    char txt[4][16];
    snprintf(txt[0], sizeof(txt[0]), "%.2fx", sens_);
    snprintf(txt[1], sizeof(txt[1]), "%d%%", (int)(volMusic_ * 100.0f + 0.5f));
    snprintf(txt[2], sizeof(txt[2]), "%d%%", (int)(volSfx_ * 100.0f + 0.5f));
    snprintf(txt[3], sizeof(txt[3]), "%d%%", (int)(volStep_ * 100.0f + 0.5f));

    float tt = 10.0f * u, ks = 30 * u;
    for (int i = 0; i < 4; ++i) {
        float ty = setTrackY_ + (float)i * setTrackGap_;
        float t01 = clampf(vals[i], 0, 1);
        r.uiTextAuto(setTrackX_, ty - 30 * u, 1.7f * u, labels[i], 0.92f, 0.93f, 0.94f, 1.0f);
        r.uiText(setPx_ + setPw_ - 30 * u - r.uiTextWidth(1.7f * u, txt[i]), ty - 30 * u, 1.7f * u, txt[i], 0.78f, 0.80f, 0.82f, 1.0f);
        // plain inset track + grey knob, the same language as the hotbar slots
        r.uiRect(setTrackX_, ty - tt * 0.5f, setTrackW_, tt, 0.24f, 0.25f, 0.26f, 1.0f);
        r.uiRect(setTrackX_, ty - tt * 0.5f, setTrackW_, 1.5f * u, 0.16f, 0.17f, 0.18f, 1.0f);
        r.uiRect(setTrackX_ + 2 * u, ty - tt * 0.5f + 2 * u, (setTrackW_ - 4 * u) * t01, tt - 4 * u,
                 0.46f, 0.62f, 0.44f, 1.0f);
        float kx2 = setTrackX_ + setTrackW_ * t01;
        r.uiRect(kx2 - ks * 0.5f, ty - ks * 0.5f, ks, ks, 0.12f, 0.12f, 0.13f, 1.0f);
        r.uiRect(kx2 - ks * 0.5f + 2 * u, ty - ks * 0.5f + 2 * u, ks - 4 * u, ks - 4 * u, 0.62f, 0.63f, 0.64f, 1.0f);
        r.uiRect(kx2 - ks * 0.5f + 2 * u, ty - ks * 0.5f + 2 * u, ks - 4 * u, 2 * u, 0.85f, 0.86f, 0.88f, 1.0f);
    }

    if (screen_ == SC_PLAY)
        mcButton(r, setLayX_, setLayY_, setLayW_, setLayH_, u, false, T(lang, S_LAYOUT), 1.9f * u);
    mcButton(r, setBackX_, setBackY_, setBackW_, setBackH_, u, false, T(lang, S_BACK), 2.2f * u);
}

// ---------------------------------------------------------------- in-game hud
void Game::drawHud(Renderer& r) {
    r.uiBegin(w_, h_);
    float u = h_ / 720.0f;
    float cx = w_ * 0.5f, cy = h_ * 0.5f;
    char buf[64];

    drawParts(r);
    if (layoutEdit_) drawLayoutOverlay(r);      // backdrop + titles first, buttons paint on top

    // ------------- vitals: two plain bars, minecraft legibility, no neon frame
    {
        float px0 = 14 * u, py0 = 12 * u;
        r.uiRect(px0, py0, 286 * u, 72 * u, 0.06f, 0.06f, 0.07f, 0.55f);
        r.uiRect(px0, py0, 286 * u, 1.5f * u, 0.78f, 0.79f, 0.80f, 0.35f);
    }
    auto bar = [&](float x, float y, float ww, float hh, float v, float cr, float cg, float cb, const char* label, const char* val) {
        float lpx = 1.8f * u;
        float lh = r.uiTextAutoHeight(lpx);
        float top = y + (hh - lh) * 0.5f;
        r.uiTextAuto(x + 1.3f * u, top + 1.3f * u, lpx, label, 0.05f, 0.05f, 0.06f, 0.85f);
        r.uiTextAuto(x, top, lpx, label, 0.95f, 0.96f, 0.97f, 1.0f);
        float bx = x + 54 * u;
        r.uiRect(bx, y, ww, hh, 0.12f, 0.12f, 0.13f, 0.95f);
        r.uiRect(bx + 1.5f * u, y + 1.5f * u, ww - 3 * u, hh - 3 * u, 0.26f, 0.26f, 0.27f, 1.0f);
        float fill = (ww - 3 * u) * clampf(v / 100.0f, 0, 1);
        r.uiRect(bx + 1.5f * u, y + 1.5f * u, fill, hh - 3 * u, cr, cg, cb, 1.0f);
        r.uiRect(bx + 1.5f * u, y + 1.5f * u, fill, 1.5f * u, cr + 0.15f, cg + 0.15f, cb + 0.15f, 1.0f);
        r.uiTextAuto(bx + ww + 10 * u, top + 1.3f * u, 1.8f * u, val, 0.05f, 0.05f, 0.06f, 0.8f);
        r.uiTextAuto(bx + ww + 8 * u, top, 1.8f * u, val, 0.95f, 0.96f, 0.97f, 1.0f);
    };
    snprintf(buf, sizeof(buf), "%d", (int)o2);
    bar(26 * u, 18 * u, 158 * u, 16 * u, o2, 0.40f, 0.66f, 0.86f, T(lang, S_O2), buf);
    snprintf(buf, sizeof(buf), "%d", (int)hp);
    bar(26 * u, 50 * u, 158 * u, 14 * u, hp, 0.78f, 0.30f, 0.32f, T(lang, S_HP), buf);

    // ------------- crosshair: white cross with a hard dark outline
    float mp0 = (previewMineProgress >= 0.0f) ? previewMineProgress : mineProgress_;
    float ch = (9 - 3.2f * clampf(mp0, 0, 1)) * u, ct = 2.0f * u;
    r.uiRect(cx - ch - 1.2f * u, cy - ct * 0.5f - 1.2f * u, (ch + 1.2f * u) * 2, ct + 2.4f * u, 0.0f, 0.0f, 0.0f, 0.55f);
    r.uiRect(cx - ct * 0.5f - 1.2f * u, cy - ch - 1.2f * u, ct + 2.4f * u, (ch + 1.2f * u) * 2, 0.0f, 0.0f, 0.0f, 0.55f);
    float ccr = aim.hit ? 0.98f : 1.0f;
    r.uiRect(cx - ch, cy - ct * 0.5f, ch * 2, ct, ccr, 1.0f, 0.98f, 0.95f);
    r.uiRect(cx - ct * 0.5f, cy - ch, ct, ch * 2, ccr, 1.0f, 0.98f, 0.95f);

    // ------------- hotbar: nine chunky slots on one strip
    float hs = 58 * u, hg = 4 * u;
    float total = 9 * hs + 8 * hg;
    float x0 = (w_ - total) * 0.5f, y0 = h_ - 28 * u - hs;
    r.uiRect(x0 - 6 * u, y0 - 6 * u, total + 12 * u, hs + 12 * u, 0.10f, 0.10f, 0.11f, 0.80f);
    r.uiRect(x0 - 6 * u, y0 - 6 * u, total + 12 * u, 1.6f * u, 0.80f, 0.81f, 0.83f, 0.55f);
    r.uiRect(x0 - 6 * u, y0 + hs + 4 * u, total + 12 * u, 1.6f * u, 0.25f, 0.26f, 0.27f, 0.7f);
    for (int i = 0; i < 9; ++i) {
        float x = x0 + i * (hs + hg);
        uint8_t b = (uint8_t)hotbar_[i];
        bool on = (i == sel);
        mcSlot(r, x, y0, hs, u, on);
        itemCell(r, x, y0, hs, u, b, inv[b]);     // owned -> the little cube, empty -> bare slot
    }
    // selected item name, minecraft-style, above the strip
    if (inv[(uint8_t)hotbar_[sel]] > 0 || true) {
        std::string nm = T(lang, blockStrId((uint8_t)hotbar_[sel]));
        textCenterS(r, cx, y0 - 26 * u, 2.0f * u, nm, 0.96f, 0.96f, 0.96f, 1.0f, u);
    }

    // ------------- joystick: plain grey disc, bevel ring, no glow
    {
        float kx = joyOX_ + joyX_ * (joyR_ - joyKnob_ * 0.45f);
        float ky = joyOY_ + joyY_ * (joyR_ - joyKnob_ * 0.45f);
        r.uiCircle(joyOX_, joyOY_, joyR_ + 2 * u, 0.10f, 0.10f, 0.11f, 0.50f, 44);
        r.uiCircle(joyOX_, joyOY_, joyR_, 0.30f, 0.31f, 0.33f, 0.26f, 44);
        r.uiRing(joyOX_, joyOY_, joyR_, 2.0f * u, 0.72f, 0.73f, 0.75f, 0.42f);
        r.uiCircle(joyOX_, joyOY_, joyR_ * 0.52f, 0.22f, 0.23f, 0.24f, 0.22f, 32);
        r.uiCircle(kx, ky, joyKnob_, 0.46f, 0.47f, 0.49f, 0.62f, 32);
        r.uiCircle(kx, ky, joyKnob_ * 0.84f, 0.60f, 0.61f, 0.63f, 0.78f, 30);
    }

    // ------------- action buttons
    for (const Btn& b : btns_) {
        if (b.id >= BTN_SLOT_BASE) continue;
        bool hot = (b.id == BTN_JUMP && jumpHeld_) || (b.id == BTN_MINE && mineHeld_) ||
                   (b.id == BTN_PLACE && placeHeld_);
        if (b.id == BTN_SET) {
            // three faders - drawn, not a glyph, but flat grey now
            r.uiRect(b.x, b.y, b.w, b.h, 0.11f, 0.11f, 0.12f, 1.0f);
            r.uiRect(b.x + 2 * u, b.y + 2 * u, b.w - 4 * u, b.h - 4 * u, 0.54f, 0.55f, 0.56f, 1.0f);
            r.uiRect(b.x + 2 * u, b.y + 2 * u, b.w - 4 * u, 1.6f * u, 0.78f, 0.79f, 0.80f, 1.0f);
            r.uiRect(b.x + 2 * u, b.y + b.h - 3.6f * u, b.w - 4 * u, 1.6f * u, 0.34f, 0.35f, 0.36f, 1.0f);
            float gx = b.x + b.w * 0.18f, gw = b.w * 0.64f;
            for (int i = 0; i < 3; ++i) {
                float gy = b.y + b.h * (0.30f + 0.20f * i);
                r.uiRect(gx, gy - 1.4f * u, gw, 2.8f * u, 0.30f, 0.31f, 0.33f, 1.0f);
            }
            r.uiRect(gx + gw * 0.26f - 4.5f * u, b.y + b.h * 0.52f - 4.5f * u, 9 * u, 9 * u, 0.86f, 0.87f, 0.88f, 1.0f);
            r.uiRect(gx + gw * 0.70f - 4.5f * u, b.y + b.h * 0.72f - 4.5f * u, 9 * u, 9 * u, 0.86f, 0.87f, 0.88f, 1.0f);
            r.uiRect(gx + gw * 0.46f - 4.5f * u, b.y + b.h * 0.32f - 4.5f * u, 9 * u, 9 * u, 0.86f, 0.87f, 0.88f, 1.0f);
        } else if (b.id == BTN_PAUSE) {
            r.uiRect(b.x, b.y, b.w, b.h, 0.11f, 0.11f, 0.12f, 1.0f);
            r.uiRect(b.x + 2 * u, b.y + 2 * u, b.w - 4 * u, b.h - 4 * u, 0.54f, 0.55f, 0.56f, 1.0f);
            r.uiRect(b.x + 2 * u, b.y + 2 * u, b.w - 4 * u, 1.6f * u, 0.78f, 0.79f, 0.80f, 1.0f);
            r.uiRect(b.x + 2 * u, b.y + b.h - 3.6f * u, b.w - 4 * u, 1.6f * u, 0.34f, 0.35f, 0.36f, 1.0f);
            float yy0 = b.y + b.h * 0.24f, yy1 = b.y + b.h * 0.76f;
            r.uiRect(b.x + b.w * 0.22f, yy0, b.w * 0.56f, 3.2f * u, 0.92f, 0.93f, 0.94f, 1.0f);
            r.uiRect(b.x + b.w * 0.22f, (yy0 + yy1) * 0.5f - 1.6f * u, b.w * 0.56f, 3.2f * u, 0.92f, 0.93f, 0.94f, 1.0f);
            r.uiRect(b.x + b.w * 0.22f, yy1 - 3.2f * u, b.w * 0.56f, 3.2f * u, 0.92f, 0.93f, 0.94f, 1.0f);
        } else if (b.id == BTN_BAG) {
            r.uiRect(b.x, b.y, b.w, b.h, 0.11f, 0.11f, 0.12f, 1.0f);
            r.uiRect(b.x + 2 * u, b.y + 2 * u, b.w - 4 * u, b.h - 4 * u, 0.54f, 0.55f, 0.56f, 1.0f);
            r.uiRect(b.x + 2 * u, b.y + 2 * u, b.w - 4 * u, 1.6f * u, 0.78f, 0.79f, 0.80f, 1.0f);
            r.uiRect(b.x + 2 * u, b.y + b.h - 3.6f * u, b.w - 4 * u, 1.6f * u, 0.34f, 0.35f, 0.36f, 1.0f);
            // backpack: body, flap, two straps
            float bx0 = b.x + b.w * 0.24f, bw0 = b.w * 0.52f;
            float by0 = b.y + b.h * 0.34f, bh0 = b.h * 0.44f;
            r.uiRect(bx0, by0, bw0, bh0, 0.24f, 0.22f, 0.18f, 1.0f);
            r.uiRect(bx0 + 1.5f * u, by0 + 1.5f * u, bw0 - 3 * u, bh0 * 0.42f, 0.40f, 0.35f, 0.26f, 1.0f);
            r.uiRect(bx0 + bw0 * 0.34f, by0 + bh0 * 0.52f, bw0 * 0.32f, 3.2f * u, 0.52f, 0.50f, 0.42f, 1.0f);
            r.uiRect(bx0 + bw0 * 0.10f, by0 - b.h * 0.12f, 3.0f * u, b.h * 0.20f, 0.34f, 0.31f, 0.24f, 1.0f);
            r.uiRect(bx0 + bw0 * 0.84f, by0 - b.h * 0.12f, 3.0f * u, b.h * 0.20f, 0.34f, 0.31f, 0.24f, 1.0f);
        } else if (b.id == BTN_LANG) {
            mcButton(r, b.x, b.y, b.w, b.h, u, false, b.label, 1.9f * u);
        } else {
            bool small = (b.id == BTN_LAY_SAVE || b.id == BTN_LAY_RESET || b.id == BTN_LAY_DONE);
            mcButton(r, b.x, b.y, b.w, b.h, u, hot, b.label, (small ? 1.85f : 2.4f) * u);
        }
    }

    // ------------- messages
    if (o2 < 30 && !dead) {
        float a = 0.55f + 0.45f * sinf(o2WarnT_ * 6.0f);
        textCenterS(r, cx, cy - 96 * u, 2.6f * u, T(lang, S_LOW_O2), 0.95f, 0.45f, 0.38f, a, u);
    }
    if (toastT > 0 && toastId >= 0) {
        // minecraft action bar: a small centred line just above the hotbar strip
        float a = clampf(toastT, 0, 1);
        std::string t = T(lang, toastId);
        float px = 2.0f * u;
        float tw = r.uiTextWidth(px, t.c_str());
        float ty = h_ - 156 * u;
        r.uiRect(cx - tw * 0.5f - 12 * u, ty - 5 * u, tw + 24 * u, 30 * u, 0.05f, 0.05f, 0.06f, 0.42f * a);
        textCenterS(r, cx, ty, px, t, 0.95f, 0.97f, 0.98f, a, u);
    }
    if (hurtT_ > 0) {
        r.uiRect(0, 0, (float)w_, (float)h_, 0.7f, 0.08f, 0.10f, 0.16f * (hurtT_ / 0.35f));
    }
    if (dead) {
        r.uiRect(0, 0, (float)w_, (float)h_, 0.05f, 0.02f, 0.03f, 0.68f);
        textCenterS(r, cx, cy - 44 * u, 4.6f * u, T(lang, S_DEAD), 0.92f, 0.36f, 0.34f, 0.98f, u);
        textCenterS(r, cx, cy + 24 * u, 2.2f * u, T(lang, S_RESPAWN), 0.88f, 0.90f, 0.92f, 0.90f, u);
    }

    if (craftOpen_) drawCraft(r);
    else if (chestOpen_) drawChest(r);
    else if (invOpen_) drawInventory(r);
    if (layoutEdit_) drawLayoutTicks(r);
    if (settingsOpen_) {
        r.uiRect(0, 0, (float)w_, (float)h_, 0.0f, 0.0f, 0.0f, 0.45f);
        mcPanel(r, setPx_, setPy_, setPw_, setPh_, u);
        drawSettingsBody(r, u);
    }
    r.uiEnd();
}

// ---------------------------------------------------------------- splash / pack / layout editor
void Game::drawSplash(Renderer& r) {
    float u = h_ / 720.0f;
    float cx = w_ * 0.5f, cy = h_ * 0.5f;
    float t = splashT_;
    float a = 1.0f;
    if (t < 1.50f) a = t / 1.50f;                       // slow fade in
    else if (t > 2.90f) a = clampf((4.0f - t) / 1.05f, 0, 1);   // slow fade out
    a = a * a * (3.0f - 2.0f * a);                      // smoothstep

    r.uiBegin(w_, h_);
    r.uiRect(0, 0, (float)w_, (float)h_, 0.015f, 0.022f, 0.035f, 1.0f);

    // emblem: two thin orbit rings, a small ringed planet and a star, all drawn from rects/arcs
    float lift = (1.0f - a) * 10 * u;
    float orbit = 118 * u * (0.90f + 0.10f * a);
    r.uiRing(cx, cy - 62 * u + lift, orbit, 2.2f * u, 0.62f, 0.70f, 0.84f, 0.55f * a, 56);
    r.uiArc(cx, cy - 62 * u + lift, orbit * 0.72f, 2.0f * u, 0.35f, 2.35f, 0.80f, 0.86f, 0.96f, 0.75f * a, 40);
    r.uiCircle(cx, cy - 62 * u + lift, 22 * u, 0.52f, 0.60f, 0.74f, 0.85f * a, 28);
    r.uiRing(cx, cy - 62 * u + lift, 34 * u, 1.8f * u, 0.86f, 0.90f, 0.98f, 0.45f * a, 40);
    r.uiRect(cx - 3 * u, cy - 62 * u + lift - orbit - 4 * u, 6 * u, 6 * u, 0.95f, 0.96f, 1.0f, a);

    textCenterS(r, cx, cy + 78 * u, 7.0f * u, T(lang, S_TITLE), 0.97f, 0.98f, 1.0f, a, u);
    textCenterS(r, cx, cy + 152 * u, 2.0f * u, "S T A R I S L E   C O.", 0.66f, 0.74f, 0.86f, a, u);

    if (t > 2.30f) {
        float blink = 0.55f + 0.45f * sinf((t - 2.30f) * 5.0f);
        textCenterS(r, cx, h_ - 64 * u, 1.9f * u, T(lang, S_TAP_START), 0.80f, 0.84f, 0.90f, a * blink, u);
    }
    r.uiEnd();
}

void Game::drawInventory(Renderer& r) {
    float u = h_ / 720.0f;
    float cx = w_ * 0.5f;
    r.uiRect(0, 0, (float)w_, (float)h_, 0.0f, 0.0f, 0.0f, 0.52f);

    mcPanel(r, invPx_, invPy_, invPw_, invPh_, u);
    textCenterS(r, cx, invPy_ + 20 * u, 3.0f * u, T(lang, S_BAG), 0.95f, 0.96f, 0.97f, 1.0f, u);
    r.uiRect(invPx_ + 24 * u, invPy_ + 62 * u, invPw_ - 48 * u, 2.0f * u, 0.42f, 0.43f, 0.45f, 1.0f);
    textCenterS(r, cx, invPy_ + 74 * u, 1.5f * u, T(lang, S_INV_HINT), 0.86f, 0.86f, 0.84f, 0.95f, u);

    // pack grid
    for (const Btn& b : btns_) {
        if (b.id < BTN_INV_BASE || b.id >= BTN_BAGHOT_BASE) continue;
        int idx = b.id - BTN_INV_BASE;
        if (idx < 0 || idx >= 15) continue;
        uint8_t blk = (uint8_t)(idx + 1);
        if (blk >= B_COUNT) { mcSlot(r, b.x, b.y, b.w, u, false); continue; }
        bool lifted = (bagDragPtr_ >= 0 && bagDragFrom_ < 0 && bagDragBlk_ == blk);
        mcSlot(r, b.x, b.y, b.w, u, false);
        if (!lifted) itemCell(r, b.x, b.y, b.w, u, blk, inv[blk]);
    }

    // hotbar row inside the sheet: drag a stack here to bind it to that slot
    textCenterS(r, cx, invHotY_ - 22 * u, 1.4f * u, T(lang, S_HOTBAR), 0.78f, 0.80f, 0.82f, 1.0f, u);
    for (const Btn& b : btns_) {
        if (b.id < BTN_BAGHOT_BASE || b.id >= BTN_BAGHOT_BASE + 9) continue;
        int slot = b.id - BTN_BAGHOT_BASE;
        bool lifted = (bagDragPtr_ >= 0 && bagDragFrom_ == slot);
        mcSlot(r, b.x, b.y, b.w, u, slot == sel && !lifted);
        uint8_t blk = hotbar_[slot];
        // the hotbar row shows what the slot will place; the pile itself (and its count) lives in the pack
        if (blk < B_COUNT && !lifted) itemCell(r, b.x, b.y, b.w, u, blk, inv[blk] > 0 ? 1 : 0);
    }

    for (const Btn& b : btns_)
        if (b.id == BTN_INV_CLOSE) mcButton(r, b.x, b.y, b.w, b.h, u, false, b.label, 2.2f * u);

    // the carried stack rides on the finger, slightly above it so the fingertip never hides it
    if (bagDragPtr_ >= 0 && bagDragBlk_ < B_COUNT) {
        float s2 = 56 * u;
        float dx = bagDragX_ - s2 * 0.5f, dy = bagDragY_ - s2 - 12 * u;
        r.uiRect(dx + 2 * u, dy + 2 * u, s2, s2, 0.0f, 0.0f, 0.0f, 0.35f);
        itemCell(r, dx, dy, s2, u, bagDragBlk_, 1);
    }
}

void Game::openChestAt(int x, int y, int z) {
    chestIdx_ = -1;
    for (int i = 0; i < (int)chests_.size(); ++i)
        if (chests_[i].x == x && chests_[i].y == y && chests_[i].z == z) { chestIdx_ = i; break; }
    if (chestIdx_ < 0) {
        ChestBox c; c.x = x; c.y = y; c.z = z;
        chests_.push_back(c);
        chestIdx_ = (int)chests_.size() - 1;
    }
    invOpen_ = false;
    chestOpen_ = true;
    layout();
}

void Game::drawChest(Renderer& r) {
    float u = h_ / 720.0f;
    r.uiRect(0, 0, (float)w_, (float)h_, 0.0f, 0.0f, 0.0f, 0.54f);
    mcPanel(r, chestPx_, chestPy_, chestPw_, chestPh_, u);
    mcPanel(r, bagPx_, chestPy_, chestPw_, chestPh_, u);
    textCenterS(r, chestPx_ + chestPw_ * 0.5f, chestPy_ + 24 * u, 2.8f * u, T(lang, S_B_CHEST), 0.95f, 0.96f, 0.97f, 1.0f, u);
    textCenterS(r, bagPx_ + chestPw_ * 0.5f, chestPy_ + 24 * u, 2.8f * u, T(lang, S_BAG), 0.95f, 0.96f, 0.97f, 1.0f, u);
    r.uiRect(chestPx_ + 24 * u, chestPy_ + 66 * u, chestPw_ - 48 * u, 2.0f * u, 0.36f, 0.37f, 0.39f, 1.0f);
    r.uiRect(bagPx_ + 24 * u, chestPy_ + 66 * u, chestPw_ - 48 * u, 2.0f * u, 0.36f, 0.37f, 0.39f, 1.0f);
    textCenterS(r, chestPx_ + chestPw_ * 0.5f, chestPy_ + chestPh_ - 110 * u, 1.5f * u, T(lang, S_CHEST_HINT), 0.86f, 0.86f, 0.84f, 0.95f, u);

    int nChest = (chestIdx_ >= 0 && chestIdx_ < (int)chests_.size()) ? chestIdx_ : -1;
    for (const Btn& b : btns_) {
        if (b.id == BTN_CHEST_CLOSE) continue;
        bool isChest = (b.id >= BTN_CHEST_BASE);
        int idx = b.id - (isChest ? BTN_CHEST_BASE : BTN_INV_BASE);
        if (!isChest && b.id < BTN_INV_BASE) continue;
        if (idx < 0 || idx >= 15) continue;
        uint8_t blk = (uint8_t)(idx + 1);
        if (blk >= B_COUNT) { mcSlot(r, b.x, b.y, b.w, u, false); continue; }
        bool inSlot = (!isChest && hotbar_[sel] == blk);
        mcSlot(r, b.x, b.y, b.w, u, inSlot);
        int cnt = isChest ? (nChest >= 0 ? chests_[nChest].cnt[blk] : 0) : inv[blk];
        itemCell(r, b.x, b.y, b.w, u, blk, cnt);
    }
    for (const Btn& b : btns_)
        if (b.id == BTN_CHEST_CLOSE) mcButton(r, b.x, b.y, b.w, b.h, u, false, b.label, 2.2f * u);
}

void Game::saveChests() {
    std::string p = dir_ + "/chests.sisl";
    FILE* f = fopen(p.c_str(), "w");
    if (!f) return;
    fprintf(f, "%d\n", (int)chests_.size());
    for (const ChestBox& c : chests_) {
        fprintf(f, "%d %d %d", c.x, c.y, c.z);
        for (int i = 0; i < B_COUNT; ++i) fprintf(f, " %d", c.cnt[i]);
        fprintf(f, "\n");
    }
    fclose(f);
}

void Game::loadChests() {
    chests_.clear();
    std::string p = dir_ + "/chests.sisl";
    FILE* f = fopen(p.c_str(), "r");
    if (!f) return;
    int n = 0;
    if (fscanf(f, "%d", &n) != 1) { fclose(f); return; }
    for (int k = 0; k < n; ++k) {
        ChestBox c;
        if (fscanf(f, "%d %d %d", &c.x, &c.y, &c.z) != 3) break;
        for (int i = 0; i < B_COUNT; ++i) if (fscanf(f, "%d", &c.cnt[i]) != 1) c.cnt[i] = 0;
        chests_.push_back(c);
    }
    fclose(f);
}

void Game::drawLayoutOverlay(Renderer& r) {
    float u = h_ / 720.0f;
    float cx = w_ * 0.5f;
    // dim the world a little and put a title strip up top (buttons paint over the strip below)
    r.uiRect(0, 0, (float)w_, (float)h_, 0.0f, 0.0f, 0.0f, 0.10f);
    r.uiRect(0, 0, (float)w_, 76 * u, 0.06f, 0.06f, 0.07f, 0.72f);
    r.uiRect(0, 76 * u, (float)w_, 1.6f * u, 0.60f, 0.61f, 0.63f, 0.5f);
    textCenterS(r, cx, 20 * u, 2.4f * u, T(lang, S_LAYOUT), 0.96f, 0.97f, 0.98f, 1.0f, u);
    textCenterS(r, cx, 48 * u, 1.7f * u, T(lang, S_LAYOUT_HINT), 0.80f, 0.82f, 0.86f, 0.95f, u);
}

void Game::drawLayoutTicks(Renderer& r) {
    float u = h_ / 720.0f;
    // corner ticks around every movable control so it is obvious what can be dragged
    auto ticks = [&](float x, float y, float ww, float hh) {
        float t = 8 * u, th = 2.4f * u, col = 0.95f;
        r.uiRect(x, y, t, th, col, col, col, 0.85f);
        r.uiRect(x, y, th, t, col, col, col, 0.85f);
        r.uiRect(x + ww - t, y, t, th, col, col, col, 0.85f);
        r.uiRect(x + ww - th, y, th, t, col, col, col, 0.85f);
        r.uiRect(x, y + hh - th, t, th, col, col, col, 0.85f);
        r.uiRect(x, y + hh - t, th, t, col, col, col, 0.85f);
        r.uiRect(x + ww - t, y + hh - th, t, th, col, col, col, 0.85f);
        r.uiRect(x + ww - th, y + hh - t, th, t, col, col, col, 0.85f);
    };
    for (const Btn& b : btns_) {
        if (b.id == BTN_JUMP || b.id == BTN_MINE || b.id == BTN_PLACE || b.id == BTN_BAG) ticks(b.x, b.y, b.w, b.h);
    }
    r.uiRing(joyOX_, joyOY_, joyR_, 2.6f * u, 0.95f, 0.95f, 0.95f, 0.55f, 48);
    r.uiRing(joyOX_, joyOY_, joyR_ * 0.52f, 2.2f * u, 0.95f, 0.95f, 0.95f, 0.45f, 32);
}

// ---------------------------------------------------------------- world transitions
void Game::saveWorld() {
    std::string p = dir_ + "/world.sisl";
    if (world.save(p.c_str())) { hasSave_ = true; sayId(S_SAVED); }
    else sayId(S_SAVE_FAIL);
}

void Game::loadWorld() {
    std::string p = dir_ + "/world.sisl";
    if (world.load(p.c_str())) { world.markAllDirty(); hasSave_ = true; }
}

void Game::startGame(bool load) {
    if (load) {
        if (hasSave_) { world.load((dir_ + "/world.sisl").c_str()); world.markAllDirty(); sayId(S_LOADED); }
        else { world.generate(20261127u); world.markAllDirty(); sayId(S_NEW_ISLAND); }
    } else {
        world.generate((uint32_t)(clockT_ * 1000.0f) + 4711u);
        world.markAllDirty();
        for (int i = 0; i < B_COUNT; ++i) inv[i] = 0;
        inv[B_REGOLITH] = 32;
        inv[B_METAL] = 16;
        inv[B_LAMP] = 4;
        inv[B_O2GEN] = 1;
        sayId(S_NEW_ISLAND);
    }
    spawn();
    parts_.clear();
    savesOpen_ = false;
    settingsOpen_ = false;
    screen_ = SC_PLAY;
    layout();
}

// ---------------------------------------------------------------- 0.3.7 crafting
bool Game::canCraft(int idx) const {
    if (idx < 0 || idx >= kRecipeCount) return false;
    const CraftRec& rc = kRecipes[idx];
    for (int i = 0; i < rc.inN; ++i) {
        uint8_t b = rc.in[i].b;
        if (b == 0 || b >= B_COUNT) continue;
        if (inv[b] < rc.in[i].n) return false;
    }
    return true;
}

void Game::makeCraft(int idx) {
    if (idx < 0 || idx >= kRecipeCount) return;
    const CraftRec& rc = kRecipes[idx];
    if (!canCraft(idx)) { sayId(S_NO_MATS); audio_.click(); return; }
    for (int i = 0; i < rc.inN; ++i) {
        uint8_t b = rc.in[i].b;
        if (b == 0 || b >= B_COUNT) continue;
        inv[b] = (uint8_t)(inv[b] - rc.in[i].n);
    }
    inv[rc.out] = (uint8_t)std::min(255, (int)inv[rc.out] + (int)rc.outN);
    audio_.place();
    sayId(S_CRAFT_OK);
}

void Game::openTableAt(int x, int y, int z) {
    (void)x; (void)y; (void)z;      // recipes are carried by the player, any table works
    craftOpen_ = true; chestOpen_ = false; invOpen_ = false; settingsOpen_ = false;
    craftSel_ = 0;
    layout();
}

void Game::drawCraft(Renderer& r) {
    float u = h_ / 720.0f;
    r.uiRect(0, 0, (float)w_, (float)h_, 0.0f, 0.0f, 0.0f, 0.54f);
    mcPanel(r, craftPx_, craftPy_, craftPw_, craftPh_, u);
    textCenterS(r, craftPx_ + craftPw_ * 0.5f, craftPy_ + 20 * u, 2.8f * u, T(lang, S_CRAFT), 0.95f, 0.96f, 0.97f, 1.0f, u);
    r.uiRect(craftPx_ + 20 * u, craftPy_ + 62 * u, craftPw_ - 40 * u, 2.0f * u, 0.36f, 0.37f, 0.39f, 1.0f);
    textCenterS(r, craftPx_ + craftPw_ * 0.5f, craftPy_ + 72 * u, 1.5f * u, T(lang, S_CRAFT_HINT), 0.86f, 0.86f, 0.84f, 0.95f, u);

    // ---- recipe rows on the left
    for (int i = 0; i < kRecipeCount; ++i) {
        float bx = craftPx_ + 22 * u, by = craftPy_ + 96 * u + i * 60 * u, bw = 330 * u, bh = 52 * u;
        bool on = (i == craftSel_);
        bool ok = canCraft(i);
        r.uiRect(bx, by, bw, bh, on ? 0.30f : 0.20f, on ? 0.31f : 0.21f, on ? 0.33f : 0.22f, 0.98f);
        r.uiRect(bx, by, bw, 2.0f * u, on ? 0.90f : 0.32f, on ? 0.91f : 0.33f, on ? 0.92f : 0.35f, 1.0f);
        itemCell(r, bx + 6 * u, by + 6 * u, 40 * u, u, kRecipes[i].out, 1);
        std::string nm = T(lang, blockStrId(kRecipes[i].out));
        r.uiTextAuto(bx + 54 * u, by + 8 * u, 1.9f * u, nm, ok ? 1.0f : 0.66f, ok ? 1.0f : 0.66f, ok ? 1.0f : 0.68f, 1.0f);
        char outn[16]; snprintf(outn, sizeof(outn), "x%d", (int)kRecipes[i].outN);
        r.uiTextAuto(bx + 54 * u, by + 31 * u, 1.3f * u, outn, 0.62f, 0.63f, 0.65f, 1.0f);
        // ingredient chips on the right: small cube + xN, red when short
        float ix = bx + bw - 22 * u, iy = by + 16 * u;   // right-aligned, drawn right to left
        for (int k = kRecipes[i].inN - 1; k >= 0; --k) {
            uint8_t b = kRecipes[i].in[k].b;
            if (b == 0 || b >= B_COUNT) continue;
            char buf[12]; snprintf(buf, sizeof(buf), "x%d", (int)kRecipes[i].in[k].n);
            float tw2 = r.uiTextAutoWidth(1.3f * u, buf);
            ix -= tw2;
            bool have = inv[b] >= kRecipes[i].in[k].n;
            r.uiTextAuto(ix, iy + 3 * u, 1.3f * u, buf, have ? 0.80f : 0.88f, have ? 0.82f : 0.40f, have ? 0.84f : 0.34f, 1.0f);
            ix -= 20 * u;
            itemCell(r, ix, iy, 20 * u, u, b, 1);
            ix -= 12 * u;
        }
    }

    // ---- selected recipe detail on the right
    if (craftSel_ >= 0 && craftSel_ < kRecipeCount) {
        const CraftRec& rc = kRecipes[craftSel_];
        float dx = craftPx_ + 388 * u;
        mcSlot(r, dx, craftPy_ + 96 * u, 92 * u, u, false);
        itemCell(r, dx, craftPy_ + 96 * u, 92 * u, u, rc.out, 1);
        std::string nm = T(lang, blockStrId(rc.out));
        textCenterS(r, dx + 46 * u, craftPy_ + 96 * u + 92 * u + 12 * u, 2.1f * u, nm, 1.0f, 1.0f, 1.0f, 1.0f, u);
        char cnt[32]; snprintf(cnt, sizeof(cnt), "x%d", (int)rc.outN);
        textCenterS(r, dx + 46 * u, craftPy_ + 96 * u + 92 * u + 40 * u, 1.4f * u, cnt, 0.78f, 0.80f, 0.82f, 1.0f, u);

        float ly = craftPy_ + 268 * u;
        r.uiTextAuto(dx, ly, 1.5f * u, T(lang, S_NEED), 0.80f, 0.81f, 0.83f, 1.0f);
        ly += 22 * u;
        for (int k = 0; k < rc.inN; ++k) {
            uint8_t b = rc.in[k].b;
            if (b == 0 || b >= B_COUNT) continue;
            itemCell(r, dx, ly, 26 * u, u, b, 1);
            std::string inm = T(lang, blockStrId(b));
            r.uiTextAuto(dx + 32 * u, ly + 2 * u, 1.5f * u, inm, 0.88f, 0.89f, 0.90f, 1.0f);
            char buf[48];
            snprintf(buf, sizeof(buf), "%d/%d", (int)inv[b], (int)rc.in[k].n);
            bool have = inv[b] >= rc.in[k].n;
            r.uiTextAuto(dx + 168 * u, ly + 2 * u, 1.5f * u, buf, have ? 0.80f : 0.92f, have ? 0.88f : 0.38f, have ? 0.62f : 0.32f, 1.0f);
            ly += 30 * u;
        }
    }

    for (const Btn& b : btns_)
        if (b.id == BTN_CRAFT_MAKE) {
            bool on = canCraft(craftSel_);
            mcButton(r, b.x, b.y, b.w, b.h, u, false, b.label, 2.2f * u);
            if (!on) r.uiRect(b.x + 3 * u, b.y + 3 * u, b.w - 6 * u, b.h - 6 * u, 0.0f, 0.0f, 0.0f, 0.38f);
        } else if (b.id == BTN_CRAFT_CLOSE) {
            mcButton(r, b.x, b.y, b.w, b.h, u, false, b.label, 2.0f * u);
        }
}

// ---------------------------------------------------------------- 0.3.7 intro
void Game::drawIntro(Renderer& r) {
    r.uiBegin(w_, h_);
    float u = h_ / 720.0f;
    // one smooth full-screen dim instead of a hard band edge: the planets still read, the text pops
    r.uiRect(0, 0, (float)w_, (float)h_, 0.02f, 0.03f, 0.05f, 0.24f);
    float cy = h_ * 0.50f;

    const float t0[3] = {0.9f, 2.9f, 4.9f};
    const int sid[3] = {S_INTRO1, S_INTRO2, S_INTRO3};
    for (int i = 0; i < 3; ++i) {
        float t = introT_ - t0[i];
        float a = 0.0f;
        if (t > 0.0f) {
            a = std::min(1.0f, t / 1.1f);
            float holdEnd = 3.4f + i * 0.6f;
            if (t > holdEnd) a *= std::max(0.0f, 1.0f - (t - holdEnd) / 1.0f);
        }
        if (a <= 0.01f) continue;
        float sz = (i == 0) ? 3.0f * u : 2.2f * u;
        float yy = cy - 58 * u + i * 58 * u;
        textCenterS(r, w_ * 0.5f, yy, sz, T(lang, sid[i]), 0.97f, 0.97f, 0.95f, a, u);
    }
    // skip hint fades in after a moment
    if (introT_ > 1.6f) {
        float a = std::min(1.0f, (introT_ - 1.6f) / 1.2f) * 0.72f;
        textCenterS(r, w_ * 0.5f, h_ - 52 * u, 1.6f * u, T(lang, S_TAP_START), 0.92f, 0.92f, 0.92f, a, u);
    }
    r.uiEnd();
}
