// ============================================================
//  StarIsle 海王星：渲染距离 + 大小，都在这里改
//  出自 src/renderer.cpp 的天空着色器 kSkyFS（GLSL 片段着色器，用 C++ 字符串存着）
//  下面两行就是"远近"和"大小"：
//      npc = 归一化方向 * 600.0     <- 600 是离相机的距离（单位=方块/米）
//      nrad = 250.0                 <- 250 是球半径
//  屏幕上的角直径 ≈ 2 * atan(nrad / 距离)：
//      600 / 250  -> 约 45°（现在这版，抬头几乎占满半屏）
//      900 / 250  -> 约 31°
//      600 / 400  -> 约 67°（更巨大，会开始顶到屏幕上下边）
//  想再近就减距离，想更巨大就加半径；两者一起改，观感最稳。
//  方向 (-0.150, 0.420, -0.895) 决定它挂在天空哪个方位（yaw≈-0.17、抬角≈0.42 附近正对）。
// ============================================================

  // ---------------------------------------------------------------- Neptune, deep blue ice giant
  {
    vec3 npc = normalize(vec3(-0.150, 0.420, -0.895)) * 600.0;
    float nrad = 250.0;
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
      float q1 = fbm(vec3(stretched * 1.05, lat * 5.0, 3.7));
      float q2 = fbm(vec3(stretched * 5.0 + q1 * 1.0, lat * 26.0, 11.0));
      float flow = sin(lat * 11.0 + q1 * 1.5 + q2 * 0.55);
      float band = smoothstep(-0.35, 0.55, flow);
      vec3 deepC = vec3(0.030, 0.088, 0.265);
      vec3 midC  = vec3(0.105, 0.265, 0.520);
      vec3 paleC = vec3(0.470, 0.640, 0.870);
      vec3 base = mix(deepC, midC, band);
      base = mix(base, paleC, smoothstep(0.55, 0.95, q2) * 0.30);
      // cirrus wisps that only exist at the high latitudes
      float cir = smoothstep(0.72, 0.98, sin(lat * 17.0 + q2 * 3.0)) * smoothstep(0.30, 0.95, abs(lat) / 1.2);
      base = mix(base, vec3(0.58, 0.74, 0.94), cir * 0.30);

      // --- relief: derivative of the fine noise gives grain instead of flat paint
      float e = 0.018;
      float nA = noise3(vec3(stretched * 20.0, lat * 44.0, 21.0));
      float nx = noise3(vec3((stretched + e) * 20.0, lat * 44.0, 21.0)) - nA;
      float ny = noise3(vec3(stretched * 20.0, (lat + e) * 44.0, 21.0)) - nA;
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
        float g = exp(-(d - nrad) / 30.0);
        float facing = smoothstep(0.0, 0.85, dot(normalize(cp), L) * 0.5 + 0.5);
        bestCol += vec3(0.26, 0.52, 1.00) * g * (0.14 + 0.34 * facing);
      }
    }
  }
