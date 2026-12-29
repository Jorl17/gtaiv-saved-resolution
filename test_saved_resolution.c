/* Runs the real code of GTAIV.exe that makes the list of resolutions, reads and writes SETTINGS.CFG and uses the position, with lists of
 * our own.   test_saved_resolution.exe <GTAIV.exe> */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <windows.h>
#define RESOLUTION_TEST
#include "saved_resolution.c"

#define AT(offset) ((void *)(0x400000u + (offset)))
#define MAKE_LIST ((void(__cdecl *)(int))AT(0x4C4530))
#define LOAD_SETTINGS ((char(__cdecl *)(void))AT(0x4B9610))
#define SAVE_SETTINGS ((void(__cdecl *)(void))AT(0x4BE930))
#define USE_POSITION ((void(__cdecl *)(int32_t *, int32_t *, int32_t *, uint8_t *))AT(GET_MODE))
#define NOW (*(int32_t *)AT(POSITION))
#define POSITION_IN_FILE 0x238

typedef struct { int width, height; } Size;
static const Size USUAL[] = {{640, 480}, {800, 600}, {1920, 1080}, {2560, 1440}, {3840, 2160}, {0, 0}};
static const Size LONGER[] = {{640, 480}, {800, 600}, {1600, 900}, {1920, 1080}, {2560, 1440}, {2954, 1662}, {3264, 1836}, {3840, 2160}, {0, 0}};
static const Size OTHER_MONITOR[] = {{640, 480}, {800, 600}, {1920, 1080}, {0, 0}};
static const int RATES[] = {60, 120, 240, 0}, SLOWER[] = {60, 120, 0};

static uint8_t g_space[0x1200000]; /* the test is at the address of the game, and this is where its code and data go */
static Mode g_modes[64], g_desktop;
static int g_mode_total, g_failed, g_offset;
static uint8_t g_file_data[0x1000]; /* SETTINGS.CFG */
static struct { int32_t width, height, rate; } g_shown;
static char g_user_folder[MAX_PATH], g_file[MAX_PATH];

static void check(int ok, const char *what) { printf("%s  %s\n", ok ? "ok    " : "FAILED", what); g_failed += !ok; }
static LONG CALLBACK on_fault(EXCEPTION_POINTERS *e) { printf("FAILED  fault at %08lX\n", e->ContextRecord->Eip); ExitProcess(3); }
static void jump(uint32_t offset, void *to) { uint8_t *at = AT(offset); at[0] = 0xE9; *(int32_t *)(at + 1) = (int32_t)((uint8_t *)to - (at + 5)); }
static int read_desktop(Mode *mode) { *mode = g_desktop; return g_desktop.width > 0; }

/* ---- what the game calls */
static int __cdecl zero(void) { return 0; }
static int __stdcall driver(int unused) { (void)unused; return 1; }
static void __cdecl choose_folder(const char *name, int is_for_user) { (void)is_for_user; snprintf(AT(FOLDER), MAX_PATH, "%s\\%s", g_user_folder, name); }
static int __cdecl open_file(void) { g_offset = 0; return 1; }
static int __cdecl read_file(int file, void *to, int size) { (void)file; memcpy(to, g_file_data + g_offset, (size_t)size); g_offset += size; return size; }
static int __cdecl write_file(int file, const void *from, int size) { (void)file; memcpy(g_file_data + g_offset, from, (size_t)size); g_offset += size; return size; }
/* The driver that has the modes of each screen */
static uint8_t g_screen[0x600];
static void *g_screens[1] = {g_screen}, *g_screen_list = g_screens;
static void *__fastcall screens(void *self) { (void)self; return &g_screen_list; }
/* The game keeps its list in an array that grows. As in its heap, unused memory contains 0xDD. */
static void *__fastcall grow(uint8_t *array, int edx, int step) {
    (void)edx; (void)step;
    static Mode *memory;
    uint16_t *count = (uint16_t *)(array + 4);
    if (!*count) { memory = malloc(sizeof(Mode) * 256); memset(memory, 0xDD, sizeof(Mode) * 256); *(Mode **)array = memory; }
    return &memory[(*count)++];
}

