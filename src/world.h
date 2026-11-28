// world.h — voxel island: block table, generation, meshing, raycast, save/load.
#pragma once
#include "starlib.h"

enum BlockId : uint8_t {
    B_AIR = 0, B_ROCK, B_REGOLITH, B_ICE, B_CRYSTAL, B_METAL, B_GLASS, B_O2GEN, B_LAMP, B_STRUT,
    B_COPPER, B_MOSS, B_SAND,          // 0.3.4: three more things to dig up
    B_CHEST,                            // 0.3.5: a chest you can put things in
    B_TABLE,                            // 0.3.7: crafting table
    B_COUNT
};

struct BlockDef {
    const char* name;
    uint8_t top, side, bottom;   // atlas tile ids
    bool solid;
    float emissive;
    float hardness;              // seconds to mine
};

const BlockDef& blockDef(uint8_t id);

static const int WSX = 64, WSY = 48, WSZ = 64;   // world size in blocks
static const int CHX = 16, CHZ = 16;             // chunk footprint
static const int NCX = WSX / CHX, NCZ = WSZ / CHZ, NCH = NCX * NCZ;

struct Vtx {
    float x, y, z;      // position
    float u, v;         // atlas uv
    float shade;        // baked light / AO
    float emis;         // emissive amount
};

struct MeshData {
    std::vector<Vtx> verts;
    std::vector<uint32_t> idx;
};

struct RayHit {
    bool hit = false;
    int x = 0, y = 0, z = 0;
    int nx = 0, ny = 0, nz = 0;     // face normal of the hit block
    float dist = 0;
    uint8_t block = 0;
};

class World {
public:
    World();
    uint8_t get(int x, int y, int z) const;
    void set(int x, int y, int z, uint8_t v);
    bool solid(int x, int y, int z) const;

    void generate(uint32_t seed);
    void clear();

    void buildChunk(int cx, int cz, MeshData& out) const;
    void markDirtyAround(int x, int y, int z);
    bool chunkDirty(int i) const { return dirty_[i]; }
    void clearDirty(int i) { dirty_[i] = false; }
    void markAllDirty() { for (int i = 0; i < NCH; ++i) dirty_[i] = true; }

    RayHit raycast(V3 origin, V3 dir, float maxDist) const;
    void findSpawn(V3& out) const;

    bool save(const char* path) const;
    bool load(const char* path);
    uint32_t seed_ = 1;
    int topAt(int x, int z) const;

private:
    uint8_t data_[WSX * WSY * WSZ];
    bool dirty_[NCH];
    inline int index(int x, int y, int z) const { return (y * WSZ + z) * WSX + x; }
};
