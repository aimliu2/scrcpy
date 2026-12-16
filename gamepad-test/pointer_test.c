// Moves a pointer over a fake game screen with the PS4 touchpad.
#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>
#include "ds4.h"

#define W 1280
#define H 720
#define TARGETS 6
#define PRESS_SLOP 30 // pad units ignored after a press, so a tap doesn't slip
#define TRAIL 512

static SDL_Mutex *mutex;
static struct {
    struct ds4_state pad;
    char status[64];
    bool connected;
    float x, y, speed;
    bool touching, pressed, dragging;
    int last_x, last_y, press_x, press_y;
    uint8_t touch_id;
    SDL_FPoint trail[TRAIL];
    int trail_len;
    bool hit[TARGETS];
    unsigned taps, hits, drags, reports, reconnects;
    Uint64 last_report, max_gap;
} g = {.x = W / 2.f, .y = H / 2.f, .speed = 1.f, .status = "Starting"};

// Different sizes, like menu and action buttons
static const SDL_FRect targets[TARGETS] = {
    {60, 130, 120, 120}, {1120, 130, 80, 80}, {600, 180, 40, 40},
    {240, 540, 60, 60}, {1060, 520, 120, 120}, {760, 440, 24, 24},
};

static void on_state(const struct ds4_state *s, void *ud) {
    (void) ud;
    SDL_LockMutex(mutex);
    Uint64 now = SDL_GetTicks();
    if (g.last_report) g.max_gap = SDL_max(g.max_gap, now - g.last_report);
    g.last_report = now;
    ++g.reports;

    uint32_t changed = s->buttons ^ g.pad.buttons;
    const struct ds4_touch *t = &s->touch[0];
    bool same_finger = t->down && g.touching && t->id == g.touch_id;

    if (changed & DS4_PAD) {
        g.pressed = s->buttons & DS4_PAD;
        if (g.pressed) {
            g.dragging = false;
            g.press_x = t->x;
            g.press_y = t->y;
            g.trail_len = 0;
            ++g.taps;
            SDL_FPoint p = {g.x, g.y};
            for (int i = 0; i < TARGETS; ++i)
                if (SDL_PointInRectFloat(&p, &targets[i])) { g.hit[i] = !g.hit[i]; ++g.hits; }
        } else if (g.dragging) {
            ++g.drags;
        }
    }
    if (g.pressed && !g.dragging && same_finger
            && SDL_abs(t->x - g.press_x) + SDL_abs(t->y - g.press_y) > PRESS_SLOP) {
        g.dragging = true;
        g.last_x = t->x; // start from here, without a jump
        g.last_y = t->y;
    }
    // Relative movement: landing a finger never moves the pointer
    if (same_finger && (!g.pressed || g.dragging)) {
        g.x = SDL_clamp(g.x + (t->x - g.last_x) * g.speed * W / 1920.f, 0, W - 1);
        g.y = SDL_clamp(g.y + (t->y - g.last_y) * g.speed * W / 1920.f, 0, H - 1);
        if (g.dragging && g.trail_len < TRAIL)
            g.trail[g.trail_len++] = (SDL_FPoint) {g.x, g.y};
    }
    g.touching = t->down;
    g.touch_id = t->id;
    g.last_x = t->x;
    g.last_y = t->y;

    if (s->dpad != g.pad.dpad) {
        if (s->dpad == 0) g.speed = SDL_min(g.speed + 0.1f, 4.f);
        if (s->dpad == 4) g.speed = SDL_max(g.speed - 0.1f, 0.2f);
    }
    g.pad = *s;
    SDL_UnlockMutex(mutex);
}

static void on_status(const char *status, bool connected, void *ud) {
    (void) ud;
    SDL_LockMutex(mutex);
    if (strcmp(status, g.status)) printf("%s\n", status);
    SDL_strlcpy(g.status, status, sizeof(g.status));
    if (connected && g.reports) ++g.reconnects;
    g.connected = connected;
    if (!connected) { // release everything, so nothing stays held
        memset(&g.pad, 0, sizeof(g.pad));
        g.pad.lx = g.pad.ly = g.pad.rx = g.pad.ry = 128;
        g.pad.dpad = 8;
        g.touching = g.pressed = g.dragging = false;
        g.last_report = 0;
    }
    SDL_UnlockMutex(mutex);
}

