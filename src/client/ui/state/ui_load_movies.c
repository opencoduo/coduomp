#include "../module/ui_functions.h"

#include <string.h>

enum {
    UI_MOVIE_LIST_BUFFER_SIZE = 4096,
    UI_MOVIE_EXTENSION_LENGTH = 4
};

// Source: uo_ui_mp_x86.dll 0x4000b860..0x4000b942
// Evidence: cgame_mp/mcode/uo_ui_mp_x86/FUN_4000b860_4000b942.mcode
// Exact same-module PPC symbol: UI_LoadMovies.
void UI_LoadMovies(void)
{
    enum { UI_MOVIE_SUFFIX_COMPARE_LIMIT = 99999 };
    char movielist[UI_MOVIE_LIST_BUFFER_SIZE];
    char *moviename;
    int32_t i;
    size_t len;

    uiInfo.movieCount = trap_FS_GetFileList("video", "roq", movielist, sizeof(movielist));
    if (uiInfo.movieCount) {
        if (uiInfo.movieCount > UI_MAX_MOVIES) {
            uiInfo.movieCount = UI_MAX_MOVIES;
        }
        moviename = movielist;
        for (i = 0; i < uiInfo.movieCount; i++) {
            len = strlen(moviename);
            /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
            if (len >= UI_MOVIE_EXTENSION_LENGTH && !Q_stricmpn(".roq", moviename + len - UI_MOVIE_EXTENSION_LENGTH, UI_MOVIE_SUFFIX_COMPARE_LIMIT)) {
                moviename[len - UI_MOVIE_EXTENSION_LENGTH] = '\0';
            }
            Q_strupr(moviename);
            uiInfo.movieList[i] = String_Alloc(moviename);
            moviename += len + 1;
        }
    }
}
