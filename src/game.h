// game.h — 星屿 / StarIsle gameplay: player, survival, touch controls, HUD.
#pragma once
#include "starlib.h"
#include "world.h"
#include "renderer.h"
#include "lang.h"
#include "audio.h"

enum BtnId {
    BTN_JUMP = 0, BTN_PLACE, BTN_EDIT, BTN_UP, BTN_DOWN, BTN_SAVE, BTN_LOAD, BTN_NEW,
    BTN_MINE, BTN_LANG, BTN_SET,
    BTN_FWD, BTN_BACK, BTN_LEFT, BTN_RIGHT,   // on-screen move pad
    BTN_PAUSE,                                // in-game: back to the title screen
    BTN_CONTINUE, BTN_SAVES, BTN_MENU_SET,    // title screen rows
    BTN_W_SAVE, BTN_W_LOAD, BTN_W_NEW, BTN_MENU_BACK,
    BTN_BAG,                                  // in-game: open the backpack
    BTN_LAYOUT,                               // settings: enter the drag-your-buttons mode
    BTN_LAY_SAVE, BTN_LAY_RESET, BTN_LAY_DONE,
    BTN_INV_CLOSE,
    BTN_CHEST_CLOSE,
    BTN_CRAFT_CLOSE,
    BTN_CRAFT_MAKE,
    BTN_SLOT_BASE = 100,
    BTN_INV_BASE = 200,
    BTN_CHEST_BASE = 300,
    BTN_RECIPE_BASE = 400,
    BTN_BAGHOT_BASE = 500
};

enum Screen { SC_SPLASH = 0, SC_INTRO, SC_MENU, SC_PLAY };
// movable on-screen controls: [0] stick, [1] jump, [2] mine, [3] place, [4] bag
enum LayElem { LE_JOY = 0, LE_JUMP, LE_MINE, LE_PLACE, LE_BAG, LE_COUNT };

struct Part { V3 p, v; float life = 0, maxLife = 1, size = 0.10f, r = 1, g = 1, b = 1; };
// a broken block that tumbles out of the wall and sits on the ground until the player walks over it
struct Drop { V3 p; float vy = 0, t = 0, spin = 0, lift = 0; uint8_t blk = 0; bool rest = false; };
// a placed chest: one chest per world cell, contents kept per block type
struct ChestBox {
    int x = 0, y = 0, z = 0;
    int cnt[B_COUNT] = {0};
};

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
    Audio audio_;                 // procedural sound: ambience / effects / footsteps
    uint8_t hotbar_[9];           // what the nine slots actually hold (the pack can reassign them)
    bool invOpen_ = false;        // backpack sheet over the world
    bool layoutEdit_ = false;     // drag controls around and save
    float lox_[LE_COUNT], loy_[LE_COUNT];   // per-control offsets, in "u" units, persisted
    float splashT_ = 0;
    float introT_ = 0;
    float craftPx_ = 0, craftPy_ = 0, craftPw_ = 0, craftPh_ = 0;
    float invPx_ = 0, invPy_ = 0, invPw_ = 0, invPh_ = 0;      // the pack sheet
    float invHotX_ = 0, invHotY_ = 0, invHotS_ = 0, invHotG_ = 0;   // its hotbar row
    float invGridX_ = 0, invGridY_ = 0;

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
    std::vector<Drop> drops_;
    std::vector<ChestBox> chests_;
    bool chestOpen_ = false;
    bool craftOpen_ = false;
    // 0.3.8 pack drag: an item picked up in the pack follows the finger until it is dropped
    int bagDragPtr_ = -1;
    int bagDragFrom_ = -1;        // -1 = grabbed from the pack grid, >=0 = grabbed from hotbar slot
    uint8_t bagDragBlk_ = 0;
    float bagDragX_ = 0, bagDragY_ = 0;
    bool bagDragged_ = false;
    int craftSel_ = 0;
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
    void drawSplash(Renderer& r);
    void drawInventory(Renderer& r);
    void drawChest(Renderer& r);
    void drawCraft(Renderer& r);
    void drawIntro(Renderer& r);
    void openTableAt(int x, int y, int z);
    bool canCraft(int idx) const;
    void makeCraft(int idx);
    void openChestAt(int x, int y, int z);
    void saveChests();
    void loadChests();
    void drawLayoutOverlay(Renderer& r);
    void drawLayoutTicks(Renderer& r);
    void drawSettingsSheet(Renderer& r);
    void drawSettingsBody(Renderer& r, float u);
    void drawParts(Renderer& r);
    void startGame(bool load);
    void burstParts(int x, int y, int z, uint8_t blk);
    void updateParts(float dt);
    void updateDrops(float dt);
    void drawDrops(Renderer& r);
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
    float volMusic_ = 0.62f, volSfx_ = 0.88f, volStep_ = 0.80f;
    int dragElem_ = -1;                 // layout edit: which control the thumb is moving
    float dragPx_ = 0, dragPy_ = 0;
    float stepAcc_ = 0;                 // metres walked since the last footstep
    bool stepLeft_ = false;
    bool settingsOpen_ = false;
    int setPtr_ = -1;
    float setPx_ = 0, setPy_ = 0, setPw_ = 0, setPh_ = 0, setTrackX_ = 0, setTrackY_ = 0, setTrackW_ = 0;
    float setBackX_ = 0, setBackY_ = 0, setBackW_ = 0, setBackH_ = 0, setTrackGap_ = 58;
    float setLayX_ = 0, setLayY_ = 0, setLayW_ = 0, setLayH_ = 0;
    int chestIdx_ = -1;
    float chestPx_ = 0, chestPy_ = 0, chestPw_ = 0, chestPh_ = 0, bagPx_ = 0;
    float placeAnim_ = 0.0f;             // swing timer for the arm when a block is placed

    float clockT_ = 0, autosaveT_ = 0;
    float vy_ = 0, fallV_ = 0;
    bool onGround_ = false, wasGround_ = false;
    V3 spawnPt_ = v3(34, 21, 36);
    int lastHitX_ = -1, lastHitY_ = -1, lastHitZ_ = -1;
    float o2WarnT_ = 0;
};