static void draw(SDL_Renderer *r, float rate) {
    SDL_SetRenderDrawColor(r, 24, 28, 38, 255);
    SDL_RenderClear(r);
    for (int i = 0; i < TARGETS; ++i) {
        if (g.hit[i]) SDL_SetRenderDrawColor(r, 60, 190, 110, 255);
        else SDL_SetRenderDrawColor(r, 70, 90, 140, 255);
        SDL_RenderFillRect(r, &targets[i]);
    }
    SDL_SetRenderDrawColor(r, 255, 190, 60, 255);
    if (g.trail_len > 1) SDL_RenderLines(r, g.trail, g.trail_len);

    // Sticks
    const uint8_t sticks[2][2] = {{g.pad.lx, g.pad.ly}, {g.pad.rx, g.pad.ry}};
    for (int i = 0; i < 2; ++i) {
        SDL_FRect box = {W - 190 + i * 90, H - 90, 70, 70};
        SDL_SetRenderDrawColor(r, 110, 120, 140, 255);
        SDL_RenderRect(r, &box);
        SDL_FRect dot = {box.x + sticks[i][0] / 255.f * 70 - 4,
                         box.y + sticks[i][1] / 255.f * 70 - 4, 8, 8};
        SDL_RenderFillRect(r, &dot);
    }

    // Pointer
    if (g.pressed) SDL_SetRenderDrawColor(r, 255, 120, 60, 255);
    else SDL_SetRenderDrawColor(r, 255, 255, 255, 255);
    SDL_FRect h = {g.x - 14, g.y - 1.5f, 28, 3}, v = {g.x - 1.5f, g.y - 14, 3, 28};
    SDL_RenderFillRect(r, &h);
    SDL_RenderFillRect(r, &v);

    static const struct { uint32_t bit; const char *name; } names[] = {
        {DS4_CROSS, "Cross"}, {DS4_CIRCLE, "Circle"}, {DS4_SQUARE, "Square"},
        {DS4_TRIANGLE, "Triangle"}, {DS4_L1, "L1"}, {DS4_R1, "R1"}, {DS4_L2, "L2"},
        {DS4_R2, "R2"}, {DS4_SHARE, "Share"}, {DS4_OPTIONS, "Options"}, {DS4_L3, "L3"},
        {DS4_R3, "R3"}, {DS4_PS, "PS"}, {DS4_PAD, "Pad"},
    };
    char held[160] = "";
    for (size_t i = 0; i < SDL_arraysize(names); ++i)
        if (g.pad.buttons & names[i].bit) {
            SDL_strlcat(held, names[i].name, sizeof(held));
            SDL_strlcat(held, " ", sizeof(held));
        }
    bool stalled = g.connected && SDL_GetTicks() - g.last_report > 2000;
    SDL_SetRenderDrawColor(r, 230, 230, 230, 255);
    SDL_SetRenderScale(r, 2, 2);
    SDL_RenderDebugTextFormat(r, 8, 8, "%s", stalled ? "FROZEN: no data for 2s" : g.status);
    SDL_RenderDebugTextFormat(r, 8, 20, "speed %.1f  taps %u  hits %u  drags %u  %.0f updates/s",
                              g.speed, g.taps, g.hits, g.drags, rate);
    SDL_RenderDebugTextFormat(r, 8, 32, "held: %s", held);
    SDL_RenderDebugText(r, 8, H / 2 - 16, "slide=move press=tap D-pad up/down=speed C=center Esc=quit");
    SDL_SetRenderScale(r, 1, 1);
}

