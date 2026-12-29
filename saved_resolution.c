/* AppRecipes.SavedResolution.asi 1.0.0: keeps the resolution when the list of resolutions changes, in GTA IV Complete Edition 1.2.0.59.
 *
 * In SETTINGS.CFG, the game saves the position of the resolution in the list from Windows and not its size. The list changes with another
 * monitor, another graphics card or a driver setting such as NVIDIA Image Scaling. Then the position belongs to another resolution, or to
 * none, and the game can stop at the start.
 *
 * We save the size and the refresh rate in AppRecipes.SavedResolution.ini, next to SETTINGS.CFG. We look for them in the list and correct the
 * position each time the list is made and each time the game has read its settings. GTA IV RTX also makes the list, before the game does, and
 * uses the position at once.
 *
 * AppRecipes.SavedResolution.log, next to the .asi, contains every correction. */

#include <windows.h>
#include "plugin_log.h"
#include <stdint.h>
#include <string.h>

/* Offsets from the start of GTAIV.exe, which Windows loads at a different address each time. */
#define GET_MODE 0x4B8140    /* returns the resolution at the saved position. We only compare its code, to recognise the version */
#define LIST_IS_MADE 0x4C462B /* the last instructions of the function that makes the list. GTA IV RTX recognises it by the first ones */
#define CLOSE_CALL 0x4B97FF  /* closes SETTINGS.CFG after reading it. The settings are in memory, and nothing has used them yet */
#define FOLDER_CALL 0x4BE941 /* chooses the folder before the game writes SETTINGS.CFG */
#define POSITION 0xD60E80    /* the saved position, an int32 */
#define MODES 0xD68BB0       /* the pointer to the list */
#define MODE_COUNT 0xD68BB4  /* a uint16 */
#define FOLDER 0xD68DD8      /* the path of the folder of SETTINGS.CFG, without a backslash at the end */

typedef struct { int32_t width, height, refresh_rate, format; } Mode; /* D3DDISPLAYMODE */
typedef int(__cdecl *CloseFile)(void *file);
typedef void(__cdecl *ChooseFolder)(const char *name, int is_for_user);

static uint8_t *g_game;
static char g_folder[MAX_PATH];         /* the folder of SETTINGS.CFG */
static int32_t g_position_in_file = -1; /* -1 when the game has not read or written its settings */
static CloseFile g_close_file;
static ChooseFolder g_choose_folder;
static char g_log[MAX_PATH];

static void log_line(const char *format, ...) {
    va_list args;
    va_start(args, format);
    plugin_log_v(g_log, format, args);
    va_end(args);
}

static int32_t mode_count(void) { return *(const uint16_t *)(g_game + MODE_COUNT); }
static const Mode *mode_at(int32_t position) { return *(const Mode *const *)(g_game + MODES) + position; }
static int is_in_list(int32_t position) { return position >= 0 && position < mode_count(); }

static int settings_path(char *path, size_t size) {
    int length = snprintf(path, size, "%s\\AppRecipes.SavedResolution.ini", g_folder);
    return length > 0 && (size_t)length < size;
}

/* Save the resolution at a position of the list, together with the position that SETTINGS.CFG contains. */
static void save_mode(int32_t position) {
    char path[MAX_PATH], text[128];
    if (!is_in_list(position) || !g_folder[0] || !settings_path(path, sizeof path)) return;
    const Mode *mode = mode_at(position);
    /* Each line ends with a 0, and the last one is followed by the 0 of the string. */
    snprintf(text, sizeof text, "Width=%d%cHeight=%d%cRefreshRate=%d%cPosition=%d%c", mode->width, 0, mode->height, 0, mode->refresh_rate, 0,
             position, 0);
    if (!WritePrivateProfileSectionA("Resolution", text, path)) log_line("We cannot write %s, error %lu.", path, GetLastError());
}

/* Return the position that belongs to the mode in our file, or -1 without one. */
static int32_t read_mode(Mode *mode) {
    char path[MAX_PATH];
    if (!g_folder[0] || !settings_path(path, sizeof path)) return -1;
    mode->width = (int32_t)GetPrivateProfileIntA("Resolution", "Width", 0, path);
    mode->height = (int32_t)GetPrivateProfileIntA("Resolution", "Height", 0, path);
    mode->refresh_rate = (int32_t)GetPrivateProfileIntA("Resolution", "RefreshRate", 0, path);
    return mode->width > 0 && mode->height > 0 ? (int32_t)GetPrivateProfileIntA("Resolution", "Position", -1, path) : -1;
}

/* Return the position of a resolution, or -1. When the list does not have it with the same refresh rate, we use the highest one. */
static int32_t find_mode(const Mode *wanted) {
    int32_t best = -1;
    for (int32_t i = 0; i < mode_count(); i++) {
        const Mode *mode = mode_at(i);
        if (mode->width != wanted->width || mode->height != wanted->height) continue;
        if (mode->refresh_rate == wanted->refresh_rate) return i;
        if (best < 0 || mode->refresh_rate > mode_at(best)->refresh_rate) best = i;
    }
    return best;
}

#ifdef RESOLUTION_TEST
static int read_desktop(Mode *mode);
#else
static int read_desktop(Mode *mode) {
    DEVMODEA now = {.dmSize = sizeof now};
    if (!EnumDisplaySettingsA(NULL, ENUM_CURRENT_SETTINGS, &now)) return 0;
    *mode = (Mode){.width = (int32_t)now.dmPelsWidth, .height = (int32_t)now.dmPelsHeight, .refresh_rate = (int32_t)now.dmDisplayFrequency};
    return 1;
}
#endif

