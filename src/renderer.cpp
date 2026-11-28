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
// value-noise fbm, 3 octaves is enough for a disc a few hundred pixels wide
float fbm(vec3 p){
  float s = 0.0, a = 0.5;
  for (int i = 0; i < 3; ++i) { s += a * noise3(p); p = p * 2.07 + vec3(1.7, 9.2, 4.1); a *= 0.5; }
  return s;
}
// ray vs sphere: returns the near hit distance, or -1
float sphHit(vec3 ro, vec3 rd, vec3 c, float r, out vec3 nrm){
  vec3 oc = ro - c;
  float b = dot(oc, rd);
  float cc = dot(oc, oc) - r * r;
  float d = b * b - cc;
  nrm = vec3(0.0);
  if (d < 0.0) return -1.0;
  float t = -b - sqrt(d);
  if (t < 0.0) return -1.0;
  nrm = normalize(ro + rd * t - c);
  return t;
}
// how much of the rings sits between a surface point and the sun (planet ring shadow)
float ringShadow(vec3 p, vec3 c, vec3 L, vec3 rn, float a0, float a1){
  float den = dot(L, rn);
  if (abs(den) < 1e-4) return 0.0;
  float t = dot(c - p, rn) / den;
  if (t <= 0.0) return 0.0;
  vec3 q = p + L * t - c;
  float rad = length(q);
  if (rad < a0 || rad > a1) return 0.0;
  float u = (rad - a0) / (a1 - a0);
  float g = 1.0;
  g *= 1.0 - 0.92 * smoothstep(0.06, 0.015, abs(u - 0.62));   // Cassini division
  g *= 1.0 - 0.80 * smoothstep(0.020, 0.004, abs(u - 0.905));  // Encke gap
  return clamp((0.55 + 0.45 * noise3(vec3(u * 96.0, 1.0, 3.0))) * g, 0.0, 1.0);
}

