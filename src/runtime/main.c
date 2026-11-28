/*
 * Gabriel Knight recomp - host.
 *
 * SIERRA.EXE's lifted code runs on pcrecomp's DOS/4GW host (runtime/dos32), which
 * answers DOS, DPMI, the BIOS, the VGA, the timer and the keyboard. This file
 * is the window around it (pcrecomp's presenter, runtime/present: F12 scaling,
 * F11 fullscreen, F9 color, F10 settings, the pad, gk1.ini), the frame dos32
 * composes, the keyboard and mouse into it, and the switches test runs use.
 *
 *   gk1 [--game DIR] [--headless] [--seconds S] [--shot S FILE]...
 *       [--keys "S:key,S:key,..."] [--log] [--mute] [--wav FILE]
 *       [--scale MODE] [--look natural|vivid] [--fullscreen] [--windowed] [--gdi] [--no-pad]
 *
 * Sound: the interpreter's own drivers, ADL.DRV (the AdLib's FM music) and
 * DACBLAST.DRV (the Sound Blaster's speech and effects), lifted with it, drive
 * pcrecomp's emulated card (sb.c) at DACBLAST's defaults, 220h, IRQ 5, DMA 1;
 * RESOURCE.CFG names them. --mute (or PCRECOMP_MUTE=1) opens no sound device,
 * and --wav FILE then writes the mix.
 *
 * --keys presses a key at S seconds of guest time: enter space esc up down
 * left right ctrl alt shift tab y n f1..f10, 1..9, a..z; key+S holds it S seconds.
 * click@X;Y clicks, rclick@X;Y right-clicks and move@X;Y moves the mouse, in
 * 320x200 screen pixels.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dos32.h"
#include "audio.h"
#include "sb.h"
#include "present/present.h"

extern const uint32_t recomp_image_base, recomp_image_size, recomp_image_stack, recomp_entry_va;
extern const uint8_t recomp_image[];
extern const dos32_module recomp_modules[];
extern const int recomp_module_count;

static dos32_config cfg;
static int headless;
static double seconds;
static volatile LONG exit_code;

/* ---- test runs ------------------------------------------------------------ */

typedef struct { double at; char what[MAX_PATH]; } due_t;
static due_t shots[16], keys[64];
static int nshots, nkeys, ishot, ikey, held_key, mouse_x, mouse_y;   /* held_key -1: the mouse button */
static double release_at;
static uint32_t frame[1280 * 1024];

static int key_code(const char* k) {
    static const struct { const char* n; int sc; } t[] = {
        {"enter",0x1C},{"space",0x39},{"esc",0x01},{"up",0xE048},{"down",0xE050},
        {"left",0xE04B},{"right",0xE04D},{"ctrl",0x1D},{"alt",0x38},{"shift",0x2A},
        {"tab",0x0F},{"y",0x15},{"n",0x31},{"f1",0x3B},{"f2",0x3C},{"f3",0x3D},{"f4",0x3E},
        {"f5",0x3F},{"f6",0x40},{"f7",0x41},{"f8",0x42},{"f9",0x43},{"f10",0x44}};
    for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++) if (!_stricmp(k, t[i].n)) return t[i].sc;
    if (k[0] == '0' && k[1] == 'x') return (int)strtol(k, NULL, 16);   /* a raw scancode */
    if (k[0] >= '1' && k[0] <= '9' && !k[1]) return 0x02 + (k[0] - '1');
    if (k[0] && !k[1]) {
        static const char row[] = "qwertyuiop\0\0\0\0asdfghjkl\0\0\0\0\0zxcvbnm";
        const char* p = memchr(row, k[0] | 0x20, sizeof row);
        if (p) return 0x10 + (int)(p - row);
    }
    return 0;
}