static void correct_position(void) {
    int32_t *position = (int32_t *)(g_game + POSITION), found = -1;
    Mode saved, desktop;
    if (!mode_count()) return;              /* the game reads its settings for the first time before there is a list */
    if (*position != g_position_in_file) return; /* it is corrected already, or the player has just chosen another resolution */
    /* Another position than in our file means that the player chose a resolution without this add-on. */
    const int is_ours = read_mode(&saved) == *position;
    if (!is_ours && is_in_list(*position)) {
        save_mode(*position);
        return;
    }
    if (is_ours) found = find_mode(&saved);
    if (found == *position) return;
    if (found >= 0) {
        log_line("%d x %d at %d Hz is now at position %d and not %d, with %d Hz.", saved.width, saved.height, saved.refresh_rate, found, *position,
                 mode_at(found)->refresh_rate);
    } else {
        if (is_ours) log_line("%d x %d is no longer in the list.", saved.width, saved.height);
        else log_line("Position %d is not in the list of %d, and we do not know its size.", *position, mode_count());
        if (read_desktop(&desktop)) found = find_mode(&desktop);
        if (found >= 0) log_line("We use the resolution of the desktop, %d x %d, at position %d.", desktop.width, desktop.height, found);
        else log_line("The resolution of the desktop is not in the list either, so we use the first one.");
    }
    *position = found >= 0 ? found : 0;
}

static void remember_folder(void) { snprintf(g_folder, sizeof g_folder, "%s", (const char *)(g_game + FOLDER)); }

static int __cdecl close_file_hook(void *file) {
    remember_folder();
    g_position_in_file = *(const int32_t *)(g_game + POSITION);
    correct_position();
    return g_close_file(file);
}

static void __cdecl choose_folder_hook(const char *name, int is_for_user) {
    g_choose_folder(name, is_for_user);
    remember_folder();
    g_position_in_file = *(const int32_t *)(g_game + POSITION);
    save_mode(g_position_in_file);
}

__attribute__((used, force_align_arg_pointer)) static void __cdecl list_is_made(void) { correct_position(); }

static const uint8_t END_OF_LIST[] = {0x5E, 0x5D, 0x5B, 0x83, 0xC4, 0x20, 0xC3}; /* pop esi, pop ebp, pop ebx, add esp 0x20, ret */

/* The game jumps here at LIST_IS_MADE. We do the same as the instructions that were there. */
__attribute__((naked)) static void list_is_made_hook(void) {
    __asm__("call _list_is_made\n\t"
            "popl %esi\n\t"
            "popl %ebp\n\t"
            "popl %ebx\n\t"
            "addl $0x20, %esp\n\t"
            "ret");
}

static int jump_to(uint32_t offset_in_game, void *target) {
    uint8_t *code = g_game + offset_in_game;
    DWORD protection;
    if (!VirtualProtect(code, 5, PAGE_EXECUTE_READWRITE, &protection)) return 0;
    code[0] = 0xE9;
    *(int32_t *)(code + 1) = (int32_t)((uint8_t *)target - (code + 5));
    VirtualProtect(code, 5, protection, &protection);
    FlushInstructionCache(GetCurrentProcess(), code, 5);
    return 1;
}

/* Replace the target of a call instruction. Return the old target, or NULL when we cannot. */
static void *replace_call(uint32_t offset_in_game, void *target) {
    uint8_t *code = g_game + offset_in_game;
    DWORD protection;
    if (!VirtualProtect(code, 5, PAGE_EXECUTE_READWRITE, &protection)) return NULL;
    int32_t *offset = (int32_t *)(code + 1);
    void *old_target = code + 5 + *offset;
    *offset = (int32_t)((uint8_t *)target - (code + 5));
    VirtualProtect(code, 5, protection, &protection);
    FlushInstructionCache(GetCurrentProcess(), code, 5);
    return old_target;
}

/* Compare the first instructions of the function that uses the position. They contain the addresses that we use. */
static int is_known_game(void) {
    const IMAGE_NT_HEADERS32 *headers = (const void *)(g_game + ((const IMAGE_DOS_HEADER *)g_game)->e_lfanew);
    if (headers->OptionalHeader.SizeOfImage < FOLDER + MAX_PATH) return 0;
    const uint8_t *code = g_game + GET_MODE;
    const uint8_t *count = g_game + MODE_COUNT, *position = g_game + POSITION;
    return !memcmp(code + 3, "\x0F\xB7\x05", 3) && !memcmp(code + 6, &count, 4) && !memcmp(code + 10, "\x8B\x0D", 2) &&
           !memcmp(code + 12, &position, 4) && g_game[CLOSE_CALL] == 0xE8 && g_game[FOLDER_CALL] == 0xE8 &&
           !memcmp(g_game + LIST_IS_MADE, END_OF_LIST, sizeof END_OF_LIST);
}

static int install(void) {
    g_game = (uint8_t *)GetModuleHandleA(NULL);
    if (!is_known_game()) {
        log_line("This is not GTA IV 1.2.0.59, or another mod changed the same code: off.");
        return 0;
    }
    g_choose_folder = (ChooseFolder)replace_call(FOLDER_CALL, (void *)choose_folder_hook);
    g_close_file = g_choose_folder ? (CloseFile)replace_call(CLOSE_CALL, (void *)close_file_hook) : NULL;
    const int is_on = g_close_file && jump_to(LIST_IS_MADE, (void *)list_is_made_hook);
    log_line(is_on ? "1.0.0 on." : "We cannot change the game code: off.");
    return is_on;
}

#ifndef RESOLUTION_TEST
BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID reserved) {
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(self);
        DWORD n = GetModuleFileNameA(self, g_log, MAX_PATH);
        char *dot = strrchr(g_log, '.');
        if (!n || n >= MAX_PATH || !dot) return TRUE;
        strcpy(dot, ".log");
        install();
    }
    return TRUE;
}
#endif
