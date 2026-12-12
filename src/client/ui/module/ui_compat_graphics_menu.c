#include "ui_functions.h"
#include "ui_globals.h"
#include "client/common/client_branding.h"
#include "client/common/client_color_settings.h"
#include "client/common/client_legacy_crt.h"
#include "client/common/client_video_settings.h"
#include "compat/coduo_native_x87.h"

#include <string.h>

/* This translation unit is an isolated improved compatibility interface. */

typedef struct ui_compat_multi_value_s {
    const char *label;
    float value;
} ui_compat_multi_value_t;

typedef struct ui_compat_resolution_s {
    const char *label;
    float value;
    int32_t width;
    int32_t height;
} ui_compat_resolution_t;

typedef struct ui_compat_aspect_s {
    int32_t width;
    int32_t height;
    long double pixelAspect;
} ui_compat_aspect_t;

enum {
    UI_COMPAT_CURRENT_DISPLAY_MODE = -2,
    UI_COMPAT_CUSTOM_RESOLUTION_MODE = -1,
    UI_COMPAT_GRAPHICS_ADDED_ITEM_COUNT = 4
};

/* NOT_FROM_ORIGINAL_SOURCE_STORAGE_FILE: the menu exposes the cgame's useful
 * range and preserves the stock 80-degree horizontal view at 4:3. */
static const float uiCompatMinimumFov = 80.0f;
static const float uiCompatMaximumFov = 120.0f;
static const long double uiCompatDegreesToHalfRadians =
    0.00872664625997164788461845384244L;
static const long double uiCompatHalfRadiansToDegrees =
    114.591559026164641753596309628L;
static const long double uiCompatAspectComparisonTolerance = 0.000001L;

/* NOT_FROM_ORIGINAL_SOURCE_STORAGE_FILE: tracks only the effective staged
 * aspect while the graphics page is visible. */
static ui_compat_aspect_t uiCompatPreviousGraphicsAspect;
static qboolean uiCompatPreviousGraphicsAspectValid;

/* NOT_FROM_ORIGINAL_SOURCE_STORAGE_FILE: labels and stable renderer mode
 * numbers used to replace the retail seven-entry resolution selector. */
static const ui_compat_resolution_t uiCompatResolutions[] = {
    { "@CODUOMP_GRAPHICS_CURRENT_DISPLAY", UI_COMPAT_CURRENT_DISPLAY_MODE, 0, 0 },
    { "640 x 480 (4:3)", 3.0f, 640, 480 },
    { "800 x 600 (4:3)", 4.0f, 800, 600 },
    { "1024 x 768 (4:3)", 6.0f, 1024, 768 },
    { "1152 x 864 (4:3)", 7.0f, 1152, 864 },
    { "1280 x 720 (16:9)", 13.0f, 1280, 720 },
    { "1280 x 800 (16:10)", 14.0f, 1280, 800 },
    { "1280 x 1024 (5:4)", 8.0f, 1280, 1024 },
    { "1366 x 768 (16:9)", 15.0f, 1366, 768 },
    { "1440 x 900 (16:10)", 16.0f, 1440, 900 },
    { "1600 x 900 (16:9)", 17.0f, 1600, 900 },
    { "1600 x 1200 (4:3)", 9.0f, 1600, 1200 },
    { "1680 x 1050 (16:10)", 18.0f, 1680, 1050 },
    { "1920 x 1080 (16:9)", 19.0f, 1920, 1080 },
    { "1920 x 1200 (16:10)", 12.0f, 1920, 1200 },
    { "2560 x 1440 (16:9)", 20.0f, 2560, 1440 },
    { "2560 x 1600 (16:10)", 21.0f, 2560, 1600 },
    { "2880 x 1800 (16:10)", 22.0f, 2880, 1800 },
    { "3024 x 1964 (16:10)", 23.0f, 3024, 1964 },
    { "3456 x 2234 (16:10)", 24.0f, 3456, 2234 },
    { "3840 x 2160 (16:9)", 25.0f, 3840, 2160 }
};

/* NOT_FROM_ORIGINAL_SOURCE: joins persistent parsed-menu scripts without
 * depending on a particular localized retail asset's existing contents. */
static const char *ui_compat_prepend_menu_script(const char *prefix,
                                                  const char *script)
{
    const size_t prefixLength = strlen(prefix);
    const size_t scriptLength = script != NULL ? strlen(script) : 0;
    char *const joined = UI_Alloc(prefixLength + scriptLength + 1);

    memcpy(joined, prefix, prefixLength);
    if (scriptLength != 0)
        memcpy(joined + prefixLength, script, scriptLength);
    joined[prefixLength + scriptLength] = '\0';
    return joined;
}

/* NOT_FROM_ORIGINAL_SOURCE: adds the compatibility cvar commit to every
 * matching confirmation control in one parsed popup menu. */
static void ui_compat_prepend_named_item_actions(menuDef_t *menu,
                                                  const char *itemName,
                                                  const char *prefix)
{
    if (menu == NULL)
        return;

    for (int32_t index = 0; index < menu->itemCount; ++index) {
        itemDef_t *const item = menu->items[index];

        if (item != NULL && item->window.name != NULL &&
            Q_stricmp(item->window.name, itemName) == 0) {
            item->action =
                ui_compat_prepend_menu_script(prefix, item->action);
        }
    }
}

/* NOT_FROM_ORIGINAL_SOURCE: locates a parsed menu control by cvar so the
 * adaptation remains independent of localized item names and labels. */
