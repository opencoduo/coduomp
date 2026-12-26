// Source: uo_cgame_mp_x86.dll 0x30030c60..0x30030f10
// Evidence: cgame_mp/mcode/uo_cgame_mp_x86/FUN_30030c60_30030f10.mcode

#include "client/cgame/client_recovered.h"
#include "client/cgame/globals.h"

/*
 * CG_DrawPlayerAmmoValue (0x30030c60) — HUD ammo-count element for the current
 * weapon. Draws the magazine (clip) count and the remaining reserve count inside
 * a rect: for a normal magazine weapon the clip count is drawn left-aligned and
 * the reserve count right-aligned within the rect; for a clip-only weapon (or a
 * weapon whose clip count is unavailable) only the single available count is
 * drawn horizontally centered. Both numbers are clamped to the [0,999] display
 * range and produced through the ring-buffer formatter va().
 *
 * The .mcode header's mechanical name "SpectatorThink" is REJECTED: it is a pure
 * size-match guess (win size 0x2b0 ~ 0x2b1) and is behaviorally wrong. This
 * routine performs no player-movement/think logic; it reads HUD/predicted-player
 * gates, computes ammo counts, and issues the 2D draw traps trap_R_Text_Paint/trap_R_Text_Width.
 * Retail UO routes CG_PLAYER_AMMO_VALUE, CG_PLAYER_AMMOCLIP_VALUE, and
 * CG_PLAYER_AMMO_VALUE_VEHICLE to this handler. The macOS owner-draw jump table
 * routes those same three ids to CG_DrawPlayerAmmoValue, establishing the exact
 * original function name.
 *
 * Non-default register ABI (proven from both callers at 0x3003218a / 0x300321b5):
 *   ECX = viewMode          (0 or 1; selects which entityStateFlags gate applies)
 *   ESI = &rect             (rectDef_t*, only x/y/w consumed)
 *   EBX = drawFontOrScale   (pass-through draw parameter)
 * plus three cdecl stack args (caller cleans 0xc = three dwords):
 *   arg0 (EDX slot) = drawStyleA   (pass-through draw parameter)
 *   arg1 (ECX slot) = drawStyleB   (pass-through draw parameter)
 *   arg2 (EAX slot) = drawColor    (pass-through draw parameter)
 * The four EBX/style/color values are forwarded verbatim into the draw traps;
 * their exact draw-parameter meaning (font handle, scale, style flags, color) is
 * not individually proven here, so they carry role-shaped pass-through names.
 * EBP save/restore, EDI save/restore, and the RET are i386 conventions.
 *
 * Prologue: EBP is zeroed (XOR EBP,EBP) and used as the default reserve/ammo
 * string pointer (NULL) so an un-drawn count is simply a null string.
 */

/* Value clamp used for both counts: the display never shows more than 999. */
enum { CG_AMMO_COUNT_DISPLAY_MAX = 999 }; /* 0x3e7 */