// Feeds made-up reports through the decoder and pointer logic; saves a picture
static int selftest(SDL_Renderer *r, const char *path) {
    int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL: %s\n", #c); ++fails; } } while (0)
    uint8_t d[78] = {0x11, 0xc0, 0, 128, 128, 128, 128, 8};
    struct ds4_state s;
#define SEND(on, fid, px, py, click) do { \
        d[37] = (fid) | ((on) ? 0 : 0x80); d[38] = (px) & 0xff; \
        d[39] = (px) >> 8 | ((py) & 0xf) << 4; d[40] = (py) >> 4; d[41] = 0x80; \
        d[9] = (click) ? 2 : 0; CHECK(ds4_decode(d, sizeof(d), &s)); on_state(&s, NULL); } while (0)
    SEND(1, 1, 1669, 506, 0);
    CHECK(s.touch[0].x == 1669 && s.touch[0].y == 506 && !s.touch[1].down);
    CHECK(g.x == W / 2.f && g.y == H / 2.f); // landing doesn't move it
    SEND(1, 1, 1579, 506, 0);
    CHECK(SDL_fabsf(g.x - (W / 2.f - 60)) < 0.01f);
    SEND(0, 1, 1579, 506, 0);
    SEND(1, 2, 100, 100, 0); // new finger elsewhere: no jump
    CHECK(SDL_fabsf(g.x - (W / 2.f - 60)) < 0.01f);
    SEND(1, 2, 100, 100, 1);
    SEND(1, 2, 110, 105, 1); // small slip while pressing is ignored
    CHECK(SDL_fabsf(g.x - (W / 2.f - 60)) < 0.01f && !g.dragging && g.taps == 1);
    SEND(1, 2, 200, 100, 1);
    SEND(1, 2, 260, 160, 1);
    CHECK(g.dragging && SDL_fabsf(g.x - (W / 2.f - 20)) < 0.01f);
    SEND(1, 2, 260, 160, 0);
    CHECK(!g.pressed && g.drags == 1);
    for (int i = 0; i < 10; ++i) { SEND(1, 2, 0, 0, 0); SEND(1, 2, 1900, 900, 0); SEND(0, 2, 0, 0, 0); }
    CHECK(g.x == W - 1 && g.y == H - 1); // stays on screen
    d[7] = 0x28; d[8] = 0x01; SEND(1, 3, 5, 5, 0);
    CHECK(s.buttons == (DS4_CROSS | DS4_L1) && s.dpad == 8);
    on_status("Disconnected", false, NULL);
    CHECK(!g.pad.buttons && !g.pressed && g.pad.lx == 128);
    g.x = 700; g.y = 400; g.hit[2] = true;
    draw(r, 57);
    SDL_Surface *shot = SDL_RenderReadPixels(r, NULL);
    CHECK(shot && SDL_SaveBMP(shot, path));
    printf("selftest: %d failed\n", fails);
    return fails != 0;
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    SDL_Window *win;
    SDL_Renderer *r;
    // Video only: SDL's gamepad support must stay off
    if (!SDL_Init(SDL_INIT_VIDEO) || !(mutex = SDL_CreateMutex())
            || !SDL_CreateWindowAndRenderer("Pointer test", W, H, SDL_WINDOW_RESIZABLE, &win, &r)) {
        fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return 1;
    }
    SDL_SetRenderLogicalPresentation(r, W, H, SDL_LOGICAL_PRESENTATION_LETTERBOX);
    SDL_SetRenderVSync(r, 1);
    if (argc == 3 && !strcmp(argv[1], "--selftest")) return selftest(r, argv[2]);

    struct ds4_callbacks cbs = {.on_state = on_state, .on_status = on_status};
    if (!ds4_start(&cbs)) return 1;

    Uint64 start = SDL_GetTicks(), rate_at = start;
    unsigned rate_reports = 0;
    float rate = 0;
    for (bool run = true; run;) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT) run = false;
            if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_ESCAPE) run = false;
            if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_C) {
                SDL_LockMutex(mutex);
                g.x = W / 2.f;
                g.y = H / 2.f;
                SDL_UnlockMutex(mutex);
            }
        }
        SDL_LockMutex(mutex);
        Uint64 now = SDL_GetTicks();
        if (now - rate_at >= 1000) {
            rate = (g.reports - rate_reports) * 1000.f / (now - rate_at);
            rate_reports = g.reports;
            rate_at = now;
        }
        draw(r, rate);
        SDL_UnlockMutex(mutex);
        SDL_RenderPresent(r);
        SDL_Delay(1);
    }
    SDL_LockMutex(mutex);
    printf("\n--- SUMMARY ---\nran for:      %.0f s\nupdates:      %u\nlongest gap:  %u ms\n"
           "reconnects:   %u\ntaps:         %u (%u on a target)\ndrags:        %u\nspeed:        %.1f\n",
           (SDL_GetTicks() - start) / 1000.0, g.reports, (unsigned) g.max_gap, g.reconnects,
           g.taps, g.hits, g.drags, g.speed);
    return 0;
}
