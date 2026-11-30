// Chicago Street Racer - prototype 0.3
// Top-down open-world street racing, Downtown Chicago.
// 0.3 adds: generated SDL2 audio (menu beeps, engine, screech, crash, HUD cues),
// on-foot character with enter/exit car + weapons, GTA-style cameras (independent
// on-foot / in-car), pause menu with MAP + CONTROLS tabs, Mod Menu (cheat codes)
// on the Start menu and by holding Select/Share (BACK) 3+ seconds, PS3 Start =
// map (GTA V PS3) and PS4/PS5 Touchpad = map, wide Chicago street blocks with
// building collision, and the Batmobile as the hero car.
//
// Driving : W/S or RT/LT = gas / brake-reverse, A/D or left stick = steer,
//           Space or A/Cross = handbrake (drift), Tab tap or Back/Share tap = Mod Tools,
//           hold Tab / Back 3s = Mod Menu, Esc or Start = pause (MAP tab),
//           Touchpad (PS4/PS5) = map, C or X = camera, E or Y = enter/exit car
// On foot : WASD / left stick = move, Shift or A = sprint, mouse / right stick = aim,
//           Space/F or RT = fire, Q = swap weapon, E or Y = enter car
// Menus   : Up/Down select, Left/Right change (hold Shift or X = faster), Enter/A confirm,
//           Esc/B back, Q/E or LB/RB switch tabs
//
// Needs SDL2 2.0.18 or newer (uses SDL_RenderGeometry, SDL_CONTROLLER_BUTTON_TOUCHPAD).
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

// Build with -DMOD_TOOLS=OFF (CMake) to turn the Mod Tools off for a release build.
#ifndef MOD_TOOLS
#define MOD_TOOLS 1
#endif
static const bool kModAvailable = (MOD_TOOLS != 0);

static const int   kWidth        = 1280;
static const int   kHeight       = 720;
static const float kMaxSpeed     = 1000.0f;
static const float kMaxReverse   = 300.0f;
static const float kAccel        = 900.0f;
static const float kBrake        = 1400.0f;
static const float kReverseAccel = 500.0f;
static const float kDrag         = 0.35f;
static const float kGrip         = 7.0f;
static const float kGripDrift    = 1.2f;
static const float kSteerRate    = 2.8f;
static const char* kCarFile      = "car_default.cfg";
static const char* kSettingsFile = "settings.cfg";

// Wide downtown Chicago street blocks: 240px blocks, 76px streets between buildings.
static const float kBlock    = 240.0f;
static const float kRoadHalf = 38.0f;

static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

// ---------------------------------------------------------------- car data
struct CarSpec {
    // Performance Trainer (1.0 = stock)
    float power = 1, topSpeed = 1, grip = 1, drift = 1, brakes = 1, steering = 1;
    // Wheels (inches / percent)
    float rimSize = 20, rimWidth = 9, tireProfile = 35;
    // Lights
    float headR = 255, headG = 245, headB = 220, headBright = 1.0f;
    float tailR = 255, tailG = 20,  tailB = 20,  tailBright = 1.0f;
    float glowR = 255, glowG = 20,  glowB = 20,  glowBright = 0.6f;
    // Glass (exterior) and interior
    float glassR = 20, glassG = 30, glassB = 40, glassDark = 0.6f;
    float intR = 120, intG = 20, intB = 20;
    // Paint (default: Batmobile gloss black)
    float bodyR = 15, bodyG = 15, bodyB = 18;
};

struct Car    { float x = 0, y = 0, vx = 0, vy = 0, angle = -1.5707963f; };
struct Input  { float steer = 0, throttle = 0, brake = 0; bool handbrake = false; };
struct Player { float x = 60, y = 0, angle = -1.5707963f; bool onFoot = false; };
struct Bullet { float x, y, vx, vy, life; };
struct Barrel { float x, y; bool alive = true; };
struct Building { float x, y, w, h; int shade; };
struct Waypoint { bool set = false; float x = 0, y = 0; };

enum Weapon { W_PISTOL, W_SHOTGUN };
enum CamMode { CAM_FAR, CAM_NEAR, CAM_HOOD, CAM_CINE };

// Cheat toggles (Mod Menu). Session-only.
struct Cheats { bool god = false, maxPower = false, infAmmo = false; float savedPower = 1.0f; };
static Cheats g_cheats;
static std::vector<Building> g_city;
static std::vector<Barrel> g_barrels;
static Waypoint g_waypoint;

// ---------------------------------------------------------------- audio (generated, no files; SDL2 audio)
struct AudioSys {
    SDL_AudioDeviceID dev = 0;
    bool on = false;
    float engFreq = 55, engFreqT = 55, engGain = 0, engGainT = 0;
    float screechGain = 0, screechT = 0;
    float phase = 0, noise = 0, noisePrev = 0, thudT = 0;
    unsigned rng = 12345;
    struct Beep { float freq, dur, t, gain, delay; int wave; };
    static const int kMaxBeeps = 8;
    Beep beeps[kMaxBeeps];
    int nBeeps = 0;
};
static AudioSys g_audio;

static void audioCallback(void*, Uint8* stream, int len) {
    Sint16* out = (Sint16*)stream;
    const int n = len / 2;
    const float dt = 1.0f / 44100.0f;
    const float twoPi = 6.2831853f;
    for (int i = 0; i < n; ++i) {
        g_audio.engFreq  += (g_audio.engFreqT  - g_audio.engFreq)  * 0.002f;
        g_audio.engGain  += (g_audio.engGainT  - g_audio.engGain)  * 0.002f;
        g_audio.screechGain += (g_audio.screechT - g_audio.screechGain) * 0.01f;
        float s = 0.0f;
        // Engine: detuned saw + sub sine, pitch follows RPM/throttle.
        g_audio.phase += twoPi * g_audio.engFreq / 44100.0f;
        if (g_audio.phase > twoPi) g_audio.phase -= twoPi;
        const float saw = 2.0f * (g_audio.phase / twoPi) - 1.0f;
        s += (saw * 0.5f + std::sin(g_audio.phase * 0.5f) * 0.5f) * g_audio.engGain;
        // Tire screech: high-passed noise.
        g_audio.rng = g_audio.rng * 1664525u + 1013904223u;
        const float white = ((g_audio.rng >> 8) & 0xFFFF) / 32768.0f - 1.0f;
        g_audio.noise = g_audio.noise * 0.5f + white * 0.5f;
        const float nz = g_audio.noise - g_audio.noisePrev;
        g_audio.noisePrev = g_audio.noise;
        s += nz * g_audio.screechGain * 2.0f;
        // One-shot beeps.
        for (int b = 0; b < g_audio.nBeeps; ++b) {
            AudioSys::Beep& bp = g_audio.beeps[b];
            if (bp.delay > 0) { bp.delay -= dt; continue; }
            bp.t += dt;
            if (bp.t >= bp.dur) continue;
            const float env = 1.0f - bp.t / bp.dur;
            const float ph = twoPi * bp.freq * bp.t;
            const float w = bp.wave == 0 ? std::sin(ph) : (std::sin(ph) >= 0 ? 1.0f : -1.0f);
            s += w * bp.gain * env;
        }
        // Compact finished beeps.
        int w = 0;
        for (int b = 0; b < g_audio.nBeeps; ++b)
            if (g_audio.beeps[b].delay > 0 || g_audio.beeps[b].t < g_audio.beeps[b].dur)
                g_audio.beeps[w++] = g_audio.beeps[b];
        g_audio.nBeeps = w;
        // Crash thud: decaying 55 Hz sine burst.
        if (g_audio.thudT > 0) {
            g_audio.thudT -= dt;
            const float env = g_audio.thudT / 0.25f;
            s += std::sin(twoPi * 55.0f * (0.25f - g_audio.thudT)) * 0.9f * env * env;
        }
        out[i] = (Sint16)(clampf(s, -1.0f, 1.0f) * 32767.0f);
    }
}

static void audioInit() {
    SDL_AudioSpec want, have;
    SDL_zero(want);
    want.freq = 44100; want.format = AUDIO_S16SYS; want.channels = 1;
    want.samples = 1024; want.callback = audioCallback;
    g_audio.dev = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
    g_audio.on = g_audio.dev != 0;
    if (g_audio.on) SDL_PauseAudioDevice(g_audio.dev, 0);
}

static void audioBeep(float freq, float dur, float gain = 0.22f, int wave = 0, float delay = 0) {
    if (!g_audio.on) return;
    SDL_LockAudioDevice(g_audio.dev);
    if (g_audio.nBeeps < AudioSys::kMaxBeeps) {
        AudioSys::Beep& b = g_audio.beeps[g_audio.nBeeps++];
        b.freq = freq; b.dur = dur; b.t = 0; b.gain = gain; b.delay = delay; b.wave = wave;
    }
    SDL_UnlockAudioDevice(g_audio.dev);
}
static void audioThud() {
    if (!g_audio.on) return;
    SDL_LockAudioDevice(g_audio.dev);
    g_audio.thudT = 0.25f;
    SDL_UnlockAudioDevice(g_audio.dev);
}
static void audioEngine(float rpm01, float throttle, bool running, float power) {
    if (!g_audio.on) return;
    g_audio.engFreqT = running ? (55.0f + rpm01 * 230.0f) * (0.9f + 0.1f * power) : 55.0f;
    g_audio.engGainT = running ? 0.10f + 0.18f * throttle : 0.0f;
}
static void audioScreech(float g) { g_audio.screechT = g; }

