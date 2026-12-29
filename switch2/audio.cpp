#include "audio.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <malloc.h>

bool AudioOut::open()
{
    static_assert(kFrames * 4 <= kBytes);
    if (R_FAILED(audoutInitialize()))
        return false;
    for (auto &b : blocks_) {
        b.data = static_cast<int16_t *>(memalign(0x1000, kBytes));
        if (!b.data) { open_ = true; close(); return false; }
        memset(b.data, 0, kBytes);
        b.busy = false;
    }
    open_ = true;
    if (R_FAILED(audoutStartAudioOut())) { close(); return false; }
    return true;
}

void AudioOut::close()
{
    if (!open_)
        return;
    audoutStopAudioOut();
    audoutExit();
    for (auto &b : blocks_) { free(b.data); b.data = nullptr; }
    open_ = false;
}

void AudioOut::collect()
{
    for (;;) {
        AudioOutBuffer *done = nullptr;
        u32 count = 0;
        if (R_FAILED(audoutGetReleasedAudioOutBuffer(&done, &count)) || !count || !done)
            break;
        for (auto &b : blocks_)
            if (&b.header == done && b.busy) { b.busy = false; --busy_; }
    }
    if (playing_ && !busy_) { ++underruns; playing_ = false; }
}

float AudioOut::level(float sample) const
{
    constexpr float knee = 0.7f; // straight up to here, then bent towards 1
    const float v = sample * gain, size = std::fabs(v);
    if (size <= knee) return v;
    return std::copysign(knee + (1 - knee) * std::tanh((size - knee) / (1 - knee)), v);
}

double AudioOut::waiting() const
{
    return double(fifo_.size() / 2) / kIn + double(busy_ * kFrames) / kOut;
}
unsigned AudioOut::queued_ms() const { return unsigned(waiting() * 1000); }

void AudioOut::push(const std::vector<float> &samples)
{
    if (!open_)
        return;
    fifo_.insert(fifo_.end(), samples.begin(), samples.end());
    collect();
    // after a long stall: throw away what is too old to be useful
    const size_t limit = size_t(kIn * 0.2) * 2;
    if (fifo_.size() > limit) {
        const size_t extra = (fifo_.size() - size_t(kIn * kTarget) * 2) & ~size_t(1);
        fifo_.erase(fifo_.begin(), fifo_.begin() + ptrdiff_t(extra));
        dropped += extra / 2;
    }
    if (!playing_ && waiting() < kTarget)
        return;
    if (!playing_) fade_ = kFade;
    // Follow the console's clock: 0.5% faster or slower is not audible. If the
    // game cannot keep up, play up to 8% slower rather than leave holes.
    const double error = std::clamp((waiting() - kTarget) / kTarget, -1.0, 1.0);
    const double wanted = error > -0.3 ? 0.005 * error : std::max(-0.08, -0.0015 + 0.4 * (error + 0.3));
    stretch_ += (wanted - stretch_) * 0.15;
    const double step = double(kIn) / kOut * (1.0 + stretch_);
    for (auto &b : blocks_) {
        if (b.busy)
            continue;
        if (double(fifo_.size() / 2) < phase_ + step * kFrames + 2)
            break;
        for (unsigned i = 0; i < kFrames; ++i) {
            const size_t at = size_t(phase_);
            const float t = float(phase_ - double(at));
            for (unsigned c = 0; c < 2; ++c) {
                const float a = fifo_[2 * at + c], z = fifo_[2 * at + 2 + c];
                float value = level(a + (z - a) * t);
                if (fade_) value *= float(kFade - fade_) / kFade;
                b.data[2 * i + c] = int16_t(std::lround(value * 32767.f));
            }
            if (fade_) --fade_;
            phase_ += step;
        }
        const size_t used = size_t(phase_);
        fifo_.erase(fifo_.begin(), fifo_.begin() + ptrdiff_t(2 * used));
        phase_ -= double(used);
        b.header = {};
        b.header.buffer = b.data;
        b.header.buffer_size = kBytes;
        b.header.data_size = kFrames * 4;
        armDCacheFlush(b.data, kBytes);
        if (R_FAILED(audoutAppendAudioOutBuffer(&b.header)))
            break;
        b.busy = true;
        ++busy_;
        playing_ = true;
    }
}
