// ndskit runtime — the screens: the window, the compositor, the host's
// input, pictures.
//
// The window shows the two screens one above the other (the upper one is
// engine A's when POWCNT1 bit 15 says so), as large as it allows at the
// DS's shape. Each frame the 2D engines' words (nds.h) go up as a texture,
// the 3D picture is drawn at 256x192 times the scale (render_gl.cpp), and a
// shader composes them per pixel of the window: the 2D layers at the DS's
// resolution, the 3D at its own. Headless pictures do the same at the DS's
// size, composed on the CPU (gpu2d_compose) from the 3D read back.
//
// Input: the keys as the oracle's melonDS has them (X A, Z B, S X, A Y, Q L,
// W R, Enter START, Backspace SELECT, the arrows; editable: ajustes.h), the left mouse button on
// the lower screen as the stylus; F12 a picture into the run's directory.
//
// The pace: the DS's 59.83 frames a second by the host's clock, each frame
// presented with the vertical sync (again at each refresh until the next is
// due: twice on a display at 120 Hz). A run with an input script ignores the
// keyboard and the mouse.
#include "display.h"
#include "ajustes.h"
#include "gl.h"
#include "render3d.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <string>
#include <vector>


void spi_set_pen(bool down, int x, int y);
#ifdef MOVIL
// movil/ui.cpp: dónde van las pantallas (lo decide la interfaz, con los mandos táctiles) y qué se está tocando
bool tactil_vista(int ww, int wh, float r[2][4]);
void tactil(uint32_t& keys, bool& fast, bool& pen, int& x, int& y);
static bool fuera;                                      // lo que dice el sistema, en cuanto SDL lo sabe
#ifdef __APPLE__
void rato(bool on);                                     // ios/sistema.mm
#endif
static bool SDLCALL vigila(void*, SDL_Event* e) {       // (estos avisos no pasan por la cola)
    if (e->type == SDL_EVENT_DID_ENTER_BACKGROUND) {
        fuera = true;
#ifdef __APPLE__
        rato(true);                                     // (sin esto, iOS lo para todo en cuanto se vuelve de aquí)
        if (SDL_GL_GetCurrentContext()) glFinish();     // y desde aquí no deja dibujar: cierra la app que lo haga
#endif
    }
    if (e->type == SDL_EVENT_DID_ENTER_FOREGROUND) fuera = false;
    return true;
}
void display_vigila() { SDL_AddEventWatch(vigila, nullptr); }
bool g_fondo;                                           // la app no está delante: no hay dónde dibujar
#endif

namespace {

SDL_Window* win;
SDL_Gamepad* pad;
SDL_GLContext ctx;
bool visible;
GlTarget t_win, t_one;                                  // the 3D at the window's scale, and at 1
GLuint comp_prog, words_tex, empty_vao;
GLint loc_atop, loc_view, loc_h, loc_dim;
bool vsync;
double refresh_ns;
uint64_t next_ns;
std::string capture;                                    // a picture of the window, taken at the next present
const double kFrameNs = 1e9 * 263 * 355 * 6 / 33513982.0;   // 16.7154 ms
std::vector<uint32_t> words(256 * 384 * 2);

const char* kCompVS = R"(#version 410 core
void main() {
    vec2 p = vec2(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0);
    gl_Position = vec4(p, 0.0, 1.0);
}
)";

// gpu2d_compose, per pixel of the window
const char* kCompFS = R"(#version 410 core
uniform usampler2D u_words;   // 256x384: the upper screen's words, then the lower's
uniform sampler2D u_3d;       // engine A's 3D, rows bottom first
uniform vec4 u_view[2];                           // each screen's rectangle in the window: x, y (top), w, h
uniform float u_h;                                // the window's height
uniform float u_dim;                              // darker while paused
uniform int u_atop;                               // engine A on the upper screen
layout(location = 0) out vec4 o_col;

