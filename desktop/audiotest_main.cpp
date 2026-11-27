// audiotest_main.cpp — offline check of the synth/mixer: writes a wav and prints levels.
#include "audio.h"
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <vector>

int main(int argc, char** argv) {
    std::string out = argc > 1 ? argv[1] : "/tmp/starisle_audio.wav";
    Audio a;
    a.init();
    int sr = a.sampleRate();
    int frames = sr * (argc > 2 ? atoi(argv[2]) : 6);
    std::vector<float> buf((size_t)frames * 2, 0.0f);

    // schedule: click at 0.2s, two steps at 0.5/0.9, break at 1.6s, place at 2.6s, click at 3.0s
    int cursor = 0;
    float peak = 0, rms = 0;
    int doneClick = 0, doneStep = 0, doneBreak = 0, donePlace = 0, doneClick2 = 0;
    for (int f = 0; f < frames; f += 256) {
        float t = (float)f / sr;
        if (!doneClick && t > 0.2f) { a.click(); doneClick = 1; }
        if (doneStep < 2 && t > 0.5f && (doneStep == 0 || t > 0.9f)) { a.step(doneStep == 0); doneStep++; }
        if (!doneBreak && t > 1.6f) { a.blockBreak(1.5f); doneBreak = 1; }
        if (!donePlace && t > 2.6f) { a.place(); donePlace = 1; }
        if (!doneClick2 && t > 3.0f) { a.click(); doneClick2 = 1; }
        int n = frames - f < 256 ? frames - f : 256;
        a.mix(&buf[(size_t)f * 2], n);
        for (int i = 0; i < n; ++i) {
            float v = buf[(size_t)(f + i) * 2];
            peak = fmaxf(peak, fabsf(v));
            rms += v * v;
        }
        cursor += n;
    }
    rms = sqrtf(rms / (float)(frames));

    FILE* fp = fopen(out.c_str(), "wb");
    if (!fp) { printf("cannot write %s\n", out.c_str()); return 1; }
    int16_t hdr[22] = {0};
    // minimal RIFF/WAVE header
    fwrite("RIFF", 1, 4, fp); uint32_t sz = frames * 4; fwrite(&sz, 4, 1, fp); fwrite("WAVEfmt ", 1, 8, fp);
    uint32_t fmtsz = 16; fwrite(&fmtsz, 4, 1, fp); uint16_t fmt = 1, ch = 2; fwrite(&fmt, 2, 1, fp);
    fwrite(&ch, 2, 1, fp); uint32_t rate = sr; fwrite(&rate, 4, 1, fp);
    uint32_t br = sr * 4; fwrite(&br, 4, 1, fp); uint16_t ba = 4; fwrite(&ba, 2, 1, fp);
    uint16_t bits = 16; fwrite(&bits, 2, 1, fp);
    fwrite("data", 1, 4, fp); uint32_t dsz = frames * 4; fwrite(&dsz, 4, 1, fp);
    for (int i = 0; i < frames * 2; ++i) {
        float v = buf[i];
        if (v > 1) v = 1; if (v < -1) v = -1;
        int16_t s = (int16_t)(v * 32000);
        fwrite(&s, 2, 1, fp);
    }
    fclose(fp);
    (void)hdr; (void)cursor;
    printf("wrote %s  frames=%d peak=%.3f rms=%.4f\n", out.c_str(), frames, peak, rms);
    return (peak > 0.02f ? 0 : 1);
}