static itemDef_t *ui_compat_find_cvar_item(menuDef_t *menu,
                                           const char *cvar,
                                           int32_t *itemIndex)
{
    for (int32_t index = 0; index < menu->itemCount; ++index) {
        itemDef_t *const item = menu->items[index];

        if (item != NULL && item->cvar != NULL &&
            Q_stricmp(item->cvar, cvar) == 0) {
            if (itemIndex != NULL)
                *itemIndex = index;
            return item;
        }
    }
    return NULL;
}

/* NOT_FROM_ORIGINAL_SOURCE: locates a parsed menu control by a stable command
 * fragment when retail gives every right-side options entry the same name. */
static itemDef_t *ui_compat_find_action_item(menuDef_t *menu,
                                             const char *command,
                                             int32_t *itemIndex)
{
    for (int32_t index = 0; index < menu->itemCount; ++index) {
        itemDef_t *const item = menu->items[index];

        if (item != NULL && item->action != NULL &&
            strstr(item->action, command) != NULL) {
            if (itemIndex != NULL)
                *itemIndex = index;
            return item;
        }
    }
    return NULL;
}

/* NOT_FROM_ORIGINAL_SOURCE: duplicates one parsed item into the persistent UI
 * memory pool and assigns ownership to its code-created menu. */
static itemDef_t *ui_compat_clone_menu_item(const itemDef_t *source,
                                            menuDef_t *parent)
{
    itemDef_t *const item = UI_Alloc(sizeof(*item));

    memcpy(item, source, sizeof(*item));
    item->parent = parent;
    item->window.flags &= ~(WINDOW_MOUSEOVER | WINDOW_HASFOCUS |
                            WINDOW_MOUSEOVERTEXT);
    return item;
}

/* NOT_FROM_ORIGINAL_SOURCE: initializes a numeric multi selector with bounded
 * arrays owned by the parsed-menu memory pool. */
static void ui_compat_set_numeric_multi(
    itemDef_t *item, const ui_compat_multi_value_t *values, int32_t count)
{
    multiDef_t *multi = UI_Alloc(sizeof(*multi));

    memset(multi, 0, sizeof(*multi));
    item->type = ITEM_TYPE_MULTI;
    item->typeValidated = ITEM_TYPE_MULTI;
    item->typeData = multi;
    multi->strDef = 0;
    multi->count = count;
    for (int32_t index = 0; index < count; ++index) {
        multi->cvarList[index] = String_Alloc(values[index].label);
        multi->cvarValue[index] = values[index].value;
    }
}

/* NOT_FROM_ORIGINAL_SOURCE: resolves the dimensions represented by the
 * staged resolution selector. */
static qboolean ui_compat_staged_resolution_dimensions(
    const glconfig_t *config, int32_t *width, int32_t *height,
    long double *pixelAspect)
{
    const float stagedMode =
        (float)trap_Cvar_VariableValue("ui_r_mode");

    if (stagedMode == UI_COMPAT_CURRENT_DISPLAY_MODE) {
        *width = coduo_crt_atoi(
            UI_Cvar_VariableString("r_currentDisplayWidth"));
        *height = coduo_crt_atoi(
            UI_Cvar_VariableString("r_currentDisplayHeight"));
        if (*width <= 0 || *height <= 0) {
            *width = config->vidWidth;
            *height = config->vidHeight;
        }
        *pixelAspect = 1.0L;
    } else if (stagedMode == UI_COMPAT_CUSTOM_RESOLUTION_MODE) {
        *width = coduo_crt_atoi(UI_Cvar_VariableString("r_customwidth"));
        *height = coduo_crt_atoi(UI_Cvar_VariableString("r_customheight"));
        *pixelAspect =
            (long double)trap_Cvar_VariableValue("r_customaspect");
        if (*pixelAspect <= 0.0L)
            *pixelAspect = 1.0L;
    } else {
        for (size_t index = 1;
             index < sizeof(uiCompatResolutions) /
                         sizeof(uiCompatResolutions[0]); ++index) {
            if (uiCompatResolutions[index].value == stagedMode) {
                *width = uiCompatResolutions[index].width;
                *height = uiCompatResolutions[index].height;
                *pixelAspect = 1.0L;
                return qtrue;
            }
        }
        *width = config->vidWidth;
        *height = config->vidHeight;
        *pixelAspect = 1.0L;
    }

    return *width > 0 && *height > 0 ? qtrue : qfalse;
}

/* NOT_FROM_ORIGINAL_SOURCE: resolves the aspect used for the staged FOV
 * default. Letterbox and Fit Screen retain the stock 4:3 horizontal angle;
 * widescreen derives its wider default from the selected resolution. */
static qboolean ui_compat_staged_graphics_aspect(
    const glconfig_t *config, ui_compat_aspect_t *aspect)
{
    if (trap_Cvar_VariableValue("ui_r_aspectMode") != CODUOMP_ASPECT_MODE_WIDESCREEN) {
        aspect->width = 4;
        aspect->height = 3;
        aspect->pixelAspect = 1.0L;
        return qtrue;
    }
    return ui_compat_staged_resolution_dimensions(
        config, &aspect->width, &aspect->height,
        &aspect->pixelAspect);
}

/* NOT_FROM_ORIGINAL_SOURCE: compares effective aspect ratios while ignoring
 * only floating-point representation noise from custom pixel-aspect cvars. */