void main(){
  vec4 wp = uInvVP * vec4(vNdc, 1.0, 1.0);
  vec3 dir = normalize(wp.xyz / wp.w - uCam);
  float cs = cos(uSpin), sn = sin(uSpin);
  vec3 dirS = vec3(dir.x * cs - dir.z * sn, dir.y, dir.x * sn + dir.z * cs);
  dir = dirS;                      // sun, planets and stars share one rotating sky

  vec3 col = vec3(0.0055, 0.0070, 0.0140);

  // ---- very faint galactic haze, keeps the black from reading as "empty void"
  float haze = fbm(dirS * 6.0) * 0.55 + fbm(dirS * 17.0) * 0.45;
  float bandw = exp(-pow(dot(dirS, normalize(vec3(0.30, 0.86, -0.42))) / 0.30, 2.0));
  col += vec3(0.040, 0.043, 0.070) * haze * (0.30 + 0.70 * bandw) * 0.55;

  // ---- stars: three layers, varied colour temperature
  {
    vec3 sp = dirS * 190.0;
    vec3 cell = floor(sp);
    vec3 f = fract(sp) - 0.5;
    float h = hash31(cell);
    vec3 off = vec3(hash31(cell + 1.7), hash31(cell + 3.3), hash31(cell + 5.9)) - 0.5;
    float sd0 = length(f - off * 0.70);
    float star = smoothstep(0.33, 0.0, sd0) * step(0.958, h);
    float tw = 0.72 + 0.28 * sin(uTime * 1.6 + h * 63.0);
    vec3 tint = mix(vec3(0.72, 0.82, 1.00), vec3(1.00, 0.88, 0.74), hash31(cell + 2.2));
    col += tint * star * tw * (0.50 + 1.30 * hash31(cell + 9.1));
    col += vec3(1.0, 0.97, 0.92) * pow(star, 3.0) * 0.75 * step(0.985, h);
    // a dusting of unresolved tiny stars
    vec3 sp2 = dirS * 420.0;
    float h2 = hash31(floor(sp2));
    col += vec3(0.55, 0.62, 0.80) * step(0.992, h2) * 0.10;
  }

  vec3 L = normalize(vec3(-0.62, 0.115, 0.78));

  // ---------------------------------------------------------------- the sun
  {
    float cang = clamp(dot(dir, L), -1.0, 1.0);
    float ang = acos(cang);
    float sunR = 0.150;
    float sdisc = smoothstep(sunR, sunR * 0.955, ang);
    col += mix(vec3(1.00, 0.985, 0.955) * 2.35, vec3(1.00, 0.815, 0.560) * 1.25,
               smoothstep(sunR * 0.55, sunR, ang)) * sdisc;
    col += vec3(1.00, 0.86, 0.66) * pow(max(cang, 0.0), 210.0) * 1.05;
    col += vec3(1.00, 0.78, 0.52) * pow(max(cang, 0.0), 34.0) * 0.24;
    col += vec3(0.86, 0.89, 1.00) * pow(max(cang, 0.0), 8.0) * 0.06;
  }

  float bestT = 1e9;
  vec3 bestCol = vec3(0.0);

  // ---------------------------------------------------------------- Neptune, deep blue ice giant
  {
    vec3 npc = normalize(vec3(-0.150, 0.420, -0.895)) * 580.0;
    float nrad = 360.0;
    vec3 nrmOut;
    float t = sphHit(uCam, dir, npc, nrad, nrmOut);
    if (t > 0.0 && t < bestT) {
      vec3 hit = uCam + dir * t;
      vec3 nrm = nrmOut;
      float mu = dot(nrm, L);
      float cv = clamp(dot(nrm, -dir), 0.0, 1.0);
      vec3 lc = normalize(hit - npc);
      float lat = asin(clamp(lc.y, -1.0, 1.0));
      float lon = atan(lc.z, lc.x) + uTime * 0.006;

      // --- banded cloud deck: long stretched flow, fine turbulence on top
      float stretched = lon * (0.45 + 0.55 * cos(lat)) ;
      float q1 = fbm(vec3(stretched * 1.55, lat * 7.5, 3.7));
      float q2 = fbm(vec3(stretched * 7.5 + q1 * 1.0, lat * 38.0, 11.0));
      float flow = sin(lat * 11.0 + q1 * 1.5 + q2 * 0.55);
      float band = smoothstep(-0.35, 0.55, flow);
      vec3 deepC = vec3(0.030, 0.088, 0.265);
      vec3 midC  = vec3(0.105, 0.265, 0.520);
      vec3 paleC = vec3(0.470, 0.640, 0.870);
      vec3 base = mix(deepC, midC, band);
      base = mix(base, paleC, smoothstep(0.55, 0.95, q2) * 0.30);
      // cirrus wisps that only exist at the high latitudes
      float cir = smoothstep(0.72, 0.98, sin(lat * 24.0 + q2 * 3.0)) * smoothstep(0.30, 0.95, abs(lat) / 1.2);
      base = mix(base, vec3(0.58, 0.74, 0.94), cir * 0.30);

      // --- relief: derivative of the fine noise gives grain instead of flat paint
      float e = 0.018;
      float nA = noise3(vec3(stretched * 29.0, lat * 62.0, 21.0));
      float nx = noise3(vec3((stretched + e) * 29.0, lat * 62.0, 21.0)) - nA;
      float ny = noise3(vec3(stretched * 29.0, (lat + e) * 62.0, 21.0)) - nA;
      base *= 1.0 + clamp((nx * 1.4 - ny * 3.0) * 5.0, -0.07, 0.07);

      // --- the dark storm oval
      vec2 stp = vec2((stretched + 0.60) * cos(lat) * 1.3, lat * 2.2 - 0.50);
      float spot = exp(-(stp.x * stp.x * 2.2 + stp.y * stp.y * 7.0));
      base = mix(base, vec3(0.018, 0.040, 0.120), spot * 0.88);

      // --- lighting: hard terminator, weak night side, limb darkening
      float day = smoothstep(-0.05, 0.12, mu);
      float lam = clamp(mu * 1.06, 0.0, 1.0);
      float limbD = 0.26 + 0.74 * pow(cv, 0.45);
      vec3 pc = base * (0.055 + 1.48 * lam * limbD);
      pc += base * vec3(0.10, 0.16, 0.30) * (1.0 - day) * 0.55;   // starlight on the night side
      // atmosphere: thin bright limb on the lit side, hazy just inside the edge
      float edge = pow(1.0 - cv, 2.6);
      pc = mix(pc, vec3(0.34, 0.62, 1.00), edge * (0.20 + 0.80 * day) * 0.75);
      bestT = t; bestCol = pc;
    }
    // outer atmospheric halo (visible even where the ray misses the disc)
    {
      vec3 oc = uCam - npc;
      float b = dot(oc, dir);
      vec3 cp = uCam + dir * b - npc;
      float d = length(cp);
      if (d > nrad) {
        float g = exp(-(d - nrad) / (nrad * 0.092));
        float facing = smoothstep(0.0, 0.85, dot(normalize(cp), L) * 0.5 + 0.5);
        bestCol += vec3(0.26, 0.52, 1.00) * g * (0.14 + 0.34 * facing);
      }
    }
  }

  // ---------------------------------------------------------------- Saturn, ringed
  float ringOwner = 0.0, ringDepth = -1.0;
  vec3 ringRGB = vec3(0.0);
  {
    vec3 spc = normalize(vec3(0.906, 0.389, 0.164)) * 2900.0;
    float srad = 850.0;   // 现实里土星半径约是海王星的 2.4 倍
    vec3 rn = normalize(vec3(-0.047, 0.966, -0.240));
    float a0 = srad * 1.45, a1 = srad * 2.28;

    vec3 nrmOut;
    float tG = sphHit(uCam, dir, spc, srad, nrmOut);

    // --- the ring plane, evaluated first so it can shadow the globe
    float tR = -1.0;
    float ringA = 0.0;
    vec3 ringC = vec3(0.0);
    float den = dot(dir, rn);
    if (abs(den) > 1e-4) {
      float tr = dot(spc - uCam, rn) / den;
      if (tr > 0.0) {
        vec3 rp = uCam + dir * tr - spc;
        float rad = length(rp);
        if (rad > a0 && rad < a1) {
          float uu = (rad - a0) / (a1 - a0);
          vec3 ex = normalize(cross(rn, vec3(0.0, 1.0, 0.001)));
          vec3 ey = cross(rn, ex);
          float th = atan(dot(rp, ey), dot(rp, ex));

          // --- radial optical depth: a few broad zones, then Cassini and Encke
          float prof = 0.72;
          prof *= 0.62 + 0.38 * noise3(vec3(uu * 8.0, 2.1, 3.0));
          prof *= 0.72 + 0.28 * noise3(vec3(uu * 23.0, 5.4, 7.0));
          prof += 0.10 * noise3(vec3(uu * 63.0, 9.1, 4.0));          // faint ringlets
          prof *= 0.62 + 0.38 * noise3(vec3(uu * 170.0, th * 1.1, 3.0));  // the finest grit
          prof *= 1.0 - 0.86 * smoothstep(0.048, 0.020, abs(uu - 0.615));   // Cassini
          prof *= 1.0 - 0.70 * smoothstep(0.016, 0.005, abs(uu - 0.902));   // Encke
          prof *= smoothstep(0.0, 0.055, uu) * smoothstep(1.0, 0.945, uu);
          prof *= 0.88 + 0.12 * sin(th * 3.0 + uu * 40.0);          // faint spokes
          prof = clamp(prof, 0.0, 1.0);

          float se = abs(dot(L, rn));
          float lit = 0.78 + 0.32 * se;
          // --- the planet's shadow sweeping across the far side of the rings
          float ts = -dot(rp, L);
          float sh = 0.0;
          if (ts > 0.0) {
            float dd = length(rp + L * ts);
            if (dd < srad) sh = 1.0 - smoothstep(srad * 0.86, srad * 1.02, dd);
          }
          lit *= 1.0 - 0.55 * sh;
          // forward scattering: rings brighten when we look toward the sun through them
          float fwd = pow(clamp(-dot(dir, L), 0.0, 1.0), 1.4);
          float tone = smoothstep(0.10, 0.92, uu);
          ringC = mix(vec3(0.520, 0.470, 0.395), vec3(1.000, 0.965, 0.880), tone) * lit * 1.40;
          ringC *= 0.92 + 0.08 * noise3(vec3(uu * 30.0, th * 2.0, 1.0));
          ringC += vec3(0.95, 0.91, 0.83) * fwd * 0.20 * lit;
          ringA = clamp(prof * 0.82, 0.0, 1.0);
          tR = tr;
        }
      }
    }

    if (tG > 0.0) {
      vec3 hit = uCam + dir * tG;
      vec3 nrm = nrmOut;
      float mu = dot(nrm, L);
      float cv = clamp(dot(nrm, -dir), 0.0, 1.0);
      vec3 lc = normalize(hit - spc);
      float lat = asin(clamp(lc.y, -1.0, 1.0));
      float lon = atan(lc.z, lc.x) + uTime * 0.004;

      float stretched = lon * (0.55 + 0.45 * cos(lat));
      float q1 = fbm(vec3(stretched * 1.0, lat * 4.0, 2.3));
      float q2 = fbm(vec3(stretched * 2.6 + q1 * 0.7, lat * 13.0, 6.5));
      float flow = sin(lat * 12.0 + q1 * 1.2 + q2 * 0.35);
      float band = smoothstep(-0.78, 0.78, flow);
      vec3 beltC = vec3(0.395, 0.320, 0.195);
      vec3 zoneC = vec3(0.700, 0.605, 0.435);
      vec3 accC  = vec3(0.905, 0.855, 0.720);
      vec3 base = mix(beltC, zoneC, band);
      base = mix(base, accC, smoothstep(0.55, 1.00, sin(lat * 19.0 + q2 * 2.2)) * 0.34);
      base *= 0.92 + 0.12 * q2;
      base *= 0.955 + 0.045 * (sin(lat * 64.0 + q1 * 3.0) * 0.5 + 0.5);   // fine dust belts
      // fine streaks along the latitude circles
      float e = 0.016;
      float nA = noise3(vec3(stretched * 24.0, lat * 58.0, 17.0));
      float nx = noise3(vec3((stretched + e) * 24.0, lat * 58.0, 17.0)) - nA;
      float ny = noise3(vec3(stretched * 24.0, (lat + e) * 58.0, 17.0)) - nA;
      base *= 1.0 + clamp((nx * 1.4 - ny * 3.2) * 5.0, -0.06, 0.06);

      // the rings cast a soft band across the globe
      float sh = ringShadow(hit, spc, L, rn, a0, a1);
      base *= 1.0 - 0.62 * sh;

      float day = smoothstep(-0.05, 0.12, mu);
      float lam = clamp(mu * 1.06, 0.0, 1.0);
      float limbD = 0.28 + 0.72 * pow(cv, 0.45);
      vec3 pc = base * (0.050 + 1.42 * lam * limbD);
      pc += base * vec3(0.12, 0.11, 0.08) * (1.0 - day) * 0.50;
      float edge = pow(1.0 - cv, 2.8);
      pc = mix(pc, vec3(0.85, 0.78, 0.62), edge * (0.10 + 0.55 * day) * 0.45);
      if (tG < bestT) { bestT = tG; bestCol = pc; }
    }
    // faint haze ring around the globe
    {
      vec3 oc = uCam - spc;
      float b = dot(oc, dir);
      vec3 cp = uCam + dir * b - spc;
      float d = length(cp);
      if (d > srad && !(tG > 0.0)) bestCol += vec3(0.80, 0.74, 0.60) * exp(-(d - srad) / (srad * 0.033)) * 0.05;
    }

    // ring thickness is treated as a thin sheet: remember it, composite at the end
    ringOwner = ringA;
    ringDepth = tR;
    ringRGB   = ringC;
  }

  // ---- depth composite: globe first, rings over it only where they are nearer
  if (bestT < 1e8) col = bestCol;
  if (ringDepth > 0.0 && ringOwner > 0.0 && ringDepth < bestT) col = mix(col, ringRGB, ringOwner);

  float vig = distance(vNdc, vec2(0.0)) * 0.55;
  col *= 1.0 - 0.35 * vig * vig;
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

    // 12 copper plate
    for (int y = 0; y < T; ++y) for (int x = 0; x < T; ++x) {
        float n = h2(x, y, 121) / 255.0f;
        float v = 0.80f + 0.20f * n;
        float seam = ((x % 8 == 0) || (y % 8 == 0)) ? 0.72f : 1.0f;
        float rivet = ((x % 8 == 3 || x % 8 == 5) && (y % 8 == 3 || y % 8 == 5)) ? 1.35f : 1.0f;
        tile(12, x, y, 0.62f * v * seam * rivet, 0.36f * v * seam * rivet, 0.20f * v * seam * rivet);
    }
    // 13 moss (grass-like top) and 14 the soil under it
    for (int y = 0; y < T; ++y) for (int x = 0; x < T; ++x) {
        float n = h2(x, y, 131) / 255.0f;
        float blade = (h2(x * 3, y, 132) / 255.0f > 0.62f) ? 0.82f : 1.0f;
        float v = (0.72f + 0.28f * n) * blade;
        tile(13, x, y, 0.24f * v, 0.44f * v, 0.20f * v);
    }
    for (int y = 0; y < T; ++y) for (int x = 0; x < T; ++x) {
        float n = h2(x, y, 141) / 255.0f;
        float rock = (h2(x, y * 5, 142) / 255.0f > 0.70f) ? 0.78f : 1.0f;
        float v = (0.66f + 0.34f * n) * rock;
        tile(14, x, y, 0.31f * v, 0.24f * v, 0.17f * v);
    }
    // 15 sand
    for (int y = 0; y < T; ++y) for (int x = 0; x < T; ++x) {
        float n = h2(x, y, 151) / 255.0f;
        float grain = (h2(x * 7 + 1, y * 7 + 3, 152) / 255.0f > 0.66f) ? 1.14f : 1.0f;
        float v = (0.80f + 0.20f * n) * grain;
        tile(15, x, y, 0.72f * v, 0.64f * v, 0.50f * v);
    }
    // 16 plain skin, 17 the palm with finger creases (the fist face of the arm)
    for (int y = 0; y < T; ++y) for (int x = 0; x < T; ++x) {
        float shade = 0.94f + 0.06f * ((float)y / (float)T);      // very soft vertical falloff only
        tile(16, x, y, 0.875f * shade, 0.700f * shade, 0.590f * shade);
    }
    for (int y = 0; y < T; ++y) for (int x = 0; x < T; ++x) {
        float shade = 0.94f + 0.06f * ((float)y / (float)T);
        float finger = 0.0f;
        if (x == 4 || x == 8 || x == 12) finger = 1.0f;            // three grooves
        float tip = (y > 11) ? 1.0f : 0.0f;                        // fingertips read lighter
        float v = shade * (1.0f - 0.12f * finger) * (1.0f + 0.06f * tip);
        tile(17, x, y, 0.875f * v, 0.700f * v, 0.590f * v);
    }

    // 19 chest: oak planks with a dark frame and a latch
    for (int y = 0; y < T; ++y) for (int x = 0; x < T; ++x) {
        float n = h2(x, y, 191) / 255.0f;
        float plank = (y % 4 == 0) ? 0.78f : 1.0f;
        float v = (0.86f + 0.14f * n) * plank;
        float border = (x < 1 || y < 1 || x > T - 2 || y > T - 2) ? 0.68f : 1.0f;
        float latch = (x >= 6 && x <= 9 && y >= 5 && y <= 9) ? 1.0f : 0.0f;
        float r0 = 0.52f * v * border, g0 = 0.34f * v * border, b0 = 0.18f * v * border;
        if (latch > 0) { r0 = 0.86f; g0 = 0.78f; b0 = 0.42f; }
        tile(19, x, y, r0, g0, b0);
    }

    // 20 crafting table top: an oak slab with the 2x2 recipe grid burned into it
    for (int y = 0; y < T; ++y) for (int x = 0; x < T; ++x) {
        float n = h2(x, y, 203) / 255.0f;
        float plank = (y % 5 == 0) ? 0.80f : 1.0f;
        float v = (0.90f + 0.14f * n) * plank;
        float grid = ((x == 7 || x == 8) || (y == 7 || y == 8)) ? 0.62f : 1.0f;
        float rim = (x < 1 || y < 1 || x > T - 2 || y > T - 2) ? 0.72f : 1.0f;
        tile(20, x, y, 0.60f * v * grid * rim, 0.41f * v * grid * rim, 0.21f * v * grid * rim);
    }

    // 21 crafting table side: planks, a tool rack shadow and two legs
    for (int y = 0; y < T; ++y) for (int x = 0; x < T; ++x) {
        float n = h2(x, y, 213) / 255.0f;
        float plank = (y % 5 == 0) ? 0.74f : 1.0f;
        float v = (0.86f + 0.14f * n) * plank;
        float legs = (y > 11 && (x < 2 || x > T - 3)) ? 0.56f : 1.0f;
        float saw = (y >= 4 && y <= 6 && x >= 3 && x <= 12) ? 0.88f : 1.0f;   // a saw hanging on the side
        float rim = (x < 1 || y < 1) ? 0.75f : 1.0f;
        tile(21, x, y, 0.55f * v * legs * saw * rim, 0.37f * v * legs * saw * rim, 0.19f * v * legs * saw * rim);
    }

    // 18 the suit sleeve the arm comes out of
    for (int y = 0; y < T; ++y) for (int x = 0; x < T; ++x) {
        float shade = 0.92f + 0.08f * ((float)y / (float)T);
        float cuff = (x == 0 || x == 1) ? 0.82f : 1.0f;
        tile(18, x, y, 0.60f * shade * cuff, 0.66f * shade * cuff, 0.72f * shade * cuff);
    }

    // ---- 0.3.6 inventory icons: a little isometric cube per block (MC style)
    //      tile 32 + blockId. Empty slots simply draw nothing, so this is only ever
    //      used for things the player actually owns.
    for (uint8_t b = 1; b < B_COUNT; ++b) {
        const BlockDef& d = blockDef(b);
        int dst = 32 + (int)b;
        auto samp = [&](int srcTile, float uu, float vv, float& rr, float& gg, float& bb) {
            int tx = (srcTile % 8) * T, ty = (srcTile / 8) * T;
            int sx = tx + (int)(clampf(uu, 0.0f, 0.998f) * T);
            int sy = ty + (int)(clampf(vv, 0.0f, 0.998f) * T);
            size_t i = (size_t)(sy * S + sx) * 4;
            rr = img[i] / 255.0f; gg = img[i + 1] / 255.0f; bb = img[i + 2] / 255.0f;
        };
        // a parallelogram face: A(0,0) B(1,0) C(0,1) -> screen corners
        auto face = [&](int srcTile, float ax, float ay, float bx, float by, float cx, float cy, float shade) {
            float e1x = bx - ax, e1y = by - ay, e2x = cx - ax, e2y = cy - ay;
            float det = e1x * e2y - e1y * e2x;
            if (fabsf(det) < 1e-6f) return;
            float px4 = bx + cx - ax, py4 = by + cy - ay;
            int x0 = (int)floorf(std::min(std::min(ax, bx), std::min(cx, px4)));
            int x1 = (int)ceilf(std::max(std::max(ax, bx), std::max(cx, px4)));
            int y0 = (int)floorf(std::min(std::min(ay, by), std::min(cy, py4)));
            int y1 = (int)ceilf(std::max(std::max(ay, by), std::max(cy, py4)));
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x) {
                    float dx = (float)x + 0.5f - ax, dy = (float)y + 0.5f - ay;
                    float uu = (dx * e2y - dy * e2x) / det;
                    float vv = (e1x * dy - e1y * dx) / det;
                    if (uu < 0.0f || uu > 1.0f || vv < 0.0f || vv > 1.0f) continue;
                    float rr, gg, bb;
                    samp(srcTile, uu, vv, rr, gg, bb);
                    tile(dst, x, y, rr * shade, gg * shade, bb * shade);
                }
        };
        // top face (bright), then the two visible sides
        face(d.top, 8.0f, 1.0f, 15.0f, 4.0f, 1.0f, 4.0f, 1.00f);    // rhombus top
        face(d.side, 1.0f, 4.0f, 8.0f, 7.0f, 1.0f, 11.0f, 0.80f);   // left side
        face(d.side, 8.0f, 7.0f, 15.0f, 4.0f, 8.0f, 14.0f, 0.62f);  // right side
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
    for (int i = 0; i < NCH; ++i) { chunks_[i].vao = 0; chunks_[i].vbo = 0; chunks_[i].ibo = 0; chunks_[i].count = 0; }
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
        // 0.3.8: a GL name is meaningless once the context is gone. If these were left
        // non-zero, the next init() would think the chunk was already uploaded, bind a dead
        // VAO and the whole island would silently stop drawing after a resume.
        chunks_[i].vao = 0; chunks_[i].vbo = 0; chunks_[i].ibo = 0; chunks_[i].count = 0;
    }
    if (atlas_) glDeleteTextures(1, &atlas_);
    if (uiTex_) glDeleteTextures(1, &uiTex_);
    if (whiteTex_) glDeleteTextures(1, &whiteTex_);
    if (cjkTex_) glDeleteTextures(1, &cjkTex_);
    if (crackTex_) glDeleteTextures(1, &crackTex_);
    atlas_ = 0; uiTex_ = 0; whiteTex_ = 0; cjkTex_ = 0; crackTex_ = 0;
    if (skyVbo_) glDeleteBuffers(1, &skyVbo_);
    if (lineVbo_) glDeleteBuffers(1, &lineVbo_);
    if (uiVbo_) glDeleteBuffers(1, &uiVbo_);
    if (quadVbo_) glDeleteBuffers(1, &quadVbo_);
    if (skyVao_) glDeleteVertexArrays(1, &skyVao_);
    if (lineVao_) glDeleteVertexArrays(1, &lineVao_);
    if (uiVao_) glDeleteVertexArrays(1, &uiVao_);
    if (quadVao_) glDeleteVertexArrays(1, &quadVao_);
    skyVao_ = 0; skyVbo_ = 0; lineVao_ = 0; lineVbo_ = 0;
    uiVao_ = 0; uiVbo_ = 0; quadVao_ = 0; quadVbo_ = 0;
    if (progSky_) glDeleteProgram(progSky_);
    if (progWorld_) glDeleteProgram(progWorld_);
    if (progUi_) glDeleteProgram(progUi_);
    if (progLine_) glDeleteProgram(progLine_);
    if (progQuad_) glDeleteProgram(progQuad_);
    progSky_ = 0; progWorld_ = 0; progUi_ = 0; progLine_ = 0; progQuad_ = 0;
    ready_ = false;
}