/* ---- the lists */
static void use_list(const Size *sizes, const int *rates) {
    g_mode_total = 0;
    for (const Size *s = sizes; s->width; s++)
        for (const int *r = rates; *r; r++) g_modes[g_mode_total++] = (Mode){s->width, s->height, *r, 0x16};
    *(Mode **)(g_screen + 0x550) = g_modes;
    *(int32_t *)(g_screen + 0x554) = g_mode_total;
}
static int position_of(int width, int height, int rate) {
    const Mode *list = *(Mode **)AT(MODES);
    for (int i = 0; i < *(uint16_t *)AT(MODE_COUNT); i++)
        if (list[i].width == width && list[i].height == height && list[i].refresh_rate == rate) return i;
    return -1;
}
/* A new start of the game: it reads the settings, makes the list, and reads the settings again before it uses them. */
static void start(void) {
    uint8_t is_full_screen;
    *(void **)AT(MODES) = NULL;
    *(uint32_t *)AT(MODE_COUNT) = 0;
    NOW = 0;
    LOAD_SETTINGS();
    MAKE_LIST(0);
    LOAD_SETTINGS();
    USE_POSITION(&g_shown.width, &g_shown.height, &g_shown.rate, &is_full_screen);
}
/* GTA IV RTX makes the list itself before the game does, and then uses the position without a check. */
static void start_with_rtx(void) {
    *(void **)AT(MODES) = NULL;
    *(uint32_t *)AT(MODE_COUNT) = 0;
    NOW = 0;
    LOAD_SETTINGS();
    *(char *)AT(FOLDER) = 0; /* the game chooses other folders in between */
    MAKE_LIST(0);
    const Mode *mode = *(Mode **)AT(MODES) + NOW;
    g_shown.width = mode->width, g_shown.height = mode->height, g_shown.rate = mode->refresh_rate;
}
static int shows(int width, int height, int rate) { return g_shown.width == width && g_shown.height == height && g_shown.rate == rate; }
static void choose(int width, int height, int rate) { NOW = position_of(width, height, rate); SAVE_SETTINGS(); }
static int32_t *in_file(void) { return (int32_t *)(g_file_data + 4 + POSITION_IN_FILE); }

static int load_game(const char *path) {
    static uint8_t header[0x1000];
    DWORD old;
    uint8_t *first = g_space, *last = first + sizeof g_space;
    FILE *f = fopen(path, "rb");
    if (!f || first > (uint8_t *)AT(0x4B0000) || !VirtualProtect(g_space, sizeof g_space, PAGE_EXECUTE_READWRITE, &old)) return 0;
    fread(header, 1, sizeof header, f);
    const IMAGE_NT_HEADERS32 *nt = (void *)(header + ((IMAGE_DOS_HEADER *)header)->e_lfanew);
    const IMAGE_SECTION_HEADER *s = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++) {
        uint8_t *from = AT(s[i].VirtualAddress), *to = from + s[i].SizeOfRawData, *begin = from < first ? first : from;
        if (to > last) to = last;
        if (begin >= to) continue;
        fseek(f, (long)(s[i].PointerToRawData + (uint32_t)(begin - from)), SEEK_SET);
        fread(begin, 1, (size_t)(to - begin), f);
    }
    fclose(f);
    return 1;
}

