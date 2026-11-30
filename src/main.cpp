// Chicago Street Racer - prototype 0.3 (3D)
// New: real 3D (OpenGL). Chase / far / hood camera, 3D car that follows the Mod Tools settings,
//      placeholder city blocks with collision. Menus, Mod Tools and controller code are unchanged.
//
// Driving : W/S or RT/LT = gas / brake-reverse, A/D or left stick = steer,
//           Space or A/Cross = handbrake (drift), C or Y = camera, Tab or Back/Share = Mod Tools,
//           Esc or Start = menu
// Menus   : Up/Down select, Left/Right change (hold Shift or X = faster), Enter/A confirm,
//           Esc/B back, Q/E or LB/RB switch tabs
//
// Needs SDL2 (2.0.5 or newer) and OpenGL 1.5+ (fixed-function, so old graphics cards and Windows 7/8 work).
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <SDL_opengl.h>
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
    // Paint
    float bodyR = 15, bodyG = 15, bodyB = 18;
};

struct Car   { float x = 0, y = 0, vx = 0, vy = 0, angle = -1.5707963f; };
struct Input { float steer = 0, throttle = 0, brake = 0; bool handbrake = false; };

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
enum Nav { N_NONE, N_UP, N_DOWN, N_LEFT, N_RIGHT, N_OK, N_BACK, N_PREV, N_NEXT, N_TUNER };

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
            case SDLK_TAB:    return N_TUNER;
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
            case SDL_CONTROLLER_BUTTON_BACK:          return N_TUNER;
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

