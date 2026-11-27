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

// one bell note added into a circular buffer so the tail wraps and the loop stays seamless
static void addBell(std::vector<float>& buf, int sr, float t0, float freq, float gain, float decay) {
    size_t n = buf.size();
    int len = (int)(decay * 3.4f * (float)sr);
    double p1 = 0.0, p2 = 0.0, p3 = 0.0, p4 = 0.0;
    for (int i = 0; i < len; ++i) {
        float t = (float)i / (float)sr;
        float env = expf(-t / decay) * (1.0f - expf(-t / 0.010f));
        p1 += 2.0 * kPi * freq / sr;
        p2 += 2.0 * kPi * freq * 2.003f / sr;
        p3 += 2.0 * kPi * freq * 3.01f / sr;
        p4 += 2.0 * kPi * freq * 0.998f / sr;
        float v = sinf((float)p1) * 1.00f + sinf((float)p2) * 0.36f * expf(-t * 2.2f)
                + sinf((float)p3) * 0.16f * expf(-t * 3.4f) + sinf((float)p4) * 0.22f;
        size_t k = (size_t)((t0 + t) * sr) % n;
        buf[k] += v * env * gain;
    }
}

bool Audio::init() {
    if (ready_) return true;
    buildBank();

    // ---- 24 s loneliness: sparse pentatonic bells, a low drone, and a wrap-around reverb
    {
        const int N = sr_ * 24;
        music_.assign((size_t)N, 0.0f);

        // --- the melody line: A minor pentatonic, slow, one note every couple of seconds
        struct Note { float t, hz, g, dec; };
        static const Note notes[] = {
            { 0.0f, 220.00f, 0.30f, 2.40f},   // A3   the phrase opens alone
            { 2.3f, 329.63f, 0.21f, 2.00f},   // E4
            { 4.1f, 261.63f, 0.20f, 2.00f},   // C4
            { 6.1f, 392.00f, 0.17f, 1.90f},   // G4
            { 7.8f, 293.66f, 0.16f, 1.90f},   // D4
            { 9.7f, 220.00f, 0.25f, 2.50f},   // A3   falls back home
            {11.5f, 174.61f, 0.21f, 2.60f},   // F3   the low turn
            {13.2f, 261.63f, 0.17f, 2.00f},   // C4
            {14.9f, 329.63f, 0.19f, 2.10f},   // E4
            {16.5f, 196.00f, 0.23f, 2.60f},   // G3
            {18.3f, 246.94f, 0.13f, 1.90f},   // B3   the lonely leading tone
            {19.9f, 164.81f, 0.22f, 2.60f},   // E3
            {21.7f, 220.00f, 0.19f, 2.40f},   // A3
            {23.1f, 293.66f, 0.11f, 1.70f},   // D4   hands back to the top of the loop
        };
        for (const Note& nt : notes) addBell(music_, sr_, nt.t, nt.hz, nt.g, nt.dec);

        // very faint octave shimmer, the "someone is still out here" layer
        addBell(music_, sr_, 5.0f, 523.25f, 0.055f, 1.6f);
        addBell(music_, sr_, 15.6f, 659.25f, 0.045f, 1.6f);

        // --- low drone: two whole-cycle tones inside the 24 s loop, slow breathing
        for (int i = 0; i < N; ++i) {
            float t = (float)i / sr_;
            float breath = 0.55f + 0.45f * sinf(2.0f * kPi * t / 12.0f);
            music_[i] += sinf(2.0f * kPi * 110.0f * t) * 0.030f * breath;
            music_[i] += sinf(2.0f * kPi * 164.7917f * t + 0.7f) * 0.017f * (1.0f - breath * 0.4f);
        }

        // --- air: filtered noise wash, seam blended so the loop does not tick
        {
            uint32_t st = 0x51ed270bu;
            float lp = 0.018f, y = 0.0f;
            std::vector<float> air((size_t)N, 0.0f);
            for (int i = 0; i < N; ++i) {
                float t = (float)i / sr_;
                st = st * 1103515245u + 12345u;
                float w = (float)((st >> 9) & 0x7fffff) / 4194304.0f - 1.0f;
                y += lp * (w - y);
                air[i] = y * 1.5f * (0.6f + 0.4f * sinf(2.0f * kPi * t / 24.0f));
            }
            int F = (int)(0.35f * sr_);
            for (int i = 0; i < F; ++i) {
                float k = (float)i / (float)F;
                air[i] = air[i] * (0.4f + 0.6f * k) + air[N - F + i] * (0.6f - 0.6f * k);
            }
            for (int i = 0; i < N; ++i) music_[i] += air[i];
        }

        // --- wrap-around reverb: five taps read circularly, so the seam is inaudible
        {
            static const float dt[5] = {0.113f, 0.197f, 0.291f, 0.423f, 0.561f};
            static const float dg[5] = {0.34f, 0.23f, 0.155f, 0.095f, 0.055f};
            std::vector<float> wet((size_t)N, 0.0f);
            for (int k = 0; k < 5; ++k) {
                int d = (int)(dt[k] * sr_);
                for (int i = 0; i < N; ++i) {
                    int j = (i - d + N) % N;
                    wet[i] += music_[j] * dg[k];
                }
            }
            // second pass gives the long diffuse tail without a convolution
            for (int i = 0; i < N; ++i) music_[i] = music_[i] * 0.72f + wet[i] * 0.55f;
        }

        // gentle gain: keep the peak under control but leave the notes audible
        double sum = 0.0;
        for (int i = 0; i < N; ++i) sum += music_[i] * music_[i];
        float rms = (float)sqrt(sum / (double)N);
        float g = (rms > 1e-5f) ? (0.085f / rms) : 1.0f;
        for (int i = 0; i < N; ++i) music_[i] *= g;
    }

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
    // pickup: short bright two-step chirp, the classic "item in the bag" pop
    {
        std::vector<float> v;
        pushTone(v, sr_, 0.05f, 660.0f, 880.0f, 0.45f, 0.06f, 2.0f);
        std::vector<float> hi;
        pushTone(hi, sr_, 0.075f, 990.0f, 1320.0f, 0.34f, 0.28f, 2.4f);
        mixInto(v, hi);
        bank_[B_PICK].pcm = v;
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
void Audio::pickup() { startVoice(B_PICK, 0.55f * sfxVol_, 1.0f, false); }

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

        float acc = mus * musicVol_ * 0.85f;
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
