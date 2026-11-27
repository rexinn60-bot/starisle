// game.h — 星屿 / StarIsle gameplay: player, survival, touch controls, HUD.
#pragma once
#include "starlib.h"
#include "world.h"
#include "renderer.h"
#include "lang.h"

enum BtnId {
    BTN_JUMP = 0, BTN_PLACE, BTN_EDIT, BTN_UP, BTN_DOWN, BTN_SAVE, BTN_LOAD, BTN_NEW,
    BTN_MINE, BTN_LANG, BTN_SET,
    BTN_FWD, BTN_BACK, BTN_LEFT, BTN_RIGHT,   // on-screen move pad
    BTN_PAUSE,                                // in-game: back to the title screen
    BTN_CONTINUE, BTN_SAVES, BTN_MENU_SET,    // title screen rows
    BTN_W_SAVE, BTN_W_LOAD, BTN_W_NEW, BTN_MENU_BACK,
    BTN_SLOT_BASE = 100
};

enum Screen { SC_MENU = 0, SC_PLAY };

struct Part { V3 p, v; float life = 0, maxLife = 1, size = 0.10f, r = 1, g = 1, b = 1; };

struct Btn { float x, y, w, h; int id; std::string label; };

class Game {
public:
    void init(int w, int h, const char* saveDir, bool touchUi);
    void resize(int w, int h) { w_ = w; h_ = h; }
    void update(const InputFrame& in, float dt);
    void render(Renderer& r, float time);

    World world;
    V3 camPos = v3(32, 20, 36);
    float yaw = 0.6f, pitch = -0.18f;
    bool freeCam = false;       // preview / photo mode: skip physics & survival
    bool touchUi = true;
    int sel = 0;
    int inv[B_COUNT];
    float hp = 100, o2 = 100;
    bool dead = false;
    float fps = 60;
    RayHit aim;
    int lang = LANG_ZH;          // 0 = english, 1 = 中文
    int toastId = -1;            // index into kStrings, drawn in the current language
    float previewMineProgress = -1.0f;
    float skySpin = 0.0f;        // slow rotation of the star/planet sky => "the station is turning"
    float swayY = 0.0f, swayP = 0.0f;   // breathing sway applied to the view only
    bool hideHud = false;        // poster / key-art mode: world only
    bool hideSky = false;        // render the island against transparent background  // >=0: preview/photo mode draws this mining progress
    float toastT = 0;
    float bootT = 0;

    const std::vector<Btn>& buttons() const { return btns_; }
    V3 eye() const { return v3(camPos.x, camPos.y + 1.62f, camPos.z); }
    V3 forward() const;
    float viewYaw() const { return yaw + swayY; }
    float viewPitch() const { return pitch + swayP; }
    void setLook(float y, float p) { yaw = y; pitch = p; }
    void spawn();


    Screen screen_ = SC_MENU;     // title screen first, like the real game
    bool savesOpen_ = false;      // 存档 panel on the title screen
    bool hasSave_ = false;
    float menuT_ = 0;
    std::vector<Part> parts_;
    M4 vp_ = m4Identity();           // current view-projection, the particle layer projects with it

    static const int kHotbar[9];

private:
    struct Ptr { int id = -1; bool down = false; float ox = 0, oy = 0, px = 0, py = 0; int role = 0; int btn = -1; bool dragged = false; float t = 0; };
    void layout();
    void onDown(int id, float x, float y);
    void onMove(int id, float x, float y);
    void onUp(int id, float x, float y);
    void physics(float dt);
    void survival(float dt);
    void tryMine(float dt);
    void tryPlace();
    void respawn();
    void sayId(int strId);
    void loadPrefs();
    void savePrefs();
    void drawHud(Renderer& r);
    void drawMenu(Renderer& r);
    void drawSettingsSheet(Renderer& r);
    void drawSettingsBody(Renderer& r, float u);
    void drawParts(Renderer& r);
    void startGame(bool load);
    void burstParts(int x, int y, int z, uint8_t blk);
    void updateParts(float dt);
    void saveWorld();
    void loadWorld();
    bool blockedAt(float x, float y, float z) const;

    int w_ = 1280, h_ = 720;
    std::string dir_ = ".";
    std::vector<Btn> btns_;
    std::vector<Ptr> ptrs_;
    int lookPtr_ = -1, joyPtr_ = -1;
    float joyX_ = 0, joyY_ = 0, joyOX_ = 0, joyOY_ = 0, joyR_ = 90, joyKnob_ = 42;
    bool jumpHeld_ = false, placeTap_ = false, mineHeld_ = false, placeHeld_ = false;
    bool mvF_ = false, mvB_ = false, mvL_ = false, mvR_ = false;
    float mineProgress_ = 0, placeCooldown_ = 0, bobT_ = 0, hurtT_ = 0, flashT_ = 0;
    float walkSpd_ = 0, stepLift_ = 0;
    float sens_ = 1.0f;                 // camera sensitivity multiplier (0.4 - 2.2)
    bool settingsOpen_ = false;
    int setPtr_ = -1;
    float setPx_ = 0, setPy_ = 0, setPw_ = 0, setPh_ = 0, setTrackX_ = 0, setTrackY_ = 0, setTrackW_ = 0;
    float setBackX_ = 0, setBackY_ = 0, setBackW_ = 0, setBackH_ = 0;

    float clockT_ = 0, autosaveT_ = 0;
    float vy_ = 0, fallV_ = 0;
    bool onGround_ = false, wasGround_ = false;
    V3 spawnPt_ = v3(34, 21, 36);
    int lastHitX_ = -1, lastHitY_ = -1, lastHitZ_ = -1;
    float o2WarnT_ = 0;
};
