#include <string.h>

#include "../module/ui_functions.h"

enum {
    UI_GAMETYPE_FILE_LIST_SIZE = 4096,
    UI_GAMETYPE_SUFFIX_LENGTH = 4,
    UI_GAMETYPE_MAX_LOADABLE = UI_MAX_GAMETYPES - 1,
};

// Source: uo_ui_mp_x86.dll 0x4000f530..0x4000f765
// Evidence: cgame_mp/mcode/uo_ui_mp_x86/FUN_4000f530_4000f765.mcode
// Exact same-module PPC symbol: UI_GetGameTypesList.
void UI_GetGameTypesList(void)
{
    enum { UI_GAMETYPE_SUFFIX_COMPARE_LIMIT = 99999 };
    char fileList[UI_GAMETYPE_FILE_LIST_SIZE];
    char *filename = fileList;
    int32_t fileCount;
    int32_t fileIndex;

    uiInfo.numGameTypes = 0;
    uiInfo.numJoinGameTypes = 0;
    uiInfo.joinGameTypes[0].gameType = String_Alloc("All");
    uiInfo.joinGameTypes[0].displayName = "";
    uiInfo.numJoinGameTypes = 1;

    fileCount = trap_FS_GetFileList("maps/mp/gametypes", "gsc", fileList,
                                    sizeof(fileList));
    for (fileIndex = 0; fileIndex < fileCount; ++fileIndex) {
        size_t length = strlen(filename);

        if (filename[0] != '_') {
            /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
            if (length < UI_GAMETYPE_SUFFIX_LENGTH) {
                Com_Printf("WARNING: ignoring malformed gametype filename %s\n",
                           filename);
                filename += length + 1;
                continue;
            }
            char *suffix = filename + length - UI_GAMETYPE_SUFFIX_LENGTH;

            if (Q_stricmpn(".gsc", suffix,
                           UI_GAMETYPE_SUFFIX_COMPARE_LIMIT) == 0) {
                suffix[0] = '\0';
            }
            if (uiInfo.numGameTypes == UI_MAX_GAMETYPES ||
                uiInfo.numJoinGameTypes == UI_MAX_GAMETYPES) {
                Com_Printf("Too many game type scripts found! Only loading "
                           "the first %i\n",
                           UI_GAMETYPE_MAX_LOADABLE);
                break;
            }

            uiInfo.gameTypes[uiInfo.numGameTypes].gameType = String_Alloc(filename);
            uiInfo.joinGameTypes[uiInfo.numJoinGameTypes].gameType =
                uiInfo.gameTypes[uiInfo.numGameTypes].gameType;
            {
                char *fileText = GetMenuBuffer(
                    va("maps/mp/gametypes/%s.txt", filename));
                const char *displayName;

                if (fileText == NULL) {
                    displayName =
                        uiInfo.gameTypes[uiInfo.numGameTypes].gameType;
                } else {
                    displayName = String_Alloc(Com_Parse(&fileText));
                }
                uiInfo.gameTypes[uiInfo.numGameTypes].displayName = displayName;
                uiInfo.joinGameTypes[uiInfo.numJoinGameTypes].displayName =
                    displayName;
            }
            ++uiInfo.numGameTypes;
            ++uiInfo.numJoinGameTypes;
        }
        filename += length + 1;
    }

    if (uiInfo.numGameTypes == 0) {
        Com_Error(ERR_FATAL,
                  "\x15" "No game type scripts found in maps/mp/gametypes folder");
    }
}