static qboolean ui_compat_graphics_aspects_equal(
    const ui_compat_aspect_t *left, const ui_compat_aspect_t *right)
{
    const long double leftCross =
        (long double)left->width * (long double)right->height *
        right->pixelAspect;
    const long double rightCross =
        (long double)right->width * (long double)left->height *
        left->pixelAspect;
    const long double difference = leftCross >= rightCross
        ? leftCross - rightCross : rightCross - leftCross;
    const long double scale = leftCross >= rightCross
        ? leftCross : rightCross;

    return difference <= scale * uiCompatAspectComparisonTolerance
        ? qtrue : qfalse;
}

/* NOT_FROM_ORIGINAL_SOURCE: derives the direct horizontal cg_fov default for
 * an aspect while preserving the stock 80-degree 4:3 vertical view. */
static float ui_compat_default_fov_for_aspect(
    const ui_compat_aspect_t *aspect)
{
    const WIDE_FLOAT classicAspect = 4.0L / 3.0L;
    const WIDE_FLOAT outputAspect =
        (WIDE_FLOAT)aspect->width /
        ((WIDE_FLOAT)aspect->height * aspect->pixelAspect);
    const WIDE_FLOAT halfAngle =
        (WIDE_FLOAT)uiCompatMinimumFov * uiCompatDegreesToHalfRadians;
    const WIDE_FLOAT tangent = coduo_x87_tanl(halfAngle);
    WIDE_FLOAT fov = coduo_x87_atan2l(
                          tangent * outputAspect / classicAspect, 1.0L) *
                      uiCompatHalfRadiansToDegrees;

    if (fov < (WIDE_FLOAT)uiCompatMinimumFov)
        fov = uiCompatMinimumFov;
    if (fov > (WIDE_FLOAT)uiCompatMaximumFov)
        fov = uiCompatMaximumFov;
    return (float)fov;
}

/* NOT_FROM_ORIGINAL_SOURCE: keeps the slider reset value synchronized with
 * the staged presentation and resets cg_fov only when its effective aspect
 * ratio changes. */
static void ui_compat_refresh_graphics_fov(
    menuDef_t *menu, const glconfig_t *config)
{
    itemDef_t *const item =
        ui_compat_find_cvar_item(menu, "cg_fov", NULL);
    ui_compat_aspect_t aspect;

    if (item == NULL || item->typeValidated != ITEM_TYPE_SLIDER ||
        item->typeData == NULL ||
        ui_compat_staged_graphics_aspect(config, &aspect) == qfalse) {
        uiCompatPreviousGraphicsAspectValid = qfalse;
        return;
    }

    const float defaultFov = ui_compat_default_fov_for_aspect(&aspect);
    editFieldDef_t *const range = item->typeData;

    range->defVal = defaultFov;
    if (uiCompatPreviousGraphicsAspectValid != qfalse &&
        ui_compat_graphics_aspects_equal(
            &uiCompatPreviousGraphicsAspect, &aspect) == qfalse) {
        trap_Cvar_SetValue("cg_fov", defaultFov);
    }
    uiCompatPreviousGraphicsAspect = aspect;
    uiCompatPreviousGraphicsAspectValid = qtrue;
}

/* NOT_FROM_ORIGINAL_SOURCE: keep the visible selector in sync with renderer
 * dimensions and retain both the active and staged modes even when the display
 * does not advertise them. Reuse the multi's storage and persistent label
 * buffers; refreshing allocates no UI pool memory. */
void ui_compat_refresh_graphics_resolution(void)
{
    static char automaticLabel[MAX_STRING_CHARS];
    static char unlistedLabels[2][64];
    menuDef_t *const menu = Menus_FindByName("options_graphics");
    itemDef_t *item;
    multiDef_t *multi;
    glconfig_t config;

    if (menu == NULL || (menu->window.flags & WINDOW_VISIBLE) == 0) {
        uiCompatPreviousGraphicsAspectValid = qfalse;
        return;
    }

    item = ui_compat_find_cvar_item(menu, "ui_r_mode", NULL);
    if (item == NULL || item->typeValidated != ITEM_TYPE_MULTI || item->typeData == NULL) {
        uiCompatPreviousGraphicsAspectValid = qfalse;
        return;
    }
    multi = item->typeData;
    if (multi->strDef != 0) {
        uiCompatPreviousGraphicsAspectValid = qfalse;
        return;
    }

    const float activeMode = (float)trap_Cvar_VariableValue("r_mode");
    const float stagedMode = (float)trap_Cvar_VariableValue("ui_r_mode");
    const float retainedModes[] = { activeMode, stagedMode };
    const uint32_t availableModes = (uint32_t)coduo_crt_atoi(UI_Cvar_VariableString("r_availableModes"));

    trap_GetGlconfig(&config);
    ui_compat_refresh_graphics_fov(menu, &config);
    multi->count = 0;
    for (size_t index = 0; index < sizeof(uiCompatResolutions) / sizeof(uiCompatResolutions[0]); ++index) {
        const ui_compat_resolution_t *const mode = &uiCompatResolutions[index];
        const qboolean automatic = mode->value == UI_COMPAT_CURRENT_DISPLAY_MODE;

        if (automatic == qfalse && mode->value != activeMode && mode->value != stagedMode &&
            (availableModes & (UINT32_C(1) << (int32_t)mode->value)) == 0) {
            continue;
        }
        if (multi->count >= MAX_MULTI_CVARS)
            break;

        const char *label = mode->label;
        if (automatic != qfalse && activeMode == UI_COMPAT_CURRENT_DISPLAY_MODE) {
            Com_sprintf(automaticLabel, sizeof(automaticLabel), "%d x %d (%s)", config.vidWidth, config.vidHeight,
                        UI_SafeTranslateString("CODUOMP_GRAPHICS_AUTOMATIC"));
            label = automaticLabel;
        }
        multi->cvarList[multi->count] = label;
        multi->cvarValue[multi->count++] = mode->value;
    }

    for (size_t index = 0; index < sizeof(retainedModes) / sizeof(retainedModes[0]); ++index) {
        const float mode = retainedModes[index];
        int32_t entry;

        for (entry = 0; entry < multi->count; ++entry) {
            if (multi->cvarValue[entry] == mode)
                break;
        }
        if (entry < multi->count || multi->count >= MAX_MULTI_CVARS)
            continue;

        int32_t width = config.vidWidth;
        int32_t height = config.vidHeight;
        if (mode == UI_COMPAT_CUSTOM_RESOLUTION_MODE && mode != activeMode) {
            const int32_t customWidth = coduo_crt_atoi(UI_Cvar_VariableString("r_customwidth"));
            const int32_t customHeight = coduo_crt_atoi(UI_Cvar_VariableString("r_customheight"));

            if (customWidth > 0 && customHeight > 0) {
                width = customWidth;
                height = customHeight;
            }
        }
        Com_sprintf(unlistedLabels[index], sizeof(unlistedLabels[index]), "%d x %d", width, height);
        multi->cvarList[multi->count] = unlistedLabels[index];
        multi->cvarValue[multi->count++] = mode;
    }
}