// ---------------------------------------------------------------- world
void Renderer::syncWorld(World& w) {
    MeshData md;
    int budget = 3;                       // 0.3.7: a whole-chunk rebuild is a few ms; never do 16 in one frame
    for (int i = 0; i < NCH; ++i) {
        if (!w.chunkDirty(i)) continue;
        if (budget-- <= 0) break;
        w.clearDirty(i);
        w.buildChunk(i % NCX, i / NCX, md);
        ChunkGpu& c = chunks_[i];
        // 0.3.8: after a resume a name kept from the dead context looks valid but is not - the
        // driver may hand the same name to something else. Re-create whenever GL says it is gone.
        if (c.vao && !glIsVertexArray(c.vao)) {
            GLuint oldV = c.vbo, oldI = c.ibo;
            c.vao = 0;
            if (oldV) glDeleteBuffers(1, &oldV);
            if (oldI) glDeleteBuffers(1, &oldI);
            c.vbo = 0; c.ibo = 0;
        }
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
    // 0.3.7 perf: the sky is drawn AFTER the world now. The full-screen triangle writes
    // depth 1.0, and LEQUAL means every pixel the terrain already covered is rejected
    // before the (very expensive) planet shader runs.
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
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
    glDepthFunc(GL_LESS);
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

// ---------------------------------------------------------------- first person arm
// a blocky forearm + fist, placed like the minecraft one: low and to the right,
// angled in toward the crosshair, and it swings hard while you are mining
void Renderer::drawArm(const M4& vp, V3 eye, V3 fwd, V3 up, float swing, float walkPhase, float walkAmp) {
    if (!itemVao_) {
        glGenVertexArrays(1, &itemVao_);
        glGenBuffers(1, &itemVbo_);
        glBindVertexArray(itemVao_);
        glBindBuffer(GL_ARRAY_BUFFER, itemVbo_);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void*)0);
        glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void*)12);
        glEnableVertexAttribArray(2); glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void*)20);
        glBindVertexArray(0);
    }
    V3 right = norm(cross(fwd, up));
    // arm axis: forward, tipped down and slightly inward
    float ang = 0.30f - 0.14f * swing;             // resting angle, pitches up while punching
    V3 D = norm(fwd * cosf(ang) - up * 0.10f - right * (0.70f - 0.12f * swing));
    float bob = sinf(walkPhase * 2.0f) * 0.012f * walkAmp;
    V3 B = eye + right * 0.40f - up * (0.30f - bob) + fwd * (0.32f + 0.05f * swing);
    V3 U1 = norm(cross(D, up));
    V3 U2 = norm(cross(D, U1));
    // punch: the whole arm kicks forward on the beat
    V3 push = fwd * (0.09f * swing) - up * (0.02f * swing);

    std::vector<Vtx> vb;
    vb.reserve(96);
    auto box = [&](float t0, float t1, float hw, float hh, float shadeMul, int tile) {
        V3 c[8];
        float ts[2] = {t0, t1}, xs[2] = {-hw, hw}, ys[2] = {-hh, hh};
        for (int i = 0; i < 2; ++i) for (int j = 0; j < 2; ++j) for (int k = 0; k < 2; ++k) {
            int n = (i * 4) + (j * 2) + k;
            c[n] = B + push + D * ts[i] + U1 * xs[j] + U2 * ys[k];
        }
        struct F { int a, b, cc, d; float sh; };
        const F faces[6] = {
            {2, 3, 1, 0, 0.62f},   // near end (toward the camera)
            {4, 5, 7, 6, 1.00f},   // far end (fist face, brightest)
            {0, 4, 6, 2, 0.92f},   // -side
            {1, 3, 7, 5, 0.84f},   // +side
            {0, 1, 5, 4, 0.88f},    // top
            {2, 6, 7, 3, 0.62f},   // bottom
        };
        float tu0 = (float)(tile % 8) / 8.0f + 0.003f, tv0 = (float)(tile / 8) / 8.0f + 0.003f;
        float tu1 = tu0 + 0.119f, tv1 = tv0 + 0.119f;
        float uvs[4][2] = {{tu0, tv1}, {tu1, tv1}, {tu1, tv0}, {tu0, tv0}};
        for (int i = 0; i < 6; ++i) {
            const F& f = faces[i];
            int idx[6] = {f.a, f.b, f.cc, f.a, f.cc, f.d};
            for (int k = 0; k < 6; ++k) {
                V3 q = c[idx[k]];
                Vtx vx;
                vx.x = q.x; vx.y = q.y; vx.z = q.z;
                int uvk = (k == 0 ? 0 : (k == 1 ? 1 : (k == 2 ? 2 : (k == 3 ? 0 : (k == 4 ? 2 : 3))))); 
                vx.u = uvs[uvk][0]; vx.v = uvs[uvk][1];
                vx.shade = f.sh * shadeMul;
                vx.emis = 0.0f;
                vb.push_back(vx);
            }
        }
    };
    box(0.000f, 0.028f, 0.030f, 0.033f, 0.96f, 18);  // a sliver of suit cuff
    box(0.026f, 0.078f, 0.026f, 0.029f, 0.94f, 16);  // wrist
    box(0.074f, 0.140f, 0.033f, 0.037f, 1.00f, 17);  // the small palm, fingers on the far face

    glUseProgram(progWorld_);
    glUniformMatrix4fv(wVP_, 1, GL_FALSE, vp.m);
    glUniform3f(wCam_, eye.x, eye.y, eye.z);
    glUniform1f(wTime_, 0.0f);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, atlas_);
    glUniform1i(wTex_, 0);
    glDisable(GL_CULL_FACE);
    glBindVertexArray(itemVao_);
    glBindBuffer(GL_ARRAY_BUFFER, itemVbo_);
    glBufferData(GL_ARRAY_BUFFER, vb.size() * sizeof(Vtx), vb.data(), GL_DYNAMIC_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)vb.size());
    glBindVertexArray(0);
    glEnable(GL_CULL_FACE);
}