// ---------------------------------------------------------------- physics
static void updateCar(Car& c, const Input& in, const CarSpec& sp, float dt) {
    const float fx = std::cos(c.angle), fy = std::sin(c.angle);
    const float rx = -fy, ry = fx;
    float vf = c.vx * fx + c.vy * fy;   // along the nose
    float vl = c.vx * rx + c.vy * ry;   // sideways slide
    const float maxSpeed = kMaxSpeed * sp.topSpeed;

    if (in.throttle > 0.0f)
        vf += kAccel * sp.power * in.throttle * (1.0f - clampf(vf / maxSpeed, 0.0f, 1.0f)) * dt;
    if (in.brake > 0.0f)
        vf -= (vf > 20.0f ? kBrake * sp.brakes : kReverseAccel) * in.brake * dt;
    vf = std::max(vf, -kMaxReverse);
    vf -= vf * kDrag * dt;
    if (in.handbrake) vf -= vf * 0.8f * dt;
    const float grip = in.handbrake ? kGripDrift / sp.drift : kGrip * sp.grip;
    vl *= std::exp(-grip * dt);

    c.vx = fx * vf + rx * vl;
    c.vy = fy * vf + ry * vl;
    c.x += c.vx * dt;
    c.y += c.vy * dt;

    const float authority = clampf(vf / 200.0f, -1.0f, 1.0f) / (1.0f + std::fabs(vf) / 1500.0f);
    c.angle += in.steer * kSteerRate * sp.steering * authority * dt;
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

// ---------------------------------------------------------------- GL helpers
static const float kPi = 3.14159265f;
static const float kSkyR = 0.045f, kSkyG = 0.055f, kSkyB = 0.09f;

static void clearFrame() {
    glViewport(0, 0, kWidth, kHeight);
    glClearColor(kSkyR, kSkyG, kSkyB, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

// 2D overlay in screen pixels (0,0 = top-left), used for menus and the HUD.
static void begin2D() {
    glViewport(0, 0, kWidth, kHeight);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0, kWidth, kHeight, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_FOG);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

static void rect(float x, float y, float w, float h, Uint8 R, Uint8 G, Uint8 B, Uint8 A) {
    glColor4ub(R, G, B, A);
    glBegin(GL_QUADS);
    glVertex2f(x, y); glVertex2f(x + w, y); glVertex2f(x + w, y + h); glVertex2f(x, y + h);
    glEnd();
}

static void drawText(int x, int y, int s, const std::string& t, Uint8 R, Uint8 G, Uint8 B) {
    glColor4ub(R, G, B, 255);
    glBegin(GL_QUADS);
    for (char ch : t) {
        if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
        for (const Glyph& g : kFont) {
            if (g.c != ch) continue;
            for (int i = 0; i < 15; ++i) {
                if (g.bits[i] != '1') continue;
                const float qx = (float)(x + (i % 3) * s), qy = (float)(y + (i / 3) * s), q = (float)s;
                glVertex2f(qx, qy); glVertex2f(qx + q, qy); glVertex2f(qx + q, qy + q); glVertex2f(qx, qy + q);
            }
            break;
        }
        x += 4 * s;
    }
    glEnd();
}

// 3D view. Uses glFrustum, so no GLU is needed. fogEnd <= 0 turns fog off.
static void begin3D(int vx, int vw, float fogStart, float fogEnd) {
    glViewport(vx, 0, vw, kHeight);
    const float aspect = (float)vw / (float)kHeight;
    const float nearZ = 8.0f, farZ = 14000.0f;
    const float top = std::tan(60.0f * 0.5f * kPi / 180.0f) * nearZ, right = top * aspect;
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glFrustum(-right, right, -top, top, nearZ, farZ);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    if (fogEnd > 0.0f) {
        const GLfloat col[4] = { kSkyR, kSkyG, kSkyB, 1.0f };
        glEnable(GL_FOG);
        glFogi(GL_FOG_MODE, GL_LINEAR);
        glFogfv(GL_FOG_COLOR, col);
        glFogf(GL_FOG_START, fogStart);
        glFogf(GL_FOG_END, fogEnd);
    } else {
        glDisable(GL_FOG);
    }
}

static void lookAt(float ex, float ey, float ez, float cx, float cy, float cz) {
    float fx = cx - ex, fy = cy - ey, fz = cz - ez;
    const float fl = std::sqrt(fx * fx + fy * fy + fz * fz);
    fx /= fl; fy /= fl; fz /= fl;
    float sx = fy * 0 - fz * 1, sy = fz * 0 - fx * 0, sz = fx * 1 - fy * 0;   // f x up(0,1,0)
    const float sl = std::sqrt(sx * sx + sy * sy + sz * sz);
    sx /= sl; sy /= sl; sz /= sl;
    const float ux = sy * fz - sz * fy, uy = sz * fx - sx * fz, uz = sx * fy - sy * fx;  // s x f
    const GLfloat m[16] = { sx, ux, -fx, 0,  sy, uy, -fy, 0,  sz, uz, -fz, 0,  0, 0, 0, 1 };
    glMultMatrixf(m);
    glTranslatef(-ex, -ey, -ez);
}

static void quadXZ(float x0, float z0, float x1, float z1, float y, float r, float g, float b) {
    glColor3f(r, g, b);
    glVertex3f(x0, y, z0); glVertex3f(x0, y, z1); glVertex3f(x1, y, z1); glVertex3f(x1, y, z0);
}

// Box with simple per-face shading (no GL lighting needed). x = forward, y = up, z = right.
static void box(float x0, float y0, float z0, float x1, float y1, float z1,
                float r, float g, float b, float a, bool lit) {
    const float sT = 1.00f, sB = lit ? 0.45f : 1.0f, sF = lit ? 0.85f : 1.0f, sK = lit ? 0.60f : 1.0f,
                sL = lit ? 0.72f : 1.0f, sR = lit ? 0.72f : 1.0f;
    glBegin(GL_QUADS);
    glColor4f(r * sT, g * sT, b * sT, a);   // top
    glVertex3f(x0, y1, z0); glVertex3f(x1, y1, z0); glVertex3f(x1, y1, z1); glVertex3f(x0, y1, z1);
    glColor4f(r * sB, g * sB, b * sB, a);   // bottom
    glVertex3f(x0, y0, z0); glVertex3f(x1, y0, z0); glVertex3f(x1, y0, z1); glVertex3f(x0, y0, z1);
    glColor4f(r * sF, g * sF, b * sF, a);   // front (+x)
    glVertex3f(x1, y0, z0); glVertex3f(x1, y1, z0); glVertex3f(x1, y1, z1); glVertex3f(x1, y0, z1);
    glColor4f(r * sK, g * sK, b * sK, a);   // back (-x)
    glVertex3f(x0, y0, z0); glVertex3f(x0, y1, z0); glVertex3f(x0, y1, z1); glVertex3f(x0, y0, z1);
    glColor4f(r * sL, g * sL, b * sL, a);   // left (-z)
    glVertex3f(x0, y0, z0); glVertex3f(x1, y0, z0); glVertex3f(x1, y1, z0); glVertex3f(x0, y1, z0);
    glColor4f(r * sR, g * sR, b * sR, a);   // right (+z)
    glVertex3f(x0, y0, z1); glVertex3f(x1, y0, z1); glVertex3f(x1, y1, z1); glVertex3f(x0, y1, z1);
    glEnd();
}

// ---------------------------------------------------------------- 3D car
// Wheel centred on its own axle: axle along z, tyre radius R, half width tw, rim radius rl.
static void drawWheel(float R, float tw, float rl, float spinDeg) {
    const int N = 14, M = 10;
    glPushMatrix();
    glRotatef(-spinDeg, 0, 0, 1);
    glBegin(GL_QUADS);   // tread
    for (int i = 0; i < N; ++i) {
        const float a0 = 2 * kPi * i / N, a1 = 2 * kPi * (i + 1) / N;
        const float k = (i & 1) ? 0.075f : 0.10f;
        glColor3f(k, k, k + 0.01f);
        glVertex3f(std::cos(a0) * R, std::sin(a0) * R, -tw); glVertex3f(std::cos(a1) * R, std::sin(a1) * R, -tw);
        glVertex3f(std::cos(a1) * R, std::sin(a1) * R,  tw); glVertex3f(std::cos(a0) * R, std::sin(a0) * R,  tw);
    }
    glEnd();
    for (int side = -1; side <= 1; side += 2) {
        const float z = side * tw, zr = side * (tw + 0.25f);
        glBegin(GL_TRIANGLES);   // side wall
        glColor3f(0.06f, 0.06f, 0.07f);
        for (int i = 0; i < N; ++i) {
            const float a0 = 2 * kPi * i / N, a1 = 2 * kPi * (i + 1) / N;
            glVertex3f(0, 0, z); glVertex3f(std::cos(a0) * R, std::sin(a0) * R, z); glVertex3f(std::cos(a1) * R, std::sin(a1) * R, z);
        }
        for (int i = 0; i < M; ++i) {   // rim with alternating wedges so the spin is visible
            const float a0 = 2 * kPi * i / M, a1 = 2 * kPi * (i + 1) / M;
            if (i & 1) glColor3f(0.22f, 0.23f, 0.26f); else glColor3f(0.80f, 0.83f, 0.88f);
            glVertex3f(0, 0, zr); glVertex3f(std::cos(a0) * rl, std::sin(a0) * rl, zr); glVertex3f(std::cos(a1) * rl, std::sin(a1) * rl, zr);
        }
        glEnd();
    }
    glPopMatrix();
}

// Draws the car at the origin of the current matrix: x = forward, y = up, z = right.
static void drawCar3D(const CarSpec& sp, bool braking, float spinDeg, float steerDeg, bool bodyVisible) {
    const float hb = clampf(sp.headBright, 0.0f, 1.5f);
    const float tb = clampf(sp.tailBright * (braking ? 1.8f : 1.0f), 0.0f, 2.0f);
    const float tbc = clampf(tb, 0.0f, 1.5f);
    const float tireW = sp.rimWidth + 2.0f, sidewall = tireW * sp.tireProfile / 100.0f;
    const float R = (sp.rimSize + 2.0f * sidewall) * 0.45f, tw = tireW * 0.4f, rl = sp.rimSize * 0.45f;

    // Underglow and light cones on the road (additive, no depth write).
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glBegin(GL_QUADS);
    for (int i = 0; i < 5; ++i) {
        const float pad = 3.0f + i * 3.0f;
        glColor4f(sp.glowR / 255.0f, sp.glowG / 255.0f, sp.glowB / 255.0f, sp.glowBright * 0.07f);
        glVertex3f(-(37 + pad), 1.6f, -(16 + pad)); glVertex3f(37 + pad, 1.6f, -(16 + pad));
        glVertex3f(37 + pad, 1.6f, 16 + pad);       glVertex3f(-(37 + pad), 1.6f, 16 + pad);
    }
    glEnd();
    glBegin(GL_TRIANGLES);
    for (int sgn = -1; sgn <= 1; sgn += 2) {
        const float len = (60.0f + 90.0f * hb) * 1.8f, sp1 = 0.30f;
        glColor4f(sp.headR / 255.0f, sp.headG / 255.0f, sp.headB / 255.0f, 0.43f * hb);
        glVertex3f(36, 1.8f, sgn * 10.0f);
        glColor4f(sp.headR / 255.0f, sp.headG / 255.0f, sp.headB / 255.0f, 0.0f);
        glVertex3f(36 + std::cos(-sp1) * len, 1.8f, sgn * 10.0f + std::sin(-sp1) * len);
        glVertex3f(36 + std::cos(sp1) * len,  1.8f, sgn * 10.0f + std::sin(sp1) * len);
        const float tl = (14.0f + 22.0f * tb) * 1.8f, sp2 = 0.7f;
        glColor4f(sp.tailR / 255.0f, sp.tailG / 255.0f, sp.tailB / 255.0f, 0.55f * tb);
        glVertex3f(-36, 1.8f, sgn * 10.0f);
        glColor4f(sp.tailR / 255.0f, sp.tailG / 255.0f, sp.tailB / 255.0f, 0.0f);
        glVertex3f(-36 - std::cos(-sp2) * tl, 1.8f, sgn * 10.0f + std::sin(-sp2) * tl);
        glVertex3f(-36 - std::cos(sp2) * tl,  1.8f, sgn * 10.0f + std::sin(sp2) * tl);
    }
    glEnd();
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);

    if (!bodyVisible) return;

    // Wheels
    const float wz = 15.0f + tw * 0.5f;
    for (int fxs = -1; fxs <= 1; fxs += 2) {
        for (int sy = -1; sy <= 1; sy += 2) {
            glPushMatrix();
            glTranslatef(fxs * 23.0f, R, sy * wz);
            if (fxs > 0) glRotatef(-steerDeg, 0, 1, 0);
            drawWheel(R, tw, rl, spinDeg);
            glPopMatrix();
        }
    }

    // Body, interior, roof, spoiler
    const float bR = sp.bodyR / 255.0f, bG = sp.bodyG / 255.0f, bB = sp.bodyB / 255.0f;
    box(-36, 8, -16.5f, 36, 20, 16.5f, bR + 0.04f, bG + 0.04f, bB + 0.05f, 1, true);
    box(14, 20, -9, 33, 21.5f, 9, bR + 0.12f, bG + 0.12f, bB + 0.12f, 1, true);          // hood panel
    box(-17, 33, -12, 9, 34.5f, 12, bR, bG, bB, 1, true);                                 // roof
    box(-15, 20, -10, 7, 31, 10, sp.intR / 255.0f, sp.intG / 255.0f, sp.intB / 255.0f, 1, true);  // interior
    box(-35, 20, -13.5f, -33, 25, -11.5f, bR + 0.12f, bG + 0.12f, bB + 0.12f, 1, true);   // spoiler posts
    box(-35, 20, 11.5f, -33, 25, 13.5f, bR + 0.12f, bG + 0.12f, bB + 0.12f, 1, true);
    box(-37, 25, -16, -31, 26.5f, 16, bR + 0.12f, bG + 0.12f, bB + 0.12f, 1, true);

    // Light units (emissive)
    for (int sgn = -1; sgn <= 1; sgn += 2) {
        box(35.2f, 12.5f, sgn * 10.0f - 4.0f, 36.8f, 16.5f, sgn * 10.0f + 4.0f,
            sp.headR / 255.0f * hb, sp.headG / 255.0f * hb, sp.headB / 255.0f * hb, 1, false);
        box(-36.8f, 12.5f, sgn * 10.0f - 4.5f, -35.2f, 16.5f, sgn * 10.0f + 4.5f,
            sp.tailR / 255.0f * tbc, sp.tailG / 255.0f * tbc, sp.tailB / 255.0f * tbc, 1, false);
    }

    // Tinted glass last (blended, no depth write) so the interior shows through.
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    box(-17, 21, -12, 9, 33, 12, sp.glassR / 255.0f, sp.glassG / 255.0f, sp.glassB / 255.0f, sp.glassDark, true);
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
}

// ---------------------------------------------------------------- city (placeholder until OpenStreetMap blocks)
// The world is a grid of cells. Roads run along the cell edges, each cell holds 2x2 building lots.
static const float kCell = 1800.0f, kRoad = 360.0f, kLot = 700.0f, kLotGap = 40.0f;
struct Lot { float x0, z0, x1, z1, h, shade; };

static unsigned hash3(int a, int b, int c) {
    unsigned h = (unsigned)a * 73856093u ^ (unsigned)b * 19349663u ^ (unsigned)c * 83492791u;
    h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
    return h;
}

static Lot lotAt(int cx, int cz, int i, int j) {
    Lot L;
    const float ox = cx * kCell + kRoad * 0.5f + i * (kLot + kLotGap);
    const float oz = cz * kCell + kRoad * 0.5f + j * (kLot + kLotGap);
    L.x0 = ox; L.z0 = oz; L.x1 = ox + kLot; L.z1 = oz + kLot;
    const unsigned h = hash3(cx, cz, i * 2 + j);
    L.h = ((h / 7u) % 6u == 0u) ? 0.0f : 250.0f + (float)(h % 1000u) * 2.2f;   // h == 0: small park
    L.shade = 0.55f + (float)((h >> 8) % 100u) / 100.0f * 0.45f;
    return L;
}

static void wall(float x0, float z0, float x1, float z1, float h, float r, float g, float b) {
    glColor3f(r * 0.35f, g * 0.35f, b * 0.35f); glVertex3f(x0, 0, z0); glVertex3f(x1, 0, z1);
    glColor3f(r, g, b);                         glVertex3f(x1, h, z1); glVertex3f(x0, h, z0);
}

static void drawBuilding(const Lot& L) {
    const float r = 0.20f * L.shade, g = 0.22f * L.shade, b = 0.29f * L.shade;
    wall(L.x0, L.z0, L.x1, L.z0, L.h, r * 0.9f, g * 0.9f, b * 0.9f);
    wall(L.x1, L.z0, L.x1, L.z1, L.h, r * 0.7f, g * 0.7f, b * 0.7f);
    wall(L.x1, L.z1, L.x0, L.z1, L.h, r * 0.8f, g * 0.8f, b * 0.8f);
    wall(L.x0, L.z1, L.x0, L.z0, L.h, r * 0.6f, g * 0.6f, b * 0.6f);
    quadXZ(L.x0, L.z0, L.x1, L.z1, L.h, r * 1.3f, g * 1.3f, b * 1.3f);
}

static void drawWorld(float camX, float camZ) {
    const int ccx = (int)std::floor(camX / kCell), ccz = (int)std::floor(camZ / kCell);
    const int span = 5;
    glBegin(GL_QUADS);
    quadXZ(camX - 20000, camZ - 20000, camX + 20000, camZ + 20000, 0.0f, 0.075f, 0.08f, 0.095f);   // asphalt
    for (int cz = ccz - span; cz <= ccz + span; ++cz) {
        for (int cx = ccx - span; cx <= ccx + span; ++cx) {
            for (int j = 0; j < 2; ++j) {
                for (int i = 0; i < 2; ++i) {
                    const Lot L = lotAt(cx, cz, i, j);
                    const float m = 24.0f;
                    if (L.h > 0.0f) quadXZ(L.x0 - m, L.z0 - m, L.x1 + m, L.z1 + m, 0.6f, 0.20f, 0.21f, 0.24f);   // sidewalk
                    else            quadXZ(L.x0 - m, L.z0 - m, L.x1 + m, L.z1 + m, 0.6f, 0.07f, 0.19f, 0.09f);   // park
                }
            }
            // dashed centre lines on the road along +x and +z of this cell
            const float ox = cx * kCell, oz = cz * kCell;
            for (float d = kRoad * 0.5f + 30.0f; d < kCell - kRoad * 0.5f - 60.0f; d += 160.0f) {
                quadXZ(ox + d, oz - 3, ox + d + 80, oz + 3, 1.2f, 0.80f, 0.68f, 0.18f);
                quadXZ(ox - 3, oz + d, ox + 3, oz + d + 80, 1.2f, 0.80f, 0.68f, 0.18f);
            }
        }
    }
    glEnd();
    glBegin(GL_QUADS);
    for (int cz = ccz - span; cz <= ccz + span; ++cz)
        for (int cx = ccx - span; cx <= ccx + span; ++cx)
            for (int j = 0; j < 2; ++j)
                for (int i = 0; i < 2; ++i) {
                    const Lot L = lotAt(cx, cz, i, j);
                    if (L.h > 0.0f) drawBuilding(L);
                }
    glEnd();
}

// Keep the car out of buildings (circle vs. box, only the lots of the car's own cell).
static void collideCity(Car& c) {
    const float radius = 38.0f;
    const int cx = (int)std::floor(c.x / kCell), cz = (int)std::floor(c.y / kCell);
    for (int j = 0; j < 2; ++j) {
        for (int i = 0; i < 2; ++i) {
            const Lot L = lotAt(cx, cz, i, j);
            if (L.h <= 0.0f) continue;
            const float nx = clampf(c.x, L.x0, L.x1), nz = clampf(c.y, L.z0, L.z1);
            float dx = c.x - nx, dz = c.y - nz;
            const float d2 = dx * dx + dz * dz;
            if (d2 >= radius * radius) continue;
            float px, pz, push;
            if (d2 > 1e-6f) {
                const float d = std::sqrt(d2);
                px = dx / d; pz = dz / d; push = radius - d;
            } else {   // centre is inside the box: leave through the nearest side
                const float l = c.x - L.x0, r = L.x1 - c.x, t = c.y - L.z0, b = L.z1 - c.y;
                const float m = std::min(std::min(l, r), std::min(t, b));
                px = pz = 0.0f;
                if (m == l) px = -1; else if (m == r) px = 1; else if (m == t) pz = -1; else pz = 1;
                push = m + radius;
            }
            c.x += px * push; c.y += pz * push;
            const float vn = c.vx * px + c.vy * pz;
            if (vn < 0.0f) { c.vx -= vn * px * 1.3f; c.vy -= vn * pz * 1.3f; }   // slide along the wall, lose some speed
        }
    }
}

// ---------------------------------------------------------------- screens
static float wrapAngle(float d) {
    while (d > kPi) d -= 2.0f * kPi;
    while (d < -kPi) d += 2.0f * kPi;
    return d;
}

// Turntable view used behind the start menu and in the Mod Tools (live car preview).
static void drawShowcase(const CarSpec& sp, bool braking, float t, int vx, int vw, float dist) {
    begin3D(vx, vw, 500.0f, 2200.0f);
    const float a = t * 0.5f;
    lookAt(std::cos(a) * dist, 70.0f, std::sin(a) * dist, 0.0f, 16.0f, 0.0f);
    glBegin(GL_QUADS);
    quadXZ(-4000, -4000, 4000, 4000, 0.0f, 0.075f, 0.08f, 0.095f);
    glEnd();
    glBegin(GL_LINES);
    glColor3f(0.17f, 0.18f, 0.22f);
    for (int i = -20; i <= 20; ++i) {
        glVertex3f(i * 80.0f, 0.5f, -1600.0f); glVertex3f(i * 80.0f, 0.5f, 1600.0f);
        glVertex3f(-1600.0f, 0.5f, i * 80.0f); glVertex3f(1600.0f, 0.5f, i * 80.0f);
    }
    glEnd();
    drawCar3D(sp, braking, t * 120.0f, std::sin(t * 1.2f) * 18.0f, true);
}

static void drawDrive(const Car& car, const CarSpec& sp, bool braking, bool modOn, int pads,
                      float camAng, int camMode, float spinDeg, float steer) {
    clearFrame();
    begin3D(0, kWidth, 3000.0f, 9000.0f);
    const float fx = std::cos(car.angle), fz = std::sin(car.angle);
    if (camMode == 2) {   // hood camera
        lookAt(car.x + fx * 6.0f, 27.0f, car.y + fz * 6.0f, car.x + fx * 400.0f, 20.0f, car.y + fz * 400.0f);
    } else {
        const float dist = camMode == 0 ? 230.0f : 420.0f, h = camMode == 0 ? 85.0f : 170.0f;
        lookAt(car.x - std::cos(camAng) * dist, h, car.y - std::sin(camAng) * dist,
               car.x + std::cos(camAng) * 60.0f, 22.0f, car.y + std::sin(camAng) * 60.0f);
    }
    drawWorld(car.x, car.y);
    glPushMatrix();
    glTranslatef(car.x, 0.0f, car.y);
    glRotatef(-car.angle * 180.0f / kPi, 0, 1, 0);
    drawCar3D(sp, braking, spinDeg, steer * 22.0f, camMode != 2);
    glPopMatrix();

    begin2D();
    const float speed = std::sqrt(car.vx * car.vx + car.vy * car.vy);
    drawText(20, kHeight - 62, 3, std::to_string((int)(speed * 0.12f)) + " MPH", 240, 240, 245);
    rect(20, kHeight - 30, 300.0f * clampf(speed / (kMaxSpeed * sp.topSpeed), 0.0f, 1.0f), 10, 80, 200, 120, 255);
    drawText(kWidth - 420, kHeight - 28, 2, modOn ? "TAB: MOD TOOLS   C: CAMERA   ESC: MENU" : "C: CAMERA   ESC: MENU", 130, 135, 150);
    drawText(kWidth - 110, 16, 2, "PADS: " + std::to_string(pads), 130, 135, 150);
}

static void drawStart(const CarSpec& sp, int sel, bool modOn, float t) {
    clearFrame();
    drawShowcase(sp, false, t, 0, kWidth, 250.0f);
    begin2D();
    rect(0, 0, kWidth, kHeight, 0, 0, 0, 130);
    const std::string title = "CHICAGO STREET RACER";
    drawText((kWidth - textW(title, 7)) / 2, 120, 7, title, 235, 60, 60);
    const std::string sub = "3D PROTOTYPE 0.3";
    drawText((kWidth - textW(sub, 3)) / 2, 208, 3, sub, 150, 154, 170);

    std::vector<std::string> items;
    items.push_back("START DRIVING");
    if (kModAvailable) items.push_back(std::string("MOD TOOLS: ") + (modOn ? "ON" : "OFF"));
    items.push_back("QUIT");
    for (size_t i = 0; i < items.size(); ++i) {
        const bool on = (int)i == sel;
        const std::string line = (on ? "> " : "  ") + items[i];
        drawText((kWidth - textW(line, 4)) / 2, 330 + (int)i * 64, 4, line, on ? 255 : 150, on ? 200 : 152, on ? 40 : 160);
    }
    const std::string hint = "UP DOWN SELECT   ENTER OR A CONFIRM   LEFT RIGHT TOGGLE";
    drawText((kWidth - textW(hint, 2)) / 2, kHeight - 50, 2, hint, 110, 114, 130);
}

static void drawTuner(const CarSpec& sp, const ParamTable& P, int group, int sel,
                      bool braking, const std::string& status, float t) {
    clearFrame();
    drawShowcase(sp, braking, t, 580, kWidth - 580, 215.0f);

    begin2D();
    rect(20, 20, 560, 680, 0, 0, 0, 205);
    drawText(40, 36, 4, "MOD TOOLS", 255, 200, 40);
    int tx = 40;
    for (int g = 0; g < kGroupCount; ++g) {
        const bool on = g == group;
        drawText(tx, 82, 2, kGroups[g], on ? 255 : 140, on ? 200 : 142, on ? 40 : 155);
        tx += textW(kGroups[g], 2) + 16;
    }

    const int rowH = 34, y0 = 116;
    const int n = (int)P[group].size();
    const int rows = n + 3;
    const char* actions[3] = { "SAVE CAR", "LOAD CAR", "RESET ALL" };
    for (int i = 0; i < rows; ++i) {
        const int y = y0 + i * rowH;
        const bool on = i == sel;
        if (on) rect(30, (float)(y - 6), 540, (float)(rowH - 4), 255, 200, 40, 50);
        if (i < n) {
            const Param& p = P[group][i];
            drawText(44, y, 3, p.label, on ? 255 : 200, on ? 200 : 204, on ? 40 : 215);
            drawText(300, y, 3, fmt(p), 240, 240, 245);
            rect(410, (float)(y + 3), 150, 10, 60, 62, 72, 255);
            const float w = 150.0f * (*p.v - p.lo) / (p.hi - p.lo);
            if (on) rect(410, (float)(y + 3), w, 10, 255, 200, 40, 255); else rect(410, (float)(y + 3), w, 10, 110, 150, 215, 255);
        } else {
            drawText(44, y, 3, actions[i - n], on ? 255 : 120, on ? 255 : 220, on ? 160 : 140);
        }
    }
    drawText(40, 640, 2, status, 120, 220, 140);
    drawText(40, 664, 2, "UP DOWN SELECT   LEFT RIGHT CHANGE   SHIFT FAST", 110, 114, 130);
    drawText(40, 680, 2, "Q E TABS   HOLD SPACE BRAKE LIGHTS   TAB EXIT", 110, 114, 130);
}

// ---------------------------------------------------------------- main
enum class Screen { Start, Drive, Tuner };

int main(int, char**) {
    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_TIMER) != 0) {
        std::fprintf(stderr, "SDL init failed: %s\n", SDL_GetError());
        return 1;
    }
    // Try 4x antialiasing first, then fall back to a plain window for older graphics cards.
    SDL_Window* win = nullptr;
    SDL_GLContext gl = nullptr;
    for (int attempt = 0; attempt < 2 && !gl; ++attempt) {
        if (win) { SDL_DestroyWindow(win); win = nullptr; }
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
        SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, attempt == 0 ? 1 : 0);
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, attempt == 0 ? 4 : 0);
        win = SDL_CreateWindow("Chicago Street Racer", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                               kWidth, kHeight, SDL_WINDOW_OPENGL | SDL_WINDOW_SHOWN);
        if (win) gl = SDL_GL_CreateContext(win);
    }
    if (!win || !gl) {
        std::fprintf(stderr, "Window/OpenGL failed: %s\n", SDL_GetError());
        return 1;
    }
    SDL_GL_SetSwapInterval(1);

    std::vector<SDL_GameController*> pads;
    for (int i = 0; i < SDL_NumJoysticks(); ++i)
        if (SDL_IsGameController(i))
            if (SDL_GameController* p = SDL_GameControllerOpen(i)) pads.push_back(p);

    CarSpec spec;
    ParamTable P = buildParams(spec);
    loadSpec(P, kCarFile);
    bool modOn = kModAvailable && loadModFlag();

    Car car;
    Screen screen = Screen::Start;
    int startSel = 0, group = 0, sel = 0, prevDir = 0, camMode = 0;
    float camAng = car.angle, spinDeg = 0.0f, steerShown = 0.0f;
    Uint32 nextRepeat = 0;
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
            if (screen == Screen::Drive) {   // C or Y switches camera: chase, far chase, hood
                if ((e.type == SDL_KEYDOWN && !e.key.repeat && e.key.keysym.sym == SDLK_c) ||
                    (e.type == SDL_CONTROLLERBUTTONDOWN && e.cbutton.button == SDL_CONTROLLER_BUTTON_Y))
                    camMode = (camMode + 1) % 3;
            }

            const Nav n = navFromEvent(e);
            if (n == N_NONE) continue;

            if (screen == Screen::Start) {
                const int items = kModAvailable ? 3 : 2;
                const int quitIdx = items - 1;
                switch (n) {
                    case N_UP:   startSel = (startSel + items - 1) % items; break;
                    case N_DOWN: startSel = (startSel + 1) % items; break;
                    case N_LEFT:
                    case N_RIGHT:
                        if (kModAvailable && startSel == 1) { modOn = !modOn; saveModFlag(modOn); }
                        break;
                    case N_OK:
                        if (startSel == 0) screen = Screen::Drive;
                        else if (startSel == quitIdx) running = false;
                        else if (kModAvailable && startSel == 1) { modOn = !modOn; saveModFlag(modOn); }
                        break;
                    case N_BACK: running = false; break;
                    default: break;
                }
            } else if (screen == Screen::Drive) {
                if (n == N_BACK) screen = Screen::Start;
                if (n == N_TUNER && kModAvailable && modOn) { screen = Screen::Tuner; prevDir = 0; status.clear(); }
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
                            if (a == 0) status = saveSpec(P, kCarFile) ? "SAVED" : "SAVE FAILED";
                            if (a == 1) status = loadSpec(P, kCarFile) ? "LOADED" : "NO SAVE FILE YET";
                            if (a == 2) { spec = CarSpec(); status = "RESET"; }
                        }
                        break;
                    case N_BACK:
                    case N_TUNER: screen = Screen::Drive; break;
                    default: break;
                }
            }
        }

        const Uint32 now = SDL_GetTicks();
        const float dt = clampf((now - last) / 1000.0f, 0.0f, 0.05f);
        last = now;
        const float t = now / 1000.0f;

        if (screen == Screen::Start) {
            drawStart(spec, startSel, modOn, t);
        } else if (screen == Screen::Drive) {
            const Input in = readInput(pads);
            updateCar(car, in, spec, dt);
            collideCity(car);
            camAng += wrapAngle(car.angle - camAng) * std::min(1.0f, 5.0f * dt);
            const float vf = car.vx * std::cos(car.angle) + car.vy * std::sin(car.angle);
            const float tireW = spec.rimWidth + 2.0f;
            const float R = (spec.rimSize + 2.0f * tireW * spec.tireProfile / 100.0f) * 0.45f;
            spinDeg += vf / R * (180.0f / kPi) * dt;
            steerShown += (in.steer - steerShown) * std::min(1.0f, 12.0f * dt);
            drawDrive(car, spec, in.brake > 0.1f, kModAvailable && modOn, (int)pads.size(),
                      camAng, camMode, spinDeg, steerShown);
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
            drawTuner(spec, P, group, sel, braking, status, t);
        }
        SDL_GL_SwapWindow(win);
    }

    for (SDL_GameController* p : pads) SDL_GameControllerClose(p);
    SDL_GL_DeleteContext(gl);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