/* NOT_FROM_ORIGINAL_SOURCE: extends the parsed retail graphics menu in memory
 * so no proprietary menu asset is copied into the source distribution. */
void ui_compat_extend_graphics_menu(void)
{
    static const char stageCompatibilityCvars[] =
        "exec \"setfromcvar ui_r_display r_display\"; "
        "exec \"setfromcvar ui_r_aspectMode r_aspectMode\"; ";
    static const char applyCompatibilityCvars[] =
        "exec \"setfromcvar r_display ui_r_display\"; "
        "exec \"setfromcvar r_aspectMode ui_r_aspectMode\"; ";
    static const ui_compat_multi_value_t displayModes[] = {
        { "@CODUOMP_GRAPHICS_WINDOWED", CODUOMP_WINDOW_MODE_WINDOWED },
        { "@CODUOMP_GRAPHICS_FULLSCREEN", CODUOMP_WINDOW_MODE_FULLSCREEN },
        { "@CODUOMP_GRAPHICS_BORDERLESS", CODUOMP_WINDOW_MODE_BORDERLESS },
        { "@CODUOMP_GRAPHICS_EXCLUSIVE", CODUOMP_WINDOW_MODE_EXCLUSIVE }
    };
    static const ui_compat_multi_value_t aspectModes[] = {
        { "@CODUOMP_GRAPHICS_FILL_SCREEN", CODUOMP_ASPECT_MODE_WIDESCREEN },
        { "@CODUOMP_GRAPHICS_LETTERBOX", CODUOMP_ASPECT_MODE_LETTERBOX },
        { "@CODUOMP_GRAPHICS_FIT_SCREEN", CODUOMP_ASPECT_MODE_FIT_SCREEN }
    };
    menuDef_t *const menu = Menus_FindByName("options_graphics");
    menuDef_t *const restartMenu = Menus_FindByName("vid_restart_popmenu");
    menuDef_t *const listenRestartMenu =
        Menus_FindByName("vid_restart_popmenu_listen");
    itemDef_t *resolutionItem;
    itemDef_t *displayModeItem;
    itemDef_t *monitorItem;
    itemDef_t *aspectItem;
    itemDef_t *gammaItem;
    itemDef_t *contrastItem;
    itemDef_t *fovItem;
    editFieldDef_t *contrastRange;
    editFieldDef_t *fovRange;
    ui_compat_multi_value_t resolutionModes[
        sizeof(uiCompatResolutions) / sizeof(uiCompatResolutions[0])];
    ui_compat_multi_value_t monitorValues[MAX_MULTI_CVARS];
    static char monitorLabels[MAX_MULTI_CVARS][32];
    int32_t resolutionModeCount = 0;
    int32_t monitorCount =
        (int32_t)trap_Cvar_VariableValue("r_displayCount");
    int32_t displayModeIndex;
    int32_t gammaLastIndex;
    const uint32_t availableModes = (uint32_t)coduo_crt_atoi(
        UI_Cvar_VariableString("r_availableModes"));

    /* Register the preference before cgame loads without replacing a saved
     * value when the UI reloads. Aspect-based resets belong to menu changes. */
    trap_Cvar_Register(NULL, "cg_fov", "80", CVAR_ARCHIVE);
    if (menu == NULL)
        return;

    resolutionItem =
        ui_compat_find_cvar_item(menu, "ui_r_mode", NULL);
    displayModeItem =
        ui_compat_find_cvar_item(
            menu, "ui_r_fullscreen", &displayModeIndex);
    gammaItem = ui_compat_find_cvar_item(menu, "r_gamma", &gammaLastIndex);
    if (resolutionItem == NULL || displayModeItem == NULL ||
        gammaItem == NULL || gammaItem->typeValidated != ITEM_TYPE_SLIDER ||
        gammaItem->typeData == NULL ||
        menu->itemCount > MAX_MENUITEMS - UI_COMPAT_GRAPHICS_ADDED_ITEM_COUNT) {
        return;
    }
    if (monitorCount < 1)
        monitorCount = 1;
    if (monitorCount > MAX_MULTI_CVARS)
        monitorCount = MAX_MULTI_CVARS;
    for (int32_t index = 0; index < monitorCount; ++index) {
        Com_sprintf(
            monitorLabels[index], sizeof(monitorLabels[index]),
            "%s %d", UI_SafeTranslateString("CODUOMP_GRAPHICS_DISPLAY"),
            index + 1);
        monitorValues[index].label = monitorLabels[index];
        monitorValues[index].value = (float)index;
    }
    for (int32_t index = gammaLastIndex + 1;
         index < menu->itemCount; ++index) {
        const itemDef_t *const item = menu->items[index];

        if (item != NULL && item->cvar != NULL &&
            Q_stricmp(item->cvar, "r_gamma") == 0) {
            gammaLastIndex = index;
        }
    }

    resolutionModes[resolutionModeCount++] = (ui_compat_multi_value_t) {
        uiCompatResolutions[0].label, uiCompatResolutions[0].value
    };
    for (size_t index = 1;
         index < sizeof(uiCompatResolutions) /
                     sizeof(uiCompatResolutions[0]); ++index) {
        const int32_t mode = (int32_t)uiCompatResolutions[index].value;

        if ((availableModes & (UINT32_C(1) << mode)) != 0)
            resolutionModes[resolutionModeCount++] =
                (ui_compat_multi_value_t) {
                    uiCompatResolutions[index].label,
                    uiCompatResolutions[index].value
                };
    }
    ui_compat_set_numeric_multi(
        resolutionItem, resolutionModes, resolutionModeCount);
    ui_compat_set_numeric_multi(
        displayModeItem, displayModes,
        (int32_t)(sizeof(displayModes) / sizeof(displayModes[0])));
    displayModeItem->text =
        String_Alloc("@CODUOMP_GRAPHICS_DISPLAY_MODE");

    /* The stock graphics page stages every restart-sensitive control in a
     * ui_r_* cvar, reveals Apply on change, and commits only in the restart
     * confirmation popup. Keep the compatibility control in that flow. */
    menu->onOpen = ui_compat_prepend_menu_script(
        stageCompatibilityCvars, menu->onOpen);
    ui_compat_prepend_named_item_actions(
        restartMenu, "yes", applyCompatibilityCvars);
    ui_compat_prepend_named_item_actions(
        listenRestartMenu, "ok", applyCompatibilityCvars);
    if (listenRestartMenu != NULL) {
        listenRestartMenu->onESC = ui_compat_prepend_menu_script(
            applyCompatibilityCvars, listenRestartMenu->onESC);
    }

    /* Make two control rows below Fullscreen and two below Brightness,
     * retaining room for the language row and stock Apply controls. */
    for (int32_t index = 0; index < menu->itemCount; ++index) {
        itemDef_t *const item = menu->items[index];

        if (item->window.rectClient.y >= 110.0f &&
            item->window.rectClient.y <= 185.0f) {
            item->window.rectClient.y += 30.0f;
        } else if (item->window.rectClient.y > 185.0f &&
                   item->window.rectClient.y <= 200.0f) {
            item->window.rectClient.y += 60.0f;
        }
    }

    monitorItem = UI_Alloc(sizeof(*monitorItem));
    memcpy(monitorItem, displayModeItem, sizeof(*monitorItem));
    monitorItem->window.name = String_Alloc("coduomp_monitor");
    monitorItem->window.rectClient.y = 110.0f;
    monitorItem->text = String_Alloc("@CODUOMP_GRAPHICS_MONITOR");
    monitorItem->cvar = String_Alloc("ui_r_display");
    monitorItem->action =
        String_Alloc("play \"mouse_click\" ; show graphicsapply ; ");
    monitorItem->parent = menu;
    ui_compat_set_numeric_multi(
        monitorItem, monitorValues, monitorCount);

    aspectItem = UI_Alloc(sizeof(*aspectItem));
    memcpy(aspectItem, displayModeItem, sizeof(*aspectItem));
    aspectItem->window.name = String_Alloc("coduomp_aspect_mode");
    aspectItem->window.rectClient.y = 125.0f;
    aspectItem->text =
        String_Alloc("@CODUOMP_GRAPHICS_GAMEPLAY_VIEW");
    aspectItem->cvar = String_Alloc("ui_r_aspectMode");
    aspectItem->action =
        String_Alloc("play \"mouse_click\" ; show graphicsapply ; ");
    aspectItem->parent = menu;
    ui_compat_set_numeric_multi(
        aspectItem, aspectModes,
        (int32_t)(sizeof(aspectModes) / sizeof(aspectModes[0])));

    /* Contrast uses the live brightness output path. Disabling color
     * correction leaves the preference saved but disables this control. */
    contrastItem = ui_compat_clone_menu_item(gammaItem, menu);
    contrastRange = UI_Alloc(sizeof(*contrastRange));
    memcpy(contrastRange, gammaItem->typeData, sizeof(*contrastRange));
    contrastRange->defVal = CODUOMP_CONTRAST_DEFAULT;
    contrastRange->minVal = CODUOMP_CONTRAST_MINIMUM;
    contrastRange->maxVal = CODUOMP_CONTRAST_MAXIMUM;
    contrastItem->window.name = String_Alloc("coduomp_contrast");
    contrastItem->window.rectClient.y = 230.0f;
    contrastItem->text = String_Alloc("@CODUOMP_GRAPHICS_CONTRAST");
    contrastItem->cvar = String_Alloc("r_contrast");
    contrastItem->cvarTest = String_Alloc("r_gammaMode");
    contrastItem->enableCvar = String_Alloc("0");
    contrastItem->cvarFlags = ITEM_CVAR_DISABLE;
    contrastItem->action = String_Alloc("play \"mouse_click\"; ");
    contrastItem->typeData = contrastRange;

    /* cg_fov directly stores the unzoomed horizontal view angle. Expose the
     * useful 80..120 range; refresh derives defVal from the staged effective
     * aspect, and the shared slider input uses it for right-click reset. */
    fovItem = ui_compat_clone_menu_item(gammaItem, menu);
    fovRange = UI_Alloc(sizeof(*fovRange));
    memcpy(fovRange, gammaItem->typeData, sizeof(*fovRange));
    fovRange->defVal = uiCompatMinimumFov;
    fovRange->minVal = uiCompatMinimumFov;
    fovRange->maxVal = uiCompatMaximumFov;
    fovItem->window.name = String_Alloc("coduomp_field_of_view");
    fovItem->window.rectClient.y = 245.0f;
    fovItem->text = String_Alloc("@CODUOMP_GRAPHICS_FIELD_OF_VIEW");
    fovItem->cvar = String_Alloc("cg_fov");
    fovItem->cvarTest = NULL;
    fovItem->enableCvar = NULL;
    fovItem->cvarFlags = 0;
    fovItem->action = String_Alloc("play \"mouse_click\"; ");
    fovItem->typeData = fovRange;

    for (int32_t index = menu->itemCount;
         index > gammaLastIndex + 1; --index) {
        menu->items[index] = menu->items[index - 1];
    }
    menu->items[gammaLastIndex + 1] = fovItem;
    menu->itemCount += 1;

    for (int32_t index = menu->itemCount; index > gammaLastIndex + 1; --index) {
        menu->items[index] = menu->items[index - 1];
    }
    menu->items[gammaLastIndex + 1] = contrastItem;
    menu->itemCount += 1;

    for (int32_t index = menu->itemCount;
         index > displayModeIndex + 1; --index) {
        menu->items[index] = menu->items[index - 1];
    }
    menu->items[displayModeIndex + 1] = aspectItem;
    menu->itemCount += 1;

    for (int32_t index = menu->itemCount;
         index > displayModeIndex + 1; --index) {
        menu->items[index] = menu->items[index - 1];
    }
    menu->items[displayModeIndex + 1] = monitorItem;
    menu->itemCount += 1;
    uiCompatPreviousGraphicsAspectValid = qfalse;
    Menu_UpdatePosition(menu);
}

