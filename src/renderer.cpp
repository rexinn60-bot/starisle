// renderer.cpp
#include "renderer.h"
#include "cjkfont.h"
#include <cstdio>
#include <cstdarg>

static GLuint compile(const char* vs, const char* fs, const char* tag, std::string* err) {
    auto mk = [&](GLenum type, const char* src) -> GLuint {
        GLuint s = glCreateShader(type);
        glShaderSource(s, 1, &src, NULL);
        glCompileShader(s);
        GLint ok = 0;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[2048]; glGetShaderInfoLog(s, sizeof(log), NULL, log);
            if (err) *err += std::string(tag) + " shader: " + log + "\n";
            fprintf(stderr, "[%s] %s\n", tag, log);
            glDeleteShader(s);
            return 0;
        }
        return s;
    };
    GLuint v = mk(GL_VERTEX_SHADER, vs), f = mk(GL_FRAGMENT_SHADER, fs);
    if (!v || !f) return 0;
    GLuint p = glCreateProgram();
    glAttachShader(p, v); glAttachShader(p, f); glLinkProgram(p);
    GLint ok = 0; glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[2048]; glGetProgramInfoLog(p, sizeof(log), NULL, log);
        if (err) *err += std::string(tag) + " link: " + log + "\n";
        fprintf(stderr, "[%s link] %s\n", tag, log);
        glDeleteProgram(p); p = 0;
    }
    glDeleteShader(v); glDeleteShader(f);
    return p;
}

// ---------------------------------------------------------------- shaders
static const char* kSkyVS = R"(#version 300 es
layout(location=0) in vec2 aPos;
out vec2 vNdc;
void main(){ vNdc = aPos; gl_Position = vec4(aPos, 1.0, 1.0); }
)";

static const char* kSkyFS = R"(#version 300 es
precision highp float;
in vec2 vNdc;
uniform mat4 uInvVP;
uniform vec3 uCam;
uniform float uTime;
uniform float uSpin;
out vec4 fragColor;

float hash31(vec3 p){
  p = fract(p * 0.3183099 + vec3(0.71, 0.113, 0.419));
  p *= 17.0;
  return fract(p.x * p.y * p.z * (p.x + p.y + p.z));
}
float noise3(vec3 x){
  vec3 i = floor(x); vec3 f = fract(x);
  f = f*f*(3.0-2.0*f);
  float n000=hash31(i), n100=hash31(i+vec3(1,0,0)), n010=hash31(i+vec3(0,1,0)), n110=hash31(i+vec3(1,1,0));
  float n001=hash31(i+vec3(0,0,1)), n101=hash31(i+vec3(1,0,1)), n011=hash31(i+vec3(0,1,1)), n111=hash31(i+vec3(1,1,1));
  float a = mix(mix(n000,n100,f.x), mix(n010,n110,f.x), f.y);
  float b = mix(mix(n001,n101,f.x), mix(n011,n111,f.x), f.y);
  return mix(a,b,f.z);
}

