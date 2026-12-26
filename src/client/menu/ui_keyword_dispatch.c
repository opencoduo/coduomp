#include "ui_parse.h"

#include "qcommon/q_string.h"
#include "ui_memory.h"
#include "ui_menu_globals.h"
#include "ui_runtime.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

enum {
    UI_KEYWORD_COMPARE_LIMIT = 99999,
    UI_FULLSCREEN_WIDTH = 640,
    UI_FULLSCREEN_HEIGHT = 480
};

/*
 * Complete shared keyword-table setup and parser-dispatch cluster. The cgame
 * and UI PE32 bodies make the same decisions and invoke the same ordered
 * handlers. Their instruction shapes differ where the UI compiler inlines
 * KeywordHash_Key/Q_stricmpn and where cgame retains calls; these are not
 * behavioral differences. Mac traceback symbols retain the canonical names.
 *
 *                                  cgame       UI
 * Item_SetupKeywordHash            0x3005a300  0x4001be70
 * Item_Parse                       0x3005a350  0x4001bf00
 * MenuParse_itemDef                0x3005aa40  0x4001c650
 * Menu_SetupKeywordHash            0x3005aba0  0x4001c7f0
 * Menu_Parse                       0x3005abf0  0x4001c880
 * Menu_New                         0x3005ad40  0x4001ca60
 */

void Item_SetupKeywordHash(void)
{
    int32_t i;

    memset(itemParseKeywordHash, 0, sizeof(itemParseKeywordHash));
    for (i = 0; itemParseKeywords[i].keyword; i++) {
        KeywordHash_Add(itemParseKeywordHash, &itemParseKeywords[i]);
    }
}

void Menu_SetupKeywordHash(void)
{
    int32_t i;
    int32_t hash;

    memset(menuParseKeywordHash, 0, sizeof(menuParseKeywordHash));
    for (i = 0; menuParseKeywords[i].keyword; i++) {
        hash = KeywordHash_Key(menuParseKeywords[i].keyword);
        menuParseKeywords[i].next = menuParseKeywordHash[hash];
        menuParseKeywordHash[hash] = &menuParseKeywords[i];
    }
}

qboolean Item_Parse(int32_t handle, itemDef_t *item)
{
    pc_token_t token;
    keywordHash_t *key;

    if (!trap_PC_ReadToken(handle, &token)) {
        return qfalse;
    }
    if (*token.string != '{') {
        return qfalse;
    }
    while (1) {
        if (!trap_PC_ReadToken(handle, &token)) {
            PC_SourceError(handle, "end of file inside menu item\n");
            return qfalse;
        }

        if (*token.string == '}') {
            return qtrue;
        }

        key = KeywordHash_Find(itemParseKeywordHash, token.string);
        if (!key) {
            PC_SourceError(handle, "unknown menu item keyword %s", token.string);
            continue;
        }
        if (!key->func(item, handle)) {
            PC_SourceError(handle, "couldn't parse menu item keyword %s", token.string);
            return qfalse;
        }
    }
    return qfalse;
}

qboolean Menu_Parse(int32_t handle, menuDef_t *menu)
{
    pc_token_t token;
    menuKeywordHash_t *key;

    if (!trap_PC_ReadToken(handle, &token)) {
        return qfalse;
    }
    if (*token.string != '{') {
        return qfalse;
    }

    while (1) {
        memset(&token, 0, sizeof(pc_token_t));
        if (!trap_PC_ReadToken(handle, &token)) {
            PC_SourceError(handle, "end of file inside menu\n");
            return qfalse;
        }

        if (*token.string == '}') {
            return qtrue;
        }

        key = menuParseKeywordHash[KeywordHash_Key(token.string)];
        while (key && key->keyword && Q_stricmpn(token.string, key->keyword, UI_KEYWORD_COMPARE_LIMIT) != 0) {
            key = key->next;
        }
        if (!key || !key->keyword) {
            PC_SourceError(handle, "unknown menu keyword %s", token.string);
            continue;
        }
        if (!key->func(menu, handle)) {
            PC_SourceError(handle, "couldn't parse menu keyword %s", token.string);
            return qfalse;
        }
    }
    return qfalse;
}

qboolean MenuParse_itemDef(menuDef_t *menu, int32_t sourceHandle)
{
    if (menu->itemCount < MAX_MENUITEMS) {
        menu->items[menu->itemCount] = UI_Alloc(sizeof(itemDef_t));
        Item_Init(menu->items[menu->itemCount], menu->loadMode);
        if (!Item_Parse(sourceHandle, menu->items[menu->itemCount])) {
            return qfalse;
        }
        Item_InitControls(menu->items[menu->itemCount]);
        menu->items[menu->itemCount++]->parent = menu;
    }
    return qtrue;
}

void Menu_New(int32_t sourceHandle, int32_t loadMode)
{
    menuDef_t *menu;

    if (menuCount < MAX_MENUS) {
        menu = &Menus[menuCount];
        Menu_Init(menu, loadMode);
        if (Menu_Parse(sourceHandle, menu)) {
            Menu_PostParse(menu);
            menuCount++;
        }
    }
}