// ---------------------------------------------------------------- city
static void buildCity() {
    g_city.clear();
    for (int gx = -10; gx <= 10; ++gx) for (int gy = -10; gy <= 10; ++gy) {
        if (gx == 0 && gy == 0) continue;  // spawn plaza
        unsigned h = (unsigned)(gx * 73 + gy * 149 + 11);
        h = (h * h * 2654435761u) >> 8;
        if (h % 7 == 0) continue;          // park / empty lot
        Building b;
        b.x = gx * kBlock + kRoadHalf; b.y = gy * kBlock + kRoadHalf;
        b.w = kBlock - 2 * kRoadHalf; b.h = kBlock - 2 * kRoadHalf;
        b.shade = (int)(h % 3);
        g_city.push_back(b);
    }
    const float bx[10] = { 300,-400,600,-700,900,-200,1200,-1000,400,-500 };
    const float by[10] = { -200,300,500,-500,-300,800,100,-800,-900,-1000 };
    g_barrels.clear();
    for (int i = 0; i < 10; ++i) { Barrel b; b.x = bx[i]; b.y = by[i]; g_barrels.push_back(b); }
}

// Circle (radius r) vs building AABBs. Pushes out, returns impact speed (0 = no hit).
static float collideBuildings(float& x, float& y, float r, float vx, float vy) {
    float impact = 0;
    for (const Building& b : g_city) {
        if (x < b.x - r || x > b.x + b.w + r || y < b.y - r || y > b.y + b.h + r) continue;
        const float cx = clampf(x, b.x, b.x + b.w), cy = clampf(y, b.y, b.y + b.h);
        float dx = x - cx, dy = y - cy;
        float d2 = dx * dx + dy * dy;
        if (d2 >= r * r) continue;
        float d = std::sqrt(d2);
        if (d < 0.001f) { dx = 0; dy = -1; d = 1; }
        const float push = r - d;
        x += dx / d * push; y += dy / d * push;
        const float vn = vx * dx / d + vy * dy / d;
        if (vn < 0) impact = std::max(impact, -vn);
    }
    return impact;
}

// One row in the Mod Tools menu. The menu is generated from this table.
struct Param { const char* key; const char* label; float* v; float lo, hi, step; };
typedef std::vector<std::vector<Param> > ParamTable;
static const int kGroupCount = 5;
static const char* kGroups[kGroupCount] = { "PERFORMANCE", "WHEELS", "LIGHTS", "GLASS", "PAINT" };

static ParamTable buildParams(CarSpec& s) {
    ParamTable t(kGroupCount);
    t[0] = {
        {"power", "POWER", &s.power, 0.5f, 3.0f, 0.05f},
        {"top_speed", "TOP SPEED", &s.topSpeed, 0.5f, 2.5f, 0.05f},
        {"grip", "GRIP", &s.grip, 0.3f, 2.5f, 0.05f},
        {"drift", "DRIFT", &s.drift, 0.3f, 3.0f, 0.05f},
        {"brakes", "BRAKES", &s.brakes, 0.5f, 3.0f, 0.05f},
        {"steering", "STEERING", &s.steering, 0.5f, 2.5f, 0.05f},
    };
    t[1] = {
        {"rim_size", "RIM SIZE", &s.rimSize, 16, 30, 1},
        {"rim_width", "RIM WIDTH", &s.rimWidth, 6, 16, 0.5f},
        {"tire_profile", "TIRE PROFILE", &s.tireProfile, 15, 70, 1},
    };
    t[2] = {
        {"head_r", "HEADLIGHT R", &s.headR, 0, 255, 5}, {"head_g", "HEADLIGHT G", &s.headG, 0, 255, 5},
        {"head_b", "HEADLIGHT B", &s.headB, 0, 255, 5}, {"head_bright", "HEAD BRIGHT", &s.headBright, 0, 2, 0.1f},
        {"tail_r", "TAILLIGHT R", &s.tailR, 0, 255, 5}, {"tail_g", "TAILLIGHT G", &s.tailG, 0, 255, 5},
        {"tail_b", "TAILLIGHT B", &s.tailB, 0, 255, 5}, {"tail_bright", "TAIL BRIGHT", &s.tailBright, 0, 2, 0.1f},
        {"glow_r", "UNDERGLOW R", &s.glowR, 0, 255, 5}, {"glow_g", "UNDERGLOW G", &s.glowG, 0, 255, 5},
        {"glow_b", "UNDERGLOW B", &s.glowB, 0, 255, 5}, {"glow_bright", "GLOW BRIGHT", &s.glowBright, 0, 2, 0.1f},
    };
    t[3] = {
        {"glass_r", "GLASS R", &s.glassR, 0, 255, 5}, {"glass_g", "GLASS G", &s.glassG, 0, 255, 5},
        {"glass_b", "GLASS B", &s.glassB, 0, 255, 5}, {"glass_dark", "GLASS TINT", &s.glassDark, 0, 1, 0.05f},
        {"int_r", "INTERIOR R", &s.intR, 0, 255, 5}, {"int_g", "INTERIOR G", &s.intG, 0, 255, 5},
        {"int_b", "INTERIOR B", &s.intB, 0, 255, 5},
    };
    t[4] = {
        {"body_r", "BODY R", &s.bodyR, 0, 255, 5}, {"body_g", "BODY G", &s.bodyG, 0, 255, 5},
        {"body_b", "BODY B", &s.bodyB, 0, 255, 5},
    };
    return t;
}

static bool saveSpec(const ParamTable& P, const char* path) {
    FILE* f = std::fopen(path, "w");
    if (!f) return false;
    for (const auto& g : P) for (const Param& p : g) std::fprintf(f, "%s=%g\n", p.key, *p.v);
    std::fclose(f);
    return true;
}

static bool loadSpec(const ParamTable& P, const char* path) {
    FILE* f = std::fopen(path, "r");
    if (!f) return false;
    char line[128];
    while (std::fgets(line, sizeof line, f)) {
        char* eq = std::strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        const float val = (float)std::atof(eq + 1);
        for (const auto& g : P) for (const Param& p : g)
            if (!std::strcmp(p.key, line)) *p.v = clampf(val, p.lo, p.hi);
    }
    std::fclose(f);
    return true;
}

static bool loadModFlag() {
    FILE* f = std::fopen(kSettingsFile, "r");
    if (!f) return true;  // default: on
    char line[64];
    bool on = false;
    while (std::fgets(line, sizeof line, f)) if (!std::strncmp(line, "mod_tools=1", 11)) on = true;
    std::fclose(f);
    return on;
}

static void saveModFlag(bool on) {
    FILE* f = std::fopen(kSettingsFile, "w");
    if (!f) return;
    std::fprintf(f, "mod_tools=%d\n", on ? 1 : 0);
    std::fclose(f);
}

static void adjust(Param& p, int dir, bool fast) {
    float v = *p.v + dir * p.step * (fast ? 5.0f : 1.0f);
    v = std::floor(v / p.step + 0.5f) * p.step;
    *p.v = clampf(v, p.lo, p.hi);
}

static std::string fmt(const Param& p) {
    char b[32];
    if (p.step >= 1.0f) std::snprintf(b, sizeof b, "%d", (int)std::lround(*p.v));
    else                std::snprintf(b, sizeof b, "%.2f", *p.v);
    return b;
}

// ---------------------------------------------------------------- input
enum Nav { N_NONE, N_UP, N_DOWN, N_LEFT, N_RIGHT, N_OK, N_BACK, N_PREV, N_NEXT, N_CAM, N_ENTER, N_MAP };

static Nav navFromEvent(const SDL_Event& e) {
    if (e.type == SDL_KEYDOWN && !e.key.repeat) {
        switch (e.key.keysym.sym) {
            case SDLK_UP:     return N_UP;
            case SDLK_DOWN:   return N_DOWN;
            case SDLK_LEFT:   return N_LEFT;
            case SDLK_RIGHT:  return N_RIGHT;
            case SDLK_RETURN: return N_OK;
            case SDLK_ESCAPE: return N_BACK;
            case SDLK_q:      return N_PREV;
            case SDLK_e:      return N_NEXT;
            case SDLK_c:      return N_CAM;
            default: break;
        }
    }
    if (e.type == SDL_CONTROLLERBUTTONDOWN) {
        switch (e.cbutton.button) {
            case SDL_CONTROLLER_BUTTON_DPAD_UP:       return N_UP;
            case SDL_CONTROLLER_BUTTON_DPAD_DOWN:     return N_DOWN;
            case SDL_CONTROLLER_BUTTON_DPAD_LEFT:     return N_LEFT;
            case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:    return N_RIGHT;
            case SDL_CONTROLLER_BUTTON_A:             return N_OK;
            case SDL_CONTROLLER_BUTTON_B:             return N_BACK;
            case SDL_CONTROLLER_BUTTON_START:         return N_BACK;
            case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:  return N_PREV;
            case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return N_NEXT;
            case SDL_CONTROLLER_BUTTON_X:             return N_CAM;
            case SDL_CONTROLLER_BUTTON_Y:             return N_ENTER;
            case SDL_CONTROLLER_BUTTON_TOUCHPAD:      return N_MAP;
            default: break;
        }
    }
    return N_NONE;
}

