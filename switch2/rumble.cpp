#include "rumble.h"
#include <switch.h>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {
// Where the game keeps these.
constexpr uint32_t STATE = 0x2020ac, GROUND = 0x214208, AIR = 0x214250, SLIDE = 0x214254, WALL = 0x2142c8,
                   GEAR = 0x2142ec, COURSE = 0x214354, CAR_X = 0x500014, CAR_Z = 0x50001c, PUSH_X = 0x500020, PUSH_Z = 0x500028;
float real(uint32_t word)
{
    float value;
    std::memcpy(&value, &word, 4);
    return std::isfinite(value) ? value : 0.f;
}
// The motor board's language: 80..9f pull right, c0..df pull left, 32 strengths.
float torque(uint8_t command)
{
    const int family = command & 0xe0;
    if (family != 0x80 && family != 0xc0) return 0;
    return float((command & 31) + 1) / 32.f * (family == 0x80 ? 1.f : -1.f);
}
}

float Feel::random()
{
    seed_ = seed_ * 1103515245u + 12345u;
    return float(seed_ >> 16 & 0x7fff) / 32767.f;
}

void Feel::hit(float low, float high, int frames)
{
    const float left = hit_left_ > 0 ? float(hit_left_) / float(hit_frames_) : 0.f;
    if (low + high < (hit_.low + hit_.high) * left) return; // a stronger one is still going
    hit_ = {low, high};
    hit_left_ = hit_frames_ = frames;
}

// Adds what is left of the last hit.
void Feel::ring(Shake &out)
{
    if (hit_left_ <= 0) return;
    const float left = float(hit_left_--) / float(hit_frames_);
    out.low = std::max(out.low, hit_.low * left);
    out.high = std::max(out.high, hit_.high * left);
}

Shake Feel::frame(const Read &read, uint8_t motor)
{
    const float pull = torque(motor), change = std::fabs(pull - torque_);
    torque_ = pull;
    seen.state = read(STATE);
    const bool racing = seen.state == 3 || seen.state == 5;
    if (!racing) {
        const Seen counts = seen;
        *this = Feel();
        seen = counts;
        torque_ = pull;
        return {};
    }
    // the wheel being snatched one way or the other
    if (change > 0.25f) { hit(0.25f + 0.5f * std::min(change, 1.f), 0.2f, 6); ++seen.jolts; }

    seen.air = read(AIR);
    seen.ground = read(GROUND);
    seen.wall = read(WALL);
    seen.slide = real(read(SLIDE));
    const float x = real(read(CAR_X)), z = real(read(CAR_Z));
    const float px = real(read(PUSH_X)), pz = real(read(PUSH_Z));
    const uint32_t gear = read(GEAR);
    // speed from the car's own movement (units a second, about 25 when quick)
    const float moved = std::hypot(x - x_, z - z_);
    if (racing_ && moved < 10.f) seen.speed += (moved * 57.5f - seen.speed) * 0.15f;
    x_ = x; z_ = z;
    const float quick = std::clamp(seen.speed / 25.f, 0.f, 1.f);
    // values that cannot be what they should: another edition of the game keeps
    // something else there, so only the steering motor's part is used
    if (seen.air > 1000 || seen.wall > 15 || seen.ground > 0xffff) { ++seen.odd; racing_ = touching_ = false; Shake only; ring(only); return only; }

    if (racing_) {
        if (seen.air >= 4) longest_ = std::max(longest_, seen.air);
        else {
            if (longest_ >= 8) {
                const float force = std::clamp(0.5f + float(longest_) / 60.f, 0.f, 1.f);
                hit(force, 0.6f * force, 13);
                ++seen.landings;
            }
            longest_ = 0;
        }
        if (seen.wall == 1 && wall_ != 1) { hit(0.6f + 0.4f * quick, 0.8f, 14); ++seen.walls; }
        const float push = std::hypot(px, pz);
        seen.push = push;
        const bool touching = push > 0.001f && push < 10.f;
        if (touching && !touching_) { hit(0.75f, 0.55f, 9); ++seen.contacts; }
        touching_ = touching;
        if (gear_wait_ > 0) --gear_wait_;
        if (gear != gear_ && gear_ && gear && !gear_wait_) { hit(0.35f, 0.25f, 4); gear_wait_ = 9; ++seen.gears; }
    }
    wall_ = seen.wall;
    gear_ = gear;
    racing_ = true;

    // the ground under the wheels, a bit for each kind
    const float slide = seen.slide > 0 && seen.slide < 5 ? std::min(seen.slide / 0.2f, 1.f) : 0.f;
    float rough = 0, buzz = 0;
    if (seen.air < 4) {
        const bool lakeside = (read(COURSE) & 3) == 3;
        for (int kind = 0; kind < 16; ++kind) {
            if (!(seen.ground >> kind & 1)) continue;
            if (kind == 6) { rough = std::max(rough, 0.20f); buzz = std::max(buzz, 0.10f); }                      // grass
            else if (kind == 3 || (kind == 2 && lakeside)) rough = std::max(rough, 0.24f);                      // mud
            else if (kind == 2) { rough = std::max(rough, 0.13f + 0.12f * slide); buzz = std::max(buzz, 0.14f + 0.12f * slide); } // dirt
            else if (kind != 1) buzz = std::max(buzz, 0.16f * slide);                                         // tarmac, only sliding
        }
    }
    ground_ += (1.f - ground_) * 0.1f;
    const float uneven = 0.55f + 0.45f * random();
    Shake out{rough * quick * uneven * ground_, buzz * quick * uneven * ground_};
    // rubbing along a wall or a rival
    on_wall_ = (seen.wall == 1 || seen.wall == 2) && seen.air < 4 ? on_wall_ + 1 : 0;
    if (on_wall_ > 4) out.high = std::max(out.high, 0.35f * quick * uneven);
    if (touching_) out.low = std::max(out.low, 0.22f * uneven);
    ring(out);
    return out;
}