uint blend(uint a, uint b, uint eva, uint evb) {
    uint o = 0u;
    for (int s = 0; s < 18; s += 6) o |= min(((a >> s & 63u) * eva + (b >> s & 63u) * evb + 8u) >> 4, 63u) << s;
    return o;
}
uint brighter(uint a, uint evy) {
    uint o = 0u;
    for (int s = 0; s < 18; s += 6) { uint c = a >> s & 63u; o |= (c + ((63u - c) * evy >> 4)) << s; }
    return o;
}
uint darker(uint a, uint evy) {
    uint o = 0u;
    for (int s = 0; s < 18; s += 6) { uint c = a >> s & 63u; o |= (c - ((c * evy + 7u) >> 4)) << s; }
    return o;
}

void main() {
    vec2 win = vec2(gl_FragCoord.x, u_h - gl_FragCoord.y), ds = vec2(-1.0);   // DS pixels over both screens, y down
    for (int i = 0; i < 2; ++i) {
        vec2 q = (win - u_view[i].xy) / u_view[i].zw;
        if (q.x >= 0.0 && q.y >= 0.0 && q.x < 1.0 && q.y < 1.0) ds = q * vec2(256.0, 192.0) + vec2(0.0, float(i) * 192.0);
    }
    if (ds.x < 0.0) { o_col = vec4(0.0, 0.0, 0.0, 1.0); return; }
    ivec2 p = ivec2(ds);
    uvec2 w = texelFetch(u_words, p, 0).rg;
    bool upper = p.y < 192;
    bool isA = upper == (u_atop != 0);
    uint c = w.x & 0x3FFFFu, mode = w.x >> 24 & 3u;
    uint c3 = 0u, a3 = 0u;
    if (isA && mode != 0u) {
        vec2 uv = vec2(ds.x / 256.0, 1.0 - (ds.y - (upper ? 0.0 : 192.0)) / 192.0);
        vec4 t = texture(u_3d, uv);
        uvec3 q = uvec3(round(t.rgb * 63.0));
        c3 = q.r | q.g << 6 | q.b << 12;
        a3 = uint(round(t.a * 31.0));
    }
    if (mode == 1u) {
        if (a3 != 0u) {
            if ((w.x & (1u << 26)) != 0u) {
                uint eva = a3 + 1u, evb = 32u - eva, o = 0u;
                for (int s = 0; s < 18; s += 6) o |= (((c3 >> s & 63u) * eva + (c >> s & 63u) * evb) >> 5) << s;
                c = o;
            } else {
                c = c3;
            }
            uint bm = w.y >> 21 & 3u, evy = w.y >> 16 & 31u;
            if (bm == 2u) c = brighter(c, evy);
            else if (bm == 3u) c = darker(c, evy);
        }
    } else if (mode == 2u && a3 != 0u) {
        c = blend(c, c3, w.y & 31u, w.y >> 8 & 31u);
    }
    uint mm = w.y >> 24 & 3u, mf = w.y >> 26 & 31u;
    if (mm == 1u) c = brighter(c, mf);
    else if (mm == 2u) c = darker(c, mf);
    uvec3 rgb = uvec3(c & 63u, c >> 6 & 63u, c >> 12 & 63u);
    rgb = rgb << 2 | rgb >> 4;
    o_col = vec4(vec3(rgb) / 255.0 * u_dim, 1.0);
}
)";

// The 2D words of both screens, upper first.
void gather_words() {
    bool atop = gpu2d_top_is_a();
    for (int s = 0; s < 2; ++s) {
        int e = (s == 0) == atop ? 0 : 1;
        std::memcpy(&words[(size_t)s * 192 * 256 * 2], &g_2d.px[e][0][0][0], 192 * 256 * 8);
    }
}

// The layouts, in DS pixels: the whole, then each screen's place.
const struct { int w, h; int r[2][4]; } kLay[NLAY] = {
    {256, 384, {{0, 0, 256, 192}, {0, 192, 256, 192}}}, {512, 192, {{0, 0, 256, 192}, {256, 0, 256, 192}}},
    {768, 384, {{0, 0, 512, 384}, {512, 192, 256, 192}}}, {768, 384, {{512, 0, 256, 192}, {0, 0, 512, 384}}}};

