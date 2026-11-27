// game.cpp
#include "game.h"
#include <cstdarg>
#include <cstdlib>

const int Game::kHotbar[8] = {B_REGOLITH, B_ROCK, B_ICE, B_CRYSTAL, B_METAL, B_LAMP, B_O2GEN, B_GLASS};

static const char* blockName(uint8_t b) { return blockDef(b).name; }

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
    loadPrefs();
    spawn();
    layout();
}

void Game::loadPrefs() {
    std::string p = dir_ + "/prefs.txt";
    FILE* f = fopen(p.c_str(), "r");
    if (!f) return;
    char k[32] = {0};
    int v = 0;
    if (fscanf(f, "%31s %d", k, &v) == 2 && std::string(k) == "lang") lang = (v == 1) ? LANG_ZH : LANG_EN;
    fclose(f);
    f = fopen(p.c_str(), "r");
    if (!f) return;
    char k2[32] = {0}; int s2 = 100;
    while (fscanf(f, "%31s %d", k2, &s2) == 2) {
        if (std::string(k2) == "sens") sens_ = clampf(s2 / 100.0f, 0.4f, 2.2f);
    }
    fclose(f);
}

void Game::savePrefs() {
    std::string p = dir_ + "/prefs.txt";
    FILE* f = fopen(p.c_str(), "w");
    if (!f) return;
    fprintf(f, "lang %d\n", lang == LANG_ZH ? 1 : 0);
    fprintf(f, "sens %d\n", (int)(sens_ * 100.0f + 0.5f));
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

    // language switch, top-right, always in the same spot
    float lw = 58 * u, lh = 54 * u;
    add(right - lw, 22 * u, lw, lh, BTN_LANG, (lang == LANG_ZH) ? "EN" : "\xE4\xB8\xAD");
    add(right - lw - lh - 8 * u, 22 * u, lh, lh, BTN_SET, "");

    // settings sheet (drawn into the same overlay); geometry shared by draw + hit test
    setPw_ = 520 * u; setPh_ = 316 * u;
    setPx_ = (w_ - setPw_) * 0.5f; setPy_ = (h_ - setPh_) * 0.5f;
    setTrackX_ = setPx_ + 56 * u; setTrackY_ = setPy_ + 96 * u; setTrackW_ = setPw_ - 112 * u;
    // update row inside the sheet (the game UI is native GL, so this is its own button)
    updX_ = setPx_ + 56 * u; updW_ = setPw_ - 112 * u;
    updY_ = setPy_ + 186 * u; updH_ = 58 * u;

    // action column (right, thumb reach)
    float bw = 112 * u, gapV = 12 * u, bottom = 26 * u;
    float yPlace = h_ - bottom - bw;
    float yMine = yPlace - gapV - bw;
    float yJump = yMine - gapV - 96 * u;
    add(right - bw, yJump, bw, 96 * u, BTN_JUMP, T(lang, S_JUMP));
    add(right - bw, yMine, bw, bw, BTN_MINE, T(lang, S_MINE));
    add(right - bw, yPlace, bw, bw, BTN_PLACE, T(lang, S_PLACE));

    // round free joystick (left) — walking is camera relative, any direction, analog
    joyR_ = 104 * u;
    joyOX_ = 30 * u + joyR_;
    joyOY_ = h_ - 30 * u - joyR_;
    joyKnob_ = 42 * u;

    // hotbar
    float hs = 56 * u, hg = 7 * u;
    float total = 8 * hs + 7 * hg;
    float x0 = (w_ - total) * 0.5f;
    float y0 = h_ - 26 * u - hs;
    for (int i = 0; i < 8; ++i) add(x0 + i * (hs + hg), y0, hs, hs, BTN_SLOT_BASE + i, "");
}

