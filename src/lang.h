// lang.h — 中英双语字符串表（像素字体渲染）。
#pragma once

enum Lang { LANG_EN = 0, LANG_ZH = 1 };

enum StrId {
    S_O2 = 0, S_HP, S_STATUS, S_EDITOR_TITLE, S_BLOCK, S_LOW_O2, S_DEAD, S_RESPAWN,
    S_SAVED, S_SAVE_FAIL, S_LOADED, S_NO_SAVE, S_NEW_ISLAND, S_VOID,
    S_B_AIR, S_B_ROCK, S_B_REGOLITH, S_B_ICE, S_B_CRYSTAL, S_B_METAL, S_B_GLASS, S_B_O2GEN, S_B_LAMP, S_B_STRUT,
    S_EDIT, S_EXIT, S_UP, S_DOWN, S_PLACE, S_MINE, S_JUMP, S_SAVE, S_LOAD, S_NEW,
    S_HINT_MINE, S_HINT_PLACE, S_HINT_MOVE, S_LANG, S_OXY,
    S_EDIT_ON, S_EDIT_OFF, S_NO_BLOCKS, S_GRAV, S_SENS, S_SENS_HINT, S_CLOSE,
    S_SAVES, S_CONTINUE, S_SETTINGS, S_SAVE_W, S_LOAD_W, S_NEW_W, S_BACK, S_PAUSE,
    S_MENU_HINT, S_NO_SAVE_YET, S_TITLE, S_COUNT
};

struct StrDef { const char* en; const char* zh; };

static const StrDef kStrings[S_COUNT] = {
    /* S_O2          */ {"O2",   "氧气"},
    /* S_HP          */ {"HP",   "血量"},
    /* S_STATUS      */ {"TEMP -141C   VACUUM 0 Pa", "温度 -141C   真空 0 Pa"},
    /* S_EDITOR_TITLE*/ {"EDIT MODE - C++ LEVEL EDITOR", "编辑模式 - C++ 关卡编辑器"},
    /* S_BLOCK       */ {"BLOCK: ", "方块: "},
    /* S_LOW_O2      */ {"LOW OXYGEN - GET TO THE O2 GENERATOR", "氧气不足 - 前往氧气机"},
    /* S_DEAD        */ {"YOU DIED", "你死亡了"},
    /* S_RESPAWN     */ {"TAP TO RESPAWN", "点击屏幕复活"},
    /* S_SAVED       */ {"WORLD SAVED", "世界已保存"},
    /* S_SAVE_FAIL   */ {"SAVE FAILED", "保存失败"},
    /* S_LOADED      */ {"WORLD LOADED", "世界已读取"},
    /* S_NO_SAVE     */ {"NO SAVE FILE", "没有存档"},
    /* S_NEW_ISLAND  */ {"NEW ISLAND", "已生成新岛"},
    /* S_VOID        */ {"LOST IN THE VOID", "失落在虚空"},
    /* S_B_AIR       */ {"AIR", "空气"},
    /* S_B_ROCK      */ {"ROCK", "岩石"},
    /* S_B_REGOLITH  */ {"REGOLITH", "月壤"},
    /* S_B_ICE       */ {"ICE", "冰"},
    /* S_B_CRYSTAL   */ {"CRYSTAL", "晶体"},
    /* S_B_METAL     */ {"METAL", "金属"},
    /* S_B_GLASS     */ {"GLASS", "玻璃"},
    /* S_B_O2GEN     */ {"O2 GEN", "氧气机"},
    /* S_B_LAMP      */ {"LAMP", "灯"},
    /* S_B_STRUT     */ {"STRUT", "支柱"},
    /* S_EDIT        */ {"EDIT", "编辑"},
    /* S_EXIT        */ {"EXIT", "退出"},
    /* S_UP          */ {"UP", "上"},
    /* S_DOWN        */ {"DOWN", "下"},
    /* S_PLACE       */ {"PLACE", "放"},
    /* S_MINE        */ {"MINE", "挖"},
    /* S_JUMP        */ {"JUMP", "跳"},
    /* S_SAVE        */ {"SAVE", "存"},
    /* S_LOAD        */ {"LOAD", "读"},
    /* S_NEW         */ {"NEW", "新"},
    /* S_HINT_MINE   */ {"HOLD TO MINE", "按住挖掘"},
    /* S_HINT_PLACE  */ {"TAP PLACE", "点击放置"},
    /* S_HINT_MOVE   */ {"STICK TO MOVE", "摇杆移动"},
    /* S_LANG        */ {"EN", "中"},
    /* S_OXY         */ {"OXY", "氧"},
    /* S_EDIT_ON     */ {"EDIT MODE ON", "进入编辑模式"},
    /* S_EDIT_OFF    */ {"EDIT MODE OFF", "退出编辑模式"},
    /* S_NO_BLOCKS   */ {"NO BLOCKS - MINE FIRST", "没有方块 - 先去挖矿"},
    /* S_GRAV        */ {"GRAV 0.63G", "重力 0.63G"},
    /* S_SENS        */ {"CAMERA SENSITIVITY", "镜头灵敏度"},
    /* S_SENS_HINT   */ {"DRAG THE SLIDER TO ADJUST", "拖动滑块 调整镜头速度"},
    /* S_CLOSE       */ {"DONE", "完成"},
    /* S_SAVES       */ {"WORLD", "存档"},
    /* S_CONTINUE    */ {"PLAY", "继续游戏"},
    /* S_SETTINGS    */ {"OPTIONS", "设置"},
    /* S_SAVE_W      */ {"SAVE WORLD", "保存世界"},
    /* S_LOAD_W      */ {"LOAD SAVE", "读取存档"},
    /* S_NEW_W       */ {"NEW WORLD", "新世界"},
    /* S_BACK        */ {"BACK", "返回"},
    /* S_PAUSE       */ {"MENU", "菜单"},
    /* S_MENU_HINT   */ {"TOUCH TO LOOK, HOLD MINE TO DIG", "拖动转视角 按住挖方块"},
    /* S_NO_SAVE_YET */ {"NO SAVE YET - A FRESH ISLAND", "还没有存档 - 直接开新岛"},
    /* S_TITLE       */ {"STARISLE", "星屿"},
};

inline const char* T(int lang, int id) { return (lang == LANG_ZH) ? kStrings[id].zh : kStrings[id].en; }
