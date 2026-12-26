#include "server_client_maintenance.h"

#include "qcommon/qcommon_runtime_types.h"
#include "server_client_message.h"

#include <stdint.h>

enum {
    SERVER_MAX_PING = 999,
    SERVER_TIMEOUT_SECONDS_TO_MSEC = 1000,
    SERVER_TIMEOUT_DROP_SCANS = 5
};

extern serverStatic_t svs;
extern cvar_t *sv_maxclients;
extern cvar_t *sv_timeout;
extern cvar_t *sv_zombietime;
extern cvar_t *cl_paused;
extern cvar_t *sv_paused;

void Com_DPrintf(const char *format, ...);
/*
 * Complete periodic client ping, timeout, and pause-maintenance cluster
 * shared by the Windows client engine and Linux dedicated engine:
 *
 * Function                    Windows       Linux
 * SV_CalcPings                0x00462d50    0x08094cad
 * SV_CheckTimeouts            0x00462ec0    0x08094e0d
 * SV_CheckPaused              0x00462fb0    0x08094f3a
 *
 * The client-state gates, 32-frame ping sample, 999 clamp, timeout/zombie
 * aging, five-scan grace period, and single-connected-client pause rule agree.
 * The supporting Mac client exports the same canonical names.
 */

/* Source: CoDUOMP.exe 0x00462d50..0x00462e54.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_00462d50_00462e55.mcode.
 * Name and source structure: exact same-module Mac symbol SV_CalcPings. */
void SV_CalcPings(void)
{
    int32_t clientNum, frameIndex;
    client_t *client;
    int32_t pingTotal, pingSamples;
    int32_t delta;

    for (clientNum = 0; clientNum < sv_maxclients->integer; clientNum++) {
        client = &svs.clients[clientNum];
        if (client->state != CS_ACTIVE) {
            client->ping = SERVER_MAX_PING;
            continue;
        }
        if (!client->gentity) {
            client->ping = SERVER_MAX_PING;
            continue;
        }

        pingTotal = 0;
        pingSamples = 0;
        for (frameIndex = 0; frameIndex < SERVER_CLIENT_SNAPSHOT_FRAME_COUNT; frameIndex++) {
            if (client->snapshotFrames[frameIndex].messageAcknowledgedTime <= 0)
                continue;
            delta = client->snapshotFrames[frameIndex].messageAcknowledgedTime - client->snapshotFrames[frameIndex].messageSentTime;
            pingSamples++;
            pingTotal += delta;
        }
        if (!pingSamples) {
            client->ping = SERVER_MAX_PING;
        } else {
            client->ping = pingTotal / pingSamples;
            if (client->ping > SERVER_MAX_PING)
                client->ping = SERVER_MAX_PING;
        }
    }
}

/* Source: CoDUOMP.exe 0x00462ec0..0x00462faf.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_00462ec0_00462fb0.mcode.
 * Name and source structure: exact same-module Mac symbol SV_CheckTimeouts. */
void SV_CheckTimeouts(void)
{
    int32_t clientNum;
    client_t *client;
    int32_t timeoutLimit;
    int32_t zombieLimit;

    timeoutLimit = svs.realTime - sv_timeout->integer * SERVER_TIMEOUT_SECONDS_TO_MSEC;
    zombieLimit = svs.realTime - sv_zombietime->integer * SERVER_TIMEOUT_SECONDS_TO_MSEC;

    for (clientNum = 0, client = svs.clients; clientNum < sv_maxclients->integer; clientNum++, client++) {
        if (client->lastPacketTime > svs.realTime)
            client->lastPacketTime = svs.realTime;

        if (client->isTestClient)
            continue;

        if (client->state == CS_ZOMBIE && client->lastPacketTime < zombieLimit) {
            Com_DPrintf("Going from CS_ZOMBIE to CS_FREE for %s\n", client->name);
            client->state = CS_FREE;
        } else if (client->state >= CS_CONNECTED && client->lastPacketTime < timeoutLimit) {
            ++client->timeoutCount;
            if (client->timeoutCount > SERVER_TIMEOUT_DROP_SCANS) {
                SV_DropClient(client, "EXE_TIMEDOUT");
                client->state = CS_FREE;
            }
        } else {
            client->timeoutCount = 0;
        }
    }
}

/* Source: CoDUOMP.exe 0x00462fb0..0x00463004.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_00462fb0_00463005.mcode.
 * Name and source structure: exact same-module Mac symbol SV_CheckPaused. */
qboolean SV_CheckPaused(void)
{
    int32_t connectedClients;
    client_t *client;
    int32_t clientNum;

    if (!cl_paused->integer)
        return qfalse;

    connectedClients = 0;
    for (clientNum = 0, client = svs.clients; clientNum < sv_maxclients->integer; clientNum++, client++) {
        if (client->state >= CS_CONNECTED)
            ++connectedClients;
    }

    if (connectedClients > 1) {
        sv_paused->integer = 0;
        return qfalse;
    }

    sv_paused->integer = 1;
    return qtrue;
}
