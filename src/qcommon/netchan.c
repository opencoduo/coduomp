#include "netchan.h"

#include "net_text.h"
#include "q_command.h"
#include "q_cvar.h"
#include "q_shared_types.h"
#include "q_string.h"
#include "qcommon_limits.h"

#include <stdint.h>
#include <string.h>

enum {
    NETCHAN_SEQUENCE_HEADER_BYTES = sizeof(int32_t),
    NETCHAN_FIRST_OUTGOING_SEQUENCE = 1
};

void Com_Error(errorParm_t code, const char *format, ...);
void Com_Printf(const char *format, ...);

/* This original string table is consumed by both the transport and profile
 * subsystems.  CoDUOMP.exe stores it at 0x005c5cd0; coduo_lnxded stores it at
 * 0x080f0940. */
const char *const net_profileSocketNames[NET_PROFILE_SOCKET_NAME_COUNT] = {
    "client", "server"
};

/*
 * Complete reliable-channel framing and fragment-reassembly subsystem.
 * Windows and Linux agree on the record transitions, packet bytes, fragment
 * limits, diagnostic gates, and profiling calls:
 *
 *   Netchan_Init
 *     CoDUOMP.exe   0x0044d470..0x0044d529
 *     coduo_lnxded  0x08083e5f..0x08083f56
 *   Netchan_Setup
 *     CoDUOMP.exe   0x0044d530..0x0044d58a
 *     coduo_lnxded  0x08083f57..0x08083fcf
 *   Netchan_TransmitNextFragment
 *     CoDUOMP.exe   0x0044d590..0x0044d787
 *     coduo_lnxded  0x08083fd0..0x080841cd
 *   Netchan_Transmit
 *     CoDUOMP.exe   0x0044d790..0x0044d96f
 *     coduo_lnxded  0x080841ce..0x08084377
 *   Netchan_Process
 *     CoDUOMP.exe   0x0044d970..0x0044dd44
 *     coduo_lnxded  0x08084378..0x08084801
 *
 * Windows's optimized fragment constructors inline MSG_Init's state setup;
 * Linux calls MSG_Init.  Linux also calls the identity body at 0x08085130
 * before rewriting the completed sequence dword, whereas Windows stores the
 * same dword directly.  Neither compiler realization changes the packet.
 */

void Netchan_Init(int32_t port)
{
    showpackets = Cvar_Get("showpackets", "0", CVAR_TEMP);
    showdrop = Cvar_Get("showdrop", "0", CVAR_TEMP);
    qport = Cvar_Get("net_qport", va("%i", (int32_t)((uint32_t)port & UINT16_MAX)), CVAR_INIT);
    net_profile = Cvar_Get("net_profile", "0", CVAR_TEMP);
    net_showprofile = Cvar_Get("net_showprofile", "0", CVAR_TEMP);
    net_lanauthorize = Cvar_Get("net_lanauthorize", "0", CVAR_NONE);
    Cmd_AddCommand("net_dumpprofile", Net_DumpProfile_f);
}

void Netchan_Setup(netsrc_t source, netchan_t *channel,
                   netadr_t address, int32_t qport)
{
    memset(channel, 0, sizeof(*channel));
    channel->sock = source;
    channel->remoteAddress = address;
    channel->qport = qport;
    channel->incomingSequence = 0;
    channel->outgoingSequence = NETCHAN_FIRST_OUTGOING_SEQUENCE;
    NetProf_PrepProfiling(&channel->profile);
}

void Netchan_TransmitNextFragment(netchan_t *channel)
{
    msg_t message;
    uint8_t packetData[NETCHAN_PACKET_BUFFER_SIZE];
    int32_t fragmentLength;

    NetProf_PrepProfiling(&channel->profile);
    MSG_Init(&message, packetData, (int32_t)sizeof(packetData));
    MSG_WriteLong(&message, (int32_t)((uint32_t)channel->outgoingSequence | UINT32_C(0x80000000)));
    if (channel->sock == NS_CLIENT) {
        MSG_WriteShort(&message, qport->integer);
    }

    fragmentLength = NETCHAN_FRAGMENT_SIZE;
    if (channel->unsentFragmentStart + NETCHAN_FRAGMENT_SIZE > channel->unsentLength) {
        fragmentLength = channel->unsentLength - channel->unsentFragmentStart;
    }

    MSG_WriteShort(&message, channel->unsentFragmentStart);
    MSG_WriteShort(&message, fragmentLength);
    MSG_WriteData(&message, channel->unsentBuffer + channel->unsentFragmentStart, fragmentLength);

    NET_SendPacket(channel->sock, message.cursize, message.data, channel->remoteAddress);
    NetProf_NewSendPacket(channel, message.cursize, qtrue);

    if (showpackets->integer != 0) {
        Com_Printf("%s send %4i : s=%i fragment=%i,%i\n", net_profileSocketNames[channel->sock], message.cursize,
                   channel->outgoingSequence - 1, channel->unsentFragmentStart, fragmentLength);
    }

    channel->unsentFragmentStart += fragmentLength;
    if (channel->unsentFragmentStart == channel->unsentLength && fragmentLength != NETCHAN_FRAGMENT_SIZE) {
        /* Preserve this recovered boundary's validated input, state, and compatibility invariants. */
        ++channel->outgoingSequence;
        channel->unsentFragments = qfalse;
    }
}

