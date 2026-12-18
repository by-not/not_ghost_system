# not_ghost_system

[Guide (ES)](docs/Guia.md) · [Changes (ES)](docs/Cambios.md)

> **Language:** English | [Español](README.es.md)

A complete **client-side Ghost NPC, Vehicle, and Scene/Killcam Replay** toolkit for **SA-MP** and **open.mp** powered by **Pawn.RakNet** — with **zero FCNPC dependency** and **zero server bot slots used**.

## Included Libraries

1. **`not_ghost_npc.inc`** — Core engine for creating and controlling 100% client-side ghost players (`Ghost:`) and ghost vehicles (`GhostVehicle:`) via raw RPCs and sync packets. Supports public or private per-player visibility (`ownerid`), raw spectate targeting, and client-side real player hiding without changing virtual worlds.
2. **not_ghost_recorder.inc** manages focus-based recording and explicit participant lists.
3. **not_ghost_storage.inc** implements the NGR6 journal, segments and validation.
4. **not_ghost_playback.inc** provides the shared NGR6 full/range playback engine.

## Installation

Copy all four .inc files together into the compiler include path. Create a writable scriptfiles/replays/ directory **before capturing**. Install a_samp, Pawn.RakNet and YSI y_malloc for v5 imports. Load the matching server plugin or component. Define optional overrides before including the recorder.

```pawn
#include <a_samp>
#include <Pawn.RakNet>
#include <YSI_Coding/y_malloc>
#define RECORDING_SAVE_FOLDER "replays/"
#define PLAYBACK_TICK_INTERVAL 25
#include <not_ghost_npc>
#include <not_ghost_recorder>

new Recording:session = INVALID_RECORDING_ID;

stock BeginRound(playerid, const uniqueFile[])
{
    if (Recording_IsValid(session)) return 0;
    session = Recording_StartSession(uniqueFile);
    if (!Recording_AddPlayer(session, playerid))
    {
        if (Recording_IsValid(session)) Recording_Destroy(session);
        return 0;
    }
    return 1;
}

stock EndRound()
{
    if (!Recording_IsValid(session)) return 0;
    new bool:saved = Recording_Stop(session);
    Recording_Destroy(session);
    return _:saved;
}
```

## Sessions and playback

- Recording_Start(playerid, true, filename) follows the focus player's streaming scope. Recording_StartSession(filename) starts empty. Manage membership with Recording_AddPlayer, Recording_RemovePlayer, Recording_AddVehicle and Recording_RemoveVehicle. A reused ID starts a new track. Use unique file names without directories.
- Named recordings persist after destruction. An unnamed recording uses a temporary file. Stop it, check Recording_SaveToFile and destroy it. Export copies synchronously. Keep the base file and all .000001, .000002 and subsequent segments together.
- Recording_Event(rec, code, data, size) accepts nonnegative codes and up to 64 cells. Set NG_ON_EVENT, NG_ON_PACKET, NG_ON_PLAYBACK_END or NG_ON_ERROR to your functions. See regression.pwn for playback callbacks. Inventory updates use event code -796. Handle priming=true as state reconstruction. Avoid mutating or destroying a session inside its callbacks.
- Recording_Play(rec) broadcasts a stopped session. Recording_Play(rec, viewer) targets one viewer. Recording_PlayRange(rec, startMs, endMs, viewer) and Recording_PlayRecent(rec, viewer, ms) can read live captures. Check Recording_IsRangeActive before switching cameras. Use Recording_StopRange, Recording_Destroy and Recording_CloseAll for cleanup.
- Recording_LoadFromFile(filename) validates synchronously. For incremental v6 validation call Recording_LoadFromFile(filename, false, true), then poll Recording_CheckLoad(rec, 4) on a timer. It returns 0 while pending, 1 when ready and -1 on failure. Destroy failed handles. With recover=true a valid v6 prefix can be loaded as incomplete. Check Recording_IsComplete. Version 5 imports use RAM. Random-access getters scan v6 files and should stay out of tick loops.

## Capacity and tests

OnFoot, InCar, Passenger, Aim, Bullet, WeaponsUpdate, Unoccupied and Trailer are supported. Eligible valid updates retain their original bytes alongside decoded state. Other traffic, invalid input and entities outside the session are excluded. In-session order survives millisecond ties. Actual rendering depends on the receiving client.

No cumulative frame cap. Defaults are 10 sessions, 96 active tracks per session, 20 readers, 96 ghost players and 30 vehicles. Free virtual IDs are required. Pages hold 4096 cells, with three queued pages and 16 recent restore points per session. Segments rotate near 512 MiB. Signed relative milliseconds support about 24.85 days per session. Monitor free space and retention. A timer drains the queue. Saturation can trigger synchronous writes on the main thread. Interrupted writes may lose pending pages.

Recording_GetStats reports received, written, pending and failed records, peak queued payload and maximum observed write time. Recording_GetRejected counts malformed inputs. Recording_GetSequence returns high and low words. OS write acceptance does not guarantee persistence after power loss.

Compile test.pwn as an example. Run regression.pwn on an isolated open.mp server with one free NPC slot. It generates 24,000 updates and 240 markers and checks playback order. Expect 24,452 records and zero errors. Test archives remain under regression_*.rec and numbered segments.

## Credits

- Designed and written by **not**.
- Powered by **Pawn.RakNet** (urShadow) and **YSI `y_malloc`** (Y_Less).

## License

Released under the [MIT License](LICENSE).