static void write_bmp(const char* path) {
    int w, h;
    if (!dos32_frame(frame, 1280, 1024, &w, &h)) { printf("[shot] no graphics mode yet (mode %02X)\n", dos32_video_mode()); return; }
    FILE* f = fopen(path, "wb");
    if (!f) return;
    uint32_t stride = ((uint32_t)w * 3 + 3) & ~3u, size = stride * h;
    BITMAPINFOHEADER bh = { sizeof bh, w, h, 1, 24, BI_RGB };
    BITMAPFILEHEADER fh = { 0x4D42, sizeof fh + sizeof bh + size, 0, 0, sizeof fh + sizeof bh };
    fwrite(&fh, sizeof fh, 1, f);
    fwrite(&bh, sizeof bh, 1, f);
    uint8_t* row = calloc(1, stride);
    for (int y = h - 1; y >= 0; y--) {
        for (int x = 0; x < w; x++) {
            uint32_t p = frame[y * w + x];
            row[x * 3] = (uint8_t)p; row[x * 3 + 1] = (uint8_t)(p >> 8); row[x * 3 + 2] = (uint8_t)(p >> 16);
        }
        fwrite(row, stride, 1, f);
    }
    free(row);
    fclose(f);
    printf("[shot] %dx%d mode %02X -> %s\n", w, h, dos32_video_mode(), path);
}

/* At every retrace: what is due. */
static LARGE_INTEGER qpf, qp0;
static double now_s(void) {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return (double)(t.QuadPart - qp0.QuadPart) / qpf.QuadPart;
}

static void on_retrace(void) {
    double t = now_s();
    while (ishot < nshots && t >= shots[ishot].at) write_bmp(shots[ishot++].what);
    if (held_key && t >= release_at) {
        if (held_key < 0) dos32_mouse(mouse_x, mouse_y, 0); else dos32_key(held_key, 0);
        held_key = 0;
    }
    while (!held_key && ikey < nkeys && t >= keys[ikey].at) {
        char* hold = strchr(keys[ikey].what, '+');   /* key+S: hold it S seconds */
        double dur = hold ? (*hold = 0, atof(hold + 1)) : 0.15;
        int mx, my;
        const char* w = keys[ikey].what;
        if (sscanf(w, "click@%d;%d", &mx, &my) == 2 || sscanf(w, "rclick@%d;%d", &mx, &my) == 2 ||
            sscanf(w, "move@%d;%d", &mx, &my) == 2) {
            int click = w[0] == 'c' ? 1 : w[0] == 'r' ? 2 : 0;   /* screen pixels of the 320x200 frame */
            printf("[keys] %.1fs %s\n", t, keys[ikey].what);
            ikey++;
            dos32_mouse(mx, my, click);
            if (click) { held_key = -1; release_at = t + dur; mouse_x = mx; mouse_y = my; }
            continue;
        }
        int sc = key_code(keys[ikey].what);
        printf("[keys] %.1fs %s\n", t, keys[ikey].what);
        ikey++;
        if (sc) { dos32_key(sc, 1); held_key = sc; release_at = t + dur; }
    }
    if (seconds > 0 && t >= seconds) { printf("[gk] %.0f s: done\n", seconds); dos32_quit = 1; }
}

static int parse_due(const char* s, due_t* d, int n, int max) {
    while (s && *s && n < max) {
        char* end;
        d[n].at = strtod(s, &end);
        if (*end != ':') break;
        s = end + 1;
        int k = 0;
        while (*s && *s != ',' && k < MAX_PATH - 1) d[n].what[k++] = *s++;
        d[n].what[k] = 0;
        n++;
        if (*s == ',') s++;
    }
    return n;
}

/* ---- the window: pcrecomp's presenter --------------------------------------- */

static uint32_t* shown;          /* dos32's screen through the palette, on the heap */
static int shown_w = 320, shown_h = 200;

static int gk_frame(present_frame* f) {
    int w, h;
    if (!shown && !(shown = calloc(1280 * 1024, 4))) return 0;
    if (dos32_frame(shown, 1280, 1024, &w, &h)) { shown_w = w; shown_h = h; }
    memset(f, 0, sizeof *f);
    f->px = shown; f->w = shown_w; f->h = shown_h; f->bpp = 32;
    f->aspect_w = 4; f->aspect_h = 3;   /* 320x200 on a 4:3 monitor: its pixels were tall */
    return 1;
}

