#include "ui_runtime.h"

#include "ui_parse.h"

#include <string.h>

enum {
    UI_SCRIPT_COMMAND_COUNT = 30,
    UI_SCRIPT_COMMAND_COMPARE_LIMIT = 99999
};

/*
 * Complete menu-script dispatch subsystem.  The authoritative Windows bodies
 * are instruction-identical after rebasing calls, the display context, the
 * command table, the command count, and the compiler's security cookie:
 *
 *                                  cgame       UI
 * Item_RunScript                   0x300526e0  0x40014230
 * command table                    0x3008acc0  0x400405b8
 * command count                    0x3008adb0  0x400406a8
 *
 * Both supporting Mac modules export Item_RunScript and the same Script_*
 * handlers.  The table and its separately loaded count remain writable
 * initialized data, as in both original PE32 modules.
 */
static commandDef_t scriptCommandList[UI_SCRIPT_COMMAND_COUNT] = {
    { "fadein", Script_FadeIn },
    { "fadeout", Script_FadeOut },
    { "show", Script_Show },
    { "hide", Script_Hide },
    { "setcolor", Script_SetColor },
    { "open", Script_Open },
    { "openforgametype", Script_OpenForGameType },
    { "closeforgametype", Script_CloseForGameType },
    { "conditionalopen", Script_ConditionalOpen },
    { "close", Script_Close },
    { "ingameopen", Script_InGameOpen },
    { "ingameclose", Script_InGameClose },
    { "setasset", Script_SetAsset },
    { "setbackground", Script_SetBackground },
    { "setitemcolor", Script_SetItemColor },
    { "setteamcolor", Script_SetTeamColor },
    { "setfocus", Script_SetFocus },
    { "setplayermodel", Script_SetPlayerModel },
    { "setplayerhead", Script_SetPlayerHead },
    { "transition", Script_Transition },
    { "setcvar", Script_SetCvar },
    { "exec", Script_Exec },
    { "execOnCvarStringValue", Script_ExecOnCvarStringValue },
    { "execOnCvarIntValue", Script_ExecOnCvarIntValue },
    { "execOnCvarFloatValue", Script_ExecOnCvarFloatValue },
    { "play", Script_Play },
    { "orbit", Script_Orbit },
    { "addlistitem", Script_AddListItem },
    { "getautoupdate", Script_GetAutoUpdate },
    { "scriptmenuresponse", Script_ScriptMenuResponse }
};
static int32_t scriptCommandCount = UI_SCRIPT_COMMAND_COUNT;

void Item_RunScript(itemDef_t *item, const char *s)
{
    char script[MAX_STRING_CHARS], *p;
    int32_t i;
    qboolean bRan;

    /* Both originals clear the complete 0x400-byte work buffer before testing
     * either argument. */
    memset(script, 0, sizeof(script));
    if (item && s && s[0]) {
        Q_strcat(script, MAX_STRING_CHARS, s);
        p = script;
        while (1) {
            const char *command;

            if (!String_Parse(&p, &command)) {
                return;
            }

            if (command[0] == ';' && command[1] == '\0') {
                continue;
            }

            bRan = qfalse;
            for (i = 0; i < scriptCommandCount; i++) {
                if (scriptCommandList[i].name && Q_stricmpn(scriptCommandList[i].name, command, UI_SCRIPT_COMMAND_COMPARE_LIMIT) == 0) {
                    scriptCommandList[i].handler(item, &p);
                    bRan = qtrue;
                    break;
                }
            }
            if (!bRan) {
                DC->runScript(&p);
            }
        }
    }
}
