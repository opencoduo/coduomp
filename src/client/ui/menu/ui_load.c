#include "../module/ui_functions.h"
#include "client/common/client_legacy_crt.h"

enum {
    UI_SAVED_MENU_NAME_SIZE = 1024,
    UI_MENU_LOAD_ALL = 2
};

// Source: uo_ui_mp_x86.dll 0x400098e0..0x400099de
// Evidence: cgame_mp/mcode/uo_ui_mp_x86/FUN_400098e0_400099de.mcode
// Exact same-module PPC symbol and call graph: UI_Load.
void UI_Load(void)
{
    /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
    char lastName[UI_SAVED_MENU_NAME_SIZE] = {0};
    qboolean reopenFocusedMenu = qfalse;
    menuDef_t *menu = Menu_GetFocused();
    const char *menuSet = UI_Cvar_VariableString("ui_menuFiles");

    if (menu && menu->window.name) {
        coduo_client_crt_strcpy(lastName, menu->window.name);
        reopenFocusedMenu = qtrue;
    }
    if (menuSet[0] == '\0') {
        menuSet = "ui_mp/menus.txt";
    }

    String_Init();
    UI_GetGameTypesList();
    UI_LoadArenas();
    UI_LoadMenus(menuSet, qtrue, UI_MENU_LOAD_ALL);
    Menus_CloseAll();
    if (reopenFocusedMenu) {
        Menus_OpenByName(lastName);
    }
}
