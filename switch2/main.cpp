// Sega Rally Championship (Model 2A) on Nintendo Switch 2, drawn with Vulkan.
// The game code comes from your own ROMs (see build.sh); nothing of it is here.
// (the game's headers first: the console's <switch.h> defines BIT, which they use as a name)
#include "app/native/vulkan/vulkan_presenter.h"
#include "runtime/model2a_machine.h"
#include "runtime/video.h"
#include <SDL3/SDL.h>
#include <switch.h>
#include "audio.h"
#include "rumble.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <sys/stat.h>
#include <vector>

namespace {
using Machine = rt::Model2AMachine;
std::string base = "sdmc:/switch/segarally-vk/";
FILE *logfile = nullptr;
bool failed = false, vulkan_started = false;
std::string failure;

void say(const char *format, ...)
{
    if (!logfile) return;
    va_list args;
    va_start(args, format);
    vfprintf(logfile, format, args);
    va_end(args);
    fputc('\n', logfile);
    fflush(logfile);
}

} // namespace
void rumble_log(const char *format, ...)
{
    char text[200];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof text, format, args);
    va_end(args);
    say("%s", text);
}
namespace {
bool read_file(const std::string &path, std::vector<uint8_t> &out)
{
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    out.resize(size > 0 ? size_t(size) : 0);
    const bool ok = fread(out.data(), 1, out.size(), f) == out.size();
    fclose(f);
    return ok;
}
std::vector<uint8_t> asset(const char *name)
{
    std::vector<uint8_t> data;
    if (!read_file(base + "assets/" + name, data) || data.empty())
        throw std::runtime_error(std::string("missing file: ") + base + "assets/" + name);
    return data;
}
void write_file(const std::string &path, const std::vector<uint8_t> &data)
{
    const std::string temporary = path + ".tmp";
    FILE *f = fopen(temporary.c_str(), "wb");
    if (!f) { say("cannot save %s", path.c_str()); return; }
    const bool ok = fwrite(data.data(), 1, data.size(), f) == data.size();
    if (fclose(f) != 0 || !ok) { say("cannot save %s", path.c_str()); return; }
    remove(path.c_str()); // rename does not replace a file on the SD card
    rename(temporary.c_str(), path.c_str());
}
void save(const Machine &machine)
{
    write_file(base + "save/eeprom.bin", machine.save_eeprom());
    write_file(base + "save/backup.bin", machine.save_backup());
}
bool exists(const char *name)
{
    struct stat st;
    return stat((base + name).c_str(), &st) == 0;
}
int number(const char *name, int fallback, int low, int high)
{
    std::vector<uint8_t> text;
    if (!read_file(base + name, text) || text.empty()) return fallback;
    text.push_back(0);
    const int value = atoi(reinterpret_cast<const char *>(text.data()));
    return value < low || value > high ? fallback : value;
}
uint64_t now_ns() { return armTicksToNs(armGetSystemTick()); }

// The cabinet's controls, from the pad.
struct Controls {
    PadState pad;
    int gear = 0; // 0 neutral, then 1..4
    uint64_t exit_held = 0;
    bool crt_toggle = false, wide_toggle = false, sky_next = false, leave = false;
    void init()
    {
        padConfigureInput(1, HidNpadStyleSet_NpadStandard);
        padInitializeDefault(&pad);
    }
    rt::Model2AIO::Inputs sample()
    {
        padUpdate(&pad);
        const u64 held = padGetButtons(&pad), down = padGetButtonsDown(&pad);
        const u64 both = HidNpadButton_Plus | HidNpadButton_Minus;
        const bool leaving = (held & both) == both;
        if (!leaving) exit_held = 0;
        else if (!exit_held) exit_held = now_ns();
        leave = leaving && now_ns() - exit_held > 1000000000ull;
        crt_toggle = down & HidNpadButton_StickL;
        wide_toggle = down & HidNpadButton_Up;
        sky_next = down & HidNpadButton_Down;

        rt::Model2AIO::Inputs in;
        float steer = float(padGetStickPos(&pad, 0).x) / float(JOYSTICK_MAX);
        const float dead = 0.10f, size = std::min(std::fabs(steer), 1.f);
        steer = size <= dead ? 0.f : std::copysign((size - dead) / (1.f - dead), steer);
        if (held & HidNpadButton_Left) steer = -1;
        if (held & HidNpadButton_Right) steer = 1;
        in.analog[0] = uint8_t(std::lround(128.f + (steer < 0 ? 128.f : 127.f) * steer));
        in.analog[1] = held & (HidNpadButton_ZR | HidNpadButton_A) ? 0xff : 0;
        in.analog[2] = held & (HidNpadButton_ZL | HidNpadButton_B) ? 0xff : 0;
        const auto low = [&](unsigned bit, bool on) { if (on) in.in0 &= uint8_t(~(1u << bit)); };
        low(0, (held & HidNpadButton_Minus) && !leaving);  // coin
        low(6, (held & HidNpadButton_Plus) && !leaving);   // start
        low(5, held & HidNpadButton_X);                    // view
        low(2, held & HidNpadButton_StickR);               // test menu
        if (down & (HidNpadButton_R | HidNpadButton_StickRUp)) gear = std::min(4, gear + 1);
        if (down & (HidNpadButton_L | HidNpadButton_StickRDown)) gear = std::max(0, gear - 1);
        static constexpr uint8_t gears[] = {0, 0x20, 0x10, 0x60, 0x50};
        in.in1 = uint8_t(0x8f | gears[gear]);
        in.in2 = held & HidNpadButton_Y ? 0xff : 0;        // handbrake
        return in;
    }
};

// The cores this program may use, the current one left out.
std::vector<int> other_cores()
{
    u64 mask = 0;
    const int here = int(svcGetCurrentProcessorNumber());
    if (R_FAILED(svcGetInfo(&mask, InfoType_CoreMask, CUR_PROCESS_HANDLE, 0))) mask = 0;
    std::vector<int> cores;
    for (int core = 0; core < 64; ++core)
        if ((mask >> core & 1) && core != here) cores.push_back(core);
    say("core %d, allowed cores %llx", here, (unsigned long long)mask);
    return cores;
}

// A console thread on one given core.
class Helper {
public:
    bool start(int core, ThreadFunc run, void *arg)
    {
        if (R_FAILED(threadCreate(&thread_, run, arg, nullptr, 2 * 1024 * 1024, 0x2c, core))) return false;
        if (R_FAILED(threadStart(&thread_))) { threadClose(&thread_); return false; }
        return running_ = true;
    }
    void finish()
    {
        if (!running_) return;
        threadWaitForExit(&thread_);
        threadClose(&thread_);
        running_ = false;
    }
private:
    Thread thread_{};
    bool running_ = false;
};

// Draws the game's frames on another core. The game goes on meanwhile and only
// waits if it is about to change something the drawing still reads.
class Picture {
public:
    Picture(app::native::VulkanPresenter &screen, const rt::Video &video) : screen_(screen), video_(video)
    {
        semaphoreInit(&wake_, 0);
        screen_.set_on_encoded([this] { reading_.store(false, std::memory_order_release); });
    }
    bool start(int core) { return threaded_ = helper_.start(core, [](void *self) { static_cast<Picture *>(self)->loop(); }, this); }
    void stop()
    {
        if (!threaded_) return;
        quit_.store(true, std::memory_order_release);
        semaphoreSignal(&wake_);
        helper_.finish();
        threaded_ = false;
    }
    void wait_read() const
    {
        while (reading_.load(std::memory_order_acquire)) svcSleepThread(20000);
    }
    // False if the screen is still busy with an earlier frame: this one is left out.
    bool show(int scale, const app::CrtSettings &crt)
    {
        if (!threaded_) { draw(scale, crt); return true; }
        if (busy_.load(std::memory_order_acquire)) return false;
        scale_ = scale;
        crt_ = crt;
        reading_.store(true, std::memory_order_release);
        busy_.store(true, std::memory_order_release);
        semaphoreSignal(&wake_);
        return true;
    }
    bool failed() const { return failed_.load(std::memory_order_acquire); }
    std::atomic<uint64_t> spent{0};
private:
    void draw(int scale, const app::CrtSettings &crt)
    {
        const uint64_t begin = now_ns();
        const auto shown = screen_.present(video_, scale, false, crt);
        reading_.store(false, std::memory_order_release);
        spent += now_ns() - begin;
        if (shown == app::native::VulkanPresenter::Outcome::error ||
            shown == app::native::VulkanPresenter::Outcome::device_lost) failed_.store(true, std::memory_order_release);
    }
    void loop()
    {
        for (;;) {
            semaphoreWait(&wake_);
            if (quit_.load(std::memory_order_acquire)) return;
            draw(scale_, crt_);
            busy_.store(false, std::memory_order_release);
        }
    }
    app::native::VulkanPresenter &screen_;
    const rt::Video &video_;
    Helper helper_;
    Semaphore wake_{};
    bool threaded_ = false;
    std::atomic<bool> busy_{false}, quit_{false}, reading_{false}, failed_{false};
    int scale_ = 1;
    app::CrtSettings crt_;
};

// Stops the helper threads on every way out of game().
template <typename F> struct Finally { F run; ~Finally() { run(); } };
template <typename F> Finally(F) -> Finally<F>;

void game()
{
    mkdir((base + "save").c_str(), 0777);
    Controls controls;
    controls.init();

    Machine::Images images;
    images.program = asset("program.bin");
    images.main_data = asset("main_data.bin");
    images.tgp_tables = asset("tgp_tables.bin");
    images.copro_data = asset("copro_data.bin");
    images.polygons = asset("polygons.bin");
    images.textures = asset("textures.bin");
    Machine::Options options;
    options.external_video = true;
    options.sound = !exists("nosound.txt");
    if (options.sound) {
        images.sound_program = asset("sound_program.bin");
        images.sound_samples = asset("sound_samples.bin");
    }
    options.instruction_boundary_hook = true;
    const std::vector<int> cores = exists("onecore.txt") ? std::vector<int>{} : other_cores();
    options.sound_thread = options.sound && cores.size() >= 1;
    say("game files read");
    Machine machine(std::move(images), options);
    std::vector<uint8_t> bytes;
    if (read_file(base + "save/eeprom.bin", bytes) && !bytes.empty()) machine.load_eeprom(bytes);
    if (read_file(base + "save/backup.bin", bytes) && !bytes.empty()) machine.load_backup(bytes);
    say("machine ready");

    SDL_Window window{1920, 1080};
    app::native::VulkanPresenter screen;
    vulkan_started = true;
    if (!screen.init(&window)) throw std::runtime_error("Vulkan: " + screen.error());
    say("Vulkan ready: %s", screen.renderer().device_name().c_str());

    AudioOut audio;
    if (options.sound && !audio.open()) say("no audio output");
    audio.gain = float(number("volume.txt", 6, 1, 20));
    const int scale = number("scale.txt", 3, 1, 4);
    app::CrtSettings crt;
    crt.enabled = exists("crt.txt");
    // 16:9 with the game's square pixels: 682x384 instead of 496x384
    constexpr int kSides = 93;
    bool wide = !exists("4-3.txt");
    int sky = -1; // how the sky fills the sides: -1 by itself, 0 edge colours, 1 one colour, 2 stretched
    say("internal resolution %dx%d, wide %d, CRT effect %d", (496 + 2 * kSides * wide) * scale, 384 * scale, int(wide), int(crt.enabled));
    Feel feel;
    Motors motors(float(number("vibra.txt", 6, 0, 10)) / 6.f);
    const Feel::Read look = [&machine](uint32_t address) { return machine.peek(address); };

    Helper sound;
    if (options.sound_thread) {
        machine.start_sound_worker();
        if (!sound.start(cores[0], [](void *m) { static_cast<Machine *>(m)->sound_worker(); }, &machine))
            throw std::runtime_error("cannot start the sound thread");
    }
    Picture picture(screen, machine.video());
    const Finally stop{[&] {
        motors.stop();
        picture.stop();
        machine.stop_sound_worker();
        sound.finish();
    }};
    const bool aside = cores.size() >= 2 && picture.start(cores[1]);
    if (aside) machine.set_picture_guard([&picture] { picture.wait_read(); });
    say("sound on core %d, picture on core %d (-1: with the game)", options.sound_thread ? cores[0] : -1, aside ? cores[1] : -1);

    machine.video().set_stretch_backdrop(true);
    machine.set_wide_margin(wide ? kSides : 0);

    uint64_t start = now_ns(), frames = 0, late = 0, skipped = 0;
    uint64_t run_total = 0, run_worst = 0, since = start;
    Machine::Stats last;
    while (appletMainLoop()) {
        machine.inputs() = controls.sample();
        if (controls.leave) break;
        if (controls.crt_toggle) crt.enabled = !crt.enabled;
        if (controls.wide_toggle) {
            wide = !wide;
            machine.set_wide_margin(wide ? kSides : 0);
            say("frame %llu: wide %d", (unsigned long long)frames, int(wide));
        }
        if (controls.sky_next && wide) {
            sky = sky == 2 ? -1 : sky + 1;
            picture.wait_read();
            machine.video().force_backdrop(sky);
            say("frame %llu: sky %d", (unsigned long long)frames, sky);
        }

        const uint64_t t0 = now_ns();
        Machine::RunResult outcome;
        do outcome = machine.run_until_frame(1000000);
        while (outcome.reason == Machine::Reason::Budget);
        if (outcome.reason != Machine::Reason::Frame) {
#ifdef RALLY_MOCK
            if (frames >= 400) break;
#else
            char where[64];
            snprintf(where, sizeof where, "game stopped at %08x: ", unsigned(outcome.pc));
            save(machine);
            throw std::runtime_error(where + outcome.message);
#endif
        }
        if (options.sound) audio.push(machine.take_audio());
        // a short shake at the start says that the motors answer
        const Shake shake = feel.frame(look, machine.drive_command());
        motors.play(frames < 15 ? Shake{0.5f, 0.5f} : shake);
        const uint64_t t1 = now_ns();
        if (!picture.show(scale, crt)) ++skipped;
        if (picture.failed()) throw std::runtime_error("Vulkan: " + screen.error());
        run_total += t1 - t0; run_worst = std::max(run_worst, t1 - t0);
        ++frames;

        // the game's own clock (about 57.5 frames a second) sets the pace
        const uint64_t due = start + machine.stats().board_time_ns, now = now_ns();
        if (due > now + 1000000000ull || now > due + 100000000ull) start = now - machine.stats().board_time_ns;
        else if (due > now) svcSleepThread(s64(due - now));
        else ++late;

        if (frames % 300 == 0) {
            const Machine::Stats now_stats = machine.stats();
            const double seconds = double(now_ns() - since) / 1e9;
            say("frame %llu: %.1f fps, game %.1f ms (worst %.1f), picture %.1f ms, skipped %llu, late %llu, "
                "audio %u ms, gaps %llu, dropped %llu, polygons %llu, instructions %llu + %llu",
                (unsigned long long)frames, 300 / seconds, double(run_total) / 300e6, double(run_worst) / 1e6,
                double(picture.spent.exchange(0)) / 300e6, (unsigned long long)skipped, (unsigned long long)late, audio.queued_ms(),
                (unsigned long long)audio.underruns, (unsigned long long)audio.dropped,
                (unsigned long long)now_stats.polygons,
                (unsigned long long)(now_stats.instructions - last.instructions) / 300,
                (unsigned long long)(now_stats.sound_instructions - last.sound_instructions) / 300);
            const auto &polys = machine.video().gpu_polys();
            unsigned full = 0;
            int left = polys.empty() ? 0 : 9999, right = polys.empty() ? 0 : -9999;
            for (const auto &poly : polys) {
                left = std::min(left, int(poly.viewport[0]));
                right = std::max(right, int(poly.viewport[2]));
                full += poly.viewport[0] <= 0 && poly.viewport[2] >= 495;
            }
            const Feel::Seen &f = feel.seen;
            say("  picture: windows %d, 3D covers %d%%, views %d..%d, %u of %u polygons full width, sky %d; "
                "car: state %u, motor %02x, air %u, ground %x, wall %u, slide %.2f, speed %.1f, push %.3f; "
                "landings %u, walls %u, contacts %u, gears %u, jolts %u, odd %u",
                machine.video().gpu_windows(), machine.video().coverage(), left, right, full, unsigned(polys.size()),
                int(machine.video().backdrop()), unsigned(f.state), unsigned(machine.drive_command()), unsigned(f.air),
                unsigned(f.ground), unsigned(f.wall), f.slide, f.speed, f.push,
                f.landings, f.walls, f.contacts, f.gears, f.jolts, f.odd);
            last = now_stats;
            run_total = run_worst = late = skipped = 0;
            since = now_ns();
        }
    }
    audio.close();
    picture.stop();
    screen.drain();
    save(machine);
    say("closed normally after %llu frames", (unsigned long long)frames);
}

void game_thread(void *)
{
    try { game(); }
    catch (const std::exception &error) { failed = true; failure = error.what(); }
    catch (...) { failed = true; failure = "unknown error"; }
    if (failed) say("ERROR: %s", failure.c_str());
}
} // namespace