void main(){
  vec4 wp = uInvVP * vec4(vNdc, 1.0, 1.0);
  vec3 dir = normalize(wp.xyz / wp.w - uCam);
  float cs = cos(uSpin), sn = sin(uSpin);
  vec3 dirS = vec3(dir.x * cs - dir.z * sn, dir.y, dir.x * sn + dir.z * cs);

  vec3 col = vec3(0.008, 0.010, 0.020);

  // ---- faint dust, no neon nebula
  float n = noise3(dirS*3.2)*0.70 + noise3(dirS*8.0)*0.30;
  col += vec3(0.048, 0.044, 0.078) * pow(n, 3.2) * 0.42;

  // ---- stars
  vec3 sp = dirS * 190.0;
  vec3 cell = floor(sp);
  vec3 f = fract(sp) - 0.5;
  float h = hash31(cell);
  vec3 off = vec3(hash31(cell+1.7), hash31(cell+3.3), hash31(cell+5.9)) - 0.5;
  float sd0 = length(f - off*0.70);
  float star = smoothstep(0.33, 0.0, sd0) * step(0.958, h);
  float tw = 0.72 + 0.28*sin(uTime*1.6 + h*63.0);
  col += vec3(0.86,0.91,1.0) * star * tw * (0.55 + 1.25*hash31(cell+9.1));
  col += vec3(1.0,0.97,0.90) * pow(star, 3.0) * 0.72 * step(0.988, h);

  // ---------------------------------------------------------------- the sun: a huge disc
  vec3 sunDir = normalize(vec3(-0.62, 0.115, 0.78));
  float cang = clamp(dot(dir, sunDir), -1.0, 1.0);
  float ang = acos(cang);
  float sunR = 0.155;
  float sdisc = smoothstep(sunR, sunR*0.93, ang);
  // hot white core, warm limb, then a couple of wide-ish corona shells
  float limb = smoothstep(sunR*0.62, sunR*1.00, ang);
  vec3 core = vec3(1.00, 0.985, 0.950) * 2.30;
  vec3 edge = vec3(1.00, 0.760, 0.430) * 1.05;
  col += mix(core, edge, limb*0.62) * sdisc;
  col += vec3(1.00,0.82,0.55) * pow(max(cang,0.0), 150.0) * 0.95;
  col += vec3(1.00,0.72,0.42) * pow(max(cang,0.0), 26.0)  * 0.20;
  col += vec3(0.86,0.88,1.00) * pow(max(cang,0.0), 7.0)   * 0.055;

  vec3 L = sunDir;
  float bestT = 1e9;
  vec3 bestCol = vec3(0.0);

  // ---------------------------------------------------------------- Neptune, deep blue
  vec3 npc = normalize(vec3(0.46, 0.255, -0.86)) * 1150.0;
  float nrad = 285.0;
  {
    float b = dot(dir, npc);
    float c2 = dot(npc, npc) - nrad*nrad;
    float disc2 = b*b - c2;
    if (disc2 > 0.0) {
      float t = b - sqrt(disc2);
      if (t > 0.0 && t < bestT) {
        vec3 hit = dir * t;
        vec3 nrm = normalize(hit - npc);
        float mu = dot(nrm, L);
        vec3 lc = hit / nrad;
        float lat = asin(clamp(lc.y, -1.0, 1.0));
        float lon = atan(lc.z, lc.x + 0.0001) + uTime * 0.010;
        float shear = sin(lat*8.0)*0.30;
        float bandA = noise3(vec3(lon*1.2 + shear, lat*6.4, 2.7));
        float bandB = noise3(vec3(lon*3.4 + shear*1.5, lat*16.0, 5.1));
        float bandC = noise3(vec3(lon*8.4 + shear*2.2, lat*36.0, 8.3));
        float turb = bandA*0.60 + bandB*0.28 + bandC*0.12;
        float st1 = sin(lat*13.0 + turb*4.6);
        vec3 belt = vec3(0.045, 0.115, 0.300);
        vec3 zone = vec3(0.130, 0.330, 0.640);
        vec3 cirr = vec3(0.520, 0.720, 0.920);
        vec3 base = mix(belt, zone, smoothstep(-0.55, 0.55, st1));
        base = mix(base, cirr, smoothstep(0.62, 0.98, sin(lat*28.0 + bandB*5.0)) * (0.20 + 0.38*turb));
        base *= 0.85 + 0.25*turb;
        vec2 stp = vec2((lon + 0.35)*cos(lat*0.9), lat*1.85 - 0.42);
        float spot = exp(-(stp.x*stp.x*3.0 + stp.y*stp.y*7.5));
        base = mix(base, vec3(0.020, 0.055, 0.170), spot*0.80);
        // night side stays readable instead of collapsing into a black hole
        float lit = 0.34 + 0.66*smoothstep(-0.25, 0.30, mu);
        float limb = pow(1.0 - clamp(dot(nrm, -dir), 0.0, 1.0), 2.4);
        vec3 pc = base * lit;
        pc = mix(pc, vec3(0.12, 0.28, 0.50), limb*0.30);
        bestT = t; bestCol = pc;
      }
    }
    float dd = dot(npc, npc) - b*b;
    if (dd > 0.0 && b > 0.0) {
      float gap = sqrt(dd) - nrad;
      if (gap > 0.0 && gap < 70.0) {
        vec3 haze = vec3(0.22,0.50,0.95) * exp(-gap/9.0) * 0.30;
        if (bestT < 1e8) bestCol += haze*0.35; else col += haze;
      }
    }
  }

  // ---------------------------------------------------------------- Saturn, ringed
  vec3 spc = normalize(vec3(0.82, 0.14, 0.55)) * 940.0;
  float srad = 215.0;
  vec3 rn2 = normalize(vec3(0.42, 0.74, -0.52));
  float ringT = 1e9;
  vec3 ringC = vec3(0.0);
  float ringA = 0.0;
  {
    float b = dot(dir, spc);
    float c2 = dot(spc, spc) - srad*srad;
    float disc2 = b*b - c2;
    if (disc2 > 0.0) {
      float t = b - sqrt(disc2);
      if (t > 0.0) {
        vec3 hit = dir * t;
        vec3 nrm = normalize(hit - spc);
        float mu = dot(nrm, L);
        vec3 lc = hit / srad;
        float lat = asin(clamp(lc.y, -1.0, 1.0));
        float lon = atan(lc.z, lc.x + 0.0001) + uTime * 0.008;
        float bandA = noise3(vec3(lon*1.4, lat*7.0, 1.7));
        float bandB = noise3(vec3(lon*4.0, lat*18.0, 4.3));
        float st1 = sin(lat*11.0 + bandA*3.4);
        float st2 = sin(lat*24.0 + bandB*4.0);
        vec3 belt = vec3(0.500, 0.395, 0.240);
        vec3 zone = vec3(0.820, 0.700, 0.480);
        vec3 acc  = vec3(0.930, 0.860, 0.660);
        vec3 base = mix(belt, zone, smoothstep(-0.60, 0.60, st1));
        base = mix(base, acc, smoothstep(0.55, 0.95, st2) * 0.55);
        base *= 0.88 + 0.22*bandA;
        float lit = 0.32 + 0.68*smoothstep(-0.22, 0.32, mu);
        float limb = pow(1.0 - clamp(dot(nrm, -dir), 0.0, 1.0), 2.4);
        vec3 pc = base * lit;
        pc = mix(pc, vec3(0.55, 0.48, 0.34), limb*0.45);
        if (t < bestT) { bestT = t; bestCol = pc; }
        // rings occluded by the globe are handled below with ringT vs bestT
      }
    }
    float denom = dot(dir, rn2);
    if (abs(denom) > 1e-4) {
      float tr = dot(spc, rn2) / denom;
      if (tr > 0.0) {
        vec3 rp = dir*tr - spc;
        float rad = length(rp);
        float a0 = srad*1.45, a1 = srad*2.50;
        if (rad > a0 && rad < a1) {
          float u = (rad - a0)/(a1 - a0);
          float bands = 0.55 + 0.45*noise3(vec3(u*70.0, 0.0, 0.0));
          bands *= 0.70 + 0.30*noise3(vec3(u*14.0, 3.0, 1.0));
          // Cassini division
          float cd = 1.0 - 0.80*smoothstep(0.10, 0.03, abs(u - 0.64));
          bands *= cd;
          bands *= smoothstep(0.0, 0.06, u) * smoothstep(1.0, 0.93, u);
          vec3 rc = mix(vec3(0.60,0.53,0.40), vec3(0.92,0.86,0.72), smoothstep(0.15, 0.88, u));
          float sunOnRing = 0.60 + 0.40*abs(dot(L, rn2));
          ringT = tr; ringC = rc*sunOnRing; ringA = bands*0.62*sunOnRing;
        }
      }
    }
  }

  if (bestT < 1e8) col = bestCol;
  // rings in front of the globe (or of empty sky) paint over whatever is behind
  if (ringA > 0.0 && ringT < bestT) col = mix(col, ringC, clamp(ringA, 0.0, 1.0));

  // subtle vignette so HUD reads well
  float vig = distance(vNdc, vec2(0.0)) * 0.55;
  col *= 1.0 - 0.35*vig*vig;
  fragColor = vec4(col, 1.0);
}
)";

static const char* kWorldVS = R"(#version 300 es
layout(location=0) in vec3 aPos;
layout(location=1) in vec2 aUV;
layout(location=2) in vec2 aShade;
uniform mat4 uVP;
out vec2 vUV;
out vec2 vShade;
out vec3 vWPos;
void main(){
  vUV = aUV; vShade = aShade; vWPos = aPos;
  gl_Position = uVP * vec4(aPos, 1.0);
}
)";

static const char* kWorldFS = R"(#version 300 es
precision mediump float;
in vec2 vUV;
in vec2 vShade;
in vec3 vWPos;
uniform sampler2D uTex;
uniform vec3 uCam;
uniform float uTime;
out vec4 fragColor;
void main(){
  vec4 t = texture(uTex, vUV);
  vec3 base = t.rgb;
  vec3 c = base * vShade.x;
  c += base * vShade.y * 1.25;
  // altitude haze: distant blocks fade toward space
  float d = length(vWPos - uCam);
  float haze = smoothstep(45.0, 130.0, d) * 0.22;
  c = mix(c, vec3(0.030, 0.038, 0.075), haze);
  fragColor = vec4(c, 1.0);
}
)";