void CG_DrawPlayerAmmoValue(int32_t vehicle /*ECX*/, const rectDef_t *rect /*ESI*/, int32_t font /*EBX*/,
                            int32_t scale /*stack arg0*/, const vec4_t color /*stack arg1*/,
                            int32_t textStyle /*stack arg2*/)
{
    int ammoShown;
    const char *clipStr = NULL; /* S-0x8 */
    int clipShown;
    int32_t ammo;
    const char *ammoStr = NULL; /* EBP, initialized NULL at entry */
    const centity_t *cent;
    int32_t weapon;
    int32_t clip;
    weaponInfo_t *wi;
    int32_t textWidth;
    WIDE_FLOAT rightEdge;
    float x;

    /* EAX at entry: cg.predictedPlayerState.entityStateFlags (0x30483248). */

    /* 0x30030c6b TEST AH,0x60 / JNZ: any scope/zoom-FOV bit set suppresses the
     * whole HUD ammo element. */
    if (cg.predictedPlayerState.entityStateFlags & EF_ZOOM_FOV_MASK) {
        return;
    }

    /* 0x30030c78..0x30030c8e: the EF_IN_VEHICLE (0x100000) gate flips with
     * vehicle. vehicle==0 requires the flag CLEAR; vehicle!=0 requires it SET. */
    if (!vehicle) {
        if (cg.predictedPlayerState.entityStateFlags & EF_IN_VEHICLE) {
            return;
        }
        /* JMP 0x30030c94 with EF_IN_VEHICLE clear */
    } else if (!(cg.predictedPlayerState.entityStateFlags & EF_IN_VEHICLE)) {
        return;
    }

    /* 0x30030c94 CMP EAX,0 / JZ 0x30030cb6: when EF_IN_VEHICLE is set (only reachable via
     * vehicle!=0 here) the element additionally requires a specific vehicle state:
     * vehicleType == 1 and vehiclePosition == 3. When the flag is clear (vehicle==0)
     * this block is skipped. */
    if ((cg.predictedPlayerState.entityStateFlags & EF_IN_VEHICLE) &&
        (cg.predictedPlayerState.vehicleType != 1 || cg.predictedPlayerState.vehiclePosition != 3)) {
        return;
    }

    /* 0x30030cb6: require a current weapon. */
    if (!cg.predictedPlayerState.currentWeapon) {
        return;
    }

    /* 0x30030cc2..0x30030cff: resolve which weapon index to display ammo for.
     * Default is the followed/local snapshot entity's weaponIndex (the
     * centity_t at cg_entities[cg.snap->ps.psClientNum]); but for the active local
     * player, use a valid local weapon selection instead. */

    /* cg_entities base 0x3048c6e0, stride 0x288 (centity_t), indexed by
     * snapshot clientNum (0x30030cc8: [cg.snap+0xe0], IMUL 0x288, ADD base). */
    cent = &cg_entities[cg.snap->ps.psClientNum];
    /* [cg.snap+0x18] PSF_ACTIVE_PLAYER; cg_weaponSelect at 0x3044034c; default [cent+0xcc] */
    if ((cg.snap->ps.playerStateFlags & PSF_ACTIVE_PLAYER) && cg_weaponSelect.integer >= 0 &&
        cg_weaponSelect.integer < bg_numWeapons) {
        weapon = cg_weaponSelect.integer;
    } else {
        weapon = cent->currentState.weapon;
    }

    if (!weapon) {
        return; /* 0x30030cff JZ: no weapon to draw */
    }

    /* 0x30030d0c/0x30030d10: both count-present flags default to shown (1). */
    ammoShown = 1; /* S-0x4 */
    clipShown = 1; /* S-0xc */

    /* 0x30030d14: total reserve+clip ammo usable through this weapon. */
    ammo = BG_GetTotalAmmoReserve(&cg.predictedPlayerState, weapon);

    wi = bg_weaponInfos[weapon]; /* [0x30134cd8 + weapon*4] */

    /* 0x30030d22..0x30030d47: derive the clip (magazine) count. A clip-only weapon
     * (weaponInfo_t.clipRequired != 0) has no separate reserve display, so its clip
     * value is forced to the "unavailable" sentinel -1; otherwise the clip count
     * is the predicted clips[] entry for this weapon's clipIndex. A negative clip
     * count clears the clip-shown flag. */
    if (wi->clipRequired) {
        clip = -1;
    } else {
        clip = cg.predictedPlayerState.clips[wi->clipIndex]; /* [clipIndex*4 + 0x304834f8] */
    }
    if (clip < 0) {
        clipShown = 0;
    }

    /* 0x30030d51: clamp the clip count to the display maximum. */
    if (clip > CG_AMMO_COUNT_DISPLAY_MAX) {
        clip = CG_AMMO_COUNT_DISPLAY_MAX;
    }

    /* 0x30030d5e: a negative total ammo count clears the ammo-shown flag. */
    if (ammo < 0) {
        ammoShown = 0;
    }

    /* 0x30030d6a: clamp the total ammo count to the display maximum. */
    if (ammo > CG_AMMO_COUNT_DISPLAY_MAX) {
        ammo = CG_AMMO_COUNT_DISPLAY_MAX;
    }

    /* 0x30030d7d..0x30030dad: format the two counts into ring-buffer strings. The
     * clip string is a right-justified two-column "%2i"; the reserve/total string
     * is a plain "%i". EBP (ammoStr) is NULL unless the ammo count is shown. */
    if (clipShown) {
        clipStr = va("%2i", clip);
    }
    if (ammoShown) {
        ammoStr = va("%i", ammo);
    }

    /* 0x30030db3..: three draw layouts.
     *   clipShown && ammoShown : clip left-aligned, reserve right-aligned
     *   clipShown && !ammoShown : clip only, centered
     *   !clipShown && ammoShown : reserve only, centered
     *   !clipShown && !ammoShown: nothing
     */
    if (clipShown) {
        if (ammoShown) {
            /* 0x30030dc7 block: left clip + centered "|" separator + right reserve. */

            /* Left-aligned clip string drawn at (rect.x, rect.y). */
            trap_R_Text_Paint(CG_FloatBits(rect->x), CG_FloatBits(rect->y), font, scale, (intptr_t)color,
                              (intptr_t)clipStr, 0, 0, textStyle);

            /* Reserve string width, then right-align it inside the rect:
             * x = rect.w + rect.x - reserveWidth. */
            /* 0x30030de8..0x30030e04 forms and retains the right edge in
             * ST0 across the width callback, then subtracts the returned
             * integer without an intervening binary32 store. */
            rightEdge = (WIDE_FLOAT)rect->w + (WIDE_FLOAT)rect->x;
            textWidth = trap_R_Text_Width(ammoStr, font, scale, 0);
            x = (float)(rightEdge - (WIDE_FLOAT)textWidth);
            trap_R_Text_Paint(CG_FloatBits(x), CG_FloatBits(rect->y), font, scale, (intptr_t)color,
                              (intptr_t)ammoStr, 0, 0, textStyle);

            /* 0x30030e25..0x30030e69: draw the "|" clip/reserve separator centered.
             * After trap_R_Text_Width(ammoStr), 0x30030e0c reloads the caller's
             * color pointer into EBP from the expanded stack.  The separator draw
             * therefore receives the same color as both number draws; EBP no longer
             * holds ammoStr at 0x30030e4f. */
            textWidth = trap_R_Text_Width(cg_ammoCountSeparator, font, scale, 0);
            /* 0x30030e3b FILD textWidth; FSUBR rect->w -- fed straight into the
             * subtract with no FSTP DWORD, so no (float) cast. */
            x = (float)((WIDE_FLOAT)rect->x + ((WIDE_FLOAT)rect->w - (WIDE_FLOAT)textWidth) * 0.5L);
            trap_R_Text_Paint(CG_FloatBits(x), CG_FloatBits(rect->y), font, scale, (intptr_t)color,
                              (intptr_t)cg_ammoCountSeparator, 0, 0, textStyle);
        } else {
            /* 0x30030e72 block: clip only, horizontally centered. */
            textWidth = trap_R_Text_Width(clipStr, font, scale, 0);
            /* 0x30030e8b FILD textWidth; FSUBR rect->w (no FSTP DWORD) -> no cast. */
            x = (float)((WIDE_FLOAT)rect->x + ((WIDE_FLOAT)rect->w - (WIDE_FLOAT)textWidth) * 0.5L);
            trap_R_Text_Paint(CG_FloatBits(x), CG_FloatBits(rect->y), font, scale, (intptr_t)color,
                              (intptr_t)clipStr, 0, 0, textStyle);
        }
    } else if (ammoShown) {
        /* 0x30030ebf block: reserve/total only, horizontally centered. */
        textWidth = trap_R_Text_Width(ammoStr, font, scale, 0);
        /* 0x30030edc FILD textWidth; FSUBR rect->w (no FSTP DWORD) -> no cast. */
        x = (float)((WIDE_FLOAT)rect->x + ((WIDE_FLOAT)rect->w - (WIDE_FLOAT)textWidth) * 0.5L);
        trap_R_Text_Paint(CG_FloatBits(x), CG_FloatBits(rect->y), font, scale, (intptr_t)color,
                          (intptr_t)ammoStr, 0, 0, textStyle);
    }
}