// Left/Right held down in the Mod Tools (keyboard or D-pad), with auto-repeat handled by the caller.
static int heldDir(const std::vector<SDL_GameController*>& pads, bool& fast) {
    const Uint8* k = SDL_GetKeyboardState(nullptr);
    int d = 0;
    if (k[SDL_SCANCODE_LEFT])  d -= 1;
    if (k[SDL_SCANCODE_RIGHT]) d += 1;
    fast = k[SDL_SCANCODE_LSHIFT] || k[SDL_SCANCODE_RSHIFT];
    for (SDL_GameController* p : pads) {
        if (SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_DPAD_LEFT))  d -= 1;
        if (SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) d += 1;
        if (SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_X)) fast = true;
    }
    return d < 0 ? -1 : (d > 0 ? 1 : 0);
}

static float axis(SDL_GameController* pad, SDL_GameControllerAxis a) {
    float v = SDL_GameControllerGetAxis(pad, a) / 32767.0f;
    return std::fabs(v) < 0.12f ? 0.0f : clampf(v, -1.0f, 1.0f);
}

static Input readInput(const std::vector<SDL_GameController*>& pads) {
    Input in;
    const Uint8* k = SDL_GetKeyboardState(nullptr);
    if (k[SDL_SCANCODE_A] || k[SDL_SCANCODE_LEFT])  in.steer -= 1.0f;
    if (k[SDL_SCANCODE_D] || k[SDL_SCANCODE_RIGHT]) in.steer += 1.0f;
    if (k[SDL_SCANCODE_W] || k[SDL_SCANCODE_UP])    in.throttle = 1.0f;
    if (k[SDL_SCANCODE_S] || k[SDL_SCANCODE_DOWN])  in.brake = 1.0f;
    if (k[SDL_SCANCODE_SPACE]) in.handbrake = true;
    for (SDL_GameController* pad : pads) {
        in.steer += axis(pad, SDL_CONTROLLER_AXIS_LEFTX);
        in.throttle = std::max(in.throttle, axis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT));
        in.brake    = std::max(in.brake,    axis(pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT));
        if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_A)) in.handbrake = true;
    }
    in.steer = clampf(in.steer, -1.0f, 1.0f);
    return in;
}

// On-foot movement: x right, y down, sprint, aim (mouse or right stick).
static void readFootInput(const std::vector<SDL_GameController*>& pads, float& mx, float& my,
                          bool& sprint, bool& firing, float& aimX, float& aimY, float px, float py,
                          float camX, float camY, float zoom) {
    mx = my = 0;
    const Uint8* k = SDL_GetKeyboardState(nullptr);
    if (k[SDL_SCANCODE_A] || k[SDL_SCANCODE_LEFT])  mx -= 1.0f;
    if (k[SDL_SCANCODE_D] || k[SDL_SCANCODE_RIGHT]) mx += 1.0f;
    if (k[SDL_SCANCODE_W] || k[SDL_SCANCODE_UP])    my -= 1.0f;
    if (k[SDL_SCANCODE_S] || k[SDL_SCANCODE_DOWN])  my += 1.0f;
    sprint = k[SDL_SCANCODE_LSHIFT] || k[SDL_SCANCODE_RSHIFT];
    firing = k[SDL_SCANCODE_SPACE] || k[SDL_SCANCODE_F] || (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_LMASK);
    aimX = aimY = 0;
    int mouseX, mouseY;
    SDL_GetMouseState(&mouseX, &mouseY);
    const float mwx = camX + (mouseX - kWidth * 0.5f) / zoom;
    const float mwy = camY + (mouseY - kHeight * 0.5f) / zoom;
    aimX = mwx - px; aimY = mwy - py;
    for (SDL_GameController* pad : pads) {
        mx += axis(pad, SDL_CONTROLLER_AXIS_LEFTX);
        my += axis(pad, SDL_CONTROLLER_AXIS_LEFTY);
        if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_A)) sprint = true;
        if (axis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 0.4f) firing = true;
        const float rx = axis(pad, SDL_CONTROLLER_AXIS_RIGHTX);
        const float ry = axis(pad, SDL_CONTROLLER_AXIS_RIGHTY);
        if (std::fabs(rx) > 0.3f || std::fabs(ry) > 0.3f) { aimX = rx; aimY = ry; }
    }
    const float len = std::sqrt(mx * mx + my * my);
    if (len > 1.0f) { mx /= len; my /= len; }
}

// ---------------------------------------------------------------- physics
static void updateCar(Car& c, const Input& in, const CarSpec& sp, float dt, bool god, float& latSlide) {
    const float fx = std::cos(c.angle), fy = std::sin(c.angle);
    const float rx = -fy, ry = fx;
    float vf = c.vx * fx + c.vy * fy;   // along the nose
    float vl = c.vx * rx + c.vy * ry;   // sideways slide
    const float maxSpeed = kMaxSpeed * sp.topSpeed;
    const float power = g_cheats.maxPower ? 3.0f : sp.power;

    if (in.throttle > 0.0f)
        vf += kAccel * power * in.throttle * (1.0f - clampf(vf / maxSpeed, 0.0f, 1.0f)) * dt;
    if (in.brake > 0.0f)
        vf -= (vf > 20.0f ? kBrake * sp.brakes : kReverseAccel) * in.brake * dt;
    vf = std::max(vf, -kMaxReverse);
    vf -= vf * kDrag * dt;
    if (in.handbrake) vf -= vf * 0.8f * dt;
    const float grip = in.handbrake ? kGripDrift / sp.drift : kGrip * sp.grip;
    vl *= std::exp(-grip * dt);
    latSlide = vl;

    c.vx = fx * vf + rx * vl;
    c.vy = fy * vf + ry * vl;
    c.x += c.vx * dt;
    c.y += c.vy * dt;

    if (!god) {
        const float impact = collideBuildings(c.x, c.y, 30.0f, c.vx, c.vy);
        if (impact > 250.0f) {
            audioThud();
            c.vx *= 0.35f; c.vy *= 0.35f;
        }
    }

    const float authority = clampf(vf / 200.0f, -1.0f, 1.0f) / (1.0f + std::fabs(vf) / 1500.0f);
    c.angle += in.steer * kSteerRate * sp.steering * authority * dt;
}

static void updatePlayer(Player& p, float mx, float my, bool sprint, float dt) {
    const float speed = sprint ? 320.0f : 170.0f;
    p.x += mx * speed * dt;
    p.y += my * speed * dt;
    if (mx != 0 || my != 0) p.angle = std::atan2(my, mx);
    float vx = mx * speed, vy = my * speed;
    collideBuildings(p.x, p.y, 12.0f, vx, vy);
}

static void updateBullets(std::vector<Bullet>& bullets, float dt) {
    for (size_t i = 0; i < bullets.size();) {
        Bullet& b = bullets[i];
        b.x += b.vx * dt; b.y += b.vy * dt; b.life -= dt;
        bool dead = b.life <= 0;
        if (!dead) {
            float vx = b.vx, vy = b.vy;
            if (collideBuildings(b.x, b.y, 2.0f, vx, vy) > 0) { dead = true; audioBeep(2400, 0.03f, 0.10f); }
        }
        if (!dead) for (Barrel& br : g_barrels) {
            if (!br.alive) continue;
            const float dx = b.x - br.x, dy = b.y - br.y;
            if (dx * dx + dy * dy < 18.0f * 18.0f) { br.alive = false; dead = true; audioThud(); audioBeep(180, 0.15f, 0.3f, 1); }
        }
        if (dead) bullets.erase(bullets.begin() + i);
        else ++i;
    }
}

// ---------------------------------------------------------------- tiny 3x5 pixel font
struct Glyph { char c; const char* bits; };
static const Glyph kFont[] = {
    {'A',"010101111101101"}, {'B',"110101110101110"}, {'C',"011100100100011"}, {'D',"110101101101110"},
    {'E',"111100110100111"}, {'F',"111100110100100"}, {'G',"011100101101011"}, {'H',"101101111101101"},
    {'I',"111010010010111"}, {'J',"001001001101010"}, {'K',"101101110101101"}, {'L',"100100100100111"},
    {'M',"101111111101101"}, {'N',"110101101101101"}, {'O',"010101101101010"}, {'P',"110101110100100"},
    {'Q',"010101101110011"}, {'R',"110101110101101"}, {'S',"011100010001110"}, {'T',"111010010010010"},
    {'U',"101101101101111"}, {'V',"101101101101010"}, {'W',"101101111111101"}, {'X',"101101010101101"},
    {'Y',"101101010010010"}, {'Z',"111001010100111"},
    {'0',"111101101101111"}, {'1',"010110010010111"}, {'2',"110001010100111"}, {'3',"110001010001110"},
    {'4',"101101111001001"}, {'5',"111100110001110"}, {'6',"011100111101111"}, {'7',"111001010010010"},
    {'8',"111101111101111"}, {'9',"111101111001110"},
    {':',"000010000010000"}, {'.',"000000000000010"}, {'-',"000000111000000"}, {'+',"000010111010000"},
    {'/',"001001010100100"}, {'>',"100010001010100"}, {'<',"001010100010001"}, {'%',"101001010100101"},
};