static const char* kUiVS = R"(#version 300 es
layout(location=0) in vec2 aPos;
layout(location=1) in vec2 aUV;
layout(location=2) in vec4 aColor;
uniform mat4 uProj;
out vec2 vUV;
out vec4 vColor;
void main(){ vUV = aUV; vColor = aColor; gl_Position = uProj * vec4(aPos, 0.0, 1.0); }
)";

static const char* kUiFS = R"(#version 300 es
precision mediump float;
in vec2 vUV;
in vec4 vColor;
uniform sampler2D uTex;
out vec4 fragColor;
void main(){ fragColor = texture(uTex, vUV) * vColor; }
)";

static const char* kLineVS = R"(#version 300 es
layout(location=0) in vec3 aPos;
uniform mat4 uVP;
void main(){ gl_Position = uVP * vec4(aPos, 1.0); }
)";

static const char* kLineFS = R"(#version 300 es
precision mediump float;
uniform vec4 uColor;
out vec4 fragColor;
void main(){ fragColor = uColor; }
)";

static const char* kQuadVS = R"(#version 300 es
layout(location=0) in vec3 aPos;
layout(location=1) in vec2 aUV;
uniform mat4 uVP;
out vec2 vUV;
void main(){ vUV = aUV; gl_Position = uVP * vec4(aPos, 1.0); }
)";

static const char* kQuadFS = R"(#version 300 es
precision mediump float;
in vec2 vUV;
uniform sampler2D uTex;
out vec4 fragColor;
void main(){
  vec4 t = texture(uTex, vUV);
  if (t.a < 0.045) discard;
  fragColor = vec4(0.062, 0.070, 0.092, 0.72);
}
)";

// ---------------------------------------------------------------- atlas art
static inline uint8_t h2(int x, int y, int s) {
    return (uint8_t)(hash3i(x, y, s) & 0xff);
}
struct Pix {
    std::vector<uint8_t>& p;
    int w;
    void set(int x, int y, float r, float g, float b, float a = 1.0f) {
        if (x < 0 || y < 0 || x >= w || y >= w) return;
        size_t i = (size_t)(y * w + x) * 4;
        p[i + 0] = (uint8_t)(clampf(r, 0, 1) * 255);
        p[i + 1] = (uint8_t)(clampf(g, 0, 1) * 255);
        p[i + 2] = (uint8_t)(clampf(b, 0, 1) * 255);
        p[i + 3] = (uint8_t)(clampf(a, 0, 1) * 255);
    }
};

void Renderer::buildAtlas() {
    const int S = 128, T = 16;
    std::vector<uint8_t> img(S * S * 4, 0);
    Pix px{img, S};
    auto tile = [&](int id, int x, int y, float r, float g, float b) { px.set(id % 8 * T + x, id / 8 * T + y, r, g, b); };

    // 0 regolith top
    for (int y = 0; y < T; ++y) for (int x = 0; x < T; ++x) {
        float n = h2(x, y, 11) / 255.0f;
        float v = 0.94f + 0.14f * n;
        if (h2(x / 2, y / 2, 12) > 236) v *= 0.90f;
        float cr = ((x - 5) * (x - 5) + (y - 6) * (y - 6));
        if (cr < 5) v *= 0.62f;
        tile(0, x, y, 0.66f * v, 0.60f * v, 0.72f * v);
    }
    // 1 regolith side
    for (int y = 0; y < T; ++y) for (int x = 0; x < T; ++x) {
        float n = h2(x, y, 21) / 255.0f;
        float v = 0.92f + 0.16f * n;
        float strat = (y % 5 == 0) ? 0.72f : 1.0f;
        tile(1, x, y, 0.52f * v * strat, 0.47f * v * strat, 0.60f * v * strat);
    }
    // 2 rock
    for (int y = 0; y < T; ++y) for (int x = 0; x < T; ++x) {
        float n = h2(x, y, 31) / 255.0f;
        float v = 0.85f + 0.30f * n;
        if (h2(x, y, 32) > 226) v *= 1.25f;
        tile(2, x, y, 0.36f * v, 0.35f * v, 0.49f * v);
    }
    // 3 rock dark
    for (int y = 0; y < T; ++y) for (int x = 0; x < T; ++x) {
        float n = h2(x, y, 41) / 255.0f;
        float v = 0.82f + 0.3f * n;
        tile(3, x, y, 0.25f * v, 0.24f * v, 0.35f * v);
    }
    // 4 ice
    for (int y = 0; y < T; ++y) for (int x = 0; x < T; ++x) {
        float n = h2(x, y, 51) / 255.0f;
        float v = 0.92f + 0.16f * n;
        float line = (abs(y - x) < 1 && h2(x, 3, 52) > 140) ? 1.35f : 1.0f;
        tile(4, x, y, 0.52f * v * line, 0.76f * v * line, 0.92f * v * line);
    }
    // 5 crystal
    for (int y = 0; y < T; ++y) for (int x = 0; x < T; ++x) {
        float n = h2(x, y, 61) / 255.0f;
        tile(5, x, y, 0.06f + 0.06f * n, 0.16f + 0.10f * n, 0.22f + 0.12f * n);
    }
    for (int shard = 0; shard < 3; ++shard) {
        int cx = 3 + shard * 5, cy = 4 + (shard % 2) * 5;
        for (int y = 0; y < 9; ++y) {
            int halfw = (4 - std::abs(y - 4)) / 2 + 1;
            for (int x = -halfw; x <= halfw; ++x) {
                float t = 1.0f - (float)std::abs(y - 4) / 5.0f;
                tile(5, cx + x, cy + y, 0.30f + 0.55f * t, 0.85f + 0.15f * t, 0.95f + 0.05f * t);
            }
        }
    }
    // 6 metal
    for (int y = 0; y < T; ++y) for (int x = 0; x < T; ++x) {
        float n = h2(x / 3, y, 71) / 255.0f;
        float v = 0.88f + 0.18f * n;
        float edge = (x == 0 || y == 0 || x == T - 1 || y == T - 1) ? 0.55f : 1.0f;
        tile(6, x, y, 0.40f * v * edge, 0.44f * v * edge, 0.51f * v * edge);
    }
    for (int i = 0; i < 4; ++i) { tile(6, 2 + (i % 2) * 11, 2 + (i / 2) * 11, 0.92f, 0.95f, 1.0f); }
    // 7 metal plate
    for (int y = 0; y < T; ++y) for (int x = 0; x < T; ++x) {
        float n = h2(x, y, 81) / 255.0f;
        float v = 0.86f + 0.2f * n;
        float seam = (x == 7 || x == 8 || y == 7 || y == 8) ? 0.45f : 1.0f;
        tile(7, x, y, 0.36f * v * seam, 0.41f * v * seam, 0.48f * v * seam);
    }
    // 8 glass
    for (int y = 0; y < T; ++y) for (int x = 0; x < T; ++x) {
        float n = h2(x, y, 91) / 255.0f;
        float frame = (x == 0 || y == 0 || x == T - 1 || y == T - 1) ? 0.55f : 1.0f;
        float shine = (x + y > 20 && x + y < 26) ? 1.5f : 1.0f;
        tile(8, x, y, 0.30f * n * frame * shine + 0.10f, 0.62f * n * frame * shine + 0.12f, 0.70f * frame * shine + 0.10f);
    }
    // 9 lamp
    for (int y = 0; y < T; ++y) for (int x = 0; x < T; ++x) {
        float d = sqrtf((float)((x - 8) * (x - 8) + (y - 8) * (y - 8)));
        float glow = clampf(1.0f - d / 9.0f, 0, 1);
        float v = 0.18f + 0.9f * glow * glow;
        tile(9, x, y, 0.95f * v + 0.05f, 0.92f * v + 0.05f, 0.72f * v + 0.12f);
    }
    // 10 o2 generator
    for (int y = 0; y < T; ++y) for (int x = 0; x < T; ++x) {
        float n = h2(x, y, 101) / 255.0f;
        float v = 0.75f + 0.25f * n;
        tile(10, x, y, 0.30f * v, 0.34f * v, 0.40f * v);
    }
    for (int y = 0; y < T; ++y) for (int x = 0; x < T; ++x) {
        float d = sqrtf((float)((x - 8) * (x - 8) + (y - 8) * (y - 8)));
        float ring = (d > 3.4f && d < 5.0f) ? 1.0f : 0.0f;
        if (ring > 0) tile(10, x, y, 0.30f, 0.95f, 0.95f);
        float core = clampf(1.0f - d / 3.5f, 0, 1);
        if (core > 0) tile(10, x, y, 0.15f + 0.4f * core, 0.7f + 0.3f * core, 0.85f + 0.15f * core);
    }
    // 11 strut
    for (int y = 0; y < T; ++y) for (int x = 0; x < T; ++x) {
        float n = h2(x, y, 111) / 255.0f;
        float rib = (x % 4 == 0) ? 1.25f : 1.0f;
        float v = (0.78f + 0.22f * n) * rib;
        tile(11, x, y, 0.30f * v, 0.33f * v, 0.40f * v);
    }

    glGenTextures(1, &atlas_);
    glBindTexture(GL_TEXTURE_2D, atlas_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, S, S, 0, GL_RGBA, GL_UNSIGNED_BYTE, img.data());
}

