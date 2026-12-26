// Source: uo_cgame_mp_x86.dll 0x30034a00..0x30034abf
// Evidence: cgame_mp/mcode/uo_cgame_mp_x86/FUN_30034a00_30034abf.mcode
//
// CG_CheckAmmo — per-frame check that plays the "player_out_of_ammo" local
// warning sound when the viewed player runs low on / out of ammunition, using a
// persistent state so the sound fires only on the transition into the low state.
//
// Name evidence: the sound it plays is the registered "player_out_of_ammo" handle
// (cgs.media.soundOutOfAmmo, 0x3044bbb8 — see globals.c: the registration pass 0x3002b560
// stores syscall-0xc3("player_out_of_ammo") there). The Mac cgame symbol table has
// CG_CheckAmmo for this per-frame warning check; the separate CG_OutOfAmmoChange is
// already recovered at 0x300475f0. The mechanical size-guess "QuatEigenTrace" is
// rejected outright: this function does integer weapon-bit / ammo-sum logic and a
// local-sound call — no quaternion or eigen math whatsoever.
//
// Machine-code notes (every statement is traced to the .mcode):
//   - cg.snap == *(snapshot_t **)0x30459160 (current client snapshot).
//   - The embedded playerState begins at snapshot+0x0c, so snapshot+0x140 is
//     ps.ammo[] (cg.snap->ps.ammo) and snapshot+0x540 is ps.weaponBits[4]
//     (cg.snap->ps.weaponBits) — corroborated by server playerState_s
//     (ammo[128] @ ps+0x134, weaponBits[4] @ ps+0x534).
//   - bg_numWeapons == *(int *)0x30134cd4, bg_weaponInfos == *(weaponInfo_t ***)0x30134cd8.
//   - The per-weapon ammo index is bg_weaponInfos[i]->ammoIndex (weaponInfo_t +0x1e8).
//   - All four psWeaponBits dwords are loaded up front; psWeaponBits[2]/[3] are
//     stored into two stack locals that the rest of the body never re-reads
//     (dead stores preserved as a plain local copy for machine-code fidelity).
//   - The scaling constant is IMUL ...,0x3e8 == *1000; the threshold is
//     CMP ...,0x1388 == 5000 (signed JGE). Both are ordinary integer quantities.
//   - The final state value comes from SETZ CL / INC ECX: (total == 0) ? 2 : 1.
//   - Takes no arguments and cleans its own stack (RET, no imm); void return.

#include "client/cgame/client_recovered.h"
#include "client/cgame/globals.h"

#include <stdint.h>
#include <string.h>

void CG_CheckAmmo(void)
{
    int32_t i;
    uint32_t totalBits;
    int32_t signedTotal;
    uint32_t weapons[WEAPON_BITSET_WORD_COUNT];
    snapshot_t *snap = cg.snap;

    /* Load the 128-bit owned-weapon mask. Only weapons[0] is scanned by the
     * loop below; weapons[1] participates in the early-out guard, and
     * weapons[2]/[3] are copied but not otherwise consumed (the machine code
     * stores them to [ESP+0x10]/[ESP+0x14] and never reads them; dead stores,
     * kept for fidelity). */
    memcpy(weapons, snap->ps.weaponBits, sizeof(weapons));

    /* If the player owns no weapons in the first 64 bits of the mask, do nothing
     * (this early return does not touch cg.lowAmmoWarning). */
    if (!weapons[0] && !weapons[1]) {
        return;
    }

    totalBits = 0u;
    for (i = 1; i < BG_GetNumWeapons(); i++) {
        /* Preserve this recovered boundary's validated input, state, and compatibility invariants. */
        if (!(weapons[0] & (1u << ((uint32_t)i & 31u)))) {
            continue;
        }
        /* IMUL and ADD wrap modulo 2^32, then CMP/JGE interprets the
         * accumulated bits as a signed value. */
        totalBits += 1000u * (uint32_t)snap->ps.ammo[BG_AmmoForWeapon(i)];
        memcpy(&signedTotal, &totalBits, sizeof(signedTotal));
        if (signedTotal >= 5000) {
            /* Enough ammo across owned weapons: clear the warning state. */
            cg.lowAmmoWarning = 0;
            return;
        }
    }

    /* Below threshold. Fire the warning sound only on the transition from the
     * "not warned" state (0). The original CG_PlaySoundAliasByName call receives
     * &cg.snap->ps.psOrigin as the channel object, the registered sound identifier,
     * and the viewed client number. */
    if (cg.lowAmmoWarning == 0) {
        /* NOT_FROM_ORIGINAL_SOURCE: stabilize the nonspatial HUD warning while
         * retaining the viewed player's spatial source and ammo-state logic. */
        cgame_compat_play_local_sound_alias(snap->ps.psClientNum, &snap->ps.psOrigin,
                                           cgs.media.soundOutOfAmmo);
    }

    /* Record the warned state: 2 when completely out of ammo, 1 otherwise. */
    if (totalBits == 0u) {
        cg.lowAmmoWarning = 2;
    } else {
        cg.lowAmmoWarning = 1;
    }
}