// The rectangles of the window the screens fill.
void view_rects(int ww, int wh, float r[2][4]) {
#ifdef MOVIL
    if (tactil_vista(ww, wh, r)) return;
#endif
    const auto& L = kLay[g_aj.layout];
    float s = std::min(ww / (float)L.w, wh / (float)L.h);
    if (g_aj.integer && s > 1) s = std::floor(s);
    const float x = std::floor((ww - L.w * s) / 2), y = std::floor((wh - L.h * s) / 2);
    for (int i = 0; i < 2; ++i) { r[i][0] = x + L.r[i][0] * s; r[i][1] = y + L.r[i][1] * s; r[i][2] = L.r[i][2] * s; r[i][3] = L.r[i][3] * s; }
}

bool pad_on(int c) {
    if (!pad || c < 0) return false;
    if (c < 100) return SDL_GetGamepadButton(pad, (SDL_GamepadButton)c);
    const int v = SDL_GetGamepadAxis(pad, (SDL_GamepadAxis)((c - 100) / 2));
    return c & 1 ? v < -14000 : v > 14000;
}
bool keys_on() { return !ui_command_key(); }                       // (con Cmd, o Control, son órdenes del menú)
bool act_on(int a) {
    const bool* k = SDL_GetKeyboardState(nullptr);
    return (keys_on() && ((g_aj.key[a][0] && k[g_aj.key[a][0]]) || (g_aj.key[a][1] && k[g_aj.key[a][1]]))) || (ui_active() && pad_on(g_aj.pad[a]));
}

void read_input() {
    uint32_t keys = 0;
    for (int i = 0; i < ACT_DS; ++i) if (act_on(i)) keys |= 1u << i;
    if (pad && ui_active()) {
        const int ax = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX), ay = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY);
        if (ax > 14000) keys |= 1u << 4;
        if (ax < -14000) keys |= 1u << 5;
        if (ay < -14000) keys |= 1u << 6;
        if (ay > 14000) keys |= 1u << 7;
    }
#ifdef MOVIL
    bool fast = false, touch = false;
    int tx = 0, ty = 0;
    tactil(keys, fast, touch, tx, ty);
#endif
    // (a pad cannot press two opposite ways; a keyboard can, and the DS's games do not expect it)
    if ((keys & 0x30) == 0x30) keys &= ~0x30u;
    if ((keys & 0xC0) == 0xC0) keys &= ~0xC0u;
#ifdef MOVIL
    mmio_set_keys((uint16_t)(~keys & 0x3FF), (uint16_t)(0x7F & ~((keys >> 10) & 3) & ~(touch ? 0x40 : 0)));
    spi_set_pen(touch, tx, ty);
    return;
#endif
    float mx, my;
    const bool held = SDL_GetMouseFocus() == win && (SDL_GetMouseState(&mx, &my) & SDL_BUTTON_LMASK);
    static bool pen;                            // down since a click on the lower screen: then held to its borders
    static int dx, dy;
    if (held) {
        int ww, wh, lw, lh;
        SDL_GetWindowSizeInPixels(win, &ww, &wh);
        SDL_GetWindowSize(win, &lw, &lh);
        float r[2][4];
        view_rects(ww, wh, r);
        const int x = (int)std::floor((mx * ww / std::max(lw, 1) - r[1][0]) / r[1][2] * 256);
        const int y = (int)std::floor((my * wh / std::max(lh, 1) - r[1][1]) / r[1][3] * 192);
        if (!pen && x >= 0 && x < 256 && y >= 0 && y < 192) pen = true;
        dx = std::clamp(x, 0, 255); dy = std::clamp(y, 0, 191);
    } else pen = false;
    mmio_set_keys((uint16_t)(~keys & 0x3FF), (uint16_t)(0x7F & ~((keys >> 10) & 3) & ~(pen ? 0x40 : 0)));
    spi_set_pen(pen, pen ? dx : 0, pen ? dy : 0);
}

