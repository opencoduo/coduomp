#include "q_shared.h"

#include "client/cgame.h"
#include "scripting/script_runtime.h"
#include "server/server.h"
#include "system_console.h"
#include "system_process_lock.h"

#include <setjmp.h>

#if defined(_WIN32)
#include <windows.h>
#endif

enum {
    COM_STATMON_FPS_ENTRY = 0,
    COM_STATMON_FILE_ENTRY = 1,
    COM_STATMON_WARNING_DURATION_MSEC = 3000,
    COM_STATMON_SLOW_FRAME_MSEC = 33,
    COM_CONSOLE_VISIBLE = 1
};

/* Original common-frame bookkeeping. These are private to Com_Frame in the
 * Windows executable; addresses are retained only as binary evidence. */
static int32_t comPreviousEventTime;        /* original 0x00980230 */
static int32_t prevFrameTime; /* original 0x00981e80 */
static int32_t com_frameNumber;              /* original 0x049290a0 */

/* Source: CoDUOMP.exe 0x0043c580..0x0043c9e5.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_0043c580_0043c9e6.mcode.
 * Name and source-level boundaries: exact same-module Mac symbol Com_Frame.
 * The Windows optimizer inlines Com_WriteConfiguration, the millisecond clock,
 * and the dedicated-mode Sys_ShowConsole call; the maintained source uses
 * their recovered APIs. */
void Com_Frame(void)
{
    int32_t frameStartTime;
    int32_t serverStartTime;
    int32_t clientStartTime;
    int32_t frameEndTime;
    int32_t postServerTime;
    int32_t minimumMsec;
    int32_t msec;
    int32_t realMsec;
    int32_t scaledMsec;

    if (setjmp(abortframe) != 0) {
        Com_ErrorCleanup();
        return;
    }

    frameStartTime = 0;
    serverStartTime = 0;
    postServerTime = 0;
    clientStartTime = 0;
    frameEndTime = 0;

    Com_WriteConfiguration();

    if (com_statmon->integer != 0 && fs_fileAccess != qfalse) {
        StatMon_Warning(COM_STATMON_FILE_ENTRY,
                        COM_STATMON_WARNING_DURATION_MSEC,
                        "gfx/2d/warning@file.jpg");
        fs_fileAccess = qfalse;
    }

    if (com_viewlog->modified != qfalse) {
        if (dedicated->value == 0.0f)
            Sys_ShowConsole(com_viewlog->integer, qfalse);
        com_viewlog->modified = qfalse;
    }

    SetAnimCheck(com_animCheck->integer);

    if (com_speeds->integer != 0)
        frameStartTime = (int32_t)Sys_Milliseconds();

    minimumMsec = 1;
    if (com_maxfps->integer > 0 && dedicated->integer == 0)
        minimumMsec = 1000 / com_maxfps->integer;

    do {
        com_frameTime = Com_EventLoop();
        if (comPreviousEventTime > com_frameTime)
            comPreviousEventTime = com_frameTime;
        msec = com_frameTime - comPreviousEventTime;
    } while (msec < minimumMsec);

    Cbuf_Execute();
    /* NOT_FROM_ORIGINAL_SOURCE: a server-selected mod can be torn down
     * by a command executed above. Finish its frontend restart only after the
     * stock command tokenizer's global argument storage is no longer live. */
    coduomp_client_complete_server_mod_teardown();
    comPreviousEventTime = com_frameTime;

    realMsec = Com_ClampMsec(msec);
    scaledMsec = Com_ModifyMsec(realMsec);

    if (com_speeds->integer != 0)
        serverStartTime = (int32_t)Sys_Milliseconds();

    SV_Frame(realMsec);

    if (dedicated->modified != qfalse) {
        const int32_t previousDedicated = dedicated->integer;
        (void)Cvar_Get("dedicated", "0", 0);
        dedicated->modified = qfalse;

        if (dedicated->integer == 0) {
            qboolean processLockAvailable = qtrue;
#if defined(_WIN32)
            processLockAvailable = Sys_CheckProcessLock();
#endif
            if (processLockAvailable == qfalse) {
                Com_Printf(
                    "cannot become non-dedicated, since a non-dedicated "
                    "game is already running\n");
                Cvar_Set("dedicated", va("%i", previousDedicated));
                (void)Cvar_Get("dedicated", "1", 0);
                dedicated->modified = qfalse;
            } else {
                SV_RemoveDedicatedCommands();
                CL_Init();
                CL_StartHunkUsers();
                Sys_ShowConsole(com_viewlog->integer, qfalse);
            }
        } else {
            CL_Shutdown();
            Sys_ShowConsole(COM_CONSOLE_VISIBLE, qtrue);
#if defined(_WIN32)
            Sys_DeleteProcessLockFile();
#endif
            SV_AddDedicatedCommands();
        }
    }

    if (com_speeds->integer != 0)
        postServerTime = (int32_t)Sys_Milliseconds();

    if (dedicated->integer == 0) {
        (void)Com_EventLoop();
        Cbuf_Execute();
        coduomp_client_complete_server_mod_teardown();

        if (com_speeds->integer != 0)
            clientStartTime = (int32_t)Sys_Milliseconds();

        CL_Frame(scaledMsec, realMsec);

        if (com_statmon->integer || com_speeds->integer) {
            const int32_t previousFrameTime = prevFrameTime;
            prevFrameTime = (int32_t)Sys_Milliseconds();

            if (com_statmon->integer && prevFrameTime - previousFrameTime > COM_STATMON_SLOW_FRAME_MSEC &&
                previousFrameTime) {
                StatMon_Warning(COM_STATMON_FPS_ENTRY,
                                COM_STATMON_WARNING_DURATION_MSEC,
                                "gfx/2d/warning@fps.jpg");
            }

            if (com_speeds->integer)
                frameEndTime = prevFrameTime;
        }
    } else if (com_speeds->integer != 0) {
        frameEndTime = (int32_t)Sys_Milliseconds();
        clientStartTime = frameEndTime;
    }

    if (com_speeds->integer != 0) {
        int32_t all, sv, ev, cl;

        all = frameEndTime - serverStartTime;
        sv = postServerTime - serverStartTime;
        ev = serverStartTime - frameStartTime + clientStartTime - postServerTime;
        cl = frameEndTime - clientStartTime;
        /* The three renderer/game counters are subtracted from their owning
         * frame phases exactly as in the original instruction sequence. */
        sv -= time_game;
        cl -= time_frontend + time_backend;
        Com_Printf(
            "frame:%i all:%3i sv:%3i ev:%3i cl:%3i "
            "gm:%3i rf:%3i bk:%3i\n",
            com_frameNumber, all, sv, ev, cl,
            time_game, time_frontend, time_backend);
    }

    ++com_frameNumber;
}
