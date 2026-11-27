// starlib.h — 星屿 / StarIsle : the only "engine SDK" this game needs.
// math, hashing/noise, bitmap font, touch state. Header-only C++11, no deps.
#pragma once
#include <cmath>
#include <cstdarg>
#include <ctime>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <string>
#include <algorithm>

// ---------------------------------------------------------------- math
struct V2 { float x = 0, y = 0; };
struct V3 { float x = 0, y = 0, z = 0; };

inline V3 v3(float x, float y, float z) { V3 r; r.x = x; r.y = y; r.z = z; return r; }
inline V3 operator+(V3 a, V3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
inline V3 operator-(V3 a, V3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
inline V3 operator*(V3 a, float s) { return v3(a.x * s, a.y * s, a.z * s); }
inline V3 operator*(float s, V3 a) { return a * s; }
inline V3 operator/(V3 a, float s) { return v3(a.x / s, a.y / s, a.z / s); }
inline V3& operator+=(V3& a, V3 b) { a = a + b; return a; }
inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(V3 a, V3 b) { return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
inline float len(V3 a) { return sqrtf(dot(a, a)); }
inline V3 norm(V3 a) { float l = len(a); return l > 1e-8f ? a / l : v3(0, 0, 0); }
inline V3 clampv(V3 a, float lo, float hi) { return v3(std::max(lo, std::min(hi, a.x)), std::max(lo, std::min(hi, a.y)), std::max(lo, std::min(hi, a.z))); }
inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline float smoothstepf(float a, float b, float x) { float t = clampf((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t); }
inline float signf(float v) { return v < 0 ? -1.0f : 1.0f; }

struct M4 { float m[16]; }; // column-major, OpenGL style.

inline M4 m4Identity() { M4 r; memset(r.m, 0, sizeof(r.m)); r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1; return r; }
inline M4 m4Mul(const M4& a, const M4& b) {
    M4 r; memset(r.m, 0, sizeof(r.m));
    for (int c = 0; c < 4; ++c)
        for (int rr = 0; rr < 4; ++rr) {
            float s = 0;
            for (int k = 0; k < 4; ++k) s += a.m[k * 4 + rr] * b.m[c * 4 + k];
            r.m[c * 4 + rr] = s;
        }
    return r;
}
inline M4 m4Persp(float fovyDeg, float aspect, float zn, float zf) {
    M4 r; memset(r.m, 0, sizeof(r.m));
    float f = 1.0f / tanf(fovyDeg * 3.14159265f / 360.0f);
    r.m[0] = f / aspect; r.m[5] = f;
    r.m[10] = (zf + zn) / (zn - zf); r.m[11] = -1.0f;
    r.m[14] = (2.0f * zf * zn) / (zn - zf);
    return r;
}
inline M4 m4RotX(float a) {
    M4 r = m4Identity(); float c = cosf(a), s = sinf(a);
    r.m[5] = c; r.m[6] = s; r.m[9] = -s; r.m[10] = c; return r;
}
inline M4 m4RotY(float a) {
    M4 r = m4Identity(); float c = cosf(a), s = sinf(a);
    r.m[0] = c; r.m[2] = -s; r.m[8] = s; r.m[10] = c; return r;
}
inline M4 m4Translate(V3 t) { M4 r = m4Identity(); r.m[12] = t.x; r.m[13] = t.y; r.m[14] = t.z; return r; }
inline M4 m4LookAt(V3 eye, V3 center, V3 up) {
    V3 f = norm(center - eye), s = norm(cross(f, up)), u = cross(s, f);
    M4 r = m4Identity();
    r.m[0] = s.x; r.m[4] = s.y; r.m[8] = s.z;
    r.m[1] = u.x; r.m[5] = u.y; r.m[9] = u.z;
    r.m[2] = -f.x; r.m[6] = -f.y; r.m[10] = -f.z;
    r.m[12] = -dot(s, eye); r.m[13] = -dot(u, eye); r.m[14] = dot(f, eye);
    return r;
}
inline M4 m4Invert(const M4& mm) {
    const float* m = mm.m;
    float inv[16];
    inv[0] = m[5] * m[10] * m[15] - m[5] * m[11] * m[14] - m[9] * m[6] * m[15] + m[9] * m[7] * m[14] + m[13] * m[6] * m[11] - m[13] * m[7] * m[10];
    inv[4] = -m[4] * m[10] * m[15] + m[4] * m[11] * m[14] + m[8] * m[6] * m[15] - m[8] * m[7] * m[14] - m[12] * m[6] * m[11] + m[12] * m[7] * m[10];
    inv[8] = m[4] * m[9] * m[15] - m[4] * m[11] * m[13] - m[8] * m[5] * m[15] + m[8] * m[7] * m[13] + m[12] * m[5] * m[11] - m[12] * m[7] * m[9];
    inv[12] = -m[4] * m[9] * m[14] + m[4] * m[10] * m[13] + m[8] * m[5] * m[14] - m[8] * m[6] * m[13] - m[12] * m[5] * m[10] + m[12] * m[6] * m[9];
    inv[1] = -m[1] * m[10] * m[15] + m[1] * m[11] * m[14] + m[9] * m[2] * m[15] - m[9] * m[3] * m[14] - m[13] * m[2] * m[11] + m[13] * m[3] * m[10];
    inv[5] = m[0] * m[10] * m[15] - m[0] * m[11] * m[14] - m[8] * m[2] * m[15] + m[8] * m[3] * m[14] + m[12] * m[2] * m[11] - m[12] * m[3] * m[10];
    inv[9] = -m[0] * m[9] * m[15] + m[0] * m[11] * m[13] + m[8] * m[1] * m[15] - m[8] * m[3] * m[13] - m[12] * m[1] * m[11] + m[12] * m[3] * m[9];
    inv[13] = m[0] * m[9] * m[14] - m[0] * m[10] * m[13] - m[8] * m[1] * m[14] + m[8] * m[2] * m[13] + m[12] * m[1] * m[10] - m[12] * m[2] * m[9];
    inv[2] = m[1] * m[6] * m[15] - m[1] * m[7] * m[14] - m[5] * m[2] * m[15] + m[5] * m[3] * m[14] + m[13] * m[2] * m[7] - m[13] * m[3] * m[6];
    inv[6] = -m[0] * m[6] * m[15] + m[0] * m[7] * m[14] + m[4] * m[2] * m[15] - m[4] * m[3] * m[14] - m[12] * m[2] * m[7] + m[12] * m[3] * m[6];
    inv[10] = m[0] * m[5] * m[15] - m[0] * m[7] * m[13] - m[4] * m[1] * m[15] + m[4] * m[3] * m[13] + m[12] * m[1] * m[7] - m[12] * m[3] * m[5];
    inv[14] = -m[0] * m[5] * m[14] + m[0] * m[6] * m[13] + m[4] * m[1] * m[14] - m[4] * m[2] * m[13] - m[12] * m[1] * m[6] + m[12] * m[2] * m[5];
    inv[3] = -m[1] * m[6] * m[11] + m[1] * m[7] * m[10] + m[5] * m[2] * m[11] - m[5] * m[3] * m[10] - m[9] * m[2] * m[7] + m[9] * m[3] * m[6];
    inv[7] = m[0] * m[6] * m[11] - m[0] * m[7] * m[10] - m[4] * m[2] * m[11] + m[4] * m[3] * m[10] + m[8] * m[2] * m[7] - m[8] * m[3] * m[6];
    inv[11] = -m[0] * m[5] * m[11] + m[0] * m[7] * m[9] + m[4] * m[1] * m[11] - m[4] * m[3] * m[9] - m[8] * m[1] * m[7] + m[8] * m[3] * m[5];
    inv[15] = m[0] * m[5] * m[10] - m[0] * m[6] * m[9] - m[4] * m[1] * m[10] + m[4] * m[2] * m[9] + m[8] * m[1] * m[6] - m[8] * m[2] * m[5];
    float det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
    M4 r; memset(r.m, 0, sizeof(r.m));
    if (fabsf(det) < 1e-12f) return m4Identity();
    det = 1.0f / det;
    for (int i = 0; i < 16; ++i) r.m[i] = inv[i] * det;
    return r;
}
inline V3 m4Point(const M4& a, V3 p) {
    float x = a.m[0] * p.x + a.m[4] * p.y + a.m[8] * p.z + a.m[12];
    float y = a.m[1] * p.x + a.m[5] * p.y + a.m[9] * p.z + a.m[13];
    float z = a.m[2] * p.x + a.m[6] * p.y + a.m[10] * p.z + a.m[14];
    return v3(x, y, z);
}

// ---------------------------------------------------------------- hash & noise
inline uint32_t hashU(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x;
}
inline uint32_t hash3i(int x, int y, int z, uint32_t seed = 0) {
    uint32_t h = hashU((uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u ^ seed);
    return h;
}
inline float hash3f(int x, int y, int z, uint32_t seed = 0) {
    return (float)(hash3i(x, y, z, seed) & 0xffffff) / 16777216.0f;
}
inline float noise2(float x, float y, uint32_t seed = 0) {
    int ix = (int)floorf(x), iy = (int)floorf(y);
    float fx = x - ix, fy = y - iy;
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
    float a = hash3f(ix, iy, 0, seed), b = hash3f(ix + 1, iy, 0, seed);
    float c = hash3f(ix, iy + 1, 0, seed), d = hash3f(ix + 1, iy + 1, 0, seed);
    return lerpf(lerpf(a, b, fx), lerpf(c, d, fx), fy);
}
inline float noise3(float x, float y, float z, uint32_t seed = 0) {
    int ix = (int)floorf(x), iy = (int)floorf(y), iz = (int)floorf(z);
    float fx = x - ix, fy = y - iy, fz = z - iz;
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy); fz = fz * fz * (3 - 2 * fz);
    float n000 = hash3f(ix, iy, iz, seed), n100 = hash3f(ix + 1, iy, iz, seed);
    float n010 = hash3f(ix, iy + 1, iz, seed), n110 = hash3f(ix + 1, iy + 1, iz, seed);
    float n001 = hash3f(ix, iy, iz + 1, seed), n101 = hash3f(ix + 1, iy, iz + 1, seed);
    float n011 = hash3f(ix, iy + 1, iz + 1, seed), n111 = hash3f(ix + 1, iy + 1, iz + 1, seed);
    float x00 = lerpf(n000, n100, fx), x10 = lerpf(n010, n110, fx);
    float x01 = lerpf(n001, n101, fx), x11 = lerpf(n011, n111, fx);
    return lerpf(lerpf(x00, x10, fy), lerpf(x01, x11, fy), fz);
}
inline float fbm2(float x, float y, int oct, uint32_t seed = 0) {
    float s = 0, a = 0.5f;
    for (int i = 0; i < oct; ++i) { s += a * noise2(x, y, seed + i * 91u); x *= 2.03f; y *= 2.03f; a *= 0.5f; }
    return s;
}

// ---------------------------------------------------------------- bitmap font 5x7
struct Font {
    // rows[y] bit4..bit0 = left..right pixel of the 5-wide glyph
    uint8_t g[96][7];
    bool ready = false;

    void setGlyph(int ch, const char* const rows[7]) {
        if (ch < 32 || ch > 127) return;
        int idx = ch - 32;
        for (int y = 0; y < 7; ++y) {
            uint8_t bits = 0;
            const char* s = rows[y];
            for (int x = 0; x < 5 && s[x]; ++x) if (s[x] == '1' || s[x] == '#') bits |= (uint8_t)(1u << (4 - x));
            g[idx][y] = bits;
        }
    }
#define GL(ch, a, b, c, d, e, f, h) { const char* r[7] = {a, b, c, d, e, f, h}; setGlyph(ch, r); }
    void init() {
        if (ready) return; ready = true;
        memset(g, 0, sizeof(g));
        GL(' ', "00000", "00000", "00000", "00000", "00000", "00000", "00000");
        GL('A', "01110", "10001", "10001", "11111", "10001", "10001", "10001");
        GL('B', "11110", "10001", "11110", "11111", "10001", "10001", "01110");
        GL('C', "01110", "10001", "10000", "10000", "10000", "10001", "01110");
        GL('D', "11100", "10010", "10001", "10001", "10001", "10010", "11100");
        GL('E', "11111", "10000", "11110", "10000", "11110", "10000", "11111");
        GL('F', "11111", "10000", "11110", "10000", "10000", "10000", "10000");
        GL('G', "01110", "10001", "10000", "10111", "10001", "10001", "01111");
        GL('H', "10001", "10001", "10001", "11111", "10001", "10001", "10001");
        GL('I', "01110", "00100", "00100", "01110", "00100", "00100", "01110");
        GL('J', "00111", "00100", "00100", "00100", "00100", "00101", "01110");
        GL('K', "10001", "10010", "10100", "11000", "10100", "10010", "10001");
        GL('L', "10000", "10000", "10000", "10000", "10000", "10000", "11111");
        GL('M', "10001", "11011", "10101", "10101", "10001", "10001", "10001");
        GL('N', "10001", "11001", "10101", "10011", "10001", "10001", "10001");
        GL('O', "01110", "10001", "10001", "10001", "10001", "10001", "01110");
        GL('P', "11110", "10001", "10001", "11110", "10000", "10000", "10000");
        GL('Q', "01110", "10001", "10001", "10001", "10101", "10010", "01100");
        GL('R', "11110", "10001", "10001", "11110", "10100", "10010", "10001");
        GL('S', "01111", "10000", "10000", "01110", "00001", "00001", "11110");
        GL('T', "11111", "00100", "00100", "00100", "00100", "00100", "00100");
        GL('U', "10001", "10001", "10001", "10001", "10001", "10001", "01110");
        GL('V', "10001", "10001", "10001", "10001", "10001", "01010", "00100");
        GL('W', "10001", "10001", "10001", "10101", "10101", "11011", "10001");
        GL('X', "10001", "10001", "01010", "00100", "01010", "10001", "10001");
        GL('Y', "10001", "10001", "01010", "00100", "00100", "00100", "00100");
        GL('Z', "11111", "00001", "00010", "00100", "01000", "10000", "11111");
        GL('0', "01110", "10001", "10011", "10101", "11001", "10001", "01110");
        GL('1', "00100", "01100", "00100", "00100", "00100", "00100", "01110");
        GL('2', "01110", "10001", "00001", "00010", "00100", "01001", "11110");
        GL('3', "11110", "00001", "00001", "01110", "00001", "00001", "11110");
        GL('4', "00010", "00110", "01010", "10010", "11111", "00010", "00010");
        GL('5', "11111", "10000", "11110", "00001", "00001", "10001", "01110");
        GL('6', "00110", "01001", "10000", "10111", "10001", "10001", "01110");
        GL('7', "11111", "00001", "00010", "00100", "01000", "10000", "10000");
        GL('8', "01110", "10001", "10001", "01110", "10001", "10001", "01110");
        GL('9', "01110", "10001", "10001", "01111", "00001", "00001", "01110");
        GL('.', "00000", "00000", "00000", "00000", "00000", "01100", "01100");
        GL(':', "00000", "01100", "01100", "00000", "01100", "01100", "00000");
        GL('-', "00000", "00000", "00000", "11111", "00000", "00000", "00000");
        GL('/', "00001", "00010", "00100", "00100", "01000", "10000", "10000");
        GL('%', "11001", "11011", "00010", "00100", "01000", "11011", "10011");
        GL('+', "00000", "00100", "00100", "11111", "00100", "00100", "00000");
        GL('!', "00100", "00100", "00100", "00100", "00100", "00000", "00100");
        GL('?', "01110", "00001", "00010", "00100", "01110", "00000", "00100");
        GL('x', "10001", "01010", "00100", "00000", "00100", "01010", "10001");
        GL('<', "00001", "00010", "00100", "01000", "00100", "00010", "00001");
        GL('>', "10000", "01000", "00100", "00010", "00100", "01000", "10000");
        GL('=', "00000", "11111", "00000", "11111", "00000", "00000", "00000");
    }
#undef GL
};

// ---------------------------------------------------------------- utf8
// decode one codepoint starting at i, advancing i past the sequence
inline uint32_t utf8Next(const std::string& s, size_t& i) {
    unsigned char c = (unsigned char)s[i];
    if (c < 0x80) { ++i; return c; }
    int n = 0; uint32_t cp = 0;
    if ((c & 0xE0) == 0xC0) { n = 1; cp = c & 0x1F; }
    else if ((c & 0xF0) == 0xE0) { n = 2; cp = c & 0x0F; }
    else if ((c & 0xF8) == 0xF0) { n = 3; cp = c & 0x07; }
    else { ++i; return 0xFFFD; }
    if (i + n >= s.size()) { i = s.size(); return 0xFFFD; }
    for (int k = 1; k <= n; ++k) {
        unsigned char cc = (unsigned char)s[i + k];
        cp = (cp << 6) | (cc & 0x3F);
    }
    i += n + 1;
    return cp;
}
inline bool isWideCp(uint32_t cp) { return cp >= 0x2E80; }

// ---------------------------------------------------------------- input
struct TouchEvent { int type; int id; float x, y; }; // type: 0=down 1=move 2=up ; x,y normalized 0..1
struct InputFrame {
    std::vector<TouchEvent> touches;
    int width = 0, height = 0;
};

// ---------------------------------------------------------------- misc
inline std::string fmt(const char* f, ...) {
    char buf[256];
    va_list ap;
    va_start(ap, f);
    vsnprintf(buf, sizeof(buf), f, ap);
    va_end(ap);
    return std::string(buf);
}