static int textW(const std::string& t, int s) { return t.empty() ? 0 : (int)t.size() * 4 * s - s; }

static void drawText(SDL_Renderer* r, int x, int y, int s, const std::string& t, Uint8 R, Uint8 G, Uint8 B) {
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r, R, G, B, 255);
    for (char ch : t) {
        if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
        for (const Glyph& g : kFont) {
            if (g.c != ch) continue;
            for (int i = 0; i < 15; ++i) {
                if (g.bits[i] != '1') continue;
                SDL_Rect q = { x + (i % 3) * s, y + (i / 3) * s, s, s };
                SDL_RenderFillRect(r, &q);
            }
            break;
        }
        x += 4 * s;
    }
}

// ---------------------------------------------------------------- drawing helpers
static SDL_Color rgba(float r, float g, float b, float a) {
    SDL_Color c = { (Uint8)clampf(r, 0, 255), (Uint8)clampf(g, 0, 255), (Uint8)clampf(b, 0, 255), (Uint8)clampf(a, 0, 255) };
    return c;
}

// Filled rectangle in the car's local space (x forward, y right), scaled by k.
static void fillQuad(SDL_Renderer* r, float cx, float cy, float ang, float k,
                     float ox, float oy, float hl, float hw, SDL_Color col) {
    const float c = std::cos(ang), s = std::sin(ang);
    const float px = cx + (ox * c - oy * s) * k, py = cy + (ox * s + oy * c) * k;
    const float L = hl * k, W = hw * k;
    const float dx[4] = { -1, 1, 1, -1 }, dy[4] = { -1, -1, 1, 1 };
    SDL_Vertex v[4];
    for (int i = 0; i < 4; ++i) {
        const float lx = dx[i] * L, ly = dy[i] * W;
        v[i].position.x = px + lx * c - ly * s;
        v[i].position.y = py + lx * s + ly * c;
        v[i].color = col;
        v[i].tex_coord.x = 0;
        v[i].tex_coord.y = 0;
    }
    const int idx[6] = { 0, 1, 2, 0, 2, 3 };
    SDL_RenderGeometry(r, nullptr, v, 4, idx, 6);
}

// Light cone that fades out with distance (used with additive blending).
static void fillCone(SDL_Renderer* r, float x, float y, float ang, float len, float spread,
                     SDL_Color nearC, SDL_Color farC) {
    SDL_Vertex v[3];
    v[0].position.x = x;                                  v[0].position.y = y;                                  v[0].color = nearC;
    v[1].position.x = x + std::cos(ang - spread) * len;   v[1].position.y = y + std::sin(ang - spread) * len;   v[1].color = farC;
    v[2].position.x = x + std::cos(ang + spread) * len;   v[2].position.y = y + std::sin(ang + spread) * len;   v[2].color = farC;
    for (int i = 0; i < 3; ++i) { v[i].tex_coord.x = 0; v[i].tex_coord.y = 0; }
    SDL_RenderGeometry(r, nullptr, v, 3, nullptr, 0);
}

static void drawCar(SDL_Renderer* r, float cx, float cy, float ang, float k, const CarSpec& sp, bool braking) {
    const float c = std::cos(ang), s = std::sin(ang);
    auto wx = [&](float lx, float ly) { return cx + (lx * c - ly * s) * k; };
    auto wy = [&](float lx, float ly) { return cy + (lx * s + ly * c) * k; };
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);

    // Underglow
    for (int i = 0; i < 5; ++i) {
        const float pad = 3.0f + i * 3.0f;
        fillQuad(r, cx, cy, ang, k, 0, 0, 37 + pad, 16 + pad, rgba(sp.glowR, sp.glowG, sp.glowB, sp.glowBright * 18.0f));
    }

    // Wheels: tire size comes from rim size, rim width and tire profile.
    const float tireW   = sp.rimWidth + 2.0f;
    const float sidewall = tireW * sp.tireProfile / 100.0f;
    const float tl = (sp.rimSize + 2.0f * sidewall) * 0.45f;  // tire half length
    const float tw = tireW * 0.4f;                            // tire half width
    const float rl = sp.rimSize * 0.45f;                      // rim half length
    for (int fxs = -1; fxs <= 1; fxs += 2) {
        for (int sy = -1; sy <= 1; sy += 2) {
            const float wxp = fxs * 23.0f, wyp = sy * (15.0f + tw * 0.5f);
            fillQuad(r, cx, cy, ang, k, wxp, wyp, tl, tw, rgba(18, 18, 20, 255));
            fillQuad(r, cx, cy, ang, k, wxp, wyp + sy * tw * 0.15f, rl, tw * 0.55f, rgba(205, 210, 222, 255));
        }
    }

    // Body (Batmobile: gloss black wedge, twin rear fins, red LED side slats)
    const float bR = sp.bodyR, bG = sp.bodyG, bB = sp.bodyB;
    fillQuad(r, cx, cy, ang, k, 0, 0, 36.5f, 16.5f, rgba(75, 78, 90, 255));
    fillQuad(r, cx, cy, ang, k, 0, 0, 35, 15, rgba(bR, bG, bB, 255));
    fillQuad(r, cx, cy, ang, k, 20, 0, 13, 5, rgba(bR + 30, bG + 30, bB + 30, 255));
    // Rear bat fins
    fillQuad(r, cx, cy, ang, k, -36, -13, 7, 2.0f, rgba(bR + 12, bG + 12, bB + 12, 255));
    fillQuad(r, cx, cy, ang, k, -36, 13, 7, 2.0f, rgba(bR + 12, bG + 12, bB + 12, 255));
    fillQuad(r, cx, cy, ang, k, -40, -17, 4, 1.5f, rgba(bR + 12, bG + 12, bB + 12, 255));
    fillQuad(r, cx, cy, ang, k, -40, 17, 4, 1.5f, rgba(bR + 12, bG + 12, bB + 12, 255));
    // Red LED side slats (4 per side)
    for (int sgn = -1; sgn <= 1; sgn += 2)
        for (int i = 0; i < 4; ++i)
            fillQuad(r, cx, cy, ang, k, -8 + i * 7.0f, sgn * 15.5f, 2.2f, 1.1f,
                     rgba(255, 30, 30, 255));
    // Gold nose emblem
    fillQuad(r, cx, cy, ang, k, 33, 0, 2.5f, 2.5f, rgba(212, 175, 55, 255));

    // Interior, then tinted glass on top (lighter tint = interior shows through)
    fillQuad(r, cx, cy, ang, k, -3, 0, 9, 9, rgba(sp.intR, sp.intG, sp.intB, 255));
    fillQuad(r, cx, cy, ang, k, -2, 0, 12, 11.5f, rgba(sp.glassR, sp.glassG, sp.glassB, sp.glassDark * 255.0f));

    // Light units
    const float hb = clampf(sp.headBright, 0.0f, 1.5f);
    const float tb = clampf(sp.tailBright * (braking ? 1.8f : 1.0f), 0.0f, 2.0f);
    const float tbc = clampf(tb, 0.0f, 1.5f);
    for (int sgn = -1; sgn <= 1; sgn += 2) {
        fillQuad(r, cx, cy, ang, k, 34, sgn * 10.0f, 2.5f, 4, rgba(sp.headR * hb, sp.headG * hb, sp.headB * hb, 255));
        fillQuad(r, cx, cy, ang, k, -34, sgn * 10.0f, 2, 4.5f, rgba(sp.tailR * tbc, sp.tailG * tbc, sp.tailB * tbc, 255));
    }

    // Glow (additive)
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_ADD);
    for (int sgn = -1; sgn <= 1; sgn += 2) {
        fillCone(r, wx(36, sgn * 10.0f), wy(36, sgn * 10.0f), ang, (60.0f + 90.0f * sp.headBright) * k, 0.30f,
                 rgba(sp.headR, sp.headG, sp.headB, 110.0f * sp.headBright), rgba(sp.headR, sp.headG, sp.headB, 0));
        fillCone(r, wx(-36, sgn * 10.0f), wy(-36, sgn * 10.0f), ang + 3.14159265f, (14.0f + 22.0f * tb) * k, 0.7f,
                 rgba(sp.tailR, sp.tailG, sp.tailB, 140.0f * tb), rgba(sp.tailR, sp.tailG, sp.tailB, 0));
    }
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
}

static void drawPlayer(SDL_Renderer* r, float cx, float cy, float ang, float k, bool armed) {
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    // Shadow + body (jacket), head, gun
    fillQuad(r, cx, cy, ang, k, 0, 0, 9, 7, rgba(0, 0, 0, 90));
    fillQuad(r, cx, cy, ang, k, 0, 0, 8, 6, rgba(40, 90, 160, 255));
    fillQuad(r, cx, cy, ang, k, 5, 0, 3.5f, 3.5f, rgba(220, 180, 140, 255));
    if (armed) fillQuad(r, cx, cy, ang, k, 11, 2, 4.5f, 1.2f, rgba(30, 30, 34, 255));
}