#ifdef _WIN32
const int kBar = 64;                            // (the title bar and the menus)
#else
const int kBar = 32;                            // (the title bar)
#endif
SDL_Rect usable() {
    SDL_Rect u{0, 0, 1280, 720};
    SDL_GetDisplayUsableBounds(win ? SDL_GetDisplayForWindow(win) : SDL_GetPrimaryDisplay(), &u);
    u.h -= kBar;
    return u;
}
void fit(float s) {                             // the window at s times the layout's size, no larger than the display
    const auto& L = kLay[g_aj.layout];
    const SDL_Rect u = usable();
    s = std::min({s, u.w / (float)L.w, u.h / (float)L.h});
    SDL_SetWindowSize(win, (int)(L.w * s), (int)(L.h * s));
    SDL_SetWindowPosition(win, u.x + (u.w - (int)(L.w * s)) / 2, u.y + kBar + (u.h - (int)(L.h * s)) / 2);
}
std::string shot_path() {
    const std::string d = ui_shots_dir();
    std::error_code e;
    std::filesystem::create_directories(d, e);
    char t[64];
    const time_t now = std::time(nullptr);
    std::strftime(t, sizeof t, "/%Y-%m-%d %H.%M.%S", std::localtime(&now));
    std::string p = d + t + ".png";
    for (int i = 2; std::filesystem::exists(p); ++i) p = d + t + " (" + std::to_string(i) + ").png";
    return p;
}
void title() {
    static int was = -1;
    const int now = app_waiting() ? 1 : g_app.fastlock ? 2 : g_aj.mute ? 3 : 0;
    if (now == was) return;
    was = now;
    static const char* const t[] = {"Bisagra", "Bisagra — En pausa", "Bisagra — Avance rápido", "Bisagra — Sin sonido"};
    SDL_SetWindowTitle(win, t[now]);
}
void command(int a) {
    if (a == ACT_FASTLOCK) g_app.fastlock = !g_app.fastlock;
    if (a == ACT_PAUSE) g_app.paused = !g_app.paused;
    if (a == ACT_FULL) display_toggle_full();
    if (a == ACT_SHOT) g_app.shot = true;
    if (a == ACT_MUTE) { g_aj.mute = !g_aj.mute; ajustes_save(); }
}

}  // namespace

GLuint gl_program(const char* vs, const char* fs) {
    auto compile = [](GLenum type, const char* src) -> GLuint {
        GLuint sh = glCreateShader(type);
#ifdef MOVIL
        const std::string es = es_shader(src);
        src = es.c_str();
#endif
        glShaderSource(sh, 1, &src, nullptr);
        glCompileShader(sh);
        GLint ok = 0;
        glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[4096];
            glGetShaderInfoLog(sh, sizeof log, nullptr, log);
            nds_note("display: a shader does not compile:\n%s", log);
            glDeleteShader(sh);
            return 0;
        }
        return sh;
    };
    GLuint v = compile(GL_VERTEX_SHADER, vs), f = compile(GL_FRAGMENT_SHADER, fs);
    if (!v || !f) return 0;
    GLuint p = glCreateProgram();
    glAttachShader(p, v);
    glAttachShader(p, f);
    glLinkProgram(p);
    glDeleteShader(v);
    glDeleteShader(f);
    GLint ok = 0;
    // (GLSL 4.10 has no layout(binding): the samplers' units, by name)
    struct { const char* n; int u; } units[] = {{"u_words", 0}, {"u_3d", 1}, {"u_tex", 0}, {"u_pal", 1}, {"u_col", 0}, {"u_attr", 1}, {"u_depth", 2}};
    for (auto& k : units) { GLint l = glGetUniformLocation(p, k.n); if (l >= 0) glProgramUniform1i(p, l, k.u); }
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[4096];
        glGetProgramInfoLog(p, sizeof log, nullptr, log);
        nds_note("display: a program does not link: %s", log);
        return 0;
    }
    return p;
}