// ---------------------------------------------------------------- input
void Game::onDown(int id, float x, float y) {
    if (dead) { respawn(); return; }
    if (settingsOpen_) {
        // slider band, generous vertical slack so a thumb can grab it
        if (x >= setTrackX_ - 40 * (h_ / 720.0f) && x <= setTrackX_ + setTrackW_ + 40 * (h_ / 720.0f) &&
            y >= setTrackY_ - 46 * (h_ / 720.0f) && y <= setTrackY_ + 46 * (h_ / 720.0f)) {
            for (Ptr& p : ptrs_) if (p.id == id) { p.role = 4; p.px = x; p.py = y; }
            setPtr_ = id;
            float t = (x - setTrackX_) / std::max(1.0f, setTrackW_);
            sens_ = clampf(0.4f + t * 1.8f, 0.4f, 2.2f);
            return;
        }
        if (x >= updX_ && x <= updX_ + updW_ && y >= updY_ && y <= updY_ + updH_) {
            updReq_ = true;                 // the platform layer picks this up and opens the update dialog
            updFlashT_ = 0.9f; updWaitT_ = 7.0f;
            return;                        // pointer keeps role 0: it neither looks nor walks
        }
        if (!(x >= setPx_ && x <= setPx_ + setPw_ && y >= setPy_ && y <= setPy_ + setPh_)) {
            settingsOpen_ = false;
            savePrefs();
            return;
        }
    }
    for (const Btn& b : btns_) {
        if (x >= b.x && x <= b.x + b.w && y >= b.y && y <= b.y + b.h) {
            if (b.id >= BTN_SLOT_BASE) { sel = b.id - BTN_SLOT_BASE; return; }
            switch (b.id) {
                case BTN_JUMP: jumpHeld_ = true; break;
                case BTN_MINE: mineHeld_ = true; break;
                case BTN_PLACE: placeTap_ = true; placeHeld_ = true; break;
                case BTN_FWD: mvF_ = true; break;
                case BTN_BACK: mvB_ = true; break;
                case BTN_LEFT: mvL_ = true; break;
                case BTN_RIGHT: mvR_ = true; break;
                case BTN_LANG: lang = (lang == LANG_ZH) ? LANG_EN : LANG_ZH; savePrefs(); layout(); return;
                case BTN_SET: settingsOpen_ = !settingsOpen_; if (!settingsOpen_) savePrefs(); return;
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
    // anything that is not a button is free camera space: a second finger can drag while MINE is held.
    // every such finger is a look pointer (no single "lookPtr_" lock any more, so a lost up event
    // can never wedge the camera again).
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
            float t = (x - setTrackX_) / std::max(1.0f, setTrackW_);
            sens_ = clampf(0.4f + t * 1.8f, 0.4f, 2.2f);
            p.px = x; p.py = y;
        }
        p.px = x; p.py = y;
        (void)x; (void)y;
    }
}

void Game::onUp(int id, float x, float y) {
    (void)x; (void)y;
    for (Ptr& p : ptrs_) {
        if (p.id != id) continue;

        if (p.role == 2 && lookPtr_ == p.id) lookPtr_ = -1;
        if (p.role == 1 && joyPtr_ == p.id) { joyPtr_ = -1; joyX_ = 0; joyY_ = 0; }
        if (p.role == 4 && setPtr_ == p.id) { setPtr_ = -1; savePrefs(); }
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
    if (updFlashT_ > 0) updFlashT_ -= dt;
    if (updWaitT_ > 0) updWaitT_ -= dt;
    clockT_ += dt;
    // slow drift of the whole starfield / ringed planet: the station feels like it is turning
    skySpin += dt * 0.0085f;
    // gentle breathing sway so the view is never perfectly frozen
    swayY = sinf(clockT_ * 0.104f) * 0.0042f;
    swayP = sinf(clockT_ * 0.161f + 1.3f) * 0.0028f;
    if (toastT > 0) toastT -= dt;
    if (flashT_ > 0) flashT_ -= dt;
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

    V3 fwd = forward();
    aim = world.raycast(eye(), fwd, 5.6f);

    // mining is a button-only action now; a second finger is free to drag the camera meanwhile
    bool mining = mineHeld_;

    if (!freeCam && !dead) {
        physics(dt);
        survival(dt);
        if (placeHeld_) tryPlace();
        placeTap_ = false;
        if (mining) tryMine(dt); else mineProgress_ *= 0.80f;
        stepLift_ *= 0.86f;
        if (stepLift_ < 0.004f) stepLift_ = 0.0f;
    } else {
        if (freeCam) { /* photo mode: camera driven from outside */ }
        mineProgress_ = 0;
    }

    // autosave: the island quietly persists, there is no editor UI any more
    autosaveT_ += dt;
    if (autosaveT_ > 15.0f && !freeCam) {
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
        // auto step-up: a knee-high ledge is walked over instead of stopping the player dead
        if (blockedH && ground0 && (fabsf(dx) + fabsf(dz)) > 1e-4f) {
            float nx2 = camPos.x + dx, nz2 = camPos.z + dz;
            float ty = (float)floorf(camPos.y + 0.02f) + 1.02f;
            if (ty - camPos.y < 1.06f && !boxHits(nx2, ty, nz2)) {
                camPos.x = nx2; camPos.z = nz2;
                stepLift_ += ty - camPos.y;
                camPos.y = ty; vy_ = 0; onGround_ = true;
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
    if (onGround_) { bobT_ += dt * len(wish) * 3.2f; fallV_ = 0; }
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

void Game::tryMine(float dt) {
    if (!aim.hit) return;
    uint8_t b = world.get(aim.x, aim.y, aim.z);
    if (b == B_AIR) return;
    if (lastHitX_ != aim.x || lastHitY_ != aim.y || lastHitZ_ != aim.z) { mineProgress_ = 0; lastHitX_ = aim.x; lastHitY_ = aim.y; lastHitZ_ = aim.z; }
    mineProgress_ += dt * 1.7f / std::max(0.12f, blockDef(b).hardness);
    if (mineProgress_ >= 1.0f) {
        world.set(aim.x, aim.y, aim.z, B_AIR);
        world.markDirtyAround(aim.x, aim.y, aim.z);
        inv[b] = std::min(255, inv[b] + 1);
        mineProgress_ = 0;
        flashT_ = 0.08f;
    }
}

void Game::tryPlace() {
    if (!aim.hit || placeCooldown_ > 0) return;
    int tx = aim.x + aim.nx, ty = aim.y + aim.ny, tz = aim.z + aim.nz;
    if (tx < 0 || ty < 0 || tz < 0 || tx >= WSX || ty >= WSY || tz >= WSZ) return;
    if (world.solid(tx, ty, tz)) return;
    uint8_t b = (uint8_t)kHotbar[sel];
    if (inv[b] <= 0) { sayId(S_NO_BLOCKS); return; }
    // don't place inside the player
    if (tx >= camPos.x - 0.35f && tx <= camPos.x + 0.35f && tz >= camPos.z - 0.35f && tz <= camPos.z + 0.35f && ty >= camPos.y - 0.1f && ty <= camPos.y + 1.76f) return;
    world.set(tx, ty, tz, b);
    world.markDirtyAround(tx, ty, tz);
    inv[b]--;
    placeCooldown_ = 0.16f;
    flashT_ = 0.1f;
}

void Game::respawn() {
    spawn();
}

// ---------------------------------------------------------------- render
void Game::render(Renderer& r, float time) {
    layout();
    float bobPh = bobT_ * 2.2f;
    float bobY = sinf(bobPh * 2.0f) * 0.040f * walkSpd_;
    float bobX = sinf(bobPh) * 0.026f * walkSpd_;
    V3 eyeP = eye();
    eyeP.y += bobY - stepLift_;
    eyeP.x += cosf(yaw) * bobX; eyeP.z += sinf(yaw) * bobX;
    float vy_aw = yaw + swayY, vp_itch = pitch + swayP;
    V3 fwd = v3(sinf(vy_aw) * cosf(vp_itch), sinf(vp_itch), -cosf(vy_aw) * cosf(vp_itch));
    // roll-free basis: right = fwd x worldUp, up = right x fwd. Pitch is clamped to +-83 deg so
    // this never degenerates, and looking straight down can no longer roll the camera sideways.
    V3 right = cross(fwd, v3(0, 1, 0));
    V3 upv = norm(cross(norm(right), fwd));
    M4 view = m4LookAt(eyeP, eyeP + fwd, upv);
    float aspect = (float)w_ / std::max(1, h_);
    M4 proj = m4Persp(74.0f, aspect, 0.05f, 520.0f);
    M4 vp = m4Mul(proj, view);
    M4 invVP = m4Invert(vp);

    r.setViewport(w_, h_);
    if (hideSky) glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    r.syncWorld(world);
    if (!hideSky) r.drawSky(invVP, eyeP, time, skySpin);
    r.drawWorld(vp, eyeP, time);
    float mp = (previewMineProgress >= 0.0f) ? previewMineProgress : mineProgress_;
    if (aim.hit && !dead) {
        r.drawHighlight(aim.x, aim.y, aim.z, vp, mp, aim.nx, aim.ny, aim.nz);
        if (mp > 0.02f) r.drawCrack(aim.x, aim.y, aim.z, vp, mp, aim.nx, aim.ny, aim.nz);
    }
    if (!hideHud) drawHud(r);
}

static void textCenter(Renderer& r, float cx, float y, float px, const std::string& s, float cr, float cg, float cb, float ca) {
    r.uiTextAuto(cx - r.uiTextAutoWidth(px, s) * 0.5f, y, px, s, cr, cg, cb, ca);
}

void Game::drawHud(Renderer& r) {
    r.uiBegin(w_, h_);
    float u = h_ / 720.0f;
    float cx = w_ * 0.5f, cy = h_ * 0.5f;

    // ------------- vitals
    float lpx = 1.9f * u;
    float lh = r.uiTextAutoHeight(lpx);
    // vitals card: keeps the readouts legible when a bright planet fills the sky behind them
    {
        float labelW = std::max(r.uiTextAutoWidth(lpx, T(lang, S_O2)), r.uiTextAutoWidth(lpx, T(lang, S_HP)));
        float rightmost = 26 * u + labelW + 10 * u + 168 * u + 8 * u + 18 * u
                        + 16 * u + r.uiTextAutoWidth(1.9f * u, T(lang, S_GRAV));
        float px0 = 14 * u, py0 = 11 * u;
        float pw = rightmost + 12 * u, ph = 20 * u + lh + 6 * u + 26 * u + lh + 12 * u;
        r.uiRect(px0, py0, pw, ph, 0.003f, 0.005f, 0.010f, 0.84f);
        r.uiRect(px0, py0, 2.4f * u, ph, 0.36f, 0.84f, 1.0f, 0.60f);
        r.uiRect(px0, py0, pw, 1.0f * u, 0.36f, 0.84f, 1.0f, 0.26f);
    }
    auto bar = [&](float x, float y, float ww, float hh, float v, float cr, float cg, float cb, const char* label, const char* val) {
        float lw = r.uiTextAutoWidth(lpx, label);
        float bx = x + lw + 10 * u;
        float top = y - (lh - 7 * lpx) * 0.5f - 1.6f * u;
        r.uiTextAuto(x, top, lpx, label, cr, cg, cb, 0.9f);
        r.uiRect(bx, y, ww, hh, 0.04f, 0.05f, 0.09f, 0.62f);
        r.uiRect(bx + 2 * u, y + 2 * u, (ww - 4 * u) * clampf(v / 100.0f, 0, 1), hh - 4 * u, cr, cg, cb, 0.92f);
        r.uiFrame(bx, y, ww, hh, 1.2f * u, cr, cg, cb, 0.42f);
        r.uiTextAuto(bx + ww + 8 * u, y - 2.4f * u, 2.0f * u, val, 0.92f, 0.95f, 1.0f, 0.85f);
    };
    char buf[64];
    snprintf(buf, sizeof(buf), "%d", (int)o2);
    bar(26 * u, 20 * u, 168 * u, 15 * u, o2, 0.35f, 0.85f, 0.95f, T(lang, S_O2), buf);
    snprintf(buf, sizeof(buf), "%d", (int)hp);
    bar(26 * u, 20 * u + lh + 6 * u, 168 * u, 12 * u, hp, 0.95f, 0.35f, 0.42f, T(lang, S_HP), buf);
    {
        // gravity lives next to the life bar now
        float bx2 = 26 * u + r.uiTextAutoWidth(lpx, T(lang, S_HP)) + 10 * u;
        float vx2 = bx2 + 168 * u + 8 * u + r.uiTextAutoWidth(2.0f * u, buf) + 16 * u;
        r.uiTextAuto(vx2, 20 * u + lh + 6 * u - 3.2f * u, 1.9f * u, T(lang, S_GRAV), 0.55f, 0.82f, 0.92f, 0.75f);
    }

    // ------------- crosshair
    float mp0 = (previewMineProgress >= 0.0f) ? previewMineProgress : mineProgress_;
    float ch = (9 - 3.6f * clampf(mp0, 0, 1)) * u, ct = 2 * u;
    float cr = aim.hit ? 0.55f : 0.85f, cg = aim.hit ? 1.0f : 0.9f, cb = 1.0f;
    r.uiRect(cx - ch, cy - ct * 0.5f, ch * 2, ct, cr, cg, cb, 0.85f);
    r.uiRect(cx - ct * 0.5f, cy - ch, ct, ch * 2, cr, cg, cb, 0.85f);
    r.uiRect(cx - 2 * u, cy - 2 * u, 4 * u, 4 * u, 0.0f, 0.0f, 0.0f, 0.5f);

    (void)0;

    // ------------- hotbar
    float s = 56 * u, gap = 7 * u;
    float total = 8 * s + 7 * gap, x0 = (w_ - total) * 0.5f, y0 = h_ - 26 * u - s;
    for (int i = 0; i < 8; ++i) {
        float x = x0 + i * (s + gap);
        uint8_t b = (uint8_t)kHotbar[i];
        bool on = (i == sel);
        r.uiRect(x, y0, s, s, 0.04f, 0.05f, 0.09f, 0.72f);
        r.uiFrame(x, y0, s, s, on ? 2.5f * u : 1.2f * u, on ? 0.45f : 0.35f, on ? 1.0f : 0.55f, on ? 1.0f : 0.65f, on ? 0.95f : 0.5f);
        int tile = blockDef(b).top;
        float pad = 6 * u;
        r.uiIcon(x + pad, y0 + pad, s - 2 * pad, s - 2 * pad - 11 * u, tile, 1, 1, 1, inv[b] > 0 ? 1.0f : 0.35f);
        snprintf(buf, sizeof(buf), "%d", inv[b]);
        r.uiText(x + s - 15 * u, y0 + s - 13 * u, 1.6f * u, buf, 0.9f, 0.95f, 1.0f, 0.92f);
    }

    // ------------- round joystick
    {
        float kx = joyOX_ + joyX_ * (joyR_ - joyKnob_ * 0.45f);
        float ky = joyOY_ + joyY_ * (joyR_ - joyKnob_ * 0.45f);
        r.uiCircle(joyOX_, joyOY_, joyR_, 0.012f, 0.026f, 0.055f, 0.52f, 44);
        r.uiRing(joyOX_, joyOY_, joyR_, 1.8f * u, 0.42f, 0.86f, 1.0f, 0.62f);
        r.uiRing(joyOX_, joyOY_, joyR_ * 0.54f, 1.2f * u, 0.42f, 0.86f, 1.0f, 0.26f);
        r.uiCircle(kx, ky, joyKnob_, 0.13f, 0.38f, 0.55f, 0.66f, 34);
        r.uiRing(kx, ky, joyKnob_, 1.8f * u, 0.72f, 0.96f, 1.0f, 0.92f);
    }

    // ------------- buttons
    for (const Btn& b : btns_) {
        if (b.id >= BTN_SLOT_BASE) continue;
        bool hot = (b.id == BTN_JUMP && jumpHeld_) || (b.id == BTN_MINE && mineHeld_) ||
                   (b.id == BTN_PLACE && placeHeld_) || (b.id == BTN_FWD && mvF_) ||
                   (b.id == BTN_BACK && mvB_) || (b.id == BTN_LEFT && mvL_) ||
                   (b.id == BTN_RIGHT && mvR_);
        float r0 = 0.34f, g0 = 0.82f, b0 = 1.0f;
        if (hot) r.uiRect(b.x, b.y, b.w, b.h, 0.16f, 0.56f, 0.76f, 0.34f);
        else    r.uiRect(b.x, b.y, b.w, b.h, 0.02f, 0.03f, 0.07f, 0.42f);
        r.uiRect(b.x, b.y, b.w, 2.0f * u, r0, g0, b0, hot ? 1.0f : 0.70f);
        r.uiFrame(b.x, b.y, b.w, b.h, 1.4f * u, r0, g0, b0, hot ? 0.95f : 0.62f);
        if (b.id >= BTN_FWD && b.id <= BTN_RIGHT) {
            float mx2 = b.x + b.w * 0.5f, my2 = b.y + b.h * 0.5f, tri = b.w * 0.20f;
            const float cr = (b.id == BTN_FWD || b.id == BTN_BACK) ? 0.55f : 0.92f;
            if (b.id == BTN_FWD) r.uiTri(mx2, my2 - tri, mx2 - tri, my2 + tri * 0.55f, mx2 + tri, my2 + tri * 0.55f, cr, 1.0f, 0.98f, 0.95f);
            if (b.id == BTN_BACK) r.uiTri(mx2, my2 + tri, mx2 - tri, my2 - tri * 0.55f, mx2 + tri, my2 - tri * 0.55f, cr, 1.0f, 0.98f, 0.95f);
            if (b.id == BTN_LEFT) r.uiTri(mx2 - tri, my2, mx2 + tri * 0.55f, my2 - tri, mx2 + tri * 0.55f, my2 + tri, cr, 1.0f, 0.98f, 0.95f);
            if (b.id == BTN_RIGHT) r.uiTri(mx2 + tri, my2, mx2 - tri * 0.55f, my2 - tri, mx2 - tri * 0.55f, my2 + tri, cr, 1.0f, 0.98f, 0.95f);
        } else if (b.id == BTN_SET) {
            // three faders, the middle one grabbed: reads as "settings" without any font glyph
            float gx = b.x + b.w * 0.16f, gw = b.w * 0.68f;
            for (int i = 0; i < 3; ++i) {
                float gy = b.y + b.h * (0.27f + 0.23f * i);
                r.uiRect(gx, gy - 1.2f * u, gw, 2.4f * u, 0.45f, 0.88f, 1.0f, 0.55f);
            }
            r.uiCircle(gx + gw * 0.30f, b.y + b.h * 0.50f, 4.6f * u, 0.60f, 0.95f, 1.0f, 0.95f, 12);
            r.uiCircle(gx + gw * 0.72f, b.y + b.h * 0.73f, 4.6f * u, 0.60f, 0.95f, 1.0f, 0.95f, 12);
            r.uiCircle(gx + gw * 0.50f, b.y + b.h * 0.27f, 4.6f * u, 0.60f, 0.95f, 1.0f, 0.95f, 12);
        } else {
            float lh2 = r.uiTextAutoHeight(2.0f * u);
            textCenter(r, b.x + b.w * 0.5f, b.y + (b.h - lh2) * 0.5f, 2.0f * u, b.label,
                       hot ? 0.55f : 0.90f, hot ? 1.0f : 0.96f, hot ? 0.95f : 1.0f, 1.0f);
        }
    }

    // ------------- status line
    {
        // environment readout sits under the vitals, clear of the move pad
        std::string st = T(lang, S_STATUS);
        float spx = 1.75f * u;
        r.uiTextAuto(26 * u, 20 * u + lh + 6 * u + 26 * u, spx, st, 0.62f, 0.72f, 0.84f, 0.75f);
    }
    if (o2 < 30 && !dead) {
        float a = 0.55f + 0.45f * sinf(o2WarnT_ * 6.0f);
        textCenter(r, cx, cy - 90 * u, 3.0f * u, T(lang, S_LOW_O2), 1.0f, 0.45f, 0.35f, a);
    }
    if (toastT > 0 && toastId >= 0) {
        float a = clampf(toastT, 0, 1);
        textCenter(r, cx, h_ * 0.78f, 2.4f * u, T(lang, toastId), 0.85f, 1.0f, 0.95f, a);
    }
    if (hurtT_ > 0) {
        r.uiRect(0, 0, (float)w_, (float)h_, 0.9f, 0.1f, 0.15f, 0.18f * (hurtT_ / 0.35f));
    }

    if (dead) {
        r.uiRect(0, 0, (float)w_, (float)h_, 0.02f, 0.02f, 0.05f, 0.72f);
        textCenter(r, cx, cy - 40 * u, 5.0f * u, T(lang, S_DEAD), 1.0f, 0.4f, 0.4f, 0.95f);
        textCenter(r, cx, cy + 30 * u, 2.4f * u, T(lang, S_RESPAWN), 0.8f, 0.9f, 1.0f, 0.85f);
    }
    // ------------- settings sheet (camera sensitivity)
    if (settingsOpen_) {
        float du = h_ / 720.0f;
        r.uiRect(0, 0, w_, h_, 0.0f, 0.0f, 0.0f, 0.42f);
        r.uiRect(setPx_, setPy_, setPw_, setPh_, 0.008f, 0.012f, 0.022f, 0.92f);
        r.uiFrame(setPx_, setPy_, setPw_, setPh_, 1.6f * du, 0.40f, 0.86f, 1.0f, 0.55f);
        r.uiRect(setPx_, setPy_, 3.0f * du, setPh_, 0.40f, 0.86f, 1.0f, 0.75f);
        r.uiTextAuto(setPx_ + 26 * du, setPy_ + 26 * du, 2.3f * du, T(lang, S_SENS), 0.85f, 0.96f, 1.0f, 0.95f);

        // track
        float tt = 8.0f * du;
        r.uiRect(setTrackX_, setTrackY_ - tt * 0.5f, setTrackW_, tt, 0.05f, 0.07f, 0.11f, 0.85f);
        float t01 = (sens_ - 0.4f) / 1.8f;
        r.uiRect(setTrackX_, setTrackY_ - tt * 0.5f, setTrackW_ * t01, tt, 0.30f, 0.72f, 0.95f, 0.85f);
        r.uiFrame(setTrackX_, setTrackY_ - tt * 0.5f, setTrackW_, tt, 1.0f * du, 0.40f, 0.86f, 1.0f, 0.35f);
        // knob
        float kx2 = setTrackX_ + setTrackW_ * t01;
        r.uiCircle(kx2, setTrackY_, 17 * du, 0.10f, 0.30f, 0.44f, 0.75f, 26);
        r.uiRing(kx2, setTrackY_, 17 * du, 2.0f * du, 0.70f, 0.95f, 1.0f, 0.95f);

        char sb[32];
        snprintf(sb, sizeof(sb), "%.2fx", sens_);
        r.uiText(setTrackX_ + setTrackW_ - 60 * du, setTrackY_ - 46 * du, 2.6f * du, sb, 0.92f, 0.97f, 1.0f, 0.95f);
        r.uiTextAuto(setPx_ + 26 * du, setPy_ + 146 * du, 1.7f * du, T(lang, S_SENS_HINT), 0.55f, 0.72f, 0.82f, 0.85f);

        // ---- update row: one tap asks the platform layer to check the channel and, if there is
        // a newer build, pop the install dialog. Still works on a network where github is blocked
        // because the downloader walks a list of mirrors.
        float uf = clampf(updFlashT_, 0, 1);
        r.uiRect(updX_, updY_, updW_, updH_, 0.06f + 0.10f * uf, 0.10f + 0.16f * uf, 0.16f + 0.12f * uf, 0.90f);
        r.uiFrame(updX_, updY_, updW_, updH_, 1.4f * du, 0.35f + 0.35f * uf, 0.80f, 1.0f, 0.55f + 0.35f * uf);
        // refresh glyph: a circular arrow drawn from two arcs + a tick, no font needed
        float igx = updX_ + 34 * du, igy = updY_ + updH_ * 0.5f, igr = 13 * du;
        r.uiArc(igx, igy, igr, 2.2f * du, 0.62f, 5.30f, 0.55f, 0.88f, 1.0f, 0.95f, 18);
        // arrow head at the end of the arc, pointing down-right
        r.uiRect(igx + igr * 0.62f, igy - igr * 1.22f, 3.2f * du, 8 * du, 0.55f, 0.88f, 1.0f, 0.95f);
        r.uiRect(igx + igr * 0.30f, igy - igr * 1.10f, 3.2f * du, 8 * du, 0.55f, 0.88f, 1.0f, 0.95f);
        r.uiRect(igx + igr * 0.34f, igy - igr * 1.52f, 9 * du, 3.2f * du, 0.55f, 0.88f, 1.0f, 0.95f);
        const char* updTxt = (updWaitT_ > 0) ? T(lang, S_UPD_BUSY) : T(lang, S_UPD);
        r.uiTextAuto(updX_ + 62 * du, updY_ + (updH_ - 34 * du) * 0.5f, 2.1f * du, updTxt, 0.88f, 0.97f, 1.0f, 0.95f);
        r.uiText(setPx_ + setPw_ - 92 * du, updY_ + (updH_ - 22 * du) * 0.5f, 1.7f * du, T(lang, S_VER), 0.45f, 0.62f, 0.76f, 0.85f);

        // offline note under the row
        r.uiTextAuto(setPx_ + 26 * du, updY_ + updH_ + 14 * du, 1.5f * du,
                     "MIRRORS: GITHUB / JSDELIVR / GHPROXY",
                     0.42f, 0.58f, 0.70f, 0.80f);
    }
    r.uiEnd();
}