void Renderer::buildUiTexture() {
    const int CW = 136, CH2 = 64;
    std::vector<uint8_t> img(CW * CH2 * 4, 0);
    Pix px{img, CW};
    // white strip at the right edge (used for solid rects)
    for (int y = 0; y < CH2; ++y) for (int x = 128; x < 136; ++x) px.set(x, y, 1, 1, 1, 1);
    for (int ch = 32; ch < 96; ++ch) {
        int idx = ch - 32, col = idx % 16, row = idx / 16;
        int x0 = col * 8 + 1, y0 = row * 8;
        for (int y = 0; y < 7; ++y) for (int x = 0; x < 5; ++x) {
            if (font.g[(ch - 32)][y] & (1u << (4 - x))) px.set(x0 + x, y0 + y, 1, 1, 1, 1);
        }
    }
    glGenTextures(1, &uiTex_);
    glBindTexture(GL_TEXTURE_2D, uiTex_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, CW, CH2, 0, GL_RGBA, GL_UNSIGNED_BYTE, img.data());

    glGenTextures(1, &whiteTex_);
    glBindTexture(GL_TEXTURE_2D, whiteTex_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    std::vector<uint8_t> w4 = {255, 255, 255, 255};
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, w4.data());
}

// ---------------------------------------------------------------- init
bool Renderer::init(std::string* err) {
    font.init();
    progSky_ = compile(kSkyVS, kSkyFS, "sky", err);
    progWorld_ = compile(kWorldVS, kWorldFS, "world", err);
    progUi_ = compile(kUiVS, kUiFS, "ui", err);
    progLine_ = compile(kLineVS, kLineFS, "line", err);
    progQuad_ = compile(kQuadVS, kQuadFS, "quad", err);
    if (!progSky_ || !progWorld_ || !progUi_ || !progLine_ || !progQuad_) return false;

    sInvVP_ = glGetUniformLocation(progSky_, "uInvVP");
    sCam_ = glGetUniformLocation(progSky_, "uCam");
    sTime_ = glGetUniformLocation(progSky_, "uTime");
    sSpin_ = glGetUniformLocation(progSky_, "uSpin");
    wVP_ = glGetUniformLocation(progWorld_, "uVP");
    wTex_ = glGetUniformLocation(progWorld_, "uTex");
    wCam_ = glGetUniformLocation(progWorld_, "uCam");
    wTime_ = glGetUniformLocation(progWorld_, "uTime");
    uProj_ = glGetUniformLocation(progUi_, "uProj");
    uTex_ = glGetUniformLocation(progUi_, "uTex");
    lVP_ = glGetUniformLocation(progLine_, "uVP");
    lColor_ = glGetUniformLocation(progLine_, "uColor");
    qVP_ = glGetUniformLocation(progQuad_, "uVP");
    qTex_ = glGetUniformLocation(progQuad_, "uTex");

    buildAtlas();
    buildUiTexture();
    buildCjkTexture();
    buildCrackTexture();

    // textured voxel overlay (crack decal)
    glGenVertexArrays(1, &quadVao_);
    glGenBuffers(1, &quadVbo_);
    glBindVertexArray(quadVao_);
    glBindBuffer(GL_ARRAY_BUFFER, quadVbo_);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 20, (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 20, (void*)12);
    glBindVertexArray(0);

    // full screen triangle
    float tri[] = {-1, -1, 3, -1, -1, 3};
    glGenVertexArrays(1, &skyVao_);
    glGenBuffers(1, &skyVbo_);
    glBindVertexArray(skyVao_);
    glBindBuffer(GL_ARRAY_BUFFER, skyVbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(tri), tri, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 8, (void*)0);
    glBindVertexArray(0);

    // unit cube wireframe for the selection box
    float lp[] = {
        0,0,0, 1,0,0,  1,0,0, 1,0,1,  1,0,1, 0,0,1,  0,0,1, 0,0,0,
        0,1,0, 1,1,0,  1,1,0, 1,1,1,  1,1,1, 0,1,1,  0,1,1, 0,1,0,
        0,0,0, 0,1,0,  1,0,0, 1,1,0,  1,0,1, 1,1,1,  0,0,1, 0,1,1,
    };
    glGenVertexArrays(1, &lineVao_);
    glGenBuffers(1, &lineVbo_);
    glBindVertexArray(lineVao_);
    glBindBuffer(GL_ARRAY_BUFFER, lineVbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(lp), lp, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 12, (void*)0);
    glBindVertexArray(0);

    glGenVertexArrays(1, &uiVao_);
    glGenBuffers(1, &uiVbo_);
    glBindVertexArray(uiVao_);
    glBindBuffer(GL_ARRAY_BUFFER, uiVbo_);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 32, (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 32, (void*)8);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, 32, (void*)16);
    glBindVertexArray(0);

    glEnable(GL_DEPTH_TEST);
    glCullFace(GL_BACK);
    glEnable(GL_CULL_FACE);
    glClearColor(0.004f, 0.006f, 0.014f, 1.0f);
    ready_ = true;
    return true;
}