static void drawBuildings(SDL_Renderer* r, float camX, float camY, float zoom) {
    const float hw = kWidth * 0.5f, hh = kHeight * 0.5f;
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
    for (const Building& b : g_city) {
        const float sx = (b.x - camX) * zoom + hw, sy = (b.y - camY) * zoom + hh;
        const float sw = b.w * zoom, sh = b.h * zoom;
        if (sx + sw < 0 || sx > kWidth || sy + sh < 0 || sy > kHeight) continue;
        const int shade = 34 + b.shade * 8;
        SDL_SetRenderDrawColor(r, shade, shade + 4, shade + 10, 255);
        SDL_Rect q = { (int)sx, (int)sy, (int)sw, (int)sh };
        SDL_RenderFillRect(r, &q);
        SDL_SetRenderDrawColor(r, shade + 22, shade + 26, shade + 34, 255);
        SDL_Rect roof = { (int)sx + 4, (int)sy + 4, (int)sw - 8, (int)sh - 8 };
        SDL_RenderDrawRect(r, &roof);
    }
    // Barrels (shootable props)
    for (const Barrel& br : g_barrels) {
        if (!br.alive) continue;
        const float sx = (br.x - camX) * zoom + hw, sy = (br.y - camY) * zoom + hh;
        if (sx < 0 || sx > kWidth || sy < 0 || sy > kHeight) continue;
        SDL_SetRenderDrawColor(r, 150, 90, 30, 255);
        SDL_Rect q = { (int)(sx - 8 * zoom), (int)(sy - 8 * zoom), (int)(16 * zoom), (int)(16 * zoom) };
        SDL_RenderFillRect(r, &q);
    }
}

static void drawGrid(SDL_Renderer* r, float camX, float camY, float zoom) {
    const float hw = kWidth * 0.5f, hh = kHeight * 0.5f;
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(r, 40, 44, 52, 255);
    for (float gx = std::floor((camX - hw / zoom) / kBlock) * kBlock; gx < camX + hw / zoom; gx += kBlock) {
        const int sx = (int)((gx - camX) * zoom + hw);
        SDL_RenderDrawLine(r, sx, 0, sx, kHeight);
    }
    for (float gy = std::floor((camY - hh / zoom) / kBlock) * kBlock; gy < camY + hh / zoom; gy += kBlock) {
        const int sy = (int)((gy - camY) * zoom + hh);
        SDL_RenderDrawLine(r, 0, sy, kWidth, sy);
    }
    // Lane dashes down the middle of each street
    SDL_SetRenderDrawColor(r, 200, 200, 90, 255);
    for (float gx = std::floor((camX - hw / zoom) / kBlock) * kBlock; gx < camX + hw / zoom; gx += kBlock) {
        const float roadX = gx + kBlock * 0.5f;
        const int sx = (int)((roadX - camX) * zoom + hw);
        for (float gy = std::floor((camY - hh / zoom) / 60.0f) * 60.0f; gy < camY + hh / zoom; gy += 60.0f) {
            const int sy = (int)((gy - camY) * zoom + hh);
            SDL_RenderDrawLine(r, sx, sy, sx, sy + (int)(22 * zoom));
        }
    }
}

// ---------------------------------------------------------------- cameras (GTA-style, independent on-foot / in-car)
static float camZoom(CamMode m, float speed01, float t) {
    float base = 1.0f;
    if (m == CAM_FAR)  base = 0.55f;
    if (m == CAM_NEAR) base = 1.0f;
    if (m == CAM_HOOD) base = 1.9f;
    if (m == CAM_CINE) base = 0.8f + 0.25f * std::sin(t * 0.5f);
    return base * (1.0f + speed01 * 0.12f);
}
static const char* camName(CamMode m) {
    return m == CAM_FAR ? "CAM FAR" : m == CAM_NEAR ? "CAM NEAR" : m == CAM_HOOD ? "CAM HOOD" : "CAM CINE";
}

// ---------------------------------------------------------------- screens
static void drawDrive(SDL_Renderer* r, const Car& car, const Player& player, const CarSpec& sp,
                      const std::vector<Bullet>& bullets, bool braking, bool modOn, int pads,
                      CamMode camDrive, CamMode camFoot, float t, Weapon weapon, int ammo) {
    const float hw = kWidth * 0.5f, hh = kHeight * 0.5f;
    const bool onFoot = player.onFoot;
    float camX = onFoot ? player.x : car.x, camY = onFoot ? player.y : car.y;
    const float speed = std::sqrt(car.vx * car.vx + car.vy * car.vy);
    const float speed01 = clampf(speed / (kMaxSpeed * sp.topSpeed), 0.0f, 1.0f);
    const CamMode mode = onFoot ? camFoot : camDrive;
    const float zoom = camZoom(mode, onFoot ? 0 : speed01, t);
    if (mode == CAM_CINE) { camX += std::cos(t * 0.3f) * 60.0f; camY += std::sin(t * 0.3f) * 60.0f; }

    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(r, 18, 20, 24, 255);
    SDL_RenderClear(r);
    drawGrid(r, camX, camY, zoom);
    drawBuildings(r, camX, camY, zoom);

    // Bullets (world space)
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    for (const Bullet& b : bullets) {
        const float sx = (b.x - camX) * zoom + hw, sy = (b.y - camY) * zoom + hh;
        fillQuad(r, sx, sy, std::atan2(b.vy, b.vx), zoom, 0, 0, 5, 1.5f, rgba(255, 220, 80, 255));
    }

    if (onFoot) {
        // Parked car in world space, player at screen centre.
        const float sx = (car.x - camX) * zoom + hw, sy = (car.y - camY) * zoom + hh;
        drawCar(r, sx, sy, car.angle, zoom, sp, false);
        drawPlayer(r, hw, hh, player.angle, zoom, true);
    } else {
        drawCar(r, hw, hh, car.angle, zoom, sp, braking);
    }

    // HUD
    drawText(r, 20, kHeight - 62, 3, std::to_string((int)(speed * 0.12f)) + " MPH", 240, 240, 245);
    SDL_Rect bar = { 20, kHeight - 30, (int)(300.0f * speed01), 10 };
    SDL_SetRenderDrawColor(r, 80, 200, 120, 255);
    SDL_RenderFillRect(r, &bar);
    drawText(r, 20, 16, 2, camName(mode), 130, 135, 150);
    if (onFoot) {
        const std::string w = weapon == W_PISTOL ? "PISTOL INF" : "SHOTGUN " + std::to_string(ammo);
        drawText(r, 20, 44, 2, w, 240, 220, 80);
        const float d = std::sqrt((car.x - player.x) * (car.x - player.x) + (car.y - player.y) * (car.y - player.y));
        if (d < 150.0f) drawText(r, (kWidth - textW("E / Y ENTER CAR", 3)) / 2, kHeight - 120, 3, "E / Y ENTER CAR", 255, 200, 40);
        else drawText(r, 20, 72, 2, "Q SWAP WEAPON   F / SPACE / RT FIRE", 130, 135, 150);
    } else {
        drawText(r, 20, 44, 2, "E / Y EXIT CAR   C / X CAMERA", 130, 135, 150);
    }
    // Waypoint arrow
    if (g_waypoint.set) {
        const float tx = onFoot ? player.x : car.x, ty = onFoot ? player.y : car.y;
        const float dx = g_waypoint.x - tx, dy = g_waypoint.y - ty;
        const float dist = std::sqrt(dx * dx + dy * dy);
        const float ang = std::atan2(dy, dx);
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_ADD);
        fillCone(r, kWidth * 0.5f, 52, ang, 30, 0.45f, rgba(255, 220, 40, 220), rgba(255, 220, 40, 0));
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
        drawText(r, (int)(kWidth * 0.5f) - 30, 84, 2, std::to_string((int)(dist / 10)) + "M", 255, 220, 40);
    }
    drawText(r, kWidth - 330, kHeight - 28, 2, modOn ? "TAB: MOD TOOLS   ESC: MENU" : "ESC: MENU", 130, 135, 150);
    drawText(r, kWidth - 110, 16, 2, "PADS: " + std::to_string(pads), 130, 135, 150);
}

static void drawStart(SDL_Renderer* r, int sel, bool modOn) {
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(r, 14, 15, 18, 255);
    SDL_RenderClear(r);
    drawGrid(r, 0, 0, 1.0f);
    drawBuildings(r, 0, 0, 1.0f);
    const std::string title = "CHICAGO STREET RACER";
    drawText(r, (kWidth - textW(title, 7)) / 2, 150, 7, title, 235, 60, 60);
    const std::string sub = "MIDNIGHT CLUB CHICAGO";
    drawText(r, (kWidth - textW(sub, 3)) / 2, 210, 3, sub, 255, 200, 40);

    std::vector<std::string> items;
    items.push_back("START DRIVING");
    items.push_back("MOD MENU");
    if (kModAvailable) items.push_back(std::string("MOD TOOLS: ") + (modOn ? "ON" : "OFF"));
    items.push_back("QUIT");
    for (size_t i = 0; i < items.size(); ++i) {
        const bool on = (int)i == sel;
        const std::string t = (on ? "> " : "  ") + items[i];
        drawText(r, (kWidth - textW(t, 4)) / 2, 330 + (int)i * 64, 4, t, on ? 255 : 150, on ? 200 : 152, on ? 40 : 160);
    }
    const std::string hint = "UP DOWN SELECT   ENTER OR A CONFIRM   LEFT RIGHT TOGGLE";
    drawText(r, (kWidth - textW(hint, 2)) / 2, kHeight - 50, 2, hint, 110, 114, 130);
}

