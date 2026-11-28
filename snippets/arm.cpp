// ============================================================
//  StarIsle 第一人称手臂（右侧按"调这里"是全部可调参数）
//  从 src/renderer.cpp 原样摘出来，直接改这一份就行。
//  依赖：Vtx / V3 / M4 是工程里已有的类型；itemVao_/itemVbo_ 是 Renderer 的成员；
//        progWorld_/wVP_/wCam_/wTime_/wTex_ 是渲染世界方块用的同一套着色器。
//  贴图：手臂用的三块纹理来自 atlas 的 tile 16/17/18，生成代码放在文件末尾。
//
//  参数速查（都在 drawArm 里）：
//    B  = eye + right * 0.40 - up * (0.30 - bob) + fwd * 0.32
//         right*0.40 越大 -> 越靠屏幕右边（越小越居中）
//         up*0.30    越大 -> 越压低，露出的手掌越少（"往后拉"就是加大这个）
//         fwd*0.32   越大 -> 越远离相机，看起来越小
//    ang = 0.30 - 0.14 * swing        手臂相对视线的俯角
//    D                                手臂指向：fwd*cos(ang) - up*0.10 - right*(0.70-0.12*swing)
//    三个 box(...)：
//        box(t0, t1, hw, hh, 明暗, tile)   t0/t1 是沿手臂的起止距离，hw/hh 是半宽/半高
//        想"只看见一个小手掌" -> 缩小第三个 box 的 hw/hh（现在 0.033 / 0.037），
//        同时把第一个 box 缩短到 0.02 左右，让袖口只在屏幕上露出一条边。
// ============================================================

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

#if 0   // ---- 调用点（src/game.cpp 的 render() 里），改成这一份即可 ----
    // swing: 0 = 静止，1 = 挥到最前；walkPhase: 走路相位；walkAmp: 0~1 的走动幅度
    float sw = mineHeld_ ? (0.5f + 0.5f * sinf(bobT_ * 15.0f)) : 0.0f;   // 挖方块：连续来回
    if (placeAnim_ > 0.0f) {                                             // 放置：一次完整的下砸
        float a = 1.0f - placeAnim_;
        sw = std::max(sw, 0.55f + 0.45f * sinf(a * 3.14159f));
    }
    r.drawArm(vp, eyeP, fwd, upv, sw, bobT_, clampf(walkSpd_, 0, 1));
#endif

#if 0   // ---- 手臂贴图 tile 16/17/18 的生成代码（src/renderer.cpp::buildAtlas 里）----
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
#endif