void Renderer::shutdown() {
    for (int i = 0; i < NCH; ++i) {
        if (chunks_[i].vbo) glDeleteBuffers(1, &chunks_[i].vbo);
        if (chunks_[i].ibo) glDeleteBuffers(1, &chunks_[i].ibo);
        if (chunks_[i].vao) glDeleteVertexArrays(1, &chunks_[i].vao);
    }
    if (atlas_) glDeleteTextures(1, &atlas_);
    if (uiTex_) glDeleteTextures(1, &uiTex_);
    if (whiteTex_) glDeleteTextures(1, &whiteTex_);
    if (cjkTex_) glDeleteTextures(1, &cjkTex_);
    cjkTex_ = 0;
    ready_ = false;
}

// ---------------------------------------------------------------- world
void Renderer::syncWorld(World& w) {
    MeshData md;
    for (int i = 0; i < NCH; ++i) {
        if (!w.chunkDirty(i)) continue;
        w.clearDirty(i);
        w.buildChunk(i % NCX, i / NCX, md);
        ChunkGpu& c = chunks_[i];
        if (!c.vao) {
            glGenVertexArrays(1, &c.vao);
            glGenBuffers(1, &c.vbo);
            glGenBuffers(1, &c.ibo);
            glBindVertexArray(c.vao);
            glBindBuffer(GL_ARRAY_BUFFER, c.vbo);
            glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void*)0);
            glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void*)12);
            glEnableVertexAttribArray(2); glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void*)20);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, c.ibo);
            glBindVertexArray(0);
        }
        c.count = (int)md.idx.size();
        std::vector<uint16_t> idx16(md.idx.size());
        for (size_t k = 0; k < md.idx.size(); ++k) idx16[k] = (uint16_t)md.idx[k];
        glBindVertexArray(c.vao);
        glBindBuffer(GL_ARRAY_BUFFER, c.vbo);
        if (!md.verts.empty()) glBufferData(GL_ARRAY_BUFFER, md.verts.size() * sizeof(Vtx), md.verts.data(), GL_DYNAMIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, c.ibo);
        if (!idx16.empty()) glBufferData(GL_ELEMENT_ARRAY_BUFFER, idx16.size() * sizeof(uint16_t), idx16.data(), GL_DYNAMIC_DRAW);
        glBindVertexArray(0);
    }
}

void Renderer::drawSky(const M4& invVP, V3 cam, float time, float spin) {
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glUseProgram(progSky_);
    glUniformMatrix4fv(sInvVP_, 1, GL_FALSE, invVP.m);
    glUniform3f(sCam_, cam.x, cam.y, cam.z);
    glUniform1f(sTime_, time);
    glUniform1f(sSpin_, spin);
    glBindVertexArray(skyVao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
}

void Renderer::drawWorld(const M4& vp, V3 cam, float time) {
    glUseProgram(progWorld_);
    glUniformMatrix4fv(wVP_, 1, GL_FALSE, vp.m);
    glUniform3f(wCam_, cam.x, cam.y, cam.z);
    glUniform1f(wTime_, time);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, atlas_);
    glUniform1i(wTex_, 0);
    for (int i = 0; i < NCH; ++i) {
        ChunkGpu& c = chunks_[i];
        if (!c.count) continue;
        glBindVertexArray(c.vao);
        glDrawElements(GL_TRIANGLES, c.count, GL_UNSIGNED_SHORT, 0);
    }
    glBindVertexArray(0);
}