void Netchan_Transmit(netchan_t *channel, int32_t length, const void *data)
{
    msg_t message;
    uint8_t packetData[NETCHAN_PACKET_BUFFER_SIZE];

    /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
    if (length < 0 || length > MAX_MSGLEN) {
        Com_Error(ERR_DROP, "\x15" "Netchan_Transmit: length = %i", length);
        return;
    }

    channel->unsentFragmentStart = 0;
    if (length >= NETCHAN_FRAGMENT_SIZE) {
        channel->unsentFragments = qtrue;
        channel->unsentLength = length;
        memcpy(channel->unsentBuffer, data, (size_t)length);
        Netchan_TransmitNextFragment(channel);
        return;
    }

    NetProf_PrepProfiling(&channel->profile);
    MSG_Init(&message, packetData, (int32_t)sizeof(packetData));
    MSG_WriteLong(&message, channel->outgoingSequence);
    /* Preserve this recovered boundary's validated input, state, and compatibility invariants. */
    ++channel->outgoingSequence;
    if (channel->sock == NS_CLIENT) {
        MSG_WriteShort(&message, qport->integer);
    }
    MSG_WriteData(&message, data, length);

    NET_SendPacket(channel->sock, message.cursize, message.data, channel->remoteAddress);
    NetProf_NewSendPacket(channel, message.cursize, qfalse);

    if (showpackets->integer != 0) {
        Com_Printf("%s send %4i : s=%i ack=%i\n", net_profileSocketNames[channel->sock], message.cursize,
                   channel->outgoingSequence - 1, channel->incomingSequence);
    }
}

qboolean Netchan_Process(netchan_t *chan, msg_t *msg)
{
    int32_t sequence;
    int32_t fragmentStart;
    int32_t fragmentLength;
    qboolean fragmented;

    NetProf_PrepProfiling(&chan->profile);

    MSG_BeginReading(msg);
    sequence = MSG_ReadLong(msg);

    /* Preserve this recovered boundary's validated input, state, and compatibility invariants. */
    if (sequence < 0) {
        sequence = (int32_t)((uint32_t)sequence & INT32_MAX);
        fragmented = qtrue;
    } else {
        fragmented = qfalse;
    }

    if (chan->sock == NS_SERVER) {
        (void)MSG_ReadShort(msg);
    }

    if (fragmented) {
        fragmentStart = MSG_ReadShort(msg);
        fragmentLength = MSG_ReadShort(msg);
    } else {
        fragmentStart = 0;
        fragmentLength = 0;
    }

    NetProf_NewRecievePacket(chan, msg->cursize, fragmented);

    if (showpackets->integer) {
        if (fragmented) {
            Com_Printf("%s recv %4i : s=%i fragment=%i,%i\n", net_profileSocketNames[chan->sock], msg->cursize, sequence,
                       fragmentStart, fragmentLength);
        } else {
            Com_Printf("%s recv %4i : s=%i\n", net_profileSocketNames[chan->sock], msg->cursize, sequence);
        }
    }

    if (sequence <= chan->incomingSequence) {
        if (showdrop->integer || showpackets->integer) {
            Com_Printf("%s:Out of order packet %i at %i\n", NET_AdrToString(chan->remoteAddress), sequence,
                       chan->incomingSequence);
        }
        return qfalse;
    }

    chan->dropped = sequence - (chan->incomingSequence + 1);
    if (chan->dropped > 0) {
        if (showdrop->integer || showpackets->integer) {
            Com_Printf("%s:Dropped %i packets at %i\n", NET_AdrToString(chan->remoteAddress), chan->dropped, sequence);
        }
    }

    if (fragmented) {
        if (sequence != chan->fragmentSequence) {
            chan->fragmentSequence = sequence;
            chan->fragmentLength = 0;
        }

        if (fragmentStart != chan->fragmentLength) {
            if (showdrop->integer || showpackets->integer) {
                /* The original call supplies sequence as an unused extra vararg. */
                Com_Printf("%s:Dropped a message fragment\n", NET_AdrToString(chan->remoteAddress), sequence);
            }
            return qfalse;
        }

        /* Both i386 bodies compare the dword sum against MAX_MSGLEN with an
         * unsigned condition after separately rejecting a negative extent. */
        if (fragmentLength < 0 || msg->readcount + fragmentLength > msg->cursize ||
            (uint32_t)chan->fragmentLength + (uint32_t)fragmentLength > (uint32_t)MAX_MSGLEN) {
            if (showdrop->integer || showpackets->integer) {
                Com_Printf("%s:illegal fragment length\n", NET_AdrToString(chan->remoteAddress));
            }
            return qfalse;
        }

        memcpy(chan->fragmentBuffer + chan->fragmentLength, msg->data + msg->readcount, (size_t)fragmentLength);
        chan->fragmentLength += fragmentLength;

        if (fragmentLength == NETCHAN_FRAGMENT_SIZE) {
            return qfalse;
        }

        if (chan->fragmentLength > msg->maxsize) {
            Com_Printf("%s:fragmentLength %i > msg->maxsize\n", NET_AdrToString(chan->remoteAddress), chan->fragmentLength);
            return qfalse;
        }

        /* The two authoritative i386 hosts store this dword directly because
         * they are little-endian.  Spell out the same wire order so native
         * big-endian supporting builds do not inherit the host byte order. */
        msg->data[0] = (uint8_t)(uint32_t)sequence;
        msg->data[1] = (uint8_t)((uint32_t)sequence >> 8U);
        msg->data[2] = (uint8_t)((uint32_t)sequence >> 16U);
        msg->data[3] = (uint8_t)((uint32_t)sequence >> 24U);
        memcpy(msg->data + NETCHAN_SEQUENCE_HEADER_BYTES, chan->fragmentBuffer, (size_t)chan->fragmentLength);
        msg->cursize = chan->fragmentLength + NETCHAN_SEQUENCE_HEADER_BYTES;
        chan->fragmentLength = 0;
        MSG_BeginReading(msg);
        (void)MSG_ReadLong(msg);
        /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
        chan->incomingSequence = sequence;
        return qtrue;
    }

    chan->incomingSequence = sequence;
    return qtrue;
}