static void drawTuner(SDL_Renderer* r, const CarSpec& sp, const ParamTable& P, int group, int sel,
                      bool braking, const std::string& status) {
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(r, 14, 15, 18, 255);
    SDL_RenderClear(r);
    drawGrid(r, 0, 0, 1.0f);
    drawCar(r, kWidth * 0.73f, kHeight * 0.5f, -1.5707963f, 3.2f, sp, braking);

    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r, 0, 0, 0, 205);
    SDL_Rect panel = { 20, 20, 560, 680 };
    SDL_RenderFillRect(r, &panel);

    drawText(r, 40, 36, 4, "MOD TOOLS", 255, 200, 40);
    int tx = 40;
    for (int g = 0; g < kGroupCount; ++g) {
        const bool on = g == group;
        drawText(r, tx, 82, 2, kGroups[g], on ? 255 : 140, on ? 200 : 142, on ? 40 : 155);
        tx += textW(kGroups[g], 2) + 16;
    }

    const int rowH = 34, y0 = 116;
    const int n = (int)P[group].size();
    const int rows = n + 3;
    const char* actions[3] = { "SAVE CAR", "LOAD CAR", "RESET ALL" };
    for (int i = 0; i < rows; ++i) {
        const int y = y0 + i * rowH;
        const bool on = i == sel;
        if (on) {
            SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(r, 255, 200, 40, 50);
            SDL_Rect hl = { 30, y - 6, 540, rowH - 4 };
            SDL_RenderFillRect(r, &hl);
        }
        if (i < n) {
            const Param& p = P[group][i];
            drawText(r, 44, y, 3, p.label, on ? 255 : 200, on ? 200 : 204, on ? 40 : 215);
            drawText(r, 300, y, 3, fmt(p), 240, 240, 245);
            SDL_Rect back = { 410, y + 3, 150, 10 };
            SDL_SetRenderDrawColor(r, 60, 62, 72, 255);
            SDL_RenderFillRect(r, &back);
            SDL_Rect fill = { 410, y + 3, (int)(150.0f * (*p.v - p.lo) / (p.hi - p.lo)), 10 };
            if (on) SDL_SetRenderDrawColor(r, 255, 200, 40, 255); else SDL_SetRenderDrawColor(r, 110, 150, 215, 255);
            SDL_RenderFillRect(r, &fill);
        } else {
            drawText(r, 44, y, 3, actions[i - n], on ? 255 : 120, on ? 255 : 220, on ? 160 : 140);
        }
    }
    drawText(r, 40, 640, 2, status, 120, 220, 140);
    drawText(r, 40, 664, 2, "UP DOWN SELECT   LEFT RIGHT CHANGE   SHIFT FAST", 110, 114, 130);
    drawText(r, 40, 680, 2, "Q E TABS   HOLD SPACE BRAKE LIGHTS   TAB EXIT   HOLD TAB 3S MOD MENU", 110, 114, 130);
}

// Pause: tab 0 = MAP (GTA V style), tab 1 = CONTROLS (auto-detected layout).
static void drawPause(SDL_Renderer* r, int tab, float curX, float curY, const Car& car,
                      const Player& player, const std::string& padName) {
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(r, 14, 15, 18, 255);
    SDL_RenderClear(r);
    drawText(r, 40, 30, 4, "PAUSED", 255, 200, 40);
    const char* tabs[2] = { "MAP", "CONTROLS" };
    for (int i = 0; i < 2; ++i)
        drawText(r, 40 + i * 180, 80, 3, tabs[i], tab == i ? 255 : 140, tab == i ? 200 : 142, tab == i ? 40 : 155);

    if (tab == 0) {
        // Map: real Loop street order west to east.
        const float scale = 0.16f;
        const float cx = player.onFoot ? player.x : car.x, cy = player.onFoot ? player.y : car.y;
        const float ox = kWidth * 0.5f, oy = 120 + (kHeight - 140) * 0.5f;
        auto mx = [&](float wx) { return ox + (wx - cx) * scale; };
        auto my = [&](float wy) { return oy + (wy - cy) * scale; };
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
        for (const Building& b : g_city) {
            SDL_SetRenderDrawColor(r, 52, 56, 66, 255);
            SDL_Rect q = { (int)mx(b.x), (int)my(b.y), (int)(b.w * scale), (int)(b.h * scale) };
            SDL_RenderFillRect(r, &q);
        }
        SDL_SetRenderDrawColor(r, 90, 94, 110, 255);
        for (int g = -10; g <= 10; ++g) {
            SDL_RenderDrawLine(r, (int)mx(g * kBlock), 120, (int)mx(g * kBlock), kHeight - 20);
            SDL_RenderDrawLine(r, 20, (int)my(g * kBlock), kWidth - 20, (int)my(g * kBlock));
        }
        const char* streets[5] = { "DEARBORN", "STATE", "WABASH", "MICHIGAN", "COLUMBUS" };
        for (int i = 0; i < 5; ++i) {
            const float sx = mx((i - 2) * kBlock + kBlock * 0.5f);
            drawText(r, (int)sx - 30, 130, 1, streets[i], 150, 160, 180);
        }
        // Route to waypoint
        if (g_waypoint.set) {
            SDL_SetRenderDrawColor(r, 255, 220, 40, 255);
            SDL_RenderDrawLine(r, (int)mx(cx), (int)my(cy), (int)mx(g_waypoint.x), (int)my(g_waypoint.y));
            SDL_Rect wq = { (int)mx(g_waypoint.x) - 5, (int)my(g_waypoint.y) - 5, 10, 10 };
            SDL_RenderFillRect(r, &wq);
        }
        // Car + player markers
        SDL_SetRenderDrawColor(r, 255, 60, 60, 255);
        SDL_Rect cq = { (int)mx(car.x) - 5, (int)my(car.y) - 5, 10, 10 };
        SDL_RenderFillRect(r, &cq);
        SDL_SetRenderDrawColor(r, 80, 220, 120, 255);
        SDL_Rect pq = { (int)mx(player.x) - 4, (int)my(player.y) - 4, 8, 8 };
        SDL_RenderFillRect(r, &pq);
        // Cursor
        SDL_SetRenderDrawColor(r, 255, 220, 40, 255);
        const int kx = (int)mx(curX), ky = (int)my(curY);
        SDL_RenderDrawLine(r, kx - 10, ky, kx + 10, ky);
        SDL_RenderDrawLine(r, kx, ky - 10, kx, ky + 10);
        drawText(r, 40, kHeight - 40, 2, "MOVE CURSOR: STICK / WASD   A / X SET WAYPOINT   SQUARE LEGEND", 130, 135, 150);
        drawText(r, 40, kHeight - 64, 2, "RED CAR   GREEN YOU   YELLOW WAYPOINT", 130, 135, 150);
    } else {
        // Controls, auto-detected from the connected pad (DS4Windows presents as XInput).
        std::string kind = "KEYBOARD";
        if (padName.find("Sony") != std::string::npos || padName.find("Wireless Controller") != std::string::npos) kind = "PS4 / PS5";
        else if (padName.find("PS3") != std::string::npos || padName.find("PLAYSTATION(R)3") != std::string::npos) kind = "PS3";
        else if (padName.find("Xbox") != std::string::npos || padName.find("XInput") != std::string::npos) kind = "XBOX";
        drawText(r, 40, 130, 3, "CONTROLLER: " + (padName.empty() ? std::string("NONE") : padName), 240, 240, 245);
        drawText(r, 40, 170, 3, "LAYOUT: GTA V " + kind, 255, 200, 40);
        std::vector<std::string> lines;
        if (kind == "PS3") {
            lines = { "START: MAP (PAUSE)", "SELECT TAP: MOD TOOLS", "SELECT HOLD 3S: MOD MENU",
                      "R2 GAS   L2 BRAKE   L STICK STEER", "X HANDBRAKE   TRIANGLE ENTER/EXIT CAR",
                      "SQUARE FIRE (ON FOOT)   CIRCLE CAMERA", "D-PAD DOWN: MINIMAP ZOOM" };
        } else if (kind == "PS4 / PS5") {
            lines = { "TOUCHPAD: MAP", "OPTIONS: PAUSE", "SHARE TAP: MOD TOOLS", "SHARE HOLD 3S: MOD MENU",
                      "R2 GAS   L2 BRAKE   L STICK STEER", "X HANDBRAKE   TRIANGLE ENTER/EXIT CAR",
                      "R2 FIRE (ON FOOT)   SQUARE CAMERA", "DS4WINDOWS: XINPUT, HIDE DS4 TO AVOID DOUBLE INPUT" };
        } else if (kind == "XBOX") {
            lines = { "START: PAUSE   BACK TAP: MOD TOOLS", "BACK HOLD 3S: MOD MENU", "VIEW: MAP",
                      "RT GAS   LT BRAKE   L STICK STEER", "A HANDBRAKE   Y ENTER/EXIT CAR",
                      "RT FIRE (ON FOOT)   X CAMERA" };
        } else {
            lines = { "W/S GAS BRAKE   A/D STEER   SPACE HANDBRAKE", "TAB TAP: MOD TOOLS   TAB HOLD 3S: MOD MENU",
                      "ESC PAUSE / MAP   C CAMERA", "E ENTER/EXIT CAR   F/SPACE FIRE (ON FOOT)", "Q SWAP WEAPON" };
        }
        for (size_t i = 0; i < lines.size(); ++i)
            drawText(r, 40, 220 + (int)i * 40, 3, lines[i], 200, 204, 215);
    }
    drawText(r, 40, kHeight - 90, 2, "Q E TABS   ESC / B BACK TO GAME", 130, 135, 150);
}