void Renderer::buildCrackTexture() {
    // ten Minecraft-style destruction stages, 16x16 each, stacked vertically
    const int TS = 16, NST = 10;
    std::vector<uint8_t> img((size_t)TS * (TS * NST) * 4, 0);
    float tmin[TS * TS];
    for (int i = 0; i < TS * TS; ++i) tmin[i] = 9.0f;

    uint32_t rng = 0x2f6e2b1u;
    auto rnd = [&]() { rng = rng * 1664525u + 1013904223u; return (float)((rng >> 8) & 0xffff) / 65535.0f; };
    auto mark = [&](int x, int y, float t) {
        if (x < 0 || y < 0 || x >= TS || y >= TS) return;
        int i = y * TS + x;
        if (t < tmin[i]) tmin[i] = t;
    };
    for (int c = 0; c < 7; ++c) {
        // six spokes from a clear centre, plus one that creeps in from the edge
        float x, y, ang;
        if (c < 6) {
            ang = (float)c * 1.0472f + (rnd() - 0.5f) * 0.55f;
            x = 7.5f + cosf(ang) * 2.6f;
            y = 7.5f + sinf(ang) * 2.6f;
        } else {
            int side = (int)(rnd() * 4);
            x = (side == 0) ? 0.4f : (side == 1 ? 15.0f : 1.0f + rnd() * 14.0f);
            y = (side == 2) ? 0.4f : (side == 3 ? 15.0f : 1.0f + rnd() * 14.0f);
            ang = (side == 0) ? 0.0f : (side == 1 ? 3.14159f : (side == 2 ? 1.5708f : -1.5708f));
            ang += (rnd() - 0.5f) * 0.7f;
        }
        int steps = 6 + (int)(rnd() * 5);
        for (int i = 0; i < steps; ++i) {
            float t = 0.12f + (float)i / (float)steps * 0.84f;
            mark((int)x, (int)y, t);
            ang += (rnd() - 0.5f) * 0.95f;
            float px0 = x, py0 = y;
            x += cosf(ang) * 1.0f;
            y += sinf(ang) * 1.0f;
            mark((int)((px0 + x) * 0.5f), (int)((py0 + y) * 0.5f), t);
            if (x < 0.3f || x > 14.7f) ang = 3.14159f - ang;
            if (y < 0.3f || y > 14.7f) ang = -ang;
            if (i == 2 || i == 4) {                       // short side splinters
                float sp = ang + ((rnd() > 0.5f) ? 1.5708f : -1.5708f);
                float sp2 = ang + ((rnd() > 0.5f) ? 1.5708f : -1.5708f);
                mark((int)(x + cosf(sp)), (int)(y + sinf(sp)), t + 0.16f);
                mark((int)(x + cosf(sp) * 2 + cosf(sp2)), (int)(y + sinf(sp) * 2 + sinf(sp2)), t + 0.26f);
            }
        }
    }
    for (int st = 0; st < NST; ++st) {
        float thr = (float)(st + 1) / NST * 0.98f;
        for (int y = 0; y < TS; ++y)
            for (int x = 0; x < TS; ++x) {
                if (tmin[y * TS + x] > thr) continue;
                size_t o = ((size_t)(st * TS + y) * TS + x) * 4;
                // nearly black seam with a cold tint, like a real fracture
                uint8_t v = (uint8_t)(18 + 14 * st);
                img[o] = v; img[o + 1] = (uint8_t)(v + 6); img[o + 2] = (uint8_t)(v + 12);
                img[o + 3] = (uint8_t)(225 - 6 * st);
            }
    }
    {
        FILE* f = fopen("/tmp/crack_dump.ppm", "wb");
        if (f) { fprintf(f, "P6\n%d %d\n255\n", TS, TS * NST);
            for (int y = 0; y < TS * NST; ++y) for (int x = 0; x < TS; ++x) {
                size_t o = ((size_t)y * TS + x) * 4;
                uint8_t px3[3] = {img[o], img[o+1], img[o+2]};
                if (img[o+3] < 10) { px3[0]=255; px3[1]=0; px3[2]=255; }
                fwrite(px3, 1, 3, f);
            }
            fclose(f); }
    }
    glGenTextures(1, &crackTex_);
    glBindTexture(GL_TEXTURE_2D, crackTex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, TS, TS * NST, 0, GL_RGBA, GL_UNSIGNED_BYTE, img.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

void Renderer::drawHighlight(int x, int y, int z, const M4& vp, float progress, int nx, int ny, int nz) {
    (void)progress; (void)nx; (void)ny; (void)nz;
    // Minecraft-style pick box: the full 12-edge wireframe of the targeted voxel
    float e = 0.004f;
    V3 c0 = v3(x - e, y - e, z - e), c1 = v3(x + 1 + e, y + 1 + e, z + 1 + e);
    std::vector<float> vb;
    auto seg = [&](V3 a, V3 b, float t) {
        V3 d = b - a;
        V3 dn = norm(d);
        V3 up = (fabsf(dn.y) < 0.9f) ? v3(0, 1, 0) : v3(1, 0, 0);
        V3 side = norm(cross(dn, up)) * (t * 0.5f);
        V3 side2 = norm(cross(dn, norm(cross(dn, up)))) * (t * 0.5f);
        auto quad = [&](V3 a2, V3 b2, V3 o1, V3 o2) {
            V3 q[4] = {a2 - o1 - o2, b2 - o1 - o2, b2 + o1 + o2, a2 + o1 + o2};
            int tri[6] = {0, 1, 2, 0, 2, 3};
            for (int i = 0; i < 6; ++i) { vb.push_back(q[tri[i]].x); vb.push_back(q[tri[i]].y); vb.push_back(q[tri[i]].z); }
        };
        quad(a, b, side, side2);
    };
    float t = 0.020f;
    V3 cx[2] = {c0, c1};
    for (int i = 0; i < 2; ++i) for (int j = 0; j < 2; ++j) { seg(v3(c0.x, cx[i].y, cx[j].z), v3(c1.x, cx[i].y, cx[j].z), t); }
    for (int i = 0; i < 2; ++i) for (int j = 0; j < 2; ++j) { seg(v3(cx[i].x, c0.y, cx[j].z), v3(cx[i].x, c1.y, cx[j].z), t); }
    for (int i = 0; i < 2; ++i) for (int j = 0; j < 2; ++j) { seg(v3(cx[i].x, cx[j].y, c0.z), v3(cx[i].x, cx[j].y, c1.z), t); }

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glUseProgram(progLine_);
    glUniformMatrix4fv(lVP_, 1, GL_FALSE, vp.m);
    glUniform4f(lColor_, 0.02f, 0.03f, 0.05f, 0.85f);
    glBindVertexArray(lineVao_);
    glBindBuffer(GL_ARRAY_BUFFER, lineVbo_);
    glBufferData(GL_ARRAY_BUFFER, (GLsizei)(vb.size() * sizeof(float)), vb.data(), GL_DYNAMIC_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, (GLint)(vb.size() / 3));
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
}

void Renderer::drawCrack(int x, int y, int z, const M4& vp, float progress, int nx, int ny, int nz) {
    // Minecraft destruction overlay: a pixel crack texture multiplied onto every face of the voxel
    (void)nx; (void)ny; (void)nz;
    float p = clampf(progress, 0.0f, 1.0f);
    if (p <= 0.02f) return;
    int stage = (int)(p * 9.999f);
    if (stage > 9) stage = 9;
    float v0 = (float)stage / 10.0f, v1 = (float)(stage + 1) / 10.0f;
    float e = 0.0045f;
    float X = (float)x, Y = (float)y, Z = (float)z;

    std::vector<float> vb;
    auto face = [&](V3 o, V3 u, V3 v) {
        V3 q[4] = {o, o + u, o + u + v, o + v};
        float uv[4][2] = {{0, v0}, {1, v0}, {1, v1}, {0, v1}};
        int tri[6] = {0, 1, 2, 0, 2, 3};
        for (int i = 0; i < 6; ++i) {
            vb.push_back(q[tri[i]].x); vb.push_back(q[tri[i]].y); vb.push_back(q[tri[i]].z);
            vb.push_back(uv[tri[i]][0]); vb.push_back(uv[tri[i]][1]);
        }
    };
    // +X / -X
    face(v3(X + 1 + e, Y, Z), v3(0, 0, 1), v3(0, 1, 0));
    face(v3(X - e, Y, Z + 1), v3(0, 0, -1), v3(0, 1, 0));
    // +Y / -Y
    face(v3(X, Y + 1 + e, Z + 1), v3(1, 0, 0), v3(0, 0, -1));
    face(v3(X, Y - e, Z), v3(1, 0, 0), v3(0, 0, 1));
    // +Z / -Z
    face(v3(X, Y, Z + 1 + e), v3(1, 0, 0), v3(0, 1, 0));
    face(v3(X + 1, Y, Z - e), v3(-1, 0, 0), v3(0, 1, 0));

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glUseProgram(progQuad_);
    glUniformMatrix4fv(qVP_, 1, GL_FALSE, vp.m);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, crackTex_);
    glUniform1i(qTex_, 0);
    glBindVertexArray(quadVao_);
    glBindBuffer(GL_ARRAY_BUFFER, quadVbo_);
    glBufferData(GL_ARRAY_BUFFER, (GLsizei)(vb.size() * sizeof(float)), vb.data(), GL_DYNAMIC_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, (GLint)(vb.size() / 5));
    glBindVertexArray(0);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
}

static void pushQuad(std::vector<float>& v, float x, float y, float w, float h,
                     float u0, float v0, float u1, float v1, float r, float g, float b, float a);

// ---------------------------------------------------------------- CJK glyph atlas
int Renderer::cjkIndex(uint32_t cp) const {
    for (int i = 0; i < kCjkGlyphCount; ++i) if (kCjkGlyphs[i].cp == cp) return i;
    return -1;
}

void Renderer::buildCjkTexture() {
    const int CELL = 16, PAD = 1, PITCH = CELL + PAD;
    cjkCols_ = 16;
    cjkRows_ = (kCjkGlyphCount + cjkCols_ - 1) / cjkCols_;
    int W = cjkCols_ * PITCH, H = cjkRows_ * PITCH;
    std::vector<uint8_t> img((size_t)W * H * 4, 0);
    for (int gi = 0; gi < kCjkGlyphCount; ++gi) {
        int col = gi % cjkCols_, row = gi / cjkCols_;
        int x0 = col * PITCH, y0 = row * PITCH;
        const CjkGlyph& g = kCjkGlyphs[gi];
        for (int y = 0; y < CELL; ++y)
            for (int x = 0; x < CELL; ++x) {
                if (!(g.rows[y] & (1u << (15 - x)))) continue;
                size_t o = ((size_t)(y0 + y) * W + (x0 + x)) * 4;
                img[o] = img[o + 1] = img[o + 2] = img[o + 3] = 255;
            }
    }
    glGenTextures(1, &cjkTex_);
    glBindTexture(GL_TEXTURE_2D, cjkTex_);
    // 16px bitmaps look better upscaled with linear filtering than with hard nearest steps
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, img.data());
}