// What is made in the OpenGL context (on Android it can be lost, and is then made again).
static bool graphics() {
#ifdef MOVIL
    g_es_prog = 0;
    g_tex_target.clear();
    t_win = t_one = GlTarget();
#endif
    if (!render_init()) return false;
    comp_prog = gl_program(kCompVS, kCompFS);
    if (!comp_prog) return false;
    loc_view = glGetUniformLocation(comp_prog, "u_view");
    loc_h = glGetUniformLocation(comp_prog, "u_h");
    loc_dim = glGetUniformLocation(comp_prog, "u_dim");
    loc_atop = glGetUniformLocation(comp_prog, "u_atop");
    glCreateTextures(GL_TEXTURE_2D, 1, &words_tex);
    glTextureStorage2D(words_tex, 1, GL_RG32UI, 256, 384);
    // an integer texture is complete only with nearest filters (the default ones
    // leave it incomplete, and Mesa then reads it as 0: a black window)
    glTextureParameteri(words_tex, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTextureParameteri(words_tex, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glCreateVertexArrays(1, &empty_vao);
    render_target(t_one, 1);
    return true;
}

bool display_open(bool vis) {
    visible = vis;
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) { nds_note("display: SDL: %s", SDL_GetError()); return false; }
#ifdef MOVIL
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
#else
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
#endif
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");     // (the settings window hears the pad too)
    std::string title = "Bisagra";
#ifdef MOVIL
    while (fuera && !SDL_HasEvent(SDL_EVENT_QUIT)) { SDL_PumpEvents(); SDL_Delay(50); }     // (SDL, si espera ella, no se entera de que la app ha vuelto)
    uint64_t fl = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_FULLSCREEN;
    if (SDL_getenv("BISAGRA_BASTO")) fl &= ~SDL_WINDOW_HIGH_PIXEL_DENSITY;      // (pruebas: el simulador de iPad dibuja sin gráfica)
    win = SDL_CreateWindow(title.c_str(), 384, 576, fl);
#else
    win = SDL_CreateWindow(title.c_str(), 384, 576,
                           SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | (vis ? 0 : SDL_WINDOW_HIDDEN));
#endif
    if (!win) { nds_note("display: no window: %s", SDL_GetError()); return false; }
#ifdef MOVIL
    if (vis) ui_init(win);
    else
#endif
    if (vis) {
        const SDL_Rect u = usable();
        if (g_aj.win_w >= 200 && g_aj.win_h >= 150 && g_aj.win_w <= u.w && g_aj.win_h <= u.h) {
            SDL_SetWindowSize(win, g_aj.win_w, g_aj.win_h);
            SDL_SetWindowPosition(win, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
        } else fit(100);
        SDL_SetWindowMinimumSize(win, 256, 192);
        ui_init(win);
    }
    ctx = SDL_GL_CreateContext(win);
    if (!ctx) { nds_note("display: no OpenGL 4.1 context: %s", SDL_GetError()); return false; }
#ifdef _WIN32
    if (!gl_carga()) return false;
#endif
    if (!graphics()) return false;
    if (vis) {
        float hz = 0;
        if (const SDL_DisplayMode* dm = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(win))) hz = dm->refresh_rate;
        vsync = hz >= 50.0f && SDL_GL_SetSwapInterval(1);
        if (!vsync) SDL_GL_SetSwapInterval(0);
        refresh_ns = hz > 0 ? 1e9 / hz : kFrameNs;
        nds_note("display: %s, %.2f Hz, %s", (const char*)glGetString(GL_RENDERER), hz,
                 vsync ? "with the vertical sync" : "paced by the clock");
#ifdef MOVIL
        nds_note("display: %s", (const char*)glGetString(GL_VERSION));
#endif
        next_ns = SDL_GetTicksNS();
#ifndef MOVIL
        if (g_aj.full) display_toggle_full();
#endif
    }
    return true;
}
#ifdef MOVIL
static bool touch_fast() { uint32_t k = 0; bool f = false, p; int x, y; tactil(k, f, p, x, y); return f; }
bool display_fast() { return visible && !app_waiting() && (g_app.fastlock || touch_fast() || act_on(ACT_FAST)); }
#else
bool display_fast() { return visible && !app_waiting() && (g_app.fastlock || act_on(ACT_FAST)); }
#endif

#ifdef MOVIL
void display_toggle_full() {}
void display_layout_changed() {}
void display_zoom(int) {}
#else
void display_toggle_full() {
    ui_fullscreen(!(SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN));
    SDL_SetWindowFullscreen(win, !(SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN));
}
void display_zoom(int n) {
    if (SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN) return;
    fit((float)n);
}
void display_layout_changed() {
    if (SDL_GetWindowFlags(win) & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MAXIMIZED)) return;
    fit(100);
}
#endif

void display_hide() { if (win) SDL_HideWindow(win); }