int main(int argc, char **argv)
{
    if (argc > 0 && argv[0]) {
        const std::string path = argv[0];
        const size_t slash = path.rfind('/');
#ifndef RALLY_MOCK
        if (path.compare(0, 5, "sdmc:") == 0)
#endif
        if (slash != std::string::npos) base = path.substr(0, slash + 1);
    }
    logfile = fopen((base + "log.txt").c_str(), "w");
    say("Sega Rally Vulkan for Switch 2, build " RALLY_VERSION);

    // the default stack of a homebrew program is small for the game's code
    Thread thread;
    Result rc = threadCreate(&thread, game_thread, nullptr, nullptr, 16 * 1024 * 1024, 0x2c, -2);
    if (R_SUCCEEDED(rc)) rc = threadStart(&thread);
    if (R_FAILED(rc)) { failed = true; failure = "cannot start the game's thread"; say("ERROR: %s", failure.c_str()); }
    else { threadWaitForExit(&thread); threadClose(&thread); }

    if (failed && !vulkan_started) { // the screen is still free: show the message
        consoleInit(nullptr);
        PadState pad;
        padConfigureInput(1, HidNpadStyleSet_NpadStandard);
        padInitializeDefault(&pad);
        printf("Sega Rally Vulkan\n\n%s\n\nPress + to leave\n", failure.c_str());
        while (appletMainLoop()) {
            padUpdate(&pad);
            if (padGetButtonsDown(&pad) & HidNpadButton_Plus) break;
            consoleUpdate(nullptr);
        }
        consoleExit(nullptr);
    }
    if (logfile) fclose(logfile);
    return failed ? 1 : 0;
}