void rumble_log(const char *format, ...);

bool Motors::open()
{
    const u32 hand = hidGetNpadStyleSet(HidNpadIdType_Handheld);
    const HidNpadIdType id = hand ? HidNpadIdType_Handheld : HidNpadIdType_No1;
    const u32 set = hand ? hand : hidGetNpadStyleSet(HidNpadIdType_No1);
    if (!set) return false;
    const u32 style = set & HidNpadStyleTag_NpadHandheld ? u32(HidNpadStyleTag_NpadHandheld)
                    : set & HidNpadStyleTag_NpadFullKey ? u32(HidNpadStyleTag_NpadFullKey)
                    : set & HidNpadStyleTag_NpadJoyDual ? u32(HidNpadStyleTag_NpadJoyDual) : (set & (0u - set));
    if (tried_ && style == style_ && u32(id) == id_) return count_ > 0;
    const int wanted = style & (HidNpadStyleTag_NpadJoyLeft | HidNpadStyleTag_NpadJoyRight) ? 1 : 2;
    static_assert(sizeof(HidVibrationDeviceHandle) == sizeof(uint32_t));
    const Result rc = hidInitializeVibrationDevices(reinterpret_cast<HidVibrationDeviceHandle *>(handles_), wanted, id, HidNpadStyleTag(style));
    rumble_log("vibration: %s, style 0x%x, %d motors, result 0x%x", hand ? "handheld" : "controller 1", unsigned(style), wanted, unsigned(rc));
    tried_ = true;
    style_ = style;
    id_ = u32(id);
    count_ = R_SUCCEEDED(rc) ? wanted : 0;
    low_ = high_ = -1; // a controller just changed knows nothing yet
    return count_ > 0;
}

void Motors::play(Shake shake)
{
    if (strength_ <= 0) return;
    const auto level = [&](float v) { return std::round(std::clamp(v * strength_, 0.f, 1.f) * 50.f) / 50.f; };
    const float low = level(shake.low), high = level(shake.high);
    if (low == low_ && high == high_) return;
    if (!open()) return;
    HidVibrationValue value[2];
    for (auto &v : value) { v.amp_low = low; v.freq_low = 160.f; v.amp_high = high; v.freq_high = 320.f; }
    hidSendVibrationValues(reinterpret_cast<HidVibrationDeviceHandle *>(handles_), value, count_);
    low_ = low;
    high_ = high;
}

void Motors::stop() { if (count_ > 0) play({}); }