static GLuint last_pic;
#ifdef MOVIL
void ui_fondo(bool on);
void ui_captura(const std::string& p);
void tareas();
#endif
#ifdef __ANDROID__
// Al salir de delante, SDL suelta la ventana. El contexto sigue valiendo sin ella: los fotogramas de app_guarda() dibujan ahí.
static bool sin_ventana(bool on) { return eglMakeCurrent(SDL_EGL_GetCurrentDisplay(), EGL_NO_SURFACE, EGL_NO_SURFACE, on ? (EGLContext)ctx : EGL_NO_CONTEXT); }
static bool cambia_fondo() {
    static bool rehace;
    if (g_fondo == fuera) return true;
    g_fondo = fuera;
    if (g_fondo) {
        rehace = !sin_ventana(true);
        if (rehace) nds_note("display: no context without a window (%x)", eglGetError());
        ui_fondo(true);
        sin_ventana(false);
        return true;
    }
    if (rehace && !graphics()) return false;
    rehace = false;
    ui_fondo(false);
    next_ns = SDL_GetTicksNS();
    return true;
}
#elif defined(MOVIL)
// El iPad no quita el contexto ni la ventana: basta con no dibujar.
static bool cambia_fondo() {
    if (g_fondo == fuera) {
        if (g_fondo && !ui_trade_open()) rato(false);       // (lo que quedaba por hacer ya está; un intercambio sigue mientras dejen)
        return true;
    }
    g_fondo = fuera;
    ui_fondo(g_fondo);
    if (!g_fondo) { rato(false); next_ns = SDL_GetTicksNS(); }
    return true;
}
#endif
// The host's events; false: the app is to close.
static bool events() {
    SDL_Event ev;
    static bool axis_free = true;
    while (SDL_PollEvent(&ev)) {
        switch (ev.type) {
        case SDL_EVENT_QUIT:
#ifndef MOVIL
            g_aj.full = (SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN) != 0;
#endif
            ajustes_save();
            return false;
#ifdef MOVIL
        case SDL_EVENT_RENDER_DEVICE_RESET:
            nds_note("display: the OpenGL context was lost: made again");
            last_pic = 0;
            if (!graphics()) return false;
            break;
#endif
        case SDL_EVENT_WINDOW_RESIZED:
            if (!(SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN)) { g_aj.win_w = ev.window.data1; g_aj.win_h = ev.window.data2; }
            break;
        case SDL_EVENT_GAMEPAD_ADDED:
            if (!pad) pad = SDL_OpenGamepad(ev.gdevice.which);
            nds_note("display: gamepad «%s»", SDL_GetGamepadNameForID(ev.gdevice.which));
            ui_refresh();
            break;
        case SDL_EVENT_GAMEPAD_REMOVED:
            if (pad && SDL_GetGamepadID(pad) == ev.gdevice.which) {
                SDL_CloseGamepad(pad);
                pad = nullptr;
                int n = 0;
                SDL_JoystickID* ids = SDL_GetGamepads(&n);
                if (n > 0) pad = SDL_OpenGamepad(ids[0]);
                SDL_free(ids);
            }
            ui_refresh();
            break;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
            if (ui_capturing_pad()) ui_pad_event(ev.gbutton.button);
            else if (ui_active() && !ui_window_open())
                for (int a = ACT_FASTLOCK; a < NACT; ++a) if (g_aj.pad[a] == ev.gbutton.button) command(a);
            break;
        case SDL_EVENT_GAMEPAD_AXIS_MOTION: {
            const int v = ev.gaxis.value, code = 100 + ev.gaxis.axis * 2 + (v < 0);
            if (std::abs(v) < 8000) axis_free = true;
            else if (std::abs(v) > 20000 && axis_free) {
                axis_free = false;
                if (ui_capturing_pad()) ui_pad_event(code);
                else if (ui_active() && !ui_window_open())
                    for (int a = ACT_FASTLOCK; a < NACT; ++a) if (g_aj.pad[a] == code) command(a);
            }
            break;
        }
        case SDL_EVENT_KEY_DOWN:
            if (ev.key.repeat || ui_command_key() || ui_window_open()) break;
            if (ev.key.scancode == SDL_SCANCODE_ESCAPE && (SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN)) { display_toggle_full(); break; }
            for (int a = ACT_FASTLOCK; a < NACT; ++a)
                if (g_aj.key[a][0] == ev.key.scancode || g_aj.key[a][1] == ev.key.scancode) command(a);
            break;
        }
    }
#ifdef MOVIL
    tareas();
    if (!cambia_fondo()) return false;
#endif
    title();
    return true;
}

