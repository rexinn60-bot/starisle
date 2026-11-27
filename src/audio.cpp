// audio.cpp — procedural sound bank + a tiny 32-voice mixer.
#include "audio.h"
#include <cmath>
#include <cstdio>
#include <cstring>

#ifdef __ANDROID__
#include <aaudio/AAudio.h>
#endif

static const float kPi = 3.14159265f;

// ---------------------------------------------------------------- synthesis
static void pushTone(std::vector<float>& out, int sr, float dur, float f0, float f1,
                     float gain, float attack, float decayPow) {
    int n = (int)(dur * sr);
    float ph = 0.0f;
    for (int i = 0; i < n; ++i) {
        float t = (float)i / n;
        float f = f0 + (f1 - f0) * t;
        ph += 2.0f * kPi * f / sr;
        float env = (t < attack) ? (t / attack) : powf(1.0f - (t - attack) / (1.0f - attack), decayPow);
        out.push_back(sinf(ph) * env * gain);
    }
}

static void pushNoise(std::vector<float>& out, int sr, float dur, uint32_t seed, float lp, float gain,
                      float attack, float decayPow) {
    int n = (int)(dur * sr);
    uint32_t s = seed;
    float y = 0.0f;
    for (int i = 0; i < n; ++i) {
        float t = (float)i / n;
        float env = (t < attack) ? (t / attack) : powf(1.0f - (t - attack) / (1.0f - attack), decayPow);
        (void)t;
        // one-pole low pass on white noise
        s = s * 1103515245u + 12345u;
        float w = (float)((s >> 9) & 0x7fffff) / 4194304.0f - 1.0f;
        y += lp * (w - y);
        out.push_back(y * env * gain);
    }
}

static void mixInto(std::vector<float>& dst, const std::vector<float>& src) {
    if (dst.size() < src.size()) dst.resize(src.size(), 0.0f);
    for (size_t i = 0; i < src.size(); ++i) dst[i] += src[i];
}

bool Audio::init() {
    if (ready_) return true;
    buildBank();

    // ---- 12 s ambience loop: four chords, cosine windows that sum to 1 across the seam
    music_.assign((size_t)sr_ * 12, 0.0f);
    struct Chord { float f[3]; float amp; };
    static const float hz[4][3] = {
        {110.0f, 164.8f, 220.0f},   // A minor
        {87.3f, 130.8f, 174.6f},    // F major
        {98.0f, 146.8f, 196.0f},    // G
        {130.8f, 164.8f, 261.6f},   // C
    };
    for (int c = 0; c < 4; ++c) {
        for (int k = 0; k < 3; ++k) {
            // quantise so the note completes whole cycles in the 12 s loop -> seamless
            float fq = roundf(hz[c][k] * 12.0f) / 12.0f;
            float amp = 0.28f / (float)(k + 1);
            for (size_t i = 0; i < music_.size(); ++i) {
                float t = (float)i / sr_;
                float d = t - (float)c * 3.0f;
                while (d > 6.0f) d -= 12.0f;
                while (d < -6.0f) d += 12.0f;
                float win = 0.0f;
                if (fabsf(d) < 1.5f) { float x = cosf(kPi * d / 3.0f); win = x * x; }
                float lfo = 0.72f + 0.28f * sinf(2.0f * kPi * t / 6.0f + (float)k * 1.7f);
                music_[i] += sinf(2.0f * kPi * fq * t + (float)k * 0.9f) * win * amp * lfo;
            }
        }
    }
    // faint high shimmer + a slow noise wash so it feels like open space, not a test tone
    {
        uint32_t s = 0x51ed270bu;
        float lp = 0.02f, y = 0.0f;
        for (size_t i = 0; i < music_.size(); ++i) {
            float t = (float)i / sr_;
            s = s * 1103515245u + 12345u;
        float w = (float)((s >> 9) & 0x7fffff) / 4194304.0f - 1.0f;
            y += lp * (w - y);
            music_[i] += y * 2.6f * (0.55f + 0.45f * sinf(2.0f * kPi * t / 12.0f));
        }
    }
    for (size_t i = 0; i < music_.size(); ++i) music_[i] *= 0.55f;

    voices_.assign(32, Voice());
    ready_ = true;

#ifdef __ANDROID__
    AAudioStreamBuilder* b = nullptr;
    AAudio_createStreamBuilder(&b);
    AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_FLOAT);
    AAudioStreamBuilder_setChannelCount(b, 2);
    AAudioStreamBuilder_setSampleRate(b, sr_);
    AAudioStreamBuilder_setPerformanceMode(b, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    AAudioStreamBuilder_setDataCallback(b, Audio::onData, this);
    AAudioStream* st = nullptr;
    aaudio_result_t r = AAudioStreamBuilder_openStream(b, &st);
    AAudioStreamBuilder_delete(b);
    if (r != AAUDIO_OK) return true;   // game still runs, just silent
    stream_ = st;
    AAudioStream_requestStart(st);
#endif
    return true;
}

void Audio::shutdown() {
#ifdef __ANDROID__
    if (stream_) {
        AAudioStream* st = (AAudioStream*)stream_;
        AAudioStream_requestStop(st);
        AAudioStream_close(st);
        stream_ = nullptr;
    }
#endif
    ready_ = false;
}