/* NOT_FROM_ORIGINAL_SOURCE: completes the music-volume row left commented out
 * in the retail sound asset. The existing slider supplies its styling and
 * range; the quality/provider rows move into the asset's available space. */
void ui_compat_extend_sound_menu(void)
{
    menuDef_t *const menu = Menus_FindByName("options_sound");
    itemDef_t *effectsItem;
    itemDef_t *qualityItem;
    itemDef_t *providerItem;
    itemDef_t *musicItem;
    editFieldDef_t *musicRange;
    int32_t effectsIndex;

    if (menu == NULL || menu->itemCount >= MAX_MENUITEMS)
        return;

    effectsItem = ui_compat_find_cvar_item(
        menu, "mss_volume", &effectsIndex);
    qualityItem = ui_compat_find_cvar_item(
        menu, "ui_mss_khz", NULL);
    providerItem = ui_compat_find_cvar_item(
        menu, "ui_mss_3d_provider", NULL);
    if (effectsItem == NULL || qualityItem == NULL ||
        providerItem == NULL ||
        effectsItem->typeValidated != ITEM_TYPE_SLIDER ||
        effectsItem->typeData == NULL) {
        return;
    }

    effectsItem->text = String_Alloc("@CODUOMP_EFFECTS_VOLUME");

    musicItem = ui_compat_clone_menu_item(effectsItem, menu);
    musicRange = UI_Alloc(sizeof(*musicRange));
    memcpy(musicRange, effectsItem->typeData, sizeof(*musicRange));
    musicItem->window.name = String_Alloc("coduomp_music_volume");
    musicItem->window.rectClient.y =
        effectsItem->window.rectClient.y + 30.0f;
    musicItem->type = ITEM_TYPE_SLIDER;
    musicItem->typeValidated = ITEM_TYPE_SLIDER;
    musicItem->typeData = musicRange;
    musicItem->text = String_Alloc("@CODUOMP_MUSIC_VOLUME");
    musicItem->cvar = String_Alloc("musicVolume");

    qualityItem->window.rectClient.y += 30.0f;
    providerItem->window.rectClient.y += 30.0f;
    for (int32_t index = menu->itemCount;
         index > effectsIndex + 1; --index) {
        menu->items[index] = menu->items[index - 1];
    }
    menu->items[effectsIndex + 1] = musicItem;
    ++menu->itemCount;
    Menu_UpdatePosition(menu);
}

