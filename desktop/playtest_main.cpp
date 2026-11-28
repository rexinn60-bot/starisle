// playtest_main.cpp — headless gameplay test: drives the real Game with synthetic touches.
#include "game.h"
#include <stdio.h>
#include <math.h>
#include <string.h>

static InputFrame IF(int w, int h) { InputFrame f; f.width = w; f.height = h; return f; }

struct Harness {
    Game g;
    int w, h;
    std::string log;
    float t = 0;
    void frame(float dt = 1.0f / 60.0f) {
        InputFrame in = IF(w, h);
        g.update(in, dt);
        t += dt;
    }
    void touch(int id, int type, float nx, float ny) {
        InputFrame in = IF(w, h);
        in.touches.push_back({type, id, nx, ny});
        g.update(in, 1.0f / 60.0f);
    }
    void tap(float nx, float ny) { touch(1, 0, nx, ny); touch(1, 2, nx, ny); frame(); }
    void tapMove(float nx, float ny, float nx2, float ny2) {
        touch(1, 0, nx, ny); touch(1, 1, nx2, ny2); touch(1, 2, nx2, ny2); frame();
    }
};

static int countSolid(Game& g) {
    int n = 0;
    for (int x = 0; x < WSX; ++x)
        for (int z = 0; z < WSZ; ++z)
            for (int y = 0; y < WSY; ++y)
                if (g.world.solid(x, y, z)) ++n;
    return n;
}

static int gPass = 0, gFail = 0;
static void check(const char* name, bool ok, const char* detail) {
    if (ok) { ++gPass; printf("  PASS  %-28s %s\n", name, detail); }
    else { ++gFail; printf("  FAIL  %-28s %s\n", name, detail); }
    fflush(stdout);
}

