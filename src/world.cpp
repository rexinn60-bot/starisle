// world.cpp
#include "world.h"

static const BlockDef kBlocks[B_COUNT] = {
    /* B_AIR     */ {"AIR",      0,  0,  0, false, 0.00f, 0.0f},
    /* B_ROCK    */ {"ROCK",     2,  2,  3, true,  0.00f, 0.55f},
    /* B_REGOLITH*/ {"REGOLITH", 0,  1,  2, true,  0.00f, 0.40f},
    /* B_ICE     */ {"ICE",      4,  4,  4, true,  0.10f, 0.45f},
    /* B_CRYSTAL */ {"CRYSTAL",  5,  5,  5, true,  0.85f, 1.00f},
    /* B_METAL   */ {"METAL",    7,  6,  7, true,  0.00f, 0.70f},
    /* B_GLASS   */ {"GLASS",    8,  8,  8, true,  0.25f, 0.45f},
    /* B_O2GEN   */ {"O2 GEN",   10, 10, 10, true,  0.75f, 1.20f},
    /* B_LAMP    */ {"LAMP",     9,  9,  9, true,  1.00f, 0.60f},
    /* B_STRUT   */ {"STRUT",   11, 11, 11, true,  0.00f, 0.60f},
    /* B_COPPER  */ {"COPPER",  12, 12, 12, true,  0.00f, 0.75f},
    /* B_MOSS    */ {"MOSS",    13, 13, 14, true,  0.00f, 0.35f},
    /* B_SAND    */ {"SAND",    15, 15, 15, true,  0.00f, 0.30f},
    /* B_CHEST   */ {"CHEST",   19, 19, 19, true,  0.00f, 0.55f},
    /* B_TABLE   */ {"TABLE",   20, 21, 20, true,  0.00f, 0.60f},
};
const BlockDef& blockDef(uint8_t id) { return kBlocks[id < B_COUNT ? id : 0]; }