/* NOT_FROM_ORIGINAL_SOURCE: adds improved bindings without copying or replacing
 * the proprietary options_misc asset. The screenshot row supplies the
 * established multiplayer control styling, and adjacent single-player rows
 * are hidden because ui_multiplayer is a read-only one in this module. */
void ui_compat_extend_misc_binding_menu(void)
{
    menuDef_t *const menu = Menus_FindByName("options_misc");
    itemDef_t *screenshotItem;
    itemDef_t *consoleItem;
    itemDef_t *recordDemoItem;
    int32_t screenshotIndex;
    int32_t insertionIndex;
    int32_t missingItemCount;

    if (menu == NULL)
        return;

    missingItemCount =
        (ui_compat_find_cvar_item(menu, "toggleconsole", NULL) == NULL) +
        (ui_compat_find_cvar_item(menu, "togglerecord", NULL) == NULL);
    if (missingItemCount == 0 ||
        menu->itemCount > MAX_MENUITEMS - missingItemCount)
        return;

    screenshotItem = ui_compat_find_cvar_item(
        menu, "screenshotjpeg", &screenshotIndex);
    if (screenshotItem == NULL)
        return;

    insertionIndex = screenshotIndex + 1;
    if (ui_compat_find_cvar_item(menu, "toggleconsole", NULL) == NULL) {
        consoleItem = ui_compat_clone_menu_item(screenshotItem, menu);
        consoleItem->window.name = String_Alloc("coduomp_open_console");
        consoleItem->window.rectClient.y += 15.0f;
        consoleItem->text = String_Alloc("Open Console");
        consoleItem->cvar = String_Alloc("toggleconsole");

        for (int32_t index = menu->itemCount;
             index > insertionIndex; --index) {
            menu->items[index] = menu->items[index - 1];
        }
        menu->items[insertionIndex++] = consoleItem;
        ++menu->itemCount;
    }

    if (ui_compat_find_cvar_item(menu, "togglerecord", NULL) == NULL) {
        recordDemoItem = ui_compat_clone_menu_item(screenshotItem, menu);
        recordDemoItem->window.name = String_Alloc("coduomp_record_demo");
        recordDemoItem->window.rectClient.y += 30.0f;
        recordDemoItem->text = String_Alloc("Record Demo");
        recordDemoItem->cvar = String_Alloc("togglerecord");

        for (int32_t index = menu->itemCount;
             index > insertionIndex; --index) {
            menu->items[index] = menu->items[index - 1];
        }
        menu->items[insertionIndex] = recordDemoItem;
        ++menu->itemCount;
    }
    Menu_UpdatePosition(menu);
}