void Audio::buildBank() {
    bank_.assign(B_COUNT, Sample());

    // click: short two-tone blip, deliberately dry like a minecraft button
    {
        std::vector<float> v;
        pushTone(v, sr_, 0.055f, 820.0f, 540.0f, 0.55f, 0.08f, 2.6f);
        bank_[B_CLICK].pcm = v;
    }
    // footstep: low body thump + gravel crunch; played slightly detuned per step
    {
        std::vector<float> v;
        pushTone(v, sr_, 0.15f, 96.0f, 58.0f, 0.50f, 0.06f, 2.2f);
        std::vector<float> nz;
        pushNoise(nz, sr_, 0.12f, 0x1234567u, 0.28f, 0.38f, 0.10f, 2.0f);
        mixInto(v, nz);
        bank_[B_STEP].pcm = v;
    }
    // block break: broadband crunch that slides down in pitch
    {
        std::vector<float> v;
        pushNoise(v, sr_, 0.26f, 0x9e3779b9u, 0.62f, 0.72f, 0.06f, 1.8f);
        std::vector<float> th;
        pushTone(th, sr_, 0.20f, 210.0f, 70.0f, 0.30f, 0.08f, 2.0f);
        mixInto(v, th);
        bank_[B_BREAK].pcm = v;
    }
    // place: dull knock on rock
    {
        std::vector<float> v;
        pushTone(v, sr_, 0.10f, 150.0f, 92.0f, 0.55f, 0.05f, 3.0f);
        std::vector<float> nz;
        pushNoise(nz, sr_, 0.07f, 0xabcdef01u, 0.35f, 0.35f, 0.08f, 3.0f);
        mixInto(v, nz);
        bank_[B_PLACE].pcm = v;
    }
    // whoosh for the splash / panel open
    {
        std::vector<float> v;
        pushNoise(v, sr_, 0.55f, 0x7fffffffu, 0.12f, 0.55f, 0.35f, 1.2f);
        bank_[B_WHOOSH].pcm = v;
    }
}

float Audio::readBank(int bank, float pos) const {
    if (bank < 0 || bank >= (int)bank_.size()) return 0.0f;
    const std::vector<float>& p = bank_[bank].pcm;
    int i = (int)pos;
    if (i < 0 || i >= (int)p.size() - 1) return 0.0f;
    float x = pos - (float)i;
    return p[i] * (1.0f - x) + p[i + 1] * x;
}

void Audio::startVoice(int bank, float gain, float rate, bool loop) {
    if (!ready_) return;
    Voice* slot = nullptr;
    for (Voice& v : voices_) if (!v.live) { slot = &v; break; }
    if (!slot) return;
    slot->bank = bank; slot->pos = 0.0f; slot->rate = rate; slot->gain = gain; slot->loop = loop; slot->live = true;
}

void Audio::click() { startVoice(B_CLICK, 0.85f * sfxVol_, 1.0f, false); }
void Audio::place() { startVoice(B_PLACE, 0.80f * sfxVol_, 1.0f, false); }
void Audio::step(bool leftFoot) {
    startVoice(B_STEP, 0.62f * stepVol_, (leftFoot ? 1.03f : 0.97f) + 0.02f * (float)((mixedSamples_ >> 12) % 3), false);
}
void Audio::blockBreak(float hardness) {
    float r = 0.92f + 0.10f * hardness;
    startVoice(B_BREAK, 0.72f * sfxVol_, r, false);
}
void Audio::splash() { startVoice(B_WHOOSH, 0.5f * sfxVol_, 1.0f, false); }

void Audio::setMusicVol(float v) { musicVol_ = v < 0 ? 0 : (v > 1 ? 1 : v); }
void Audio::setSfxVol(float v) { sfxVol_ = v < 0 ? 0 : (v > 1 ? 1 : v); }
void Audio::setStepVol(float v) { stepVol_ = v < 0 ? 0 : (v > 1 ? 1 : v); }
void Audio::setPlaying(bool on) { playing_ = on; }

void Audio::mix(float* out, int frames) {
    if (!playing_ || !ready_) {
        for (int i = 0; i < frames * 2; ++i) out[i] = 0.0f;
        return;
    }
    float peak = 0.0f;
    for (int i = 0; i < frames; ++i) {
        float mus = music_[musicPos_];
        musicPos_ += 1.0f;
        if (musicPos_ >= (float)music_.size()) musicPos_ -= (float)music_.size();

        float acc = mus * musicVol_ * 0.55f;
        for (Voice& v : voices_) {
            if (!v.live) continue;
            acc += readBank(v.bank, v.pos) * v.gain;
            v.pos += v.rate;
            int len = (int)bank_[v.bank].pcm.size();
            if (v.pos >= (float)len - 1) {
                if (v.loop) v.pos = 0.0f; else v.live = false;
            }
        }
        if (acc > 1.0f) acc = 1.0f;
        if (acc < -1.0f) acc = -1.0f;
        float a = fabsf(acc);
        if (a > peak) peak = a;
        out[i * 2] = acc;
        out[i * 2 + 1] = acc;
    }
    lastPeak = peak;
    mixedSamples_ += frames;
}

#ifdef __ANDROID__
int Audio::onData(AAudioStream* stream, void* user, void* audioData, int32_t numFrames) {
    (void)stream;
    Audio* self = (Audio*)user;
    self->mix((float*)audioData, numFrames);
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}
#endif