static void drawModMenu(SDL_Renderer* r, int sel, const std::string& status) {
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(r, 14, 15, 18, 255);
    SDL_RenderClear(r);
    drawGrid(r, 0, 0, 1.0f);
    drawText(r, 40, 36, 4, "MOD MENU", 255, 200, 40);
    drawText(r, 40, 82, 2, "MIDNIGHT CLUB CHEAT CODES", 200, 204, 215);
    struct Item { const char* label; const char* state; };
    Item items[6] = {
        { "GOD MODE", g_cheats.god ? "ON" : "OFF" },
        { "MAX POWER", g_cheats.maxPower ? "ON" : "OFF" },
        { "UNLIMITED AMMO", g_cheats.infAmmo ? "ON" : "OFF" },
        { "BATMOBILE PAINT", "APPLY" },
        { "SPAWN CAR TO ME", "GO" },
        { "RESET CHEATS", "GO" },
    };
    for (int i = 0; i < 6; ++i) {
        const bool on = i == sel;
        const int y = 140 + i * 56;
        if (on) {
            SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(r, 255, 200, 40, 50);
            SDL_Rect hl = { 30, y - 6, 560, 44 };
            SDL_RenderFillRect(r, &hl);
        }
        drawText(r, 44, y, 3, items[i].label, on ? 255 : 200, on ? 200 : 204, on ? 40 : 215);
        drawText(r, 420, y, 3, items[i].state, 240, 240, 245);
    }
    drawText(r, 40, 560, 2, status, 120, 220, 140);
    drawText(r, 40, 640, 2, "UP DOWN SELECT   ENTER / A APPLY   ESC / B BACK", 110, 114, 130);
    drawText(r, 40, 664, 2, "HOLD SELECT / SHARE 3S ANYTIME TO OPEN", 110, 114, 130);
}

// ---------------------------------------------------------------- main
enum class Screen { Start, Drive, Tuner, Pause, ModMenu };