// The window's framebuffer: on iOS it is not 0.
static GLuint marco() {
#if defined(MOVIL) && defined(__APPLE__)
    return (GLuint)SDL_GetNumberProperty(SDL_GetWindowProperties(win), SDL_PROP_WINDOW_UIKIT_OPENGL_FRAMEBUFFER_NUMBER, 0);
#else
    return 0;
#endif
}
// The picture on the window, as it is now.
static void present() {
#ifdef MOVIL
    if (g_fondo) return;
#endif
    int ww, wh;
    SDL_GetWindowSizeInPixels(win, &ww, &wh);
    float r[2][4];
    view_rects(ww, wh, r);
    glBindFramebuffer(GL_FRAMEBUFFER, marco());
    glViewport(0, 0, ww, wh);
    glUseProgram(comp_prog);
    glUniform4fv(loc_view, 2, &r[0][0]);
    glUniform1f(loc_h, (float)wh);
    glUniform1f(loc_dim, app_waiting() && capture.empty() ? 0.45f : 1.0f);
    glProgramUniform1i(comp_prog, loc_atop, gpu2d_top_is_a() ? 1 : 0);
    glBindTextureUnit(0, words_tex);
    glBindTextureUnit(1, last_pic);
    glBindVertexArray(empty_vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    if (!capture.empty()) {                     // only the screens, without the bars around them
        const int x0 = std::max(0, (int)std::min(r[0][0], r[1][0])), y0 = std::max(0, (int)std::min(r[0][1], r[1][1]));
        const int x1 = std::min(ww, (int)std::max(r[0][0] + r[0][2], r[1][0] + r[1][2])), y1 = std::min(wh, (int)std::max(r[0][1] + r[0][3], r[1][1] + r[1][3]));
        const int w = x1 - x0, h = y1 - y0;
        std::vector<uint8_t> rgb((size_t)w * h * 3), flip(rgb.size());
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
#if defined(MOVIL) && defined(__APPLE__)
        std::vector<uint8_t> rgba((size_t)w * h * 4);       // (ES only promises this format)
        glReadPixels(x0, wh - y1, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
        for (size_t i = 0; i < (size_t)w * h; ++i) std::memcpy(&rgb[i * 3], &rgba[i * 4], 3);
#else
        glReadPixels(x0, wh - y1, w, h, GL_RGB, GL_UNSIGNED_BYTE, rgb.data());
#endif
        for (int y = 0; y < h; ++y) std::memcpy(&flip[(size_t)y * w * 3], &rgb[(size_t)(h - 1 - y) * w * 3], (size_t)w * 3);
        write_png(capture, w, h, flip.data());
#ifdef MOVIL
        ui_captura(capture);
#endif
        capture.clear();
    }
    SDL_GL_SwapWindow(win);
}

// While paused: the events, and the same picture again. False once the window is closed.
bool display_idle() {
    if (!events()) return false;
    if (g_app.shot) { g_app.shot = false; capture = shot_path(); }
    present();
#ifdef MOVIL
    if (g_fondo) SDL_Delay(100);
#endif
    SDL_Delay(12);
    next_ns = SDL_GetTicksNS();
    return true;
}

bool display_frame() {
    if (!events()) return false;
#ifdef MOVIL
    if (g_fondo) return true;
#endif
    if (g_cfg.input.empty()) read_input();     // a script drives the input instead
    if (g_app.shot) { g_app.shot = false; capture = shot_path(); }

    const bool fast = display_fast();
    static int skip;
    const int show = g_aj.fast ? g_aj.fast : 8;
    if (fast && ++skip % show) {                // one picture in so many shown
        if (g_aj.fast) {
            next_ns += (uint64_t)(kFrameNs / g_aj.fast);
            const uint64_t now = SDL_GetTicksNS();
            if (now > next_ns + 50000000ull) next_ns = now;
            else if (next_ns > now) SDL_DelayPrecise(next_ns - now);
        }
        return true;
    }
    int ww, wh;
    SDL_GetWindowSizeInPixels(win, &ww, &wh);
    float r[2][4];
    view_rects(ww, wh, r);
    int scale = g_aj.scale3d > 0 ? g_aj.scale3d : std::max(1, (int)std::lround(std::max(r[0][3], r[1][3]) / 192.0f));
    render_target(t_win, scale);
    last_pic = render_draw(gx_job(), t_win);
    gather_words();
    glTextureSubImage2D(words_tex, 0, 0, 0, 256, 384, GL_RG_INTEGER, GL_UNSIGNED_INT, words.data());
    if (fast) {
        SDL_GL_SetSwapInterval(0);
        present();
        SDL_GL_SetSwapInterval(vsync ? 1 : 0);
        if (g_aj.fast) {
            next_ns += (uint64_t)(kFrameNs / g_aj.fast);
            const uint64_t now = SDL_GetTicksNS();
            if (now > next_ns + 50000000ull) next_ns = now;
            else if (next_ns > now) SDL_DelayPrecise(next_ns - now);
        } else next_ns = SDL_GetTicksNS();
        return true;
    }
    present();
    // the next DS frame is due at next_ns: with the vertical sync, the same
    // picture again at each of the display's refreshes until then (a display
    // at 120 Hz shows each frame twice); without it, a wait
    next_ns += (uint64_t)kFrameNs;
    for (;;) {
        uint64_t now = SDL_GetTicksNS();
        if (now > next_ns + 100000000ull) { next_ns = now; break; }   // far behind: do not run to catch up
        if (!vsync) { if (next_ns > now) SDL_DelayPrecise(next_ns - now); break; }
        if (now + (uint64_t)(refresh_ns / 2) >= next_ns) break;
        present();
    }
    return true;
}

void display_read3d_soon() {}

bool display_read3d(uint32_t* out) {
    if (!win) return false;
#if defined(MOVIL) && defined(__APPLE__)
    if (g_fondo) return false;                  // (the few frames that end a save, out of sight)
#endif
    GLuint pic = render_draw(gx_job(), t_one);
    std::vector<uint8_t> px3d(256 * 192 * 4);
    glGetTextureImage(pic, 0, GL_RGBA, GL_UNSIGNED_BYTE, (GLsizei)px3d.size(), px3d.data());
    auto u6 = [](uint8_t v) { return (uint32_t)((v * 63 + 127) / 255); };
    for (int y = 0; y < 192; ++y)
        for (int x = 0; x < 256; ++x) {
            const uint8_t* q = &px3d[((size_t)(191 - y) * 256 + x) * 4];
            out[y * 256 + x] = u6(q[0]) | u6(q[1]) << 6 | u6(q[2]) << 12 | (uint32_t)((q[3] * 31 + 127) / 255) << 18;
        }
    return true;
}

void display_shot(const std::string& path) {
    GLuint pic = render_draw(gx_job(), t_one);
    std::vector<uint8_t> px3d(256 * 192 * 4);
    glGetTextureImage(pic, 0, GL_RGBA, GL_UNSIGNED_BYTE, (GLsizei)px3d.size(), px3d.data());
    std::vector<uint8_t> rgb(256 * 384 * 3);
    bool a_top = gpu2d_top_is_a();
    for (int s = 0; s < 2; ++s) {
        int e = (s == 0) == a_top ? 0 : 1;
        for (int y = 0; y < 192; ++y)
            for (int x = 0; x < 256; ++x) {
                uint32_t p3 = 0;
                if (e == 0) {
                    const uint8_t* q = &px3d[((size_t)(191 - y) * 256 + x) * 4];
                    auto u6 = [](uint8_t v) { return (uint32_t)((v * 63 + 127) / 255); };
                    p3 = u6(q[0]) | u6(q[1]) << 6 | u6(q[2]) << 12 | (uint32_t)((q[3] * 31 + 127) / 255) << 18;
                }
                uint32_t c = gpu2d_compose(g_2d.px[e][y][x], p3);
                uint8_t* p = &rgb[((size_t)(s * 192 + y) * 256 + x) * 3];
                p[0] = (uint8_t)(c >> 16); p[1] = (uint8_t)(c >> 8); p[2] = (uint8_t)c;
            }
    }
    write_png(path, 256, 384, rgb.data());
}