static const float kCjkScale = 1.90f;   // CJK box height relative to the 5x7 ascii cell (7px)
static const float kCjkAdv = 1.08f;     // advance relative to the box width

void Renderer::uiTextAuto(float x, float y, float px, const std::string& s, float r, float g, float b, float a) {
    float box = 7.0f * px * kCjkScale;        // CJK glyph height in device px
    float top = y - (box - 7.0f * px) * 0.5f; // keep the two scripts on one optical baseline
    float cur = x;
    size_t i = 0;
    while (i < s.size()) {
        uint32_t cp = utf8Next(s, i);
        if (cp < 0x80) {
            if (cp >= 32 && cp < 96) {
                useUiTex(uiTex_);
                int idx = (int)cp - 32, col = idx % 16, row = idx / 16;
                float u0 = (float)(col * 8 + 1) / 136.0f, u1 = (float)(col * 8 + 6) / 136.0f;
                float v0 = (float)(row * 8) / 64.0f, v1 = (float)(row * 8 + 7) / 64.0f;
                pushQuad(uiVerts_, cur, y, 5.0f * px, 7.0f * px, u0, v0, u1, v1, r, g, b, a);
            }
            cur += 6.0f * px;
        } else {
            int gi = cjkIndex(cp);
            if (gi >= 0) {
                useUiTex(cjkTex_);
                int col = gi % cjkCols_, row = gi / cjkCols_;
                float PITCH = 17.0f, W = cjkCols_ * PITCH, H = cjkRows_ * PITCH;
                float u0 = (col * PITCH) / W, u1 = (col * PITCH + 16.0f) / W;
                float v0 = (row * PITCH) / H, v1 = (row * PITCH + 16.0f) / H;
                pushQuad(uiVerts_, cur, top, box, box, u0, v0, u1, v1, r, g, b, a);
            }
            cur += box * kCjkAdv;
        }
    }
}

float Renderer::uiTextAutoHeight(float px) { return 7.0f * px * kCjkScale; }

float Renderer::uiTextAutoWidth(float px, const std::string& s) {
    float box = 7.0f * px * kCjkScale;
    float w = 0;
    size_t i = 0;
    while (i < s.size()) {
        uint32_t cp = utf8Next(s, i);
        w += (cp < 0x80) ? 6.0f * px : box * kCjkAdv;
    }
    return w;
}

// ---------------------------------------------------------------- ui
void Renderer::uiBegin(int w, int h) {
    vw_ = w; vh_ = h;
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(progUi_);
    float proj[16] = {2.0f / w, 0, 0, 0, 0, -2.0f / h, 0, 0, 0, 0, -1, 0, -1, 1, 0, 1};
    glUniformMatrix4fv(uProj_, 1, GL_FALSE, proj);
    glUniform1i(uTex_, 0);
    uiVerts_.clear();
    uiVerts_.reserve(4096 * 8);
    uiCurTex_ = 0;
}

void Renderer::useUiTex(GLuint tex) {
    if (uiCurTex_ == tex) return;
    flushUi();
    uiCurTex_ = tex;
}

void Renderer::flushUi() {
    if (uiVerts_.empty() || !uiCurTex_) return;
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, uiCurTex_);
    glBindVertexArray(uiVao_);
    glBindBuffer(GL_ARRAY_BUFFER, uiVbo_);
    glBufferData(GL_ARRAY_BUFFER, uiVerts_.size() * sizeof(float), uiVerts_.data(), GL_DYNAMIC_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, (int)(uiVerts_.size() / 8));
    glBindVertexArray(0);
    uiVerts_.clear();
}

void Renderer::uiEnd() {
    flushUi();
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    uiCurTex_ = 0;
}

static void pushQuad(std::vector<float>& v, float x, float y, float w, float h,
                     float u0, float v0, float u1, float v1, float r, float g, float b, float a) {
    float pts[4][2] = {{x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}};
    float uvs[4][2] = {{u0, v0}, {u1, v0}, {u1, v1}, {u0, v1}};
    for (int i = 0; i < 6; ++i) {
        int k = (i == 0 || i == 3) ? 0 : (i == 1 ? 1 : (i == 2 ? 2 : 2));
        int idx = (i == 5) ? 3 : (i == 4 ? 2 : (i == 3 ? 0 : k));
        if (i == 0) idx = 0; if (i == 1) idx = 1; if (i == 2) idx = 2;
        if (i == 3) idx = 0; if (i == 4) idx = 2; if (i == 5) idx = 3;
        v.push_back(pts[idx][0]); v.push_back(pts[idx][1]);
        v.push_back(uvs[idx][0]); v.push_back(uvs[idx][1]);
        v.push_back(r); v.push_back(g); v.push_back(b); v.push_back(a);
    }
}

