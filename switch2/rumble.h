// The controller's vibration, worked out from the game: the steering motor's
// commands and what the car is doing (jumps, walls, rivals, ground).
#pragma once
#include <cstdint>
#include <functional>

struct Shake { float low = 0, high = 0; }; // 0..1, the two bands of the motors

class Feel {
public:
    using Read = std::function<uint32_t(uint32_t)>;
    // After each frame of the game.
    Shake frame(const Read &read, uint8_t motor);
    // For the log: what was read last, and how many of each event so far.
    struct Seen {
        uint32_t state = 0, air = 0, ground = 0, wall = 0;
        float slide = 0, speed = 0, push = 0;
        unsigned landings = 0, walls = 0, contacts = 0, gears = 0, jolts = 0, odd = 0;
    } seen;
private:
    void hit(float low, float high, int frames);
    void ring(Shake &out);
    float random();
    Shake hit_;
    int hit_left_ = 0, hit_frames_ = 1, on_wall_ = 0, gear_wait_ = 0;
    uint32_t longest_ = 0, wall_ = 0, gear_ = 0, seed_ = 1;
    float torque_ = 0, x_ = 0, z_ = 0, ground_ = 0;
    bool touching_ = false, racing_ = false;
};

// The motors themselves.
class Motors {
public:
    explicit Motors(float strength) : strength_(strength) {}
    void play(Shake shake);
    void stop();
private:
    bool open();
    float strength_, low_ = 0, high_ = 0;
    int count_ = 0;
    uint32_t style_ = 0, id_ = 0;
    bool tried_ = false;
    uint32_t handles_[2]{};
};
