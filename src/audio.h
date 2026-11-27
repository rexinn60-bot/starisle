// audio.h — 星屿 / StarIsle sound: everything is synthesised in C++, no sample files.
// Backend: AAudio on Android, silent on desktop (the mixer is identical and testable).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#ifdef __ANDROID__
#include <aaudio/AAudio.h>
#endif

class Audio {
public:
    bool init();
    void shutdown();
    void setPlaying(bool on);

    // three independent buses: ambience / effects / footsteps (the last is its own mix bus)
    void setMusicVol(float v);
    void setSfxVol(float v);
    void setStepVol(float v);
    float musicVol() const { return musicVol_; }
    float sfxVol() const { return sfxVol_; }
    float stepVol() const { return stepVol_; }

    void click();                       // any ui button
    void step(bool leftFoot);           // footstep, its own bus
    void blockBreak(float hardness);    // break a block
    void place();                       // put a block down
    void splash();                      // soft whoosh when the logo appears / leaves
    void pickup();                      // item picked up off the ground

    // pulls one stereo block; used by the device callback and by the wav-dump test
    void mix(float* interleavedStereo, int frames);

    int sampleRate() const { return sr_; }
    double secondsMixed() const { return (double)mixedSamples_ / (double)sr_; }
    float lastPeak = 0.0f;              // peak of the most recent mixed block (test hook)

private:
    struct Sample { std::vector<float> pcm; };
    struct Voice { int bank = -1; int idx = 0; float pos = 0, rate = 1.0f, gain = 0.0f; bool loop = false; bool live = false; };
    enum { B_CLICK = 0, B_STEP, B_BREAK, B_PLACE, B_WHOOSH, B_PICK, B_COUNT };

    void buildBank();
    void startVoice(int bank, float gain, float rate, bool loop);
    float readBank(int bank, float pos) const;

    // --- synthesis helpers
    static uint32_t rnd(uint32_t& s) { s = s * 1103515245u + 12345u; return s; }
    static float noise(uint32_t& s) { return ((float)((rnd(s) >> 9) & 0x7fffff) / 4194304.0f) - 1.0f; }

    int sr_ = 44100;
    std::vector<Sample> bank_;
    std::vector<float> music_;          // 24 s seamless lonely-melody loop
    float musicPos_ = 0.0f;
    std::vector<Voice> voices_;
    float musicVol_ = 0.62f, sfxVol_ = 0.88f, stepVol_ = 0.80f;
    bool playing_ = true;
    bool ready_ = false;
    int64_t mixedSamples_ = 0;

#ifdef __ANDROID__
    void* stream_ = nullptr;
    static int onData(AAudioStream* stream, void* user, void* audioData, int32_t numFrames);
#endif
};