/* NOT_FROM_ORIGINAL_SOURCE: creates an Advanced System page and navigation
 * entry entirely from parsed menu records. This keeps the server-cache option
 * independent of, and absent from, the user's proprietary game assets. */
void ui_compat_extend_advanced_menu(void)
{
    static const char closeAdvancedMenu[] =
        "close options_advanced; ";
    static const char openAdvancedMenu[] =
        "play \"mouse_click\"; "
        "close options_shoot; close options_move; close options_misc; "
        "close options_look; close options_graphics; close options_sound; "
        "close options_performance; close options_view; "
        "close options_defaults; close options_driverinfo; "
        "close options_credits; close options_multi; "
        "close options_graphics_defaults; "
        "close options_control_defaults; open options_advanced; ";
    enum {
        UI_COMPAT_ADVANCED_TEMPLATE_ITEM_COUNT = 4
    };
    menuDef_t *const optionsMenu = Menus_FindByName("options_menu");
    menuDef_t *const performanceMenu =
        Menus_FindByName("options_performance");
    itemDef_t *performanceNavigation;
    itemDef_t *serverCacheItem;
#if defined(_WIN32)
    itemDef_t *rawInputItem;
#endif
    itemDef_t *advancedNavigation;
    itemDef_t *controlTemplate;
    menuDef_t *advancedMenu;
    int32_t performanceNavigationIndex;

    if (optionsMenu == NULL || performanceMenu == NULL ||
        Menus_FindByName("options_advanced") != NULL ||
        menuCount >= MAX_MENUS ||
        optionsMenu->itemCount >= MAX_MENUITEMS ||
        performanceMenu->itemCount <
            UI_COMPAT_ADVANCED_TEMPLATE_ITEM_COUNT) {
        return;
    }

    performanceNavigation = ui_compat_find_action_item(
        optionsMenu, "open options_performance",
        &performanceNavigationIndex);
    controlTemplate = ui_compat_find_cvar_item(
        performanceMenu, "r_swapinterval", NULL);
    if (performanceNavigation == NULL || controlTemplate == NULL)
        return;

    advancedMenu = &Menus[menuCount];
    memcpy(advancedMenu, performanceMenu, sizeof(*advancedMenu));
    advancedMenu->window.name = String_Alloc("options_advanced");
    advancedMenu->window.flags &= ~(WINDOW_MOUSEOVER | WINDOW_HASFOCUS |
                                    WINDOW_VISIBLE | WINDOW_MOUSEOVERTEXT);
    advancedMenu->itemCount = 0;
    advancedMenu->cursorItem = -1;
    advancedMenu->onOpen = NULL;
    advancedMenu->onClose = NULL;
    memset(advancedMenu->items, 0, sizeof(advancedMenu->items));

    for (int32_t index = 0;
         index < UI_COMPAT_ADVANCED_TEMPLATE_ITEM_COUNT; ++index) {
        advancedMenu->items[index] = ui_compat_clone_menu_item(
            performanceMenu->items[index], advancedMenu);
        ++advancedMenu->itemCount;
    }
    advancedMenu->items[UI_COMPAT_ADVANCED_TEMPLATE_ITEM_COUNT - 1]->text =
        String_Alloc("@CODUOMP_ADVANCED");

    serverCacheItem =
        ui_compat_clone_menu_item(controlTemplate, advancedMenu);
    serverCacheItem->window.name = String_Alloc("coduomp_server_cache");
    serverCacheItem->window.rectClient.y = 40.0f;
    serverCacheItem->text = String_Alloc("@CODUOMP_SERVER_CACHE");
    serverCacheItem->cvar = String_Alloc("cl_serverCache");
    serverCacheItem->action = String_Alloc("play \"mouse_click\"; ");
    advancedMenu->items[advancedMenu->itemCount] = serverCacheItem;
    ++advancedMenu->itemCount;

#if defined(_WIN32)
    rawInputItem =
        ui_compat_clone_menu_item(controlTemplate, advancedMenu);
    rawInputItem->window.name = String_Alloc("coduomp_raw_input");
    rawInputItem->window.rectClient.y = 70.0f;
    rawInputItem->text = String_Alloc("@CODUOMP_RAW_INPUT_ACTIVE");
    rawInputItem->cvar = String_Alloc("in_rawInput");
    rawInputItem->action = String_Alloc("play \"mouse_click\"; ");
    advancedMenu->items[advancedMenu->itemCount] = rawInputItem;
    ++advancedMenu->itemCount;
#endif
    Menu_UpdatePosition(advancedMenu);
    ++menuCount;

    /* Existing navigation scripts know only the retail pages. Close the new
     * panel before any of them opens its destination, and close it when the
     * parent options menu itself leaves the stack. */
    for (int32_t index = 0; index < optionsMenu->itemCount; ++index) {
        itemDef_t *const item = optionsMenu->items[index];

        if (item != NULL && item->action != NULL &&
            strstr(item->action, "open options_") != NULL) {
            item->action = ui_compat_prepend_menu_script(
                closeAdvancedMenu, item->action);
        }
    }
    optionsMenu->onClose = ui_compat_prepend_menu_script(
        closeAdvancedMenu, optionsMenu->onClose);

    /* Reset System Defaults and the developer-only Driver Info entry occupy
     * the two rows after Performance in the retail menu. Make room for the
     * requested Advanced row without moving the fixed Back entry. */
    for (int32_t index = 0; index < optionsMenu->itemCount; ++index) {
        itemDef_t *const item = optionsMenu->items[index];

        if (item != NULL && item->action != NULL &&
            (strstr(item->action, "open options_graphics_defaults") != NULL ||
             strstr(item->action, "open options_driverinfo") != NULL)) {
            item->window.rectClient.y += 15.0f;
        }
    }

    advancedNavigation = ui_compat_clone_menu_item(
        performanceNavigation, optionsMenu);
    advancedNavigation->window.name =
        String_Alloc("coduomp_advanced_options");
    advancedNavigation->window.rectClient.y += 15.0f;
    advancedNavigation->text = String_Alloc("@CODUOMP_ADVANCED");
    advancedNavigation->action = String_Alloc(openAdvancedMenu);

    for (int32_t index = optionsMenu->itemCount;
         index > performanceNavigationIndex + 1; --index) {
        optionsMenu->items[index] = optionsMenu->items[index - 1];
    }
    optionsMenu->items[performanceNavigationIndex + 1] =
        advancedNavigation;
    ++optionsMenu->itemCount;
    Menu_UpdatePosition(optionsMenu);
}