int main(int, char**) {
    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_TIMER | SDL_INIT_AUDIO) != 0) {
        std::fprintf(stderr, "SDL init failed: %s\n", SDL_GetError());
        return 1;
    }
    audioInit();
    buildCity();
    SDL_Window* win = SDL_CreateWindow("Chicago Street Racer", SDL_WINDOWPOS_CENTERED,
                                       SDL_WINDOWPOS_CENTERED, kWidth, kHeight, 0);
    SDL_Renderer* ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);  // fallback for old GPUs / headless
    if (!win || !ren) {
        std::fprintf(stderr, "Window/renderer failed: %s\n", SDL_GetError());
        return 1;
    }

    std::vector<SDL_GameController*> pads;
    for (int i = 0; i < SDL_NumJoysticks(); ++i)
        if (SDL_IsGameController(i))
            if (SDL_GameController* p = SDL_GameControllerOpen(i)) pads.push_back(p);

    CarSpec spec;
    ParamTable P = buildParams(spec);
    loadSpec(P, kCarFile);
    bool modOn = kModAvailable && loadModFlag();

    Car car;
    Player player;
    std::vector<Bullet> bullets;
    Weapon weapon = W_PISTOL;
    int ammo = 24;
    float nextFire = 0;
    CamMode camDrive = CAM_NEAR, camFoot = CAM_NEAR;
    Screen screen = Screen::Start;
    Screen prevScreen = Screen::Start;
    int startSel = 0, group = 0, sel = 0, prevDir = 0;
    int pauseTab = 0, modSel = 0;
    float mapCurX = 0, mapCurY = 0;
    Uint32 nextRepeat = 0, holdStart = 0;
    bool holdFired = false, prevBackHeld = false, prevTabHeld = false, exitUsed = false;
    std::string status;
    bool running = true;
    Uint32 last = SDL_GetTicks();

    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) running = false;
            if (e.type == SDL_CONTROLLERDEVICEADDED)
                if (SDL_GameController* p = SDL_GameControllerOpen(e.cdevice.which)) pads.push_back(p);
            if (e.type == SDL_CONTROLLERDEVICEREMOVED) {
                SDL_GameController* p = SDL_GameControllerFromInstanceID(e.cdevice.which);
                pads.erase(std::remove(pads.begin(), pads.end(), p), pads.end());
                if (p) SDL_GameControllerClose(p);
            }
            // Tab / Back exits the Tuner directly (tap = Mod Tools is Drive-only).
            if (screen == Screen::Tuner) {
                if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_TAB) { screen = Screen::Drive; exitUsed = true; audioBeep(520, 0.05f); }
                if (e.type == SDL_CONTROLLERBUTTONDOWN && e.cbutton.button == SDL_CONTROLLER_BUTTON_BACK) { screen = Screen::Drive; exitUsed = true; audioBeep(520, 0.05f); }
            }

            const Nav n = navFromEvent(e);
            if (n == N_NONE) continue;
            // Menu sounds.
            if (n == N_UP || n == N_DOWN) audioBeep(700, 0.04f, 0.18f);
            else if (n == N_OK) audioBeep(1050, 0.06f, 0.22f);
            else if (n == N_BACK) audioBeep(520, 0.05f, 0.18f);
            else if (n == N_CAM || n == N_ENTER || n == N_MAP) audioBeep(880, 0.04f, 0.15f);

            const Uint32 nowEv = SDL_GetTicks();
            if (screen == Screen::Start) {
                const int items = kModAvailable ? 4 : 3;
                const int quitIdx = items - 1;
                const int modRow = kModAvailable ? 2 : -1;
                switch (n) {
                    case N_UP:   startSel = (startSel + items - 1) % items; break;
                    case N_DOWN: startSel = (startSel + 1) % items; break;
                    case N_LEFT:
                    case N_RIGHT:
                        if (startSel == modRow) { modOn = !modOn; saveModFlag(modOn); }
                        break;
                    case N_OK:
                        if (startSel == 0) screen = Screen::Drive;
                        else if (startSel == 1) { prevScreen = Screen::Start; screen = Screen::ModMenu; }
                        else if (startSel == quitIdx) running = false;
                        else if (startSel == modRow) { modOn = !modOn; saveModFlag(modOn); }
                        break;
                    case N_BACK: running = false; break;
                    default: break;
                }
            } else if (screen == Screen::Drive) {
                if (n == N_BACK || n == N_MAP) { screen = Screen::Pause; pauseTab = 0; }
                else if (n == N_CAM) {
                    if (player.onFoot) camFoot = (CamMode)(((int)camFoot + 1) % 4);
                    else camDrive = (CamMode)(((int)camDrive + 1) % 4);
                } else if (n == N_ENTER || n == N_NEXT) {
                    if (player.onFoot) {
                        const float dx = car.x - player.x, dy = car.y - player.y;
                        if (dx * dx + dy * dy < 150.0f * 150.0f) {
                            player.onFoot = false; ammo = 24; audioBeep(900, 0.05f, 0.25f);
                        }
                    } else {
                        player.onFoot = true;
                        player.x = car.x + (-std::sin(car.angle)) * 55.0f;
                        player.y = car.y + std::cos(car.angle) * 55.0f;
                        player.angle = car.angle;
                        car.vx = car.vy = 0;
                        audioBeep(900, 0.05f, 0.25f);
                    }
                } else if (n == N_PREV) {
                    weapon = weapon == W_PISTOL ? W_SHOTGUN : W_PISTOL;
                    audioBeep(1200, 0.04f, 0.2f);
                }
            } else if (screen == Screen::Pause) {
                if (n == N_BACK) screen = Screen::Drive;
                else if (n == N_PREV) pauseTab = (pauseTab + 1) % 2;
                else if (n == N_NEXT) pauseTab = (pauseTab + 1) % 2;
                else if (n == N_OK && pauseTab == 0) {
                    g_waypoint.set = true; g_waypoint.x = mapCurX; g_waypoint.y = mapCurY;
                    audioBeep(1320, 0.06f, 0.22f);
                }
            } else if (screen == Screen::ModMenu) {
                switch (n) {
                    case N_UP:   modSel = (modSel + 5) % 6; break;
                    case N_DOWN: modSel = (modSel + 1) % 6; break;
                    case N_OK:
                        if (modSel == 0) { g_cheats.god = !g_cheats.god; status = g_cheats.god ? "GOD MODE ON" : "GOD MODE OFF"; }
                        else if (modSel == 1) { g_cheats.maxPower = !g_cheats.maxPower; status = g_cheats.maxPower ? "MAX POWER ON" : "MAX POWER OFF"; }
                        else if (modSel == 2) { g_cheats.infAmmo = !g_cheats.infAmmo; status = g_cheats.infAmmo ? "UNLIMITED AMMO ON" : "UNLIMITED AMMO OFF"; }
                        else if (modSel == 3) {
                            spec.bodyR = 15; spec.bodyG = 15; spec.bodyB = 18;
                            spec.glowR = 255; spec.glowG = 20; spec.glowB = 20; spec.glowBright = 0.8f;
                            spec.tailR = 255; spec.tailG = 20; spec.tailB = 20;
                            status = "BATMOBILE PAINT APPLIED";
                        } else if (modSel == 4) {
                            car.x = player.x + 90; car.y = player.y; car.vx = car.vy = 0;
                            status = "CAR SPAWNED NEXT TO YOU";
                        } else if (modSel == 5) {
                            g_cheats.god = g_cheats.maxPower = g_cheats.infAmmo = false;
                            status = "CHEATS RESET";
                        }
                        audioBeep(1320, 0.06f, 0.22f);
                        break;
                    case N_BACK: screen = prevScreen; break;
                    default: break;
                }
            } else {  // Tuner
                const int count = (int)P[group].size();
                int rows = count + 3;
                switch (n) {
                    case N_UP:   sel = (sel + rows - 1) % rows; break;
                    case N_DOWN: sel = (sel + 1) % rows; break;
                    case N_PREV: group = (group + kGroupCount - 1) % kGroupCount; sel = 0; break;
                    case N_NEXT: group = (group + 1) % kGroupCount; sel = 0; break;
                    case N_OK:
                        if (sel >= count) {
                            const int a = sel - count;
                            if (a == 0) { status = saveSpec(P, kCarFile) ? "SAVED" : "SAVE FAILED"; audioBeep(1320, 0.07f); audioBeep(1760, 0.09f, 0.22f, 0, 0.09f); }
                            if (a == 1) { status = loadSpec(P, kCarFile) ? "LOADED" : "NO SAVE FILE YET"; audioBeep(1320, 0.07f); audioBeep(1760, 0.09f, 0.22f, 0, 0.09f); }
                            if (a == 2) { spec = CarSpec(); status = "RESET"; audioBeep(660, 0.06f); }
                        }
                        break;
                    case N_BACK: screen = Screen::Drive; break;
                    default: break;
                }
            }
            (void)nowEv;
        }

        const Uint32 now = SDL_GetTicks();
        const float dt = clampf((now - last) / 1000.0f, 0.0f, 0.05f);
        last = now;
        const float tSec = now / 1000.0f;

        // Hold Select/Share (BACK) or Tab 3s = Mod Menu; quick tap = Mod Tools (Drive only).
        // Edge-triggered: a press that STARTED outside Drive (e.g. Tab exiting the Tuner)
        // must not re-open the Tuner when it is released.
        bool backHeld = false;
        for (SDL_GameController* p : pads)
            if (SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_BACK)) backHeld = true;
        const bool tabHeld = SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_TAB] != 0;
        const bool heldNow = backHeld || tabHeld;
        const bool heldPrev = prevBackHeld || prevTabHeld;
        if (heldNow && !heldPrev && screen == Screen::Drive) holdStart = now;
        if (heldNow && screen == Screen::Drive && holdStart != 0 && !holdFired
            && now - holdStart >= 3000) {
            holdFired = true;
            prevScreen = Screen::Drive;
            screen = Screen::ModMenu;
            audioBeep(1050, 0.06f, 0.25f);
        }
        if (!heldNow && heldPrev) {
            if (holdStart != 0 && !holdFired && !exitUsed && now - holdStart < 3000 && screen == Screen::Drive
                && kModAvailable && modOn) {
                screen = Screen::Tuner; prevDir = 0; status.clear();
                audioBeep(880, 0.05f, 0.2f);
            }
            holdStart = 0; holdFired = false; exitUsed = false;
        }
        prevBackHeld = backHeld; prevTabHeld = tabHeld;

        if (screen == Screen::Start) {
            drawStart(ren, startSel, modOn);
            audioEngine(0, 0, false, 1);
            audioScreech(0);
        } else if (screen == Screen::Drive) {
            float latSlide = 0;
            if (player.onFoot) {
                const float zoom = camZoom(camFoot, 0, tSec);
                float mx, my, aimX, aimY;
                bool sprint, firing;
                readFootInput(pads, mx, my, sprint, firing, aimX, aimY, player.x, player.y, player.x, player.y, zoom);
                updatePlayer(player, mx, my, sprint, dt);
                if (aimX * aimX + aimY * aimY > 0.01f) player.angle = std::atan2(aimY, aimX);
                if (firing && now >= (Uint32)nextFire) {
                    const float rate = weapon == W_PISTOL ? 180.0f : 700.0f;
                    if (weapon == W_SHOTGUN && ammo <= 0 && !g_cheats.infAmmo) {
                        audioBeep(300, 0.05f, 0.2f, 1);
                        nextFire = now + 200;
                    } else {
                        const int pellets = weapon == W_PISTOL ? 1 : 5;
                        for (int i = 0; i < pellets; ++i) {
                            const float spread = weapon == W_PISTOL ? 0.0f : (i - 2) * 0.09f;
                            const float a = player.angle + spread;
                            const float sp = weapon == W_PISTOL ? 950.0f : 800.0f;
                            Bullet b; b.x = player.x + std::cos(a) * 20; b.y = player.y + std::sin(a) * 20;
                            b.vx = std::cos(a) * sp; b.vy = std::sin(a) * sp; b.life = weapon == W_PISTOL ? 1.2f : 0.8f;
                            bullets.push_back(b);
                        }
                        if (weapon == W_SHOTGUN && !g_cheats.infAmmo) ammo--;
                        audioBeep(weapon == W_PISTOL ? 1400 : 300, weapon == W_PISTOL ? 0.05f : 0.12f, 0.3f, 1);
                        nextFire = now + (Uint32)rate;
                    }
                }
                updateBullets(bullets, dt);
                audioEngine(0, 0, false, 1);
                audioScreech(0);
                drawDrive(ren, car, player, spec, bullets, false, kModAvailable && modOn, (int)pads.size(),
                          camDrive, camFoot, tSec, weapon, ammo);
            } else {
                const Input in = readInput(pads);
                updateCar(car, in, spec, dt, g_cheats.god, latSlide);
                updateBullets(bullets, dt);
                const float speed = std::sqrt(car.vx * car.vx + car.vy * car.vy);
                const float rpm01 = clampf(speed / (kMaxSpeed * spec.topSpeed) + in.throttle * 0.15f, 0.0f, 1.0f);
                audioEngine(rpm01, in.throttle, true, spec.power);
                float scr = 0;
                if (in.handbrake && speed > 250.0f) scr = 0.5f;
                if (std::fabs(latSlide) > 180.0f) scr = std::max(scr, clampf(std::fabs(latSlide) / 400.0f, 0.0f, 0.6f));
                audioScreech(scr);
                drawDrive(ren, car, player, spec, bullets, in.brake > 0.1f, kModAvailable && modOn, (int)pads.size(),
                          camDrive, camFoot, tSec, weapon, ammo);
            }
        } else if (screen == Screen::Pause) {
            if (pauseTab == 0) {
                float cx = 0, cy = 0;
                const Uint8* k = SDL_GetKeyboardState(nullptr);
                if (k[SDL_SCANCODE_A] || k[SDL_SCANCODE_LEFT])  cx -= 1;
                if (k[SDL_SCANCODE_D] || k[SDL_SCANCODE_RIGHT]) cx += 1;
                if (k[SDL_SCANCODE_W] || k[SDL_SCANCODE_UP])    cy -= 1;
                if (k[SDL_SCANCODE_S] || k[SDL_SCANCODE_DOWN])  cy += 1;
                for (SDL_GameController* p : pads) {
                    cx += axis(p, SDL_CONTROLLER_AXIS_LEFTX);
                    cy += axis(p, SDL_CONTROLLER_AXIS_LEFTY);
                }
                mapCurX += cx * 800.0f * dt;
                mapCurY += cy * 800.0f * dt;
            }
            const std::string padName = pads.empty() ? "" :
                (SDL_GameControllerName(pads[0]) ? SDL_GameControllerName(pads[0]) : "");
            drawPause(ren, pauseTab, mapCurX, mapCurY, car, player, padName);
            audioEngine(0, 0, false, 1);
            audioScreech(0);
        } else if (screen == Screen::ModMenu) {
            drawModMenu(ren, modSel, status);
            audioEngine(0, 0, false, 1);
            audioScreech(0);
        } else {
            bool fast = false;
            const int d = heldDir(pads, fast);
            if (d != 0) {
                const bool fire = (d != prevDir) || now >= nextRepeat;
                if (fire) {
                    if (sel < (int)P[group].size()) adjust(P[group][sel], d, fast);
                    nextRepeat = now + (d != prevDir ? 350u : 55u);
                }
            }
            prevDir = d;
            const bool braking = SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_SPACE] != 0;
            drawTuner(ren, spec, P, group, sel, braking, status);
            audioEngine(0, 0, false, 1);
            audioScreech(0);
        }
        SDL_RenderPresent(ren);
    }

    if (g_audio.dev) SDL_CloseAudioDevice(g_audio.dev);
    for (SDL_GameController* p : pads) SDL_GameControllerClose(p);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