static void prepare_game(void) {
    jump(0x4C5100, (void *)choose_folder); jump(0x4C4CF0, (void *)open_file); jump(0x4C4E30, (void *)open_file); jump(0x4C4E50, (void *)read_file);
    jump(0x4C5710, (void *)write_file); jump(0x4C4650, (void *)zero); jump(0x0821B0, (void *)zero); jump(0x1BB950, (void *)zero);
    jump(0x4B7D80, (void *)zero); jump(0x4B5E30, (void *)zero); jump(0x5D17E0, (void *)driver);
    g_game = AT(0);
    replace_call(0x4C453C, (void *)zero); /* a call to 0x401250, where this test is */
    jump(0x5D1FE0, (void *)screens); jump(0x85F8A0, (void *)grow);
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc < 2 || !load_game(argv[1])) return printf("test_saved_resolution.exe <GTAIV.exe>\n"), 2;
    AddVectoredExceptionHandler(1, on_fault);
    CreateDirectoryA("out", NULL);
    CreateDirectoryA("out\\Settings", NULL);
    GetFullPathNameA("out", sizeof g_user_folder, g_user_folder, NULL);
    snprintf(g_file, sizeof g_file, "%s\\Settings\\AppRecipes.SavedResolution.ini", g_user_folder);
    DeleteFileA(g_file);
    strcpy(g_log, "test_saved_resolution.log");
    prepare_game();
    g_desktop = (Mode){3840, 2160, 240, 0};

    printf("the game without the add-on\n");
    use_list(LONGER, RATES);
    MAKE_LIST(0);
    choose(3840, 2160, 240);
    check(*in_file() == NOW && NOW == 20, "the settings contain the position, and the game leaves out sizes under 800");
    start();
    check(shows(3840, 2160, 240), "it starts with the resolution of the player");
    use_list(USUAL, RATES);
    start();
    check(!shows(3840, 2160, 240), "it starts with another resolution when the list is shorter");

    start_with_rtx();
    check(g_shown.width == (int)0xDDDDDDDD, "with GTA IV RTX, the width is what unused memory contains");

    printf("the game with the add-on\n");
    check(install(), "installed");
    use_list(LONGER, RATES);
    *in_file() = 20;
    start();
    check(shows(3840, 2160, 240) && GetFileAttributesA(g_file) != INVALID_FILE_ATTRIBUTES, "the first start saves the size");
    use_list(USUAL, RATES);
    start();
    check(shows(3840, 2160, 240), "a shorter list: the same resolution and refresh rate");
    start();
    check(shows(3840, 2160, 240), "and again, when the game has not saved its settings");
    SAVE_SETTINGS();
    check(*in_file() == position_of(3840, 2160, 240), "the game saves the new position");
    use_list(LONGER, RATES);
    start();
    check(shows(3840, 2160, 240), "the longer list again");
    choose(1920, 1080, 60);
    use_list(USUAL, RATES);
    start();
    check(shows(1920, 1080, 60), "a resolution from the menu, and then another list");
    choose(2560, 1440, 240);
    use_list(USUAL, SLOWER);
    start();
    check(shows(2560, 1440, 120), "a list without the refresh rate: the same size with the highest rate");

    use_list(LONGER, RATES);
    start();
    choose(3840, 2160, 240);
    use_list(OTHER_MONITOR, RATES);
    g_desktop = (Mode){1920, 1080, 120, 0};
    start();
    check(shows(1920, 1080, 120), "a monitor without that size: the resolution of the desktop");
    use_list(LONGER, RATES);
    start();
    check(shows(3840, 2160, 240), "back on the first monitor: the resolution of the player");
    use_list(OTHER_MONITOR, RATES);
    g_desktop = (Mode){1366, 768, 60, 0};
    start();
    check(shows(800, 600, 60), "neither that size nor the desktop is in the list: the first resolution");

    use_list(USUAL, RATES);
    g_desktop = (Mode){3840, 2160, 240, 0};
    *in_file() = 4;
    start();
    check(shows(1920, 1080, 120), "another position in the settings, chosen without the add-on, stays");
    *in_file() = 94;
    start();
    check(shows(3840, 2160, 240), "an impossible position that we do not know: the resolution of the desktop");
    *in_file() = -5;
    start();
    check(shows(3840, 2160, 240), "a negative position: the resolution of the desktop");
    FILE *f = fopen(g_file, "w");
    fputs("[Resolution]\nWidth=abc\nPosition=94\n", f);
    fclose(f);
    *in_file() = 94;
    start();
    check(shows(3840, 2160, 240), "a damaged file does no harm");
    DeleteFileA(g_file);

    printf("GTA IV RTX with the add-on\n");
    *in_file() = 94;
    start_with_rtx();
    check(shows(3840, 2160, 240), "an impossible position that we do not know: the resolution of the desktop");
    MAKE_LIST(0);
    LOAD_SETTINGS();
    check(NOW == position_of(3840, 2160, 240), "the game makes the list and reads the settings again");
    choose(1920, 1080, 60);
    use_list(LONGER, RATES);
    start_with_rtx();
    check(shows(1920, 1080, 60), "a longer list: the resolution of the player");
    MAKE_LIST(0);
    LOAD_SETTINGS();
    check(NOW == position_of(1920, 1080, 60), "and after the game has made the list and read the settings again");
    use_list(USUAL, RATES);
    start_with_rtx();
    check(shows(1920, 1080, 60), "the shorter list again");
    DeleteFileA(g_file);
    printf("%d failed\n", g_failed);
    return g_failed != 0;
}
