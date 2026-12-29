// 44.1 kHz float stereo from the sound board -> 48 kHz 16-bit audout.
#pragma once
#include <cstddef>
#include <cstdint>
#include <deque>
#include <vector>
#include <switch.h>

class AudioOut {
public:
    ~AudioOut() { close(); }
    bool open();
    void close();
    void push(const std::vector<float> &samples); // interleaved L R
    unsigned queued_ms() const;
    float gain = 6; // the board's own level is low; loud peaks are rounded off
    uint64_t underruns = 0, dropped = 0;

private:
    static constexpr unsigned kIn = 44100, kOut = 48000, kFrames = 512, kBuffers = 16;
    static constexpr size_t kBytes = 0x1000; // audout wants whole pages
    static constexpr double kTarget = 0.085; // seconds waiting to be played
    struct Block { AudioOutBuffer header; int16_t *data; bool busy; };
    void collect();
    static constexpr unsigned kFade = 256;
    float level(float sample) const;
    double waiting() const; // seconds, both queues
    Block blocks_[kBuffers] = {};
    std::deque<float> fifo_;
    double phase_ = 0, stretch_ = 0;
    unsigned fade_ = 0; // samples of fade-in left after a gap
    unsigned busy_ = 0;
    bool open_ = false, playing_ = false;
};