void Renderer::drawBlockItem(const M4& vp, V3 c, float size, int tile, float spin, float time) {
    if (!itemVao_) {
        glGenVertexArrays(1, &itemVao_);
        glGenBuffers(1, &itemVbo_);
        glBindVertexArray(itemVao_);
        glBindBuffer(GL_ARRAY_BUFFER, itemVbo_);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void*)0);
        glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void*)12);
        glEnableVertexAttribArray(2); glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void*)20);
        glBindVertexArray(0);
    }
    float h = size * 0.5f;
    float u0 = (float)(tile % 8) / 8.0f + 0.002f, v0 = (float)(tile / 8) / 8.0f + 0.002f;
    float u1 = u0 + 0.121f, v1 = v0 + 0.121f;
    float cs = cosf(spin), sn = sinf(spin);
    auto rot = [&](float x, float z, float& ox, float& oz) { ox = x * cs - z * sn; oz = x * sn + z * cs; };
    V3 corners[8] = {v3(-h,-h,-h), v3(h,-h,-h), v3(h,h,-h), v3(-h,h,-h),
                     v3(-h,-h, h), v3(h,-h, h), v3(h,h, h), v3(-h,h, h)};
    struct Face { int a, b, cc, d; float sh; };
    static const Face faces[6] = {
        {4, 5, 6, 7, 0.86f},   // +z
        {1, 0, 3, 2, 0.70f},   // -z
        {0, 4, 7, 3, 0.78f},   // -x
        {5, 1, 2, 6, 0.78f},   // +x
        {7, 6, 2, 3, 1.00f},   // +y (top, the brightest face)
        {0, 1, 5, 4, 0.55f},   // -y
    };
    std::vector<Vtx> vb;
    vb.reserve(36);
    float uvs[4][2] = {{u0, v1}, {u1, v1}, {u1, v0}, {u0, v0}};
    for (int i = 0; i < 6; ++i) {
        const Face& f = faces[i];
        int idx[6] = {f.a, f.b, f.cc, f.a, f.cc, f.d};
        for (int k = 0; k < 6; ++k) {
            V3 q = corners[idx[k]];
            float ox, oz;
            rot(q.x, q.z, ox, oz);
            Vtx vx;
            vx.x = c.x + ox; vx.y = c.y + q.y; vx.z = c.z + oz;
            vx.u = uvs[k == 0 ? 0 : (k == 1 ? 1 : (k == 2 ? 2 : (k == 3 ? 0 : (k == 4 ? 2 : 3))) )][0];
            vx.v = uvs[k == 0 ? 0 : (k == 1 ? 1 : (k == 2 ? 2 : (k == 3 ? 0 : (k == 4 ? 2 : 3))) )][1];
            vx.shade = f.sh;
            vx.emis = 0.0f;
            vb.push_back(vx);
        }
    }
    glUseProgram(progWorld_);
    glUniformMatrix4fv(wVP_, 1, GL_FALSE, vp.m);
    glUniform3f(wCam_, c.x, c.y, c.z);
    glUniform1f(wTime_, time);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, atlas_);
    glUniform1i(wTex_, 0);
    glBindVertexArray(itemVao_);
    glBindBuffer(GL_ARRAY_BUFFER, itemVbo_);
    glBufferData(GL_ARRAY_BUFFER, vb.size() * sizeof(Vtx), vb.data(), GL_DYNAMIC_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)vb.size());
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
    float t = 0.011f;
    V3 cx[2] = {c0, c1};
    for (int i = 0; i < 2; ++i) for (int j = 0; j < 2; ++j) { seg(v3(c0.x, cx[i].y, cx[j].z), v3(c1.x, cx[i].y, cx[j].z), t); }
    for (int i = 0; i < 2; ++i) for (int j = 0; j < 2; ++j) { seg(v3(cx[i].x, c0.y, cx[j].z), v3(cx[i].x, c1.y, cx[j].z), t); }
    for (int i = 0; i < 2; ++i) for (int j = 0; j < 2; ++j) { seg(v3(cx[i].x, cx[j].y, c0.z), v3(cx[i].x, cx[j].y, c1.z), t); }

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glUseProgram(progLine_);
    glUniformMatrix4fv(lVP_, 1, GL_FALSE, vp.m);
    glUniform4f(lColor_, 0.02f, 0.02f, 0.02f, 0.95f);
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