void Renderer::uiRect(float x, float y, float w, float h, float r, float g, float b, float a) {
    useUiTex(uiTex_);
    pushQuad(uiVerts_, x, y, w, h, 132.0f / 136.0f, 0.5f / 64.0f, 133.0f / 136.0f, 1.5f / 64.0f, r, g, b, a);
}

void Renderer::uiTri(float x0, float y0, float x1, float y1, float x2, float y2, float r, float g, float b, float a) {
    useUiTex(uiTex_);
    const float u0 = 132.0f / 136.0f, v0 = 0.5f / 64.0f;
    float pts[3][2] = {{x0, y0}, {x1, y1}, {x2, y2}};
    for (int i = 0; i < 3; ++i) {
        uiVerts_.push_back(pts[i][0]); uiVerts_.push_back(pts[i][1]);
        uiVerts_.push_back(u0); uiVerts_.push_back(v0);
        uiVerts_.push_back(r); uiVerts_.push_back(g); uiVerts_.push_back(b); uiVerts_.push_back(a);
    }
}

void Renderer::uiCircle(float cx, float cy, float rad, float r, float g, float b, float a, int segs) {
    useUiTex(uiTex_);
    const float u0 = 132.0f / 136.0f, v0 = 0.5f / 64.0f;
    auto put = [&](float x, float y) {
        uiVerts_.push_back(x); uiVerts_.push_back(y);
        uiVerts_.push_back(u0); uiVerts_.push_back(v0);
        uiVerts_.push_back(r); uiVerts_.push_back(g); uiVerts_.push_back(b); uiVerts_.push_back(a);
    };
    for (int i = 0; i < segs; ++i) {
        float a0 = 6.2831853f * i / segs, a1 = 6.2831853f * (i + 1) / segs;
        put(cx, cy);
        put(cx + cosf(a0) * rad, cy + sinf(a0) * rad);
        put(cx + cosf(a1) * rad, cy + sinf(a1) * rad);
    }
}

void Renderer::uiRing(float cx, float cy, float rad, float thick, float r, float g, float b, float a, int segs) {
    useUiTex(uiTex_);
    const float u0 = 132.0f / 136.0f, v0 = 0.5f / 64.0f;
    auto put = [&](float x, float y) {
        uiVerts_.push_back(x); uiVerts_.push_back(y);
        uiVerts_.push_back(u0); uiVerts_.push_back(v0);
        uiVerts_.push_back(r); uiVerts_.push_back(g); uiVerts_.push_back(b); uiVerts_.push_back(a);
    };
    float ri = rad - thick, ro = rad;
    for (int i = 0; i < segs; ++i) {
        float a0 = 6.2831853f * i / segs, a1 = 6.2831853f * (i + 1) / segs;
        float x0i = cx + cosf(a0) * ri, y0i = cy + sinf(a0) * ri;
        float x0o = cx + cosf(a0) * ro, y0o = cy + sinf(a0) * ro;
        float x1i = cx + cosf(a1) * ri, y1i = cy + sinf(a1) * ri;
        float x1o = cx + cosf(a1) * ro, y1o = cy + sinf(a1) * ro;
        put(x0i, y0i); put(x0o, y0o); put(x1o, y1o);
        put(x0i, y0i); put(x1o, y1o); put(x1i, y1i);
    }
}

void Renderer::uiArc(float cx, float cy, float rad, float thick, float a0, float a1, float r, float g, float b, float a, int segs) {
    useUiTex(uiTex_);
    const float u0 = 132.0f / 136.0f, v0 = 0.5f / 64.0f;
    auto put = [&](float x, float y) {
        uiVerts_.push_back(x); uiVerts_.push_back(y);
        uiVerts_.push_back(u0); uiVerts_.push_back(v0);
        uiVerts_.push_back(r); uiVerts_.push_back(g); uiVerts_.push_back(b); uiVerts_.push_back(a);
    };
    float ri = rad - thick, ro = rad;
    for (int i = 0; i < segs; ++i) {
        float b0 = a0 + (a1 - a0) * i / segs, b1 = a0 + (a1 - a0) * (i + 1) / segs;
        float x0i = cx + cosf(b0) * ri, y0i = cy + sinf(b0) * ri;
        float x0o = cx + cosf(b0) * ro, y0o = cy + sinf(b0) * ro;
        float x1i = cx + cosf(b1) * ri, y1i = cy + sinf(b1) * ri;
        float x1o = cx + cosf(b1) * ro, y1o = cy + sinf(b1) * ro;
        put(x0i, y0i); put(x0o, y0o); put(x1o, y1o);
        put(x0i, y0i); put(x1o, y1o); put(x1i, y1i);
    }
}

void Renderer::uiFrame(float x, float y, float w, float h, float t, float r, float g, float b, float a) {
    uiRect(x, y, w, t, r, g, b, a);
    uiRect(x, y + h - t, w, t, r, g, b, a);
    uiRect(x, y, t, h, r, g, b, a);
    uiRect(x + w - t, y, t, h, r, g, b, a);
}

void Renderer::uiIcon(float x, float y, float w, float h, int tile, float r, float g, float b, float a) {
    useUiTex(atlas_);
    int tx = (tile % 8) * 16, ty = (tile / 8) * 16;
    pushQuad(uiVerts_, x, y, w, h, (tx + 0.7f) / 128.0f, (ty + 0.7f) / 128.0f,
             (tx + 15.3f) / 128.0f, (ty + 15.3f) / 128.0f, r, g, b, a);
}

float Renderer::uiTextWidth(float px, const std::string& s) { return (float)s.size() * 6.0f * px; }

void Renderer::uiText(float x, float y, float px, const std::string& s, float r, float g, float b, float a) {
    useUiTex(uiTex_);
    float cur = x;
    for (size_t i = 0; i < s.size(); ++i) {
        int ch = (int)s[i];
        if (ch >= 32 && ch < 96) {
            int idx = ch - 32, col = idx % 16, row = idx / 16;
            float u0 = (float)(col * 8 + 1) / 136.0f, u1 = (float)(col * 8 + 6) / 136.0f;
            float v0 = (float)(row * 8) / 64.0f, v1 = (float)(row * 8 + 7) / 64.0f;
            pushQuad(uiVerts_, cur, y, 5.0f * px, 7.0f * px, u0, v0, u1, v1, r, g, b, a);
        }
        cur += 6.0f * px;
    }
}