/* NOT_FROM_ORIGINAL_SOURCE: replaces the parsed retail main-menu version
 * text in memory while retaining shortversion=1.51 for network compatibility
 * and leaving the proprietary menu asset unchanged. */
void ui_compat_brand_main_menu_version(void)
{
    menuDef_t *const menu = Menus_FindByName("main");

    if (menu == NULL)
        return;

    for (int32_t index = 0; index < menu->itemCount; ++index) {
        itemDef_t *const item = menu->items[index];

        if (item != NULL && item->window.name != NULL &&
            item->cvar != NULL &&
            Q_stricmp(item->window.name,
                      "background_version_display") == 0 &&
            Q_stricmp(item->cvar, "shortversion") == 0) {
            item->text = String_Alloc(CODUOMP_DISPLAY_LABEL);
            item->textRect.w = 0.0f;
            item->textRect.h = 0.0f;
            break;
        }
    }
}

/* NOT_FROM_ORIGINAL_SOURCE: removes the retail Single Player launcher from
 * the normal recovered client's parsed main menu. The replacement client has
 * no single-player executable to launch, and the proprietary menu asset stays
 * unchanged. */
void ui_compat_remove_single_player_menu_item(void)
{
    menuDef_t *const menu = Menus_FindByName("main");
    float vacatedRowY = 0.0f;
    qboolean removed = qfalse;

    if (menu == NULL)
        return;

    for (int32_t index = 0; index < menu->itemCount; ++index) {
        itemDef_t *const item = menu->items[index];

        if (item == NULL || item->text == NULL ||
            Q_stricmp(item->text, "@MENU_SINGLE_PLAYER") != 0) {
            continue;
        }

        vacatedRowY = item->window.rectClient.y;
        for (int32_t next = index + 1; next < menu->itemCount; ++next)
            menu->items[next - 1] = menu->items[next];
        --menu->itemCount;
        menu->items[menu->itemCount] = NULL;
        removed = qtrue;
        break;
    }

    if (removed == qfalse)
        return;

    for (int32_t index = 0; index < menu->itemCount; ++index) {
        itemDef_t *const item = menu->items[index];

        if (item != NULL && item->text != NULL &&
            Q_stricmp(item->text, "@MENU_QUIT") == 0 &&
            item->window.rectClient.y > vacatedRowY) {
            item->window.rectClient.y = vacatedRowY;
            break;
        }
    }
    Menu_UpdatePosition(menu);
}