// ---------------------------------------------------------------- faces
struct FaceInfo { int n[3]; int o[3]; int u[3]; int v[3]; float shade; };
static const FaceInfo kFaces[6] = {
    // +X  (u/v swapped so the winding is CCW seen from outside)
    {{ 1, 0, 0}, { 1, 0, 0}, {0, 1, 0}, {0, 0, 1}, 0.78f},
    // -X
    {{-1, 0, 0}, { 0, 0, 0}, {0, 0, 1}, {0, 1, 0}, 0.66f},
    // +Y (top)
    {{ 0, 1, 0}, { 0, 1, 1}, {1, 0, 0}, {0, 0,-1}, 1.00f},
    // -Y (bottom)
    {{ 0,-1, 0}, { 0, 0, 0}, {1, 0, 0}, {0, 0, 1}, 0.48f},
    // +Z
    {{ 0, 0, 1}, { 0, 0, 1}, {1, 0, 0}, {0, 1, 0}, 0.88f},
    // -Z
    {{ 0, 0,-1}, { 1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, 0.72f},
};

World::World() { memset(data_, 0, sizeof(data_)); for (int i = 0; i < NCH; ++i) dirty_[i] = true; }

uint8_t World::get(int x, int y, int z) const {
    if (x < 0 || y < 0 || z < 0 || x >= WSX || y >= WSY || z >= WSZ) return B_AIR;
    return data_[index(x, y, z)];
}
void World::set(int x, int y, int z, uint8_t v) {
    if (x < 0 || y < 0 || z < 0 || x >= WSX || y >= WSY || z >= WSZ) return;
    data_[index(x, y, z)] = v;
}
bool World::solid(int x, int y, int z) const {
    uint8_t b = get(x, y, z);
    return b != B_AIR && blockDef(b).solid;
}
int World::topAt(int x, int z) const {
    for (int y = WSY - 1; y >= 0; --y) if (solid(x, y, z)) return y;
    return -1;
}
void World::clear() {
    memset(data_, 0, sizeof(data_));
    markAllDirty();
}

// ---------------------------------------------------------------- generation
void World::generate(uint32_t seed) {
    seed_ = seed;
    clear();
    const float cx = 31.5f, cz = 31.5f;

    // ---- main island: coherent height field, ridged peaks, deep root
    for (int x = 0; x < WSX; ++x)
        for (int z = 0; z < WSZ; ++z) {
            float dx = x - cx, dz = z - cz;
            float r = sqrtf(dx * dx + dz * dz);
            float edge = (fbm2(x * 0.048f, z * 0.048f, 3, seed) - 0.5f) * 9.0f;
            float R = 19.5f + edge;
            if (r > R) continue;
            float t = clampf(r / R, 0.0f, 1.0f);
            float rid = 1.0f - fabsf(fbm2(x * 0.075f, z * 0.075f, 4, seed + 3) * 2.0f - 1.0f);
            float broad = (fbm2(x * 0.030f, z * 0.030f, 3, seed + 201) - 0.5f) * 8.0f;
            float topF = 24.0f + 6.5f * (1.0f - powf(t, 1.7f)) + rid * 3.4f * (1.0f - t * 0.5f)
                       + broad * (1.0f - t * 0.4f)
                       + (fbm2(x * 0.18f, z * 0.18f, 2, seed + 7) - 0.5f) * 2.0f;
            // crater bowl on the north-east shoulder
            float cd = sqrtf((x - 38.5f) * (x - 38.5f) + (z - 26.5f) * (z - 26.5f));
            if (cd < 6.0f) {
                float ct = cd / 6.0f;
                topF -= 3.6f * (1.0f - ct * ct);
                if (ct > 0.72f) topF += 1.1f * (1.0f - fabsf(ct - 0.86f) * 7.0f);
            }
            int topY = (int)lroundf(topF);
            float thickF = 4.0f + 27.0f * (1.0f - powf(t, 1.65f)) + (noise2(x * 0.14f, z * 0.14f, seed + 11) - 0.5f) * 4.5f;
            int botY = topY - (int)lroundf(thickF);
            if (botY < 0) botY = 0;

            for (int y = botY; y <= topY; ++y) {
                int depth = topY - y;
                uint8_t b = B_ROCK;
                if (depth < 2) b = B_REGOLITH;
                else if (depth < 4) b = B_ROCK;
                if (depth >= 2 && noise3(x * 0.17f, y * 0.17f, z * 0.17f, seed + 5) > 0.78f) b = B_ICE;
                if (depth >= 4 && noise3(x * 0.22f, y * 0.22f, z * 0.22f, seed + 9) > 0.82f) b = B_CRYSTAL;
                if (depth == 0 && noise2(x * 0.35f, z * 0.35f, seed + 21) > 0.93f) b = B_CRYSTAL;
                set(x, y, z, b);
            }
            if (botY > 4) {
                float hn = hash3f(x, 0, z, seed + 33);
                if (hn > 0.62f) {
                    int len = 2 + (int)(hash3f(x, 1, z, seed + 33) * (6.0f * (1.0f - t)));
                    for (int k = 1; k <= len; ++k) {
                        if (get(x, botY - k, z) != B_AIR) break;
                        set(x, botY - k, z, (k == len && hn > 0.9f) ? B_CRYSTAL : B_ROCK);
                    }
                }
            }
        }

    // ---- crystal spires rising off the rock
    struct Spire { float x, z; int h; };
    const Spire spires[3] = {{27.0f, 26.5f, 5}, {37.5f, 29.0f, 4}, {24.5f, 36.0f, 3}};
    for (int i = 0; i < 3; ++i) {
        int x = (int)spires[i].x, z = (int)spires[i].z;
        int top = topAt(x, z);
        if (top < 2) continue;
        for (int k = 1; k <= spires[i].h; ++k) {
            set(x, top + k, z, (k == spires[i].h) ? B_CRYSTAL : B_ROCK);
            if (k < 2) { set(x + 1, top + k, z, B_ROCK); set(x, top + k, z + 1, B_ROCK); }
        }
    }

    // ---- satellite rocks
    struct Sat { float x, z, r, y; };
    const Sat sats[2] = {{47.5f, 20.5f, 5.4f, 15.0f}, {17.5f, 46.5f, 4.2f, 20.0f}};
    for (int s = 0; s < 2; ++s) {
        for (int x = 0; x < WSX; ++x)
            for (int z = 0; z < WSZ; ++z) {
                float dx = x - sats[s].x, dz = z - sats[s].z;
                float r = sqrtf(dx * dx + dz * dz);
                float R = sats[s].r * (0.75f + 0.45f * noise2(x * 0.2f, z * 0.2f, seed + 40 + s));
                if (r > R) continue;
                float t = clampf(r / R, 0, 1);
                int topY = (int)lroundf(sats[s].y + 1.8f * (1.0f - t * t) + (noise2(x * 0.2f, z * 0.2f, seed + 50) - 0.5f) * 1.8f);
                int botY = topY - (int)lroundf(5.5f * (1.0f - powf(t, 1.3f)) + 1.0f);
                for (int y = std::max(0, botY); y <= topY; ++y) {
                    int depth = topY - y;
                    uint8_t b = (depth == 0) ? B_REGOLITH : B_ROCK;
                    if (depth == 0 && noise2(x * 0.4f, z * 0.4f, seed + 7) > 0.8f) b = B_CRYSTAL;
                    set(x, y, z, b);
                }
            }
    }

    // ---------------- base camp: leveled plaza on the surface
    const int campX = 30, campZ = 34;
    int tops[81]; int ntop = 0;
    for (int x = campX - 4; x <= campX + 4; ++x)
        for (int z = campZ - 4; z <= campZ + 4; ++z) {
            int ty = topAt(x, z);
            if (ty > 0) tops[ntop++] = ty;
        }
    int campFloor = 18;
    if (ntop) { std::sort(tops, tops + ntop); campFloor = tops[ntop / 2]; }
    for (int x = campX - 4; x <= campX + 4; ++x)
        for (int z = campZ - 4; z <= campZ + 4; ++z) {
            for (int y = campFloor + 1; y < WSY; ++y) set(x, y, z, B_AIR);
            int y = campFloor - 1;
            while (y > 0 && !solid(x, y, z)) { set(x, y, z, B_ROCK); --y; }
            bool rim = (x == campX - 4 || x == campX + 4 || z == campZ - 4 || z == campZ + 4);
            set(x, campFloor, z, rim ? B_STRUT : B_METAL);
        }
    set(campX, campFloor + 1, campZ, B_O2GEN);
    set(campX - 3, campFloor + 1, campZ - 3, B_STRUT);
    set(campX - 3, campFloor + 2, campZ - 3, B_LAMP);
    set(campX + 3, campFloor + 1, campZ + 3, B_STRUT);
    set(campX + 3, campFloor + 2, campZ + 3, B_LAMP);
    set(campX + 2, campFloor + 1, campZ - 2, B_METAL);
    set(campX + 2, campFloor + 2, campZ - 2, B_METAL);

    markAllDirty();
}

void World::findSpawn(V3& out) const {
    int x = 32, z = 36;
    int y = topAt(x, z);
    if (y < 0) { x = 32; z = 32; y = topAt(x, z); }
    out = v3(x + 0.5f, (float)y + 1.02f, z + 0.5f);
}

// ---------------------------------------------------------------- meshing
void World::buildChunk(int cx, int cz, MeshData& out) const {
    out.verts.clear();
    out.idx.clear();
    out.verts.reserve(4096);
    out.idx.reserve(6144);

    int x0 = cx * CHX, z0 = cz * CHZ;
    static const float aoF[4] = {0.56f, 0.72f, 0.86f, 1.0f};

    for (int x = x0; x < x0 + CHX; ++x)
        for (int z = z0; z < z0 + CHZ; ++z)
            for (int y = 0; y < WSY; ++y) {
                uint8_t b = get(x, y, z);
                if (b == B_AIR) continue;
                const BlockDef& bd = blockDef(b);
                for (int f = 0; f < 6; ++f) {
                    const FaceInfo& fi = kFaces[f];
                    int nx = x + fi.n[0], ny = y + fi.n[1], nz = z + fi.n[2];
                    if (solid(nx, ny, nz)) continue;

                    uint8_t tile = (f == 2) ? bd.top : (f == 3 ? bd.bottom : bd.side);
                    float tx = (float)(tile % 8) * 16.0f, ty = (float)(tile / 8) * 16.0f;
                    float u0 = (tx + 0.7f) / 128.0f, u1 = (tx + 15.3f) / 128.0f;
                    float v0 = (ty + 0.7f) / 128.0f, v1 = (ty + 15.3f) / 128.0f;

                    Vtx vs[4];
                    for (int c = 0; c < 4; ++c) {
                        int a = (c == 1 || c == 2) ? 1 : 0;    // along U
                        int bb = (c == 2 || c == 3) ? 1 : 0;   // along V
                        float px = x + fi.o[0] + fi.u[0] * a + fi.v[0] * bb;
                        float py = y + fi.o[1] + fi.u[1] * a + fi.v[1] * bb;
                        float pz = z + fi.o[2] + fi.u[2] * a + fi.v[2] * bb;

                        // ambient occlusion from the 3 neighbours around this vertex
                        int sa = a ? 1 : -1, sb = bb ? 1 : -1;
                        int s1 = solid(nx + fi.u[0] * sa, ny + fi.u[1] * sa, nz + fi.u[2] * sa) ? 1 : 0;
                        int s2 = solid(nx + fi.v[0] * sb, ny + fi.v[1] * sb, nz + fi.v[2] * sb) ? 1 : 0;
                        int sc = solid(nx + fi.u[0] * sa + fi.v[0] * sb, ny + fi.u[1] * sa + fi.v[1] * sb, nz + fi.u[2] * sa + fi.v[2] * sb) ? 1 : 0;
                        int ao = (s1 && s2) ? 0 : (3 - (s1 + s2 + sc));

                        vs[c].x = px; vs[c].y = py; vs[c].z = pz;
                        vs[c].u = a ? u1 : u0;
                        vs[c].v = bb ? v1 : v0;
                        vs[c].shade = bd.emissive > 0.5f ? 1.0f : fi.shade * aoF[ao];
                        vs[c].emis = bd.emissive;
                    }
                    uint32_t base = (uint32_t)out.verts.size();
                    for (int c = 0; c < 4; ++c) out.verts.push_back(vs[c]);
                    out.idx.push_back(base + 0); out.idx.push_back(base + 1); out.idx.push_back(base + 2);
                    out.idx.push_back(base + 0); out.idx.push_back(base + 2); out.idx.push_back(base + 3);
                }
            }
}

void World::markDirtyAround(int x, int y, int z) {
    int cx = x / CHX, cz = z / CHZ;
    auto m = [&](int a, int b) {
        if (a >= 0 && a < NCX && b >= 0 && b < NCZ) dirty_[b * NCX + a] = true;
    };
    m(cx, cz);
    if (x % CHX == 0) m(cx - 1, cz);
    if (x % CHX == CHX - 1) m(cx + 1, cz);
    if (z % CHZ == 0) m(cx, cz - 1);
    if (z % CHZ == CHZ - 1) m(cx, cz + 1);
}

// ---------------------------------------------------------------- raycast (Amanatides & Woo)
RayHit World::raycast(V3 o, V3 d, float maxDist) const {
    RayHit h;
    d = norm(d);
    if (len(d) < 0.5f) return h;

    int x = (int)floorf(o.x), y = (int)floorf(o.y), z = (int)floorf(o.z);
    int sx = d.x > 0 ? 1 : (d.x < 0 ? -1 : 0);
    int sy = d.y > 0 ? 1 : (d.y < 0 ? -1 : 0);
    int sz = d.z > 0 ? 1 : (d.z < 0 ? -1 : 0);
    float tdx = sx ? fabsf(1.0f / d.x) : 1e30f;
    float tdy = sy ? fabsf(1.0f / d.y) : 1e30f;
    float tdz = sz ? fabsf(1.0f / d.z) : 1e30f;
    float tmx = sx ? ((sx > 0 ? (x + 1 - o.x) : (o.x - x)) * tdx) : 1e30f;
    float tmy = sy ? ((sy > 0 ? (y + 1 - o.y) : (o.y - y)) * tdy) : 1e30f;
    float tmz = sz ? ((sz > 0 ? (z + 1 - o.z) : (o.z - z)) * tdz) : 1e30f;
    int nx = 0, ny = 0, nz = 0;
    float t = 0.0f;

    for (int i = 0; i < 800; ++i) {
        uint8_t b = get(x, y, z);
        if (b != B_AIR) {
            h.hit = true; h.x = x; h.y = y; h.z = z;
            h.nx = nx; h.ny = ny; h.nz = nz;
            h.dist = t; h.block = b;
            return h;
        }
        if (tmx < tmy && tmx < tmz) { x += sx; t = tmx; tmx += tdx; nx = -sx; ny = 0; nz = 0; }
        else if (tmy < tmz) { y += sy; t = tmy; tmy += tdy; nx = 0; ny = -sy; nz = 0; }
        else { z += sz; t = tmz; tmz += tdz; nx = 0; ny = 0; nz = -sz; }
        if (t > maxDist) break;
        if (x < 0 || y < 0 || z < 0 || x >= WSX || y >= WSY || z >= WSZ) break;
    }
    return h;
}

// ---------------------------------------------------------------- io
bool World::save(const char* path) const {
    FILE* f = fopen(path, "wb");
    if (!f) return false;
    uint8_t header[8] = {'S', 'I', 'S', 'L', 1, 0, 0, 0};
    fwrite(header, 1, 8, f);
    fwrite(&seed_, 4, 1, f);
    fwrite(data_, 1, sizeof(data_), f);
    fclose(f);
    return true;
}
bool World::load(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    uint8_t header[8];
    if (fread(header, 1, 8, f) != 8 || memcmp(header, "SISL", 4) != 0) { fclose(f); return false; }
    if (fread(&seed_, 4, 1, f) != 1) { fclose(f); return false; }
    if (fread(data_, 1, sizeof(data_), f) != sizeof(data_)) { fclose(f); return false; }
    fclose(f);
    markAllDirty();
    return true;
}