/* The pad (pcrecomp's mapper, controller.ini beside the exe): the game is played
 * with the mouse, so the left stick is the pointer, A the left button (the
 * current verb) and B the right (the next verb). */
#define PAD_KEYS "; Gabriel Knight's Xbox controller (pcrecomp's mapper)\r\npointer = left_stick\r\na = MOUSE1\r\nb = MOUSE2\r\n"

static void gk_mute(int on) { audio_master(on ? 0 : 127); }

present_hooks present_title = {
    .name = "Gabriel Knight",
    .section = "display",
    .frame = gk_frame,
    .key = dos32_key,
    .mouse = dos32_mouse,
    .mute = gk_mute,
};

static DWORD WINAPI game_thread(LPVOID p) {
    (void)p;
    exit_code = dos32_run(&cfg);
    printf("[gk] SIERRA.EXE exited (%ld)\n", exit_code);
    if (!headless) present_close();
    return 0;
}

int main(int argc, char** argv) {
    const char* game = "game";
    const char* wav = NULL;
    int mute = getenv("PCRECOMP_MUTE") && atoi(getenv("PCRECOMP_MUTE"));
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);   /* the presenter's lines, in order, in a redirected log */
    present_load_settings();             /* gk1.ini; the options below override it */
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--headless")) headless = 1;
        else if (present_arg(argc, argv, &i)) {}   /* --scale, --fullscreen, --gdi... */
        else if (!strcmp(argv[i], "--log")) cfg.log = 1;
        else if (!strcmp(argv[i], "--mute")) mute = 1;
        else if (!strcmp(argv[i], "--wav") && i + 1 < argc) wav = argv[++i];
        else if (!strcmp(argv[i], "--game") && i + 1 < argc) game = argv[++i];
        else if (!strcmp(argv[i], "--seconds") && i + 1 < argc) seconds = atof(argv[++i]);
        else if (!strcmp(argv[i], "--shot") && i + 2 < argc && nshots < 16) {
            shots[nshots].at = atof(argv[++i]);
            GetFullPathNameA(argv[++i], MAX_PATH, shots[nshots++].what, NULL);
        } else if (!strcmp(argv[i], "--keys") && i + 1 < argc) nkeys = parse_due(argv[++i], keys, nkeys, 64);
        else {
            printf("usage: gk1 [--game DIR] [--headless] [--seconds S] [--shot S FILE] [--keys \"S:key,...\"] [--log] [--mute] [--wav FILE]\n"
                   "           [--scale MODE] [--look natural|vivid] [--fullscreen] [--windowed] [--gdi] [--no-pad]\n");
            return 1;
        }
    }
    static char root[MAX_PATH];
    GetFullPathNameA(game, MAX_PATH, root, NULL);
    cfg.root = root;
    cfg.cwd = "\\";
    cfg.progname = "C:\\SIERRA.EXE";
    cfg.args = "";
    cfg.image = recomp_image;
    cfg.image_base = recomp_image_base;
    cfg.image_size = recomp_image_size;
    cfg.entry = recomp_entry_va;
    cfg.stack = recomp_image_stack;
    cfg.modules = recomp_modules;
    cfg.module_count = recomp_module_count;
    QueryPerformanceFrequency(&qpf);
    QueryPerformanceCounter(&qp0);
    dos32_on_retrace = on_retrace;
    printf("Gabriel Knight recomp: %s as C:\\\n", root);

    audio_init(headless || mute);        /* a sound device unless headless or muted */
    audio_pump(wav);                     /* without one, the mix at the clock's pace (and --wav) */
    sb_init(0x220, 5, 1);                /* DACBLAST.DRV's card when BLASTER is not set */

    HANDLE t = CreateThread(NULL, 256u << 20, game_thread, NULL, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
    if (headless) { WaitForSingleObject(t, INFINITE); return (int)exit_code; }
    present_pad_keys(PAD_KEYS);
    present_run();                       /* until the window closes, or the game ends */
    dos32_quit = 1;
    WaitForSingleObject(t, 5000);
    return (int)exit_code;
}