int main(int argc, char** argv) {
    const char* dir = argc > 1 ? argv[1] : ".";
    Harness hs;
    hs.w = 1280; hs.h = 720;
    hs.g.init(hs.w, hs.h, dir, true);
    hs.g.freeCam = false;
    hs.g.spawn();
    hs.g.screen_ = SC_PLAY;      // the title screen is tested separately below
    hs.g.layout();
    for (int i = 0; i < 6; ++i) hs.frame();
    printf("spawn cam=(%.2f,%.2f,%.2f) ground=%d hp=%.1f o2=%.1f\n",
           hs.g.camPos.x, hs.g.camPos.y, hs.g.camPos.z, hs.g.world.solid((int)hs.g.camPos.x, (int)(hs.g.camPos.y - 0.1f), (int)hs.g.camPos.z),
           hs.g.hp, hs.g.o2);
    char buf[256];

    // 1) player stands on ground, not falling
    bool standing = fabsf(hs.g.camPos.y - hs.g.world.topAt((int)hs.g.camPos.x, (int)hs.g.camPos.z) - 1) < 2.2f;
    snprintf(buf, sizeof buf, "y=%.2f" , hs.g.camPos.y);
    check("stands on surface", standing, buf);

    // 2) the round joystick walks the player (push the stick straight up)
    V3 p0 = hs.g.camPos;
    hs.touch(2, 0, 0.10f, 0.815f);            // grab inside the disc, centre it
    hs.touch(2, 1, 0.10f, 0.68f);            // thumb up => forward, full deflection
    for (int i = 0; i < 70; ++i) hs.frame();
    hs.touch(2, 2, 0.10f, 0.68f);
    float dist = len(v3(hs.g.camPos.x - p0.x, 0, hs.g.camPos.z - p0.z));
    snprintf(buf, sizeof buf, "moved %.2f blocks", dist);
    check("move pad walks", dist > 1.0f, buf);

    // 3) look drag rotates camera
    float yaw0 = hs.g.yaw;
    hs.touch(3, 0, 0.82f, 0.40f);
    hs.touch(3, 1, 0.62f, 0.40f);   // horizontal swipe => yaw
    hs.touch(3, 2, 0.62f, 0.40f);
    snprintf(buf, sizeof buf, "yaw %.2f -> %.2f", yaw0, hs.g.yaw);
    // swiping left must rotate the camera left (drag direction == view direction)
    check("look drags the right way", (hs.g.yaw - yaw0) < -0.2f, buf);

    // 4) hotbar tap selects a slot
    int slotWant = 4;
    for (const Btn& b : hs.g.buttons()) {
        if (b.id == BTN_SLOT_BASE + slotWant) {
            hs.tap((b.x + b.w * 0.5f) / hs.w, (b.y + b.h * 0.5f) / hs.h);
            break;
        }
    }
    snprintf(buf, sizeof buf, "sel=%d inv=%d", hs.g.sel, hs.g.inv[Game::kHotbar[slotWant]]);
    check("hotbar selects slot", hs.g.sel == slotWant, buf);

    // 5) tapping the look area must NOT mine anymore (mining is button-only)
    int before = countSolid(hs.g);
    hs.g.camPos = v3(31.0f, (float)hs.g.world.topAt(31, 38) + 1.0f, 38.0f);
    hs.g.setLook(0.0f, -0.55f);   // look down at the ground ahead
    for (int i = 0; i < 4; ++i) hs.frame();
    hs.touch(4, 0, 0.80f, 0.50f);
    for (int i = 0; i < 60; ++i) hs.frame();
    hs.touch(4, 2, 0.80f, 0.50f);
    int after = countSolid(hs.g);
    snprintf(buf, sizeof buf, "solid %d -> %d", before, after);
    check("screen tap does not mine", after == before, buf);

    // 6) PLACE button puts the selected block back
    hs.g.camPos = v3(31.0f, (float)hs.g.world.topAt(31, 42) + 1.0f, 42.0f);
    hs.g.setLook(0.0f, -0.42f);
    for (int i = 0; i < 4; ++i) hs.frame();
    int beforePlace = countSolid(hs.g);
    for (const Btn& b : hs.g.buttons()) {
        if (b.id == BTN_PLACE) {
            hs.tap((b.x + b.w * 0.5f) / hs.w, (b.y + b.h * 0.5f) / hs.h);
            break;
        }
    }
    int afterPlace = countSolid(hs.g);
    snprintf(buf, sizeof buf, "solid %d -> %d", beforePlace, afterPlace);
    check("place button builds block", afterPlace > beforePlace, buf);

    // 7) oxygen drains when far from the camp generator
    hs.g.o2 = 100;
    int t8 = hs.g.world.topAt(44, 34);
    hs.g.camPos = v3(44.0f, (float)t8 + 1.2f, 34.0f);
    printf("  [dbg] teleport to top=%d at (44,34)\n", t8);
    for (int i = 0; i < 600; ++i) {
        hs.frame();   // 10 s
        if (i % 100 == 0) printf("  [dbg] f%3d o2=%.2f cam=(%.1f,%.1f,%.1f)\n", i, hs.g.o2, hs.g.camPos.x, hs.g.camPos.y, hs.g.camPos.z);
    }
    snprintf(buf, sizeof buf, "o2=%.1f hp=%.1f", hs.g.o2, hs.g.hp);
    check("oxygen economy runs", hs.g.o2 < 100.0f && hs.g.hp > 0.0f, buf);

    // 7b) MINE button breaks the aimed block without touching the look stick
    int beforeBtn = countSolid(hs.g);
    hs.g.camPos = v3(31.0f, (float)hs.g.world.topAt(31, 38) + 1.0f, 38.0f);
    hs.g.setLook(0.0f, -0.55f);
    for (int i = 0; i < 3; ++i) hs.frame();
    {
        const Btn* mb = nullptr;
        for (const Btn& b : hs.g.buttons()) if (b.id == BTN_MINE) mb = &b;
        if (mb) {
            hs.touch(7, 0, (mb->x + mb->w * 0.5f) / hs.w, (mb->y + mb->h * 0.5f) / hs.h);
            for (int i = 0; i < 120; ++i) hs.frame();
            hs.touch(7, 2, 0.5f, 0.5f);
        }
    }
    int afterBtn = countSolid(hs.g);
    snprintf(buf, sizeof buf, "solid %d -> %d", beforeBtn, afterBtn);
    check("MINE button breaks block", afterBtn < beforeBtn, buf);

    // 7b2) MINE must not be a long grind: one aimed block inside ~0.8 s
    int beforeFast = countSolid(hs.g);
    hs.g.camPos = v3(33.0f, (float)hs.g.world.topAt(33, 38) + 1.0f, 38.0f);
    hs.g.setLook(0.0f, -0.62f);
    for (int i = 0; i < 3; ++i) hs.frame();
    int framesToBreak = -1;
    {
        const Btn* mb = nullptr;
        for (const Btn& b : hs.g.buttons()) if (b.id == BTN_MINE) mb = &b;
        if (mb) {
            hs.touch(9, 0, (mb->x + mb->w * 0.5f) / hs.w, (mb->y + mb->h * 0.5f) / hs.h);
            for (int i = 0; i < 90; ++i) {
                hs.frame();
                if (countSolid(hs.g) < beforeFast) { framesToBreak = i; break; }
            }
            hs.touch(9, 2, 0.5f, 0.5f);
        }
    }
    snprintf(buf, sizeof buf, "broke in %d frames (%.2fs)", framesToBreak, framesToBreak / 60.0f);
    check("mine speed is snappy", framesToBreak >= 0 && framesToBreak < 60, buf);

    // 7b3) one finger holds MINE, a second finger drags the camera: both work at once
    {
        int b0 = countSolid(hs.g);
        hs.g.camPos = v3(35.0f, (float)hs.g.world.topAt(35, 38) + 1.0f, 38.0f);
        hs.g.setLook(0.0f, -0.60f);
        for (int i = 0; i < 3; ++i) hs.frame();
        const Btn* mb = nullptr;
        for (const Btn& b : hs.g.buttons()) if (b.id == BTN_MINE) mb = &b;
        float yaw0b = hs.g.yaw;
        if (mb) {
            hs.touch(11, 0, (mb->x + mb->w * 0.5f) / hs.w, (mb->y + mb->h * 0.5f) / hs.h);
            hs.touch(12, 0, 0.70f, 0.35f);
            for (int k = 0; k < 8; ++k) hs.touch(12, 1, 0.70f - 0.02f * (k + 1), 0.35f);
            for (int i = 0; i < 40; ++i) hs.frame();
            hs.touch(12, 2, 0.54f, 0.35f);
            hs.touch(11, 2, 0.5f, 0.5f);
        }
        snprintf(buf, sizeof buf, "yaw %.2f -> %.2f, solid %d -> %d", yaw0b, hs.g.yaw, b0, countSolid(hs.g));
        check("hold MINE + drag camera", (hs.g.yaw - yaw0b) < -0.1f && countSolid(hs.g) < b0, buf);
    }

    // 7b4) the sky keeps turning, so the scene never looks frozen
    {
        float spin0 = hs.g.skySpin;
        for (int i = 0; i < 120; ++i) hs.frame();
        snprintf(buf, sizeof buf, "spin %.3f -> %.3f", spin0, hs.g.skySpin);
        check("space keeps rotating", hs.g.skySpin - spin0 > 0.012f, buf);
    }

    // 7c) language switch lives on the title screen now (no EN button in game any more)
    {
        int lang0 = hs.g.lang;
        bool inGameEn = false;
        for (const Btn& b : hs.g.buttons()) if (b.id == BTN_LANG) inGameEn = true;
        hs.g.screen_ = SC_MENU;
        hs.g.savesOpen_ = false;
        hs.g.settingsOpen_ = false;
        hs.g.layout();
        const Btn* lb = nullptr;
        for (const Btn& b : hs.g.buttons()) if (b.id == BTN_LANG) lb = &b;
        if (lb) hs.tap((lb->x + lb->w * 0.5f) / hs.w, (lb->y + lb->h * 0.5f) / hs.h);
        snprintf(buf, sizeof buf, "title-only EN button: inGame=%d, lang %d -> %d", (int)inGameEn, lang0, hs.g.lang);
        check("language toggle only on the title screen", !inGameEn && hs.g.lang != lang0, buf);
        hs.g.screen_ = SC_PLAY;
        hs.g.layout();
    }

    // 8) low gravity jump lifts the player off the ground
    V3 j0 = hs.g.camPos;
    float yPeak = j0.y;
    for (const Btn& b : hs.g.buttons()) {
        if (b.id == BTN_JUMP) {
            hs.touch(5, 0, (b.x + b.w * 0.5f) / hs.w, (b.y + b.h * 0.5f) / hs.h);
            break;
        }
    }
    for (int i = 0; i < 40; ++i) { hs.frame(); if (hs.g.camPos.y > yPeak) yPeak = hs.g.camPos.y; }
    snprintf(buf, sizeof buf, "rise %.2f blocks", yPeak - j0.y);
    check("low-gravity jump", yPeak - j0.y > 0.9f, buf);
    hs.touch(5, 2, 0.5f, 0.5f);

    // 8b) a knee-high ledge is stepped over automatically (no jump button needed)
    {
        // build a clean platform high above the island so the test is deterministic
        for (int x = 18; x <= 23; ++x) for (int z = 15; z <= 21; ++z) {
            hs.g.world.set(x, 39, z, B_ROCK);
            hs.g.world.markDirtyAround(x, 39, z);
        }
        hs.g.camPos = v3(20.5f, 40.0f, 20.5f);
        hs.g.setLook(0.0f, 0.0f);            // forward = -Z
        for (int i = 0; i < 4; ++i) hs.frame();
        hs.g.world.set(20, 40, 19, B_ROCK);  // one block right in the walk path
        hs.g.world.markDirtyAround(20, 40, 19);
        float y0b = hs.g.camPos.y;
        hs.touch(6, 0, 0.10f, 0.815f);
        hs.touch(6, 1, 0.10f, 0.68f);
        float yPeak2 = y0b;
        for (int i = 0; i < 40; ++i) {
            hs.frame();
            if (hs.g.camPos.y > yPeak2) yPeak2 = hs.g.camPos.y;
        }
        hs.touch(6, 2, 0.10f, 0.68f);
        snprintf(buf, sizeof buf, "step %.2f (y %.2f -> %.2f at z=%.2f)", yPeak2 - y0b, y0b, yPeak2, hs.g.camPos.z);
        check("auto step-up one block", yPeak2 - y0b > 0.85f && hs.g.camPos.z < 19.6f, buf);
    }

    // 9) the island persists on its own (no editor, no manual save UI)
    char savePath[512];
    snprintf(savePath, sizeof savePath, "%s/world.sisl", dir);
    {
        int sigBefore = countSolid(hs.g);
        hs.g.world.save(savePath);
        World w2;
        bool ok = w2.load(savePath);
        int sigLoaded = 0;
        for (int x = 0; x < WSX; ++x) for (int z = 0; z < WSZ; ++z) for (int y = 0; y < WSY; ++y) if (w2.solid(x, y, z)) ++sigLoaded;
        snprintf(buf, sizeof buf, "load=%d solid %d -> %d", (int)ok, sigBefore, sigLoaded);
        check("world round-trip", ok && abs(sigLoaded - sigBefore) < 400, buf);
    }

    // 10) autosave ticks over time without any UI
    {
        hs.g.hp = 100;
        for (int i = 0; i < 60 * 16; ++i) hs.frame();
        FILE* f = fopen(savePath, "r");
        snprintf(buf, sizeof buf, "savefile %s", f ? "written" : "missing");
        check("autosave writes the world", f != nullptr, buf);
        if (f) fclose(f);
    }

    // 11) death + respawn loop
    hs.g.hp = 0;
    hs.frame();
    hs.tap(0.5f, 0.5f);
    snprintf(buf, sizeof buf, "hp=%.0f dead=%d", hs.g.hp, (int)hs.g.dead);
    check("respawn after death", !hs.g.dead && hs.g.hp > 0.0f, buf);

    // 12) camera sensitivity slider
    {
        const Btn* sb = nullptr;
        for (const Btn& b : hs.g.buttons()) if (b.id == BTN_SET) sb = &b;
        float sx = (sb->x + sb->w * 0.5f) / hs.w, sy = (sb->y + sb->h * 0.5f) / hs.h;
        hs.tap(sx, sy);
        float maxV = 0, minV = 9;
        float ty = hs.g.setTrackY_ / hs.h;
        hs.touch(20, 0, (hs.g.setTrackX_ + hs.g.setTrackW_ * 0.98f) / hs.w, ty);
        maxV = hs.g.sens_;
        hs.touch(20, 1, (hs.g.setTrackX_ - 0.10f * hs.g.setTrackW_) / hs.w, ty);
        minV = hs.g.sens_;
        hs.touch(20, 2, (hs.g.setTrackX_ - 0.10f * hs.g.setTrackW_) / hs.w, ty);
        hs.g.sens_ = 1.0f;
        snprintf(buf, sizeof buf, "sens %.2f .. %.2f", minV, maxV);
        check("sensitivity slider", maxV > 1.9f && minV < 0.5f, buf);
        hs.g.settingsOpen_ = false;
    }

    // 12b) the footstep fader is wired up like the other three
    {
        hs.g.settingsOpen_ = true;
        hs.g.layout();
        float ty = (hs.g.setTrackY_ + 3 * hs.g.setTrackGap_) / hs.h;
        float before = hs.g.volStep_;
        hs.touch(21, 0, (hs.g.setTrackX_ + hs.g.setTrackW_ * 0.10f) / hs.w, ty);
        float lowV = hs.g.volStep_;
        hs.touch(21, 1, (hs.g.setTrackX_ + hs.g.setTrackW_ * 0.90f) / hs.w, ty);
        float highV = hs.g.volStep_;
        hs.touch(21, 2, (hs.g.setTrackX_ + hs.g.setTrackW_ * 0.30f) / hs.w, ty);
        hs.g.volStep_ = before;
        hs.g.settingsOpen_ = false;
        snprintf(buf, sizeof buf, "step %.2f -> %.2f -> %.2f", lowV, highV, before);
        check("footstep fader drags", lowV < 0.22f && highV > 0.80f, buf);
    }

    // 12c) the pack is a 4 x 3 grid now
    {
        hs.g.invOpen_ = true;
        hs.g.screen_ = SC_PLAY;
        hs.g.layout();
        int cells = 0;
        for (const Btn& b : hs.g.buttons()) if (b.id >= BTN_INV_BASE && b.id < BTN_INV_BASE + 64) ++cells;
        snprintf(buf, sizeof buf, "cells=%d blocks=%d", cells, B_COUNT - 1);
        check("pack shows fifteen slots", cells == 15, buf);
        hs.g.invOpen_ = false;
        hs.g.layout();
    }

    // 12b) a chest holds things: place -> open -> deposit -> withdraw
    {
        auto tapBtn = [&](int id) {
            for (const Btn& b : hs.g.buttons())
                if (b.id == id) hs.tap((b.x + b.w * 0.5f) / hs.w, (b.y + b.h * 0.5f) / hs.h);
        };
        hs.g.screen_ = SC_PLAY;
        hs.g.inv[B_CHEST] = 2;
        hs.g.inv[B_REGOLITH] = 5;
        int cx = (int)hs.g.camPos.x, cz = (int)hs.g.camPos.z, cy = (int)hs.g.camPos.y + 1;
        hs.g.world.set(cx, cy, cz, B_CHEST);
        hs.g.openChestAt(cx, cy, cz);
        int px = cx, py = cy, pz = cz;
        tapBtn(BTN_INV_BASE + (B_REGOLITH - 1));      // put one regolith in
        int inChest = 0, still = hs.g.inv[B_REGOLITH];
        for (const ChestBox& c : hs.g.chests_)
            if (c.x == px && c.y == py && c.z == pz) inChest = c.cnt[B_REGOLITH];
        snprintf(buf, sizeof buf, "chest=%d bag=%d", inChest, still);
        check("bag item goes into the chest", inChest == 1 && still == 4, buf);
        tapBtn(BTN_CHEST_BASE + (B_REGOLITH - 1));    // take it back out
        int back = hs.g.inv[B_REGOLITH];
        snprintf(buf, sizeof buf, "bag=%d", back);
        check("chest item comes back to the bag", back == 5, buf);
        snprintf(buf, sizeof buf, "open=%d", hs.g.chestOpen_ ? 1 : 0);
        check("chest opens together with the bag", hs.g.chestOpen_ && hs.g.screen_ == SC_PLAY, buf);
        hs.g.chestOpen_ = false; hs.g.chestIdx_ = -1; hs.g.layout();
    }

    // 13) a fast fall must not tunnel through the floor
    {
        for (int x = 18; x <= 23; ++x) for (int z = 15; z <= 21; ++z) { hs.g.world.set(x, 39, z, B_ROCK); hs.g.world.markDirtyAround(x, 39, z); }
        hs.g.camPos = v3(20.5f, 60.0f, 20.5f);
        hs.g.vy_ = -26.0f;
        hs.g.hp = 100;
        for (int i = 0; i < 90; ++i) hs.frame();
        snprintf(buf, sizeof buf, "y=%.2f", hs.g.camPos.y);
        check("no tunnelling on fast fall", hs.g.camPos.y > 39.5f, buf);
    }

    // 14) a system cancel must drop every held button
    {
        hs.g.mineHeld_ = true;
        hs.touch(30, 3, 0.5f, 0.5f);            // ACTION_CANCEL
        hs.frame();
        snprintf(buf, sizeof buf, "mineHeld=%d ptrs=%d", (int)hs.g.mineHeld_, (int)hs.g.ptrs_.size());
        check("cancel clears input", !hs.g.mineHeld_ && hs.g.ptrs_.empty(), buf);
    }

    // 15) holding MINE and dragging still works even if a pointer up went missing
    {
        const Btn* mb2 = nullptr;
        for (const Btn& b : hs.g.buttons()) if (b.id == BTN_MINE) mb2 = &b;
        hs.g.lookPtr_ = 999;                   // simulate a wedged look pointer from a lost up event
        hs.touch(31, 0, (mb2->x + mb2->w * 0.5f) / hs.w, (mb2->y + mb2->h * 0.5f) / hs.h);
        float yaw0b = hs.g.yaw;
        hs.touch(32, 0, 0.72f, 0.42f);
        for (int k = 0; k < 10; ++k) hs.touch(32, 1, 0.72f - 0.03f * (k + 1), 0.42f);
        hs.touch(32, 2, 0.42f, 0.42f);
        hs.touch(31, 2, 0.5f, 0.5f);
        snprintf(buf, sizeof buf, "yaw %.2f -> %.2f", yaw0b, hs.g.yaw);
        check("drag works with stale pointer", fabsf(hs.g.yaw - yaw0b) > 0.15f, buf);
        hs.g.lookPtr_ = -1;
    }

    // 16) standing still must not vibrate the camera
    {
        hs.g.camPos = v3(20.5f, 41.02f, 20.5f);   // on the test platform
        hs.g.joyX_ = 0; hs.g.joyY_ = 0; hs.g.walkSpd_ = 0; hs.g.vy_ = 0;
        for (int i = 0; i < 80; ++i) hs.frame();     // let it settle onto the floor first
        float lo = 1e9f, hi = -1e9f, loLift = 1e9f, hiLift = -1e9f;
        for (int i = 0; i < 120; ++i) {
            hs.frame();
            if (hs.g.camPos.y < lo) lo = hs.g.camPos.y;
            if (hs.g.camPos.y > hi) hi = hs.g.camPos.y;
            if (hs.g.stepLift_ < loLift) loLift = hs.g.stepLift_;
            if (hs.g.stepLift_ > hiLift) hiLift = hs.g.stepLift_;
        }
        snprintf(buf, sizeof buf, "y %.4f..%.4f  lift %.3f..%.3f", lo, hi, loLift, hiLift);
        check("idle camera is steady", (hi - lo) < 0.004f, buf);
    }

    // 24) brushing a one-block wall while sliding along it must not pop the player up
    {
        for (int x = 10; x < 26; ++x) for (int z = 20; z < 32; ++z) {
            for (int y = 30; y < 46; ++y) hs.g.world.set(x, y, z, B_AIR);
            hs.g.world.set(x, 30, z, B_REGOLITH);
        }
        for (int x = 14; x < 22; ++x) hs.g.world.set(x, 31, 24, B_ROCK);   // a knee-high wall
        hs.g.world.markAllDirty();
        hs.g.camPos = v3(18.5f, 31.0f, 26.0f);
        hs.g.vy_ = 0; hs.g.onGround_ = true;
        hs.g.yaw = 1.5707f;                      // face +x, wall runs alongside in z
        hs.g.joyX_ = 0; hs.g.joyY_ = 0;
        for (int i = 0; i < 20; ++i) hs.frame();
        float y0b = hs.g.camPos.y;
        // push forward + sideways: slides along the wall and used to trigger the step-up
        hs.touch(5, 0, 0.10f, 0.815f);
        hs.touch(5, 1, 0.10f + 0.06f, 0.70f);
        float hiY = y0b;
        for (int i = 0; i < 50; ++i) {
            hs.frame();
            if (hs.g.camPos.y > hiY) hiY = hs.g.camPos.y;
        }
        hs.touch(5, 2, 0.16f, 0.70f);
        snprintf(buf, sizeof buf, "y %.2f -> max %.2f", y0b, hiY);
        check("brushing a wall does not hop", (hiY - y0b) < 0.10f, buf);
    }

    // 25) breaking a block throws shards
    {
        for (int x = 10; x < 26; ++x) for (int z = 20; z < 32; ++z) {
            for (int y = 31; y < 40; ++y) hs.g.world.set(x, y, z, B_AIR);
            hs.g.world.set(x, 30, z, B_REGOLITH);
        }
        hs.g.world.set(19, 32, 26, B_ICE);
        hs.g.world.markAllDirty();
        hs.g.camPos = v3(19.5f, 31.0f, 28.6f);
        hs.g.yaw = 0.0f; hs.g.pitch = 0.0f;         // yaw 0 looks towards -z, straight at the block
        hs.g.vy_ = 0; hs.g.onGround_ = true;
        hs.g.parts_.clear();
        hs.g.mineHeld_ = true;
        for (int i = 0; i < 90 && hs.g.world.get(19, 32, 26) != B_AIR; ++i) hs.frame();
        hs.g.mineHeld_ = false;
        snprintf(buf, sizeof buf, "block gone=%d shards=%d", (int)(hs.g.world.get(19, 32, 26) == B_AIR), (int)hs.g.parts_.size());
        check("mining throws shards", hs.g.world.get(19, 32, 26) == B_AIR && hs.g.parts_.size() >= 8, buf);
    }

    // 25b) a broken block becomes a drop on the ground and is collected by walking over it
    {
        int invBefore = hs.g.inv[B_REGOLITH];
        hs.g.drops_.clear();
        for (int x = 10; x < 26; ++x) for (int z = 20; z < 32; ++z) {
            for (int y = 31; y < 40; ++y) hs.g.world.set(x, y, z, B_AIR);
            hs.g.world.set(x, 30, z, B_REGOLITH);
        }
        hs.g.world.set(19, 32, 26, B_REGOLITH);
        hs.g.world.markAllDirty();
        hs.g.camPos = v3(19.5f, 31.0f, 30.6f);       // 4 blocks away: too far to vacuum it up
        hs.g.yaw = 0.0f; hs.g.pitch = 0.0f;
        hs.g.vy_ = 0; hs.g.onGround_ = true;
        hs.g.mineHeld_ = true;
        for (int i = 0; i < 120 && hs.g.world.get(19, 32, 26) != B_AIR; ++i) hs.frame();
        hs.g.mineHeld_ = false;
        for (int i = 0; i < 80; ++i) hs.frame();
        int dropped = (int)hs.g.drops_.size();
        bool landed = dropped > 0 && hs.g.drops_[0].rest;
        int invMid = hs.g.inv[B_REGOLITH];
        snprintf(buf, sizeof buf, "drops=%d landed=%d inv %d->%d", dropped, (int)landed, invBefore, invMid);
        check("broken block drops an item", dropped == 1 && landed && invMid == invBefore, buf);

        // now walk to it: the pickup is automatic, no button
        if (dropped > 0) {
            V3 dp = hs.g.drops_[0].p;
            hs.g.camPos = v3(dp.x, dp.y - 0.85f, dp.z);
            hs.g.vy_ = 0; hs.g.onGround_ = true;
            for (int i = 0; i < 12; ++i) hs.frame();
            int invAfter = hs.g.inv[B_REGOLITH];
            snprintf(buf, sizeof buf, "inv %d->%d drops=%d", invMid, invAfter, (int)hs.g.drops_.size());
            check("walking over the drop picks it up", invAfter == invMid + 1 && hs.g.drops_.empty(), buf);
        }
    }

    // 26) title screen: three rows, continue starts the game
    {
        Harness hm2;
        hm2.w = 1280; hm2.h = 720;
        hm2.g.init(hm2.w, hm2.h, dir, true);
        hm2.g.screen_ = SC_MENU;
        hm2.g.savesOpen_ = false;
        hm2.g.layout();
        int rows = 0;
        for (const Btn& b : hm2.g.buttons()) if (b.id == BTN_CONTINUE || b.id == BTN_SAVES || b.id == BTN_MENU_SET) ++rows;
        snprintf(buf, sizeof buf, "rows=%d screen=%d", rows, (int)hm2.g.screen_);
        check("title screen has 3 rows", rows == 3 && hm2.g.screen_ == SC_MENU, buf);

        float bx = (hm2.g.buttons()[0].x + hm2.g.buttons()[0].w * 0.5f) / (float)hm2.w;
        float by = (hm2.g.buttons()[0].y + hm2.g.buttons()[0].h * 0.5f) / (float)hm2.h;
        hm2.touch(1, 0, bx, by);
        hm2.touch(1, 2, bx, by);
        snprintf(buf, sizeof buf, "screen now %d", (int)hm2.g.screen_);
        check("continue enters the world", hm2.g.screen_ == SC_PLAY, buf);
    }

    // 27) the hotbar carries nine slots and one is selected
    {
        int slots = 0;
        for (const Btn& b : hs.g.buttons()) if (b.id >= BTN_SLOT_BASE) ++slots;
        snprintf(buf, sizeof buf, "slots=%d sel=%d", slots, hs.g.sel);
        check("hotbar has nine slots", slots == 9, buf);
    }


    // 28) the boot splash owns the first four seconds, then the title screen appears
    {
        static Game gp;
        gp.init(hs.w, hs.h, dir, true);
        bool splash0 = (gp.screen_ == SC_SPLASH);
        for (int i = 0; i < 190; ++i) gp.update(InputFrame(), 1.0f / 60.0f);   // 3.1 s: still the logo
        bool stillLogo = (gp.screen_ == SC_SPLASH);
        for (int i = 0; i < 60; ++i) gp.update(InputFrame(), 1.0f / 60.0f);    // 4.1 s: the intro starts
        bool inIntro = (gp.screen_ == SC_INTRO);
        for (int i = 0; i < 540; ++i) gp.update(InputFrame(), 1.0f / 60.0f);   // +9 s: the title screen
        snprintf(buf, sizeof buf, "boot splash=%d at3s=%d intro=%d screen=%d", (int)splash0, (int)stillLogo, (int)inIntro, (int)gp.screen_);
        check("boot shows the splash, then the intro, then the title", splash0 && stillLogo && inIntro && gp.screen_ == SC_MENU, buf);
    }

    // 28b) the intro can be skipped with a tap
    {
        Harness ig; ig.w = hs.w; ig.h = hs.h; ig.g.init(ig.w, ig.h, dir, true);
        ig.g.screen_ = SC_INTRO; ig.g.introT_ = 1.0f; ig.g.layout();
        ig.tap(0.5f, 0.5f);
        ig.frame(); ig.frame();
        snprintf(buf, sizeof buf, "type=%d screen=%d", (int)ig.g.screen_, (int)ig.g.screen_);
        check("a tap skips the intro", ig.g.screen_ == SC_MENU, buf);
    }

    // 28c) crafting table: open it, check materials, consume and produce
    {
        Harness cg; cg.w = hs.w; cg.h = hs.h; cg.g.init(cg.w, cg.h, dir, true);
        cg.g.screen_ = SC_PLAY;
        cg.g.inv[B_COPPER] = 5; cg.g.inv[B_ROCK] = 4; cg.g.inv[B_TABLE] = 0;
        cg.g.openTableAt(10, 30, 10);
        bool opened = cg.g.craftOpen_;
        bool ok0 = cg.g.canCraft(0);
        cg.g.makeCraft(0);                       // 3 copper + 2 rock -> 1 table
        snprintf(buf, sizeof buf, "open=%d can=%d table=%d copper=%d rock=%d",
                 (int)opened, (int)ok0, (int)cg.g.inv[B_TABLE], (int)cg.g.inv[B_COPPER], (int)cg.g.inv[B_ROCK]);
        check("crafting consumes materials and adds the output",
              opened && ok0 && cg.g.inv[B_TABLE] == 1 && cg.g.inv[B_COPPER] == 2 && cg.g.inv[B_ROCK] == 2, buf);
        cg.g.inv[B_O2GEN] = 0; cg.g.inv[B_CRYSTAL] = 1; cg.g.inv[B_METAL] = 1; cg.g.inv[B_LAMP] = 0;
        cg.g.makeCraft(5);                       // 3 crystal + 3 metal + 1 lamp: not enough
        bool blocked = (cg.g.inv[B_O2GEN] == 0);
        cg.g.craftOpen_ = false;
        check("a recipe without materials is refused", blocked, "o2gen stayed 0");
    }

    // 28d) the pack no longer closes itself when a cell is tapped
    {
        Harness bg; bg.w = hs.w; bg.h = hs.h; bg.g.init(bg.w, bg.h, dir, true);
        bg.g.screen_ = SC_PLAY; bg.g.sel = 2; bg.g.inv[B_GLASS] = 4;
        bg.g.invOpen_ = true; bg.g.layout();
        const Btn* cell = nullptr;
        for (const Btn& b : bg.g.buttons()) if (b.id == BTN_INV_BASE + (int)B_GLASS - 1) cell = &b;
        if (cell) bg.tap((cell->x + cell->w * 0.5f) / bg.w, (cell->y + cell->h * 0.5f) / bg.h);
        snprintf(buf, sizeof buf, "open=%d slot=%d", (int)bg.g.invOpen_, (int)bg.g.hotbar_[2]);
        check("the pack stays open after picking a cell", bg.g.invOpen_ && bg.g.hotbar_[2] == B_GLASS, buf);
    }

    // 28e) dragging a stack out of the pack and dropping it on a hotbar slot binds it there
    {
        Harness dg; dg.w = hs.w; dg.h = hs.h; dg.g.init(dg.w, dg.h, dir, true);
        dg.g.screen_ = SC_PLAY; dg.g.invOpen_ = true; dg.g.sel = 0;
        dg.g.inv[B_CRYSTAL] = 7; dg.g.hotbar_[4] = 0; dg.g.layout();
        const Btn* cell = nullptr; const Btn* slot = nullptr;
        for (const Btn& b : dg.g.buttons()) {
            if (b.id == BTN_INV_BASE + (int)B_CRYSTAL - 1) cell = &b;
            if (b.id == BTN_BAGHOT_BASE + 4) slot = &b;
        }
        if (cell && slot) {
            float cx = (cell->x + cell->w * 0.5f) / dg.w, cy = (cell->y + cell->h * 0.5f) / dg.h;
            float sx = (slot->x + slot->w * 0.5f) / dg.w, sy = (slot->y + slot->h * 0.5f) / dg.h;
            dg.touch(7, 0, cx, cy);
            dg.touch(7, 1, (cx + sx) * 0.5f, (cy + sy) * 0.5f);
            dg.touch(7, 2, sx, sy);
        }
        snprintf(buf, sizeof buf, "slot4=%d sel=%d drag=%d", (int)dg.g.hotbar_[4], dg.g.sel, (int)dg.g.bagDragPtr_);
        check("drag from the pack fills the hotbar slot it is dropped on",
              dg.g.hotbar_[4] == B_CRYSTAL && dg.g.sel == 4 && dg.g.bagDragPtr_ == -1, buf);
    }

    // 28f) dragging between two hotbar slots swaps them
    {
        Harness sg; sg.w = hs.w; sg.h = hs.h; sg.g.init(sg.w, sg.h, dir, true);
        sg.g.screen_ = SC_PLAY; sg.g.invOpen_ = true;
        sg.g.hotbar_[1] = B_ICE; sg.g.hotbar_[6] = B_LAMP; sg.g.layout();
        const Btn* a = nullptr; const Btn* b2 = nullptr;
        for (const Btn& b : sg.g.buttons()) {
            if (b.id == BTN_BAGHOT_BASE + 1) a = &b;
            if (b.id == BTN_BAGHOT_BASE + 6) b2 = &b;
        }
        if (a && b2) {
            float ax = (a->x + a->w * 0.5f) / sg.w, ay = (a->y + a->h * 0.5f) / sg.h;
            float bx = (b2->x + b2->w * 0.5f) / sg.w, by = (b2->y + b2->h * 0.5f) / sg.h;
            sg.touch(9, 0, ax, ay);
            sg.touch(9, 1, bx, by);
            sg.touch(9, 2, bx, by);
        }
        snprintf(buf, sizeof buf, "slot1=%d slot6=%d", (int)sg.g.hotbar_[1], (int)sg.g.hotbar_[6]);
        check("dragging between hotbar slots swaps them",
              sg.g.hotbar_[1] == B_LAMP && sg.g.hotbar_[6] == B_ICE, buf);
    }

    // 29) the pack opens with the bag button and can refill the selected slot
    {
        hs.g.screen_ = SC_PLAY;
        hs.g.invOpen_ = false;
        hs.g.hotbar_[2] = B_ICE;
        hs.g.inv[B_GLASS] = 5;
        hs.g.layout();
        const Btn* bag = nullptr;
        for (const Btn& b : hs.g.buttons()) if (b.id == BTN_BAG) bag = &b;
        bool opened = false;
        if (bag) { hs.tap((bag->x + bag->w * 0.5f) / hs.w, (bag->y + bag->h * 0.5f) / hs.h); opened = hs.g.invOpen_; }
        hs.g.sel = 2;
        hs.g.layout();
        const Btn* cell = nullptr;
        for (const Btn& b : hs.g.buttons()) if (b.id == BTN_INV_BASE + (int)B_GLASS - 1) cell = &b;
        if (cell) hs.tap((cell->x + cell->w * 0.5f) / hs.w, (cell->y + cell->h * 0.5f) / hs.h);
        snprintf(buf, sizeof buf, "bag open=%d slot2 %d -> %d", (int)opened, (int)B_ICE, (int)hs.g.hotbar_[2]);
        check("backpack refills a hotbar slot", opened && hs.g.hotbar_[2] == B_GLASS, buf);
        hs.g.invOpen_ = false;
        hs.g.layout();
    }

    // 30) layout edit: dragging the jump button moves it and the offset is written to prefs.txt
    {
        float x0 = 0;
        const Btn* jb = nullptr;
        for (const Btn& b : hs.g.buttons()) if (b.id == BTN_JUMP) jb = &b;
        if (jb) x0 = jb->x;
        hs.g.layoutEdit_ = true;
        hs.g.layout();
        const Btn* jb2 = nullptr;
        for (const Btn& b : hs.g.buttons()) if (b.id == BTN_JUMP) jb2 = &b;
        float cx0 = jb2 ? (jb2->x + jb2->w * 0.5f) / hs.w : 0.9f;
        float cy0 = jb2 ? (jb2->y + jb2->h * 0.5f) / hs.h : 0.7f;
        float x1 = 0;
        if (jb2) {
            hs.tapMove(cx0, cy0, cx0 - 0.08f, cy0 - 0.05f);
            const Btn* jb3 = nullptr;
            for (const Btn& b : hs.g.buttons()) if (b.id == BTN_JUMP) jb3 = &b;
            if (jb3) x1 = jb3->x;
        }
        bool saved = false;
        FILE* pf = fopen((std::string(dir) + "/prefs.txt").c_str(), "r");
        if (pf) { char ln[128]; while (fgets(ln, sizeof ln, pf)) if (strstr(ln, "lay 1")) saved = true; fclose(pf); }
        snprintf(buf, sizeof buf, "jump x %.1f -> %.1f, written=%d", x0, x1, (int)saved);
        check("layout drag reshapes + saves", x1 < x0 - 20 && saved, buf);
        hs.g.layoutEdit_ = false;
        hs.g.layout();
    }

    // 31) the mixer actually produces sound when a button is clicked
    {
        float peak = 0;
        for (int i = 0; i < 40; ++i) {
            hs.g.audio_.click();
            float blk[256 * 2];
            hs.g.audio_.mix(blk, 256);
            for (int k = 0; k < 256; ++k) peak = fmaxf(peak, fabsf(blk[k * 2]));
        }
        snprintf(buf, sizeof buf, "peak %.3f", peak);
        check("button clicks make sound", peak > 0.05f, buf);
    }

    printf("\n%d passed, %d failed\n", gPass, gFail);
    return gFail ? 1 : 0;
}
