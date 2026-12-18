// not_ghost_recorder - NGR6 streaming recorder and v5 compatibility reader. See README.

#if defined _not_ghost_recorder_included
	#endinput
#endif
#define _not_ghost_recorder_included

#include <a_samp>

#if !defined _not_ghost_npc_included
    #tryinclude <not_ghost_npc>
#endif
#if !defined _INC_y_malloc
    #include <YSI_Coding/y_malloc>
#endif

#if !defined _not_ghost_npc_included
	#error "not_ghost_recorder.inc requires not_ghost_npc.inc (include not_ghost_npc.inc first)"
#endif

// ============================================================================
// Configuracion
// ============================================================================

#if !defined MAX_RECORDINGS
	#define MAX_RECORDINGS              (10)
#endif

#if !defined MAX_TRACKS_PER_RECORDING
	#define MAX_TRACKS_PER_RECORDING    (96)
#endif

#if !defined PLAYBACK_TICK_INTERVAL
	#define PLAYBACK_TICK_INTERVAL      (25)
#endif

// Carpeta (relativa a scriptfiles/) donde Recording_SaveToFile /
// Recording_LoadFromFile guardan y leen los .rec. Para cambiarla, define
// RECORDING_SAVE_FOLDER ANTES del #include <not_ghost_recorder>.
// IMPORTANTE: la carpeta debe existir ya en el disco antes de usar SaveToFile.
#if !defined RECORDING_SAVE_FOLDER
	#define RECORDING_SAVE_FOLDER       "replays/"
#endif

#define FRAME_FIELD_COUNT               (34)
#define AIM_FIELD_COUNT                 (12)
#define BULLET_FIELD_COUNT              (13)
#define VEH_FRAME_FIELD_COUNT           (17)
#define WEAPON_FIELD_COUNT              (3)
#define TRAILER_FIELD_COUNT             (2)

#define RECORDING_FILE_MAGIC            (0x4E475231) // "NGR1"
#define RECORDING_FILE_VERSION          (6)
#define NG_LEGACY_VERSION               (5)

#define INVALID_RECORDING_ID            (Recording:-1)

#define TRACK_PLAYER                    (0)
#define TRACK_VEHICLE                   (1)

#define FRAME_TYPE_FOOT                 (0)
#define FRAME_TYPE_CAR                  (1)
#define FRAME_TYPE_PASSENGER            (2)

// IDs de packet (SA-MP 0.3.7 via Pawn.RakNet)
#if !defined ONFOOT_SYNC
	static const ONFOOT_SYNC = 207;
#endif
#if !defined DRIVER_SYNC
	static const DRIVER_SYNC = 200;
#endif
#if !defined AIM_SYNC_PACKET
	static const AIM_SYNC_PACKET = 203;
#endif
#if !defined BULLET_SYNC_PACKET
	static const BULLET_SYNC_PACKET = 206;
#endif
#if !defined UNOCCUPIED_SYNC
	static const UNOCCUPIED_SYNC = 209;
#endif
#if !defined TRAILER_SYNC
	static const TRAILER_SYNC = 210;
#endif
#if !defined PASSENGER_SYNC_PACKET
	static const PASSENGER_SYNC_PACKET = 211;
#endif
#if !defined WEAPONS_UPDATE_PACKET
	static const WEAPONS_UPDATE_PACKET = 204;
#endif

// ============================================================================
// Datos internos
// ============================================================================

enum e_RECORDING_DATA
{
	bool:recSlotUsed,
	bool:recCapturing,
	recFocusPlayer,
	bool:recIncludeEmptyVehicles,
	recStartTick,
	recDuration,
	recTrackCount,
	bool:recIsPlaying,
	recPlayStartTick
};
new NG_RECORDING_DATA[MAX_RECORDINGS][e_RECORDING_DATA];

enum e_TRACK_DATA
{
	bool:trkActive,
	trkType,                       // TRACK_PLAYER / TRACK_VEHICLE
	bool:trkIsFocus,
	trkRealId,
	trkSkin,
	trkModel,
	trkStart,                      // ms relativos al inicio de la Recording
	trkEnd,                        // ms relativos, -1 mientras sigue abierto
	Float:trkSpawnX, Float:trkSpawnY, Float:trkSpawnZ,
	Float:trkSpawnAngle,
	trkFrameCount,
	trkAimCount,
	trkBulletCount,
	bool:trkIsPassenger,
	trkSeatId,
	trkVehFrameCount,
	trkWeaponCount,
	trkTrailerCount,
	// Estado de reproduccion (no se exporta a fichero)
	bool:trkPlaySpawned,
	Ghost:trkPlayGhost,
	GhostVehicle:trkPlayVehicle,
	trkPlayFrameIdx,
	trkPlayAimIdx,
	trkPlayBulletIdx,
	trkPlayVehFrameIdx,
	trkPlayWeaponIdx,
	trkPlayTrailerIdx
};
static TRACK_DATA[MAX_RECORDINGS][MAX_TRACKS_PER_RECORDING][e_TRACK_DATA];

// Timeline unificado de un track de JUGADOR. Alterna frames FOOT/CAR/PASSENGER
// a medida que el jugador se mueve, sube o baja de vehiculos.
enum e_FRAME_DATA
{
	frTick,                        // ms relativos al INICIO DEL TRACK
	frFrameType,                   // FRAME_TYPE_FOOT / FRAME_TYPE_CAR / FRAME_TYPE_PASSENGER
	Float:frX, Float:frY, Float:frZ,
	Float:frVX, Float:frVY, Float:frVZ,
	Float:frQW, Float:frQX, Float:frQY, Float:frQZ,
	frHealth,
	frArmor,
	frWeapon,
	frSpecialAction,               // solo FOOT
	frKeys,
	frLRKey,
	frUDKey,
	Float:frVehHealth,             // solo CAR
	frSiren,                       // solo CAR
	frVehTrackRef,                 // CAR/PASSENGER: indice del TRACK_VEHICLE asociado (-1 si no)
	frSeat,                        // solo PASSENGER: asiento (1/2/3)
	// Parametros completos de sync para combate fluido (C-Bug), surf y vehiculos
	frAnimId,                      // solo FOOT (PR_animationId)
	frAnimFlags,                   // solo FOOT (PR_animationFlags)
	frAdditionalKey,               // FOOT / CAR / PASSENGER (PR_additionalKey)
	frSurfingVeh,                  // solo FOOT (PR_surfingVehicleId)
	Float:frSurfingX,              // solo FOOT (PR_surfingOffsets[0])
	Float:frSurfingY,              // solo FOOT (PR_surfingOffsets[1])
	Float:frSurfingZ,              // solo FOOT (PR_surfingOffsets[2])
	frLandingGear,                 // solo CAR (PR_landingGearState)
	frTrailerId,                   // solo CAR (PR_trailerId)
	Float:frTrainSpeed,            // solo CAR (PR_trainSpeed / inclinacion / hydra)
	frDriveBy                      // solo PASSENGER (PR_driveBy)
};
static Alloc:FRAME_BUF[MAX_RECORDINGS][MAX_TRACKS_PER_RECORDING];
static FRAME_CAP[MAX_RECORDINGS][MAX_TRACKS_PER_RECORDING];

// Timeline de un track de VEHICULO sin conductor (UNOCCUPIED_SYNC) o trailer (TRAILER_SYNC).
// roll[3] y direction[3] son los vectores de orientacion del paquete UNOCCUPIED_SYNC.
// Para frames que vienen de TRAILER_SYNC (que usa quaternion) se almacenan {0,0,0}
// en ambos - Ghost_ApplyUnoccupied los trata como "sin dato" y no toca la rotacion.
enum e_VEH_FRAME_DATA
{
	vfTick,
	Float:vfX, Float:vfY, Float:vfZ,
	Float:vfVX, Float:vfVY, Float:vfVZ,
	Float:vfHealth,
	Float:vfRollX, Float:vfRollY, Float:vfRollZ,
	Float:vfDirX, Float:vfDirY, Float:vfDirZ,
	Float:vfTurnX, Float:vfTurnY, Float:vfTurnZ
};
static Alloc:VEH_FRAME_BUF[MAX_RECORDINGS][MAX_TRACKS_PER_RECORDING];
static VEH_FRAME_CAP[MAX_RECORDINGS][MAX_TRACKS_PER_RECORDING];

// Eventos discretos de cambio de arma/municion (WEAPONS_UPDATE) de un track de jugador.
enum e_WEAPON_EVENT
{
	weTick,
	weWeaponId,
	weAmmo
};
static Alloc:WEAPON_BUF[MAX_RECORDINGS][MAX_TRACKS_PER_RECORDING];
static WEAPON_CAP[MAX_RECORDINGS][MAX_TRACKS_PER_RECORDING];

// Eventos de enganche/desenganche de un track de VEHICULO que actua como trailer.
// teTowTrackRef = -1 significa "desenganchado en este momento".
enum e_TRAILER_EVENT
{
	teTick,
	teTowTrackRef
};
static Alloc:TRAILER_BUF[MAX_RECORDINGS][MAX_TRACKS_PER_RECORDING];
static TRAILER_CAP[MAX_RECORDINGS][MAX_TRACKS_PER_RECORDING];

enum e_AIM_EVENT
{
	aimTick,
	aimCamMode,
	Float:aimFrontX, Float:aimFrontY, Float:aimFrontZ,
	Float:aimPosX, Float:aimPosY, Float:aimPosZ,
	Float:aimZ,
	aimCamZoom,
	aimWeaponState,
	aimAspectRatio
};
static Alloc:AIM_BUF[MAX_RECORDINGS][MAX_TRACKS_PER_RECORDING];
static AIM_CAP[MAX_RECORDINGS][MAX_TRACKS_PER_RECORDING];

enum e_BULLET_EVENT
{
	bulTick,
	bulHitType,
	bulHitId,
	Float:bulOriginX, Float:bulOriginY, Float:bulOriginZ,
	Float:bulHitX, Float:bulHitY, Float:bulHitZ,
	Float:bulOffX, Float:bulOffY, Float:bulOffZ,
	bulWeapon
};
static Alloc:BULLET_BUF[MAX_RECORDINGS][MAX_TRACKS_PER_RECORDING];
static BULLET_CAP[MAX_RECORDINGS][MAX_TRACKS_PER_RECORDING];

#define nRec::%0(%1)          NG_RECORDING_DATA[%1][%0]
#define nTrack::%0(%1,%2)     TRACK_DATA[%1][%2][%0]

// Macros de acceso a buffers dinamicos (mget/mset via y_malloc).
// Para leer se usa nXxx:: y para escribir nXxxSet::.
#define nFrame::%0(%1,%2,%3)         Internal_FrameGet(%1,%2,%3,_:(%0))
#define nFrameSet::%0(%1,%2,%3,%4)   Internal_FrameSet(%1,%2,%3,_:(%0),(%4))
#define nAimEv::%0(%1,%2,%3)         Internal_AimGet(%1,%2,%3,_:(%0))
#define nAimEvSet::%0(%1,%2,%3,%4)   Internal_AimSet(%1,%2,%3,_:(%0),(%4))
#define nBulletEv::%0(%1,%2,%3)         Internal_BulletGet(%1,%2,%3,_:(%0))
#define nBulletEvSet::%0(%1,%2,%3,%4)   Internal_BulletSet(%1,%2,%3,_:(%0),(%4))
#define nVehFrame::%0(%1,%2,%3)         Internal_VehFrameGet(%1,%2,%3,_:(%0))
#define nVehFrameSet::%0(%1,%2,%3,%4)   Internal_VehFrameSet(%1,%2,%3,_:(%0),(%4))
#define nWeaponEv::%0(%1,%2,%3)         Internal_WeaponGet(%1,%2,%3,_:(%0))
#define nWeaponEvSet::%0(%1,%2,%3,%4)   Internal_WeaponSet(%1,%2,%3,_:(%0),(%4))
#define nTrailerEv::%0(%1,%2,%3)         Internal_TrailerGet(%1,%2,%3,_:(%0))
#define nTrailerEvSet::%0(%1,%2,%3,%4)   Internal_TrailerSet(%1,%2,%3,_:(%0),(%4))

// Tamano de chunk para copias en bloque de buffers (ver Internal_EnsureCapacity).
// Se copia en tandas para no exceder el stack de PAWN en tracks grandes.
#define COPY_CHUNK_CELLS (256)

// Asegura que 'buf' tenga lugar para 'needed' elementos. Si hace falta,
// duplica la capacidad (arrancando en 'initialCap' si no existia) y copia
// los datos viejos en bloque. 'hardCeiling' es el techo absoluto (los MAX_*
// de configuracion). Devuelve false si se supera el techo o si malloc() falla.
// Libera los buffers dinamicos de un track. CRITICO llamarla desde
// Recording_Destroy: a diferencia de arrays fijos, esta memoria no se
// devuelve sola y se pierde hasta reiniciar el gamemode si no se libera.
static stock Internal_FreeTrackBuffers(recslot, trackindex)
{
	if(_:FRAME_BUF[recslot][trackindex] != 0)      { free(FRAME_BUF[recslot][trackindex]); FRAME_BUF[recslot][trackindex] = Alloc:0; }
	if(_:AIM_BUF[recslot][trackindex] != 0)        { free(AIM_BUF[recslot][trackindex]); AIM_BUF[recslot][trackindex] = Alloc:0; }
	if(_:BULLET_BUF[recslot][trackindex] != 0)     { free(BULLET_BUF[recslot][trackindex]); BULLET_BUF[recslot][trackindex] = Alloc:0; }
	if(_:VEH_FRAME_BUF[recslot][trackindex] != 0)  { free(VEH_FRAME_BUF[recslot][trackindex]); VEH_FRAME_BUF[recslot][trackindex] = Alloc:0; }
	if(_:WEAPON_BUF[recslot][trackindex] != 0)     { free(WEAPON_BUF[recslot][trackindex]); WEAPON_BUF[recslot][trackindex] = Alloc:0; }
	if(_:TRAILER_BUF[recslot][trackindex] != 0)    { free(TRAILER_BUF[recslot][trackindex]); TRAILER_BUF[recslot][trackindex] = Alloc:0; }
	FRAME_CAP[recslot][trackindex] = 0;
	AIM_CAP[recslot][trackindex] = 0;
	BULLET_CAP[recslot][trackindex] = 0;
	VEH_FRAME_CAP[recslot][trackindex] = 0;
	WEAPON_CAP[recslot][trackindex] = 0;
	TRAILER_CAP[recslot][trackindex] = 0;
}

static stock Internal_FrameGet(recslot, trackindex, idx, field)
{
	return mget(FRAME_BUF[recslot][trackindex], idx * FRAME_FIELD_COUNT + field);
}
static stock Internal_FrameSet(recslot, trackindex, idx, field, value)
{
	mset(FRAME_BUF[recslot][trackindex], idx * FRAME_FIELD_COUNT + field, value);
}
static stock Internal_AimGet(recslot, trackindex, idx, field)
{
	return mget(AIM_BUF[recslot][trackindex], idx * AIM_FIELD_COUNT + field);
}
static stock Internal_AimSet(recslot, trackindex, idx, field, value)
{
	mset(AIM_BUF[recslot][trackindex], idx * AIM_FIELD_COUNT + field, value);
}
static stock Internal_BulletGet(recslot, trackindex, idx, field)
{
	return mget(BULLET_BUF[recslot][trackindex], idx * BULLET_FIELD_COUNT + field);
}
static stock Internal_BulletSet(recslot, trackindex, idx, field, value)
{
	mset(BULLET_BUF[recslot][trackindex], idx * BULLET_FIELD_COUNT + field, value);
}
static stock Internal_VehFrameGet(recslot, trackindex, idx, field)
{
	return mget(VEH_FRAME_BUF[recslot][trackindex], idx * VEH_FRAME_FIELD_COUNT + field);
}
static stock Internal_VehFrameSet(recslot, trackindex, idx, field, value)
{
	mset(VEH_FRAME_BUF[recslot][trackindex], idx * VEH_FRAME_FIELD_COUNT + field, value);
}
static stock Internal_WeaponGet(recslot, trackindex, idx, field)
{
	return mget(WEAPON_BUF[recslot][trackindex], idx * WEAPON_FIELD_COUNT + field);
}
static stock Internal_WeaponSet(recslot, trackindex, idx, field, value)
{
	mset(WEAPON_BUF[recslot][trackindex], idx * WEAPON_FIELD_COUNT + field, value);
}
static stock Internal_TrailerGet(recslot, trackindex, idx, field)
{
	return mget(TRAILER_BUF[recslot][trackindex], idx * TRAILER_FIELD_COUNT + field);
}
static stock Internal_TrailerSet(recslot, trackindex, idx, field, value)
{
	mset(TRAILER_BUF[recslot][trackindex], idx * TRAILER_FIELD_COUNT + field, value);
}

//      _    _ ______ _      _____  ______ _____   _____
//     | |  | |  ____| |    |  __ \|  ____|  __ \ / ____|
//     | |__| | |__  | |    | |__) | |__  | |__) | (___
//     |  __  |  __| | |    |  ___/|  __| |  _  / \___ \
//     | |  | | |____| |____| |    | |____| | \ \ ____) |
//     |_|  |_|______|______|_|    |______|_|  \_\_____/
//
//

static bool:g_PlaybackTimerRunning = false;
static g_PlaybackTimerId = -1;
static g_ActiveCaptureCount = 0;
stock bool:Recording_IsValid(Recording:rec);
stock bool:Recording_IsCapturing(Recording:rec);
stock bool:Recording_StopPlayback(Recording:rec);
#tryinclude "not_ghost_storage.inc"
#if !defined NG_LOADED_not_ghost_storage
    #include "include/not_ghost_storage.inc"
#endif

static stock Internal_FindFreeRecordingSlot()
{
	for(new i = 0; i < MAX_RECORDINGS; i++)
	{
		if(!nRec::recSlotUsed(i)) return i;
	}
	return -1;
}

// Abre un track nuevo dentro de una Recording. Una misma entidad puede
// entrar y salir del streaming varias veces generando tracks distintos.
static stock Internal_OpenTrack(recslot, type, realid, bool:isFocus, skin = -1, model = -1, Float:spawnX = 0.0, Float:spawnY = 0.0, Float:spawnZ = 0.0, Float:spawnAngle = 0.0, bool:isPassenger = false, seatId = 0)
{
	new count = nRec::recTrackCount(recslot);
    new reuse=-1;

	// Evita abrir dos tracks activos para la misma entidad a la vez
	for(new t = 0; t < count; t++)
	{
        if(nTrack::trkEnd(recslot,t)!=-1 && reuse==-1) reuse=t;
		if(nTrack::trkActive(recslot, t) && nTrack::trkType(recslot, t) == type
			&& nTrack::trkRealId(recslot, t) == realid && nTrack::trkEnd(recslot, t) == -1)
			return -1;
	}

    new t=(reuse==-1)?count:reuse;
    if(t>=MAX_TRACKS_PER_RECORDING) { NG_Fail(recslot,8); return -1; }
	nTrack::trkActive(recslot, t) = true;
	nTrack::trkType(recslot, t) = type;
	nTrack::trkIsFocus(recslot, t) = isFocus;
	nTrack::trkRealId(recslot, t) = realid;
	nTrack::trkSkin(recslot, t) = skin;
	nTrack::trkModel(recslot, t) = model;
	nTrack::trkStart(recslot, t) = GetTickCount() - nRec::recStartTick(recslot);
	nTrack::trkEnd(recslot, t) = -1;
	nTrack::trkSpawnX(recslot, t) = spawnX;
	nTrack::trkSpawnY(recslot, t) = spawnY;
	nTrack::trkSpawnZ(recslot, t) = spawnZ;
	nTrack::trkSpawnAngle(recslot, t) = spawnAngle;
	nTrack::trkFrameCount(recslot, t) = 0;
	nTrack::trkAimCount(recslot, t) = 0;
	nTrack::trkBulletCount(recslot, t) = 0;
	nTrack::trkIsPassenger(recslot, t) = isPassenger;
	nTrack::trkSeatId(recslot, t) = seatId;
	nTrack::trkVehFrameCount(recslot, t) = 0;
	nTrack::trkWeaponCount(recslot, t) = 0;
	nTrack::trkTrailerCount(recslot, t) = 0;
	nTrack::trkPlaySpawned(recslot, t) = false;
	nTrack::trkPlayGhost(recslot, t) = INVALID_GHOST_ID;
	nTrack::trkPlayVehicle(recslot, t) = INVALID_GHOST_VEHICLE_ID;
	nTrack::trkPlayFrameIdx(recslot, t) = 0;
	nTrack::trkPlayAimIdx(recslot, t) = 0;
	nTrack::trkPlayBulletIdx(recslot, t) = 0;
	nTrack::trkPlayVehFrameIdx(recslot, t) = 0;
	nTrack::trkPlayWeaponIdx(recslot, t) = 0;
	nTrack::trkPlayTrailerIdx(recslot, t) = 0;

    if(t==count) nRec::recTrackCount(recslot)=count+1;
    ngSerial[recslot][t]=ngrSession[recslot][ngTracks]++;
    new row[7];
    row[0]=type; row[1]=realid; row[2]=(type==TRACK_PLAYER)?skin:model;
    row[3]=_:spawnX; row[4]=_:spawnY; row[5]=_:spawnZ; row[6]=_:spawnAngle;
    NG_Record(recslot,t,NG_JOIN,row,7);
	return t;
}

static stock bool:Internal_CloseTrack(recslot, trackindex)
{
	if(trackindex < 0 || trackindex >= nRec::recTrackCount(recslot)) return false;
	if(!nTrack::trkActive(recslot, trackindex)) return false;
	if(nTrack::trkEnd(recslot, trackindex) != -1) return false;

	nTrack::trkEnd(recslot, trackindex) = GetTickCount() - nRec::recStartTick(recslot);
    new dummy[1];
    NG_Record(recslot,trackindex,NG_LEAVE,dummy,0);
	return true;
}

//      _____  ______ _____ ____  _____  _____ _____ _   _  _____
//     |  __ \|  ____/ ____/ __ \|  __ \|  __ \_   _| \ | |/ ____|
//     | |__) | |__ | |   | |  | | |__) | |  | || | |  \| | |  __
//     |  _  /|  __|| |   | |  | |  _  /| |  | || | | . ` | | |_ |
//     | | \ \| |___| |___| |__| | | \ \| |__| || |_| |\  | |__| |
//     |_|  \_\______\_____\____/|_|  \_\_____/_____|_| \_|\_____|
//
//

/*
	Recording_IsValid
	Verifica si una Recording existe (fue creada y no destruida todavia).
*/
stock bool:Recording_IsValid(Recording:rec)
{
	if(_:rec < 0 || _:rec >= MAX_RECORDINGS) return false;
	return nRec::recSlotUsed(_:rec);
}

/*
	Recording_Start
	Arranca una nueva sesion de grabacion centrada en focusplayerid.
	Abre automaticamente el track del jugador foco y hace un barrido
	inicial de todas las entidades que ya estan en su streaming.

	Parametros:
		focusplayerid - Jugador sobre el que se centra la grabacion
		bool:includeEmptyVehicles - Si true, graba vehiculos sin conductor

	Retorna:
		Recording:id de la sesion creada
		INVALID_RECORDING_ID si no hay slots libres o el jugador es invalido

	Ejemplo:
		new Recording:rec = Recording_Start(playerid);
*/
stock Recording:Recording_Start(focusplayerid, bool:includeEmptyVehicles = true, const filename[] = "")
{
	if((focusplayerid!=-1 && !IsPlayerConnected(focusplayerid)) || (filename[0] && !NG_Name(filename))) return INVALID_RECORDING_ID;

	new slot = Internal_FindFreeRecordingSlot();
	if(slot == -1) return INVALID_RECORDING_ID;

	nRec::recSlotUsed(slot) = true;
	nRec::recCapturing(slot) = true;
	g_ActiveCaptureCount++;
	nRec::recFocusPlayer(slot) = focusplayerid;
	nRec::recIncludeEmptyVehicles(slot) = includeEmptyVehicles;
	nRec::recStartTick(slot) = GetTickCount();
	nRec::recDuration(slot) = 0;
	nRec::recTrackCount(slot) = 0;
    NG_Init(slot,filename);
    if(!NG_NewPart(slot))
    {
        if(ngrSession[slot][ngOut]) fclose(ngrSession[slot][ngOut]);
        ngrSession[slot][ngOut]=File:0;
        ngrSession[slot][ngLive]=false;
        nRec::recSlotUsed(slot)=false;
        nRec::recCapturing(slot)=false;
        g_ActiveCaptureCount--;
        return INVALID_RECORDING_ID;
    }
    if(ngFlushTimer==-1) ngFlushTimer=SetTimer("NG_FlushTick",1000,true);
    if(focusplayerid==-1) return Recording:slot;

	new Float:fx, Float:fy, Float:fz;
	GetPlayerPos(focusplayerid, fx, fy, fz);
	Internal_OpenTrack(slot, TRACK_PLAYER, focusplayerid, true, GetPlayerSkin(focusplayerid), -1, fx, fy, fz);

	// Barrido inicial: entidades que ya estaban streameadas al momento de
	// Recording_Start nunca disparan OnPlayerStreamIn/OnVehicleStreamIn.
	for(new pid = 0; pid < MAX_PLAYERS; pid++)
	{
		if(!IsPlayerConnected(pid)) continue;
		if(pid == focusplayerid) continue;
		if(!IsPlayerStreamedIn(pid, focusplayerid)) continue;

		new Float:px, Float:py, Float:pz;
		GetPlayerPos(pid, px, py, pz);
		Internal_OpenTrack(slot, TRACK_PLAYER, pid, false, GetPlayerSkin(pid), -1, px, py, pz);
	}

	for(new vid = 1; vid <= MAX_VEHICLES; vid++)
	{
		if(!IsVehicleStreamedIn(vid, focusplayerid)) continue;
		if(!includeEmptyVehicles && !Internal_IsVehicleOccupied(vid)) continue;

		new Float:vx, Float:vy, Float:vz, Float:vAngle;
		GetVehiclePos(vid, vx, vy, vz);
		GetVehicleZAngle(vid, vAngle);
		Internal_OpenTrack(slot, TRACK_VEHICLE, vid, false, -1, GetVehicleModel(vid), vx, vy, vz, vAngle);
	}

	return Recording:slot;
}

/*
	Recording_Stop
	Detiene la captura de una sesion (cierra todos los tracks abiertos y
	fija la duracion final). La Recording sigue existiendo y puede reproducirse
	o exportarse. Usar Recording_Destroy cuando ya no se necesite.

	Parametros:
		&Recording:rec - Sesion a detener

	Retorna:
		true si se detuvo correctamente
		false si la Recording es invalida o ya estaba detenida

	Ejemplo:
		Recording_Stop(rec);
*/
stock bool:Recording_Stop(&Recording:rec)
{
	if(!Recording_IsValid(rec)) return false;

	new slot = _:rec;
	if(!nRec::recCapturing(slot)) return false;

	nRec::recDuration(slot) = GetTickCount() - nRec::recStartTick(slot);

	for(new t = 0, count = nRec::recTrackCount(slot); t < count; t++)
	{
		if(nTrack::trkActive(slot, t) && nTrack::trkEnd(slot, t) == -1)
		{
			Internal_CloseTrack(slot, t);
		}
	}

	nRec::recCapturing(slot) = false;
	if(g_ActiveCaptureCount > 0) g_ActiveCaptureCount--;
    return NG_Seal(slot)!=0;
}

/*
	Recording_Destroy
	Libera por completo el slot de una Recording, incluyendo todos los
	buffers dinamicos de tracks. Si todavia estaba capturando o reproduciendo,
	los detiene antes. Usar SIEMPRE despues de exportar a fichero o de que
	ya no se necesite la Recording, para evitar memory leaks.

	Parametros:
		&Recording:rec - Sesion a destruir (se invalida por referencia)

	Ejemplo:
		Recording_Destroy(rec);
*/
forward Internal_StopSubPlaybacksForRec(recslot);

stock bool:Recording_Destroy(&Recording:rec)
{
	if(!Recording_IsValid(rec)) return false;

	new slot = _:rec;

    if(nRec::recCapturing(slot)) Recording_Stop(rec);

	if(nRec::recIsPlaying(slot))
	{
        Recording_StopPlayback(rec);
	}

	// Prevent Use-After-Free: stop any active SubPlaybacks referencing this recording
	Internal_StopSubPlaybacksForRec(slot);
    NG_Shut(NG_QUERY+1+slot);
    if(ngrSession[slot][ngLive] && ngrSession[slot][ngTemp] && !ngrSession[slot][ngBad])
    {
        new path[144];
        for(new p;p<=ngrSession[slot][ngPart];p++)
        {
            NG_Path(slot,p,path,sizeof path);
            fremove(path);
        }
    }
    ngrSession[slot][ngLive]=false;

	for(new t = 0; t < MAX_TRACKS_PER_RECORDING; t++)
	{
		Internal_FreeTrackBuffers(slot, t);
		nTrack::trkActive(slot, t) = false;
		nTrack::trkType(slot, t) = 0;
		nTrack::trkIsFocus(slot, t) = false;
		nTrack::trkRealId(slot, t) = -1;
		nTrack::trkStart(slot, t) = 0;
		nTrack::trkEnd(slot, t) = -1;
		nTrack::trkFrameCount(slot, t) = 0;
		nTrack::trkAimCount(slot, t) = 0;
		nTrack::trkBulletCount(slot, t) = 0;
		nTrack::trkIsPassenger(slot, t) = false;
		nTrack::trkSeatId(slot, t) = 0;
		nTrack::trkVehFrameCount(slot, t) = 0;
		nTrack::trkWeaponCount(slot, t) = 0;
		nTrack::trkTrailerCount(slot, t) = 0;
		nTrack::trkPlaySpawned(slot, t) = false;
		nTrack::trkPlayGhost(slot, t) = INVALID_GHOST_ID;
		nTrack::trkPlayVehicle(slot, t) = INVALID_GHOST_VEHICLE_ID;
		nTrack::trkPlayFrameIdx(slot, t) = 0;
		nTrack::trkPlayAimIdx(slot, t) = 0;
		nTrack::trkPlayBulletIdx(slot, t) = 0;
		nTrack::trkPlayVehFrameIdx(slot, t) = 0;
		nTrack::trkPlayWeaponIdx(slot, t) = 0;
		nTrack::trkPlayTrailerIdx(slot, t) = 0;
	}

	nRec::recSlotUsed(slot) = false;
	nRec::recCapturing(slot) = false;
	nRec::recFocusPlayer(slot) = -1;
	nRec::recIncludeEmptyVehicles(slot) = false;
	nRec::recTrackCount(slot) = 0;
	nRec::recDuration(slot) = 0;
	nRec::recIsPlaying(slot) = false;

	rec = INVALID_RECORDING_ID;
	return true;
}

/*
	Recording_IsCapturing
	Verifica si una Recording todavia esta capturando (entre Start y Stop).
*/
stock bool:Recording_IsCapturing(Recording:rec)
{
	if(!Recording_IsValid(rec)) return false;
	return nRec::recCapturing(_:rec);
}

/*
	Recording_GetFocusPlayer
	Devuelve el playerid sobre el que se centro Recording_Start.
*/
stock Recording_GetFocusPlayer(Recording:rec)
{
	if(!Recording_IsValid(rec)) return -1;
	return nRec::recFocusPlayer(_:rec);
}

/*
	Recording_IncludesEmptyVehicles
	Devuelve el valor de includeEmptyVehicles pasado en Recording_Start.
*/
stock bool:Recording_IncludesEmptyVehicles(Recording:rec)
{
	if(!Recording_IsValid(rec)) return false;
	return nRec::recIncludeEmptyVehicles(_:rec);
}

/*
	Recording_GetDuration
	Duracion de la sesion en ms. Mientras captura, devuelve el tiempo
	transcurrido hasta ahora; despues de Stop, la duracion final fija.
*/
stock Recording_GetDuration(Recording:rec)
{
	if(!Recording_IsValid(rec)) return 0;
	if(nRec::recCapturing(_:rec)) return GetTickCount() - nRec::recStartTick(_:rec);
	return nRec::recDuration(_:rec);
}

/*
	Recording_GetTrackCount
	Cantidad de tracks (entidades) que tiene la sesion hasta el momento.
*/
stock Recording_GetTrackCount(Recording:rec)
{
	if(!Recording_IsValid(rec)) return 0;
    if(ngrSession[_:rec][ngLive]) return ngrSession[_:rec][ngTracks];
	return nRec::recTrackCount(_:rec);
}

/*
	Recording_GetTrackInfo
	Devuelve los datos basicos de un track por indice (0-based).
*/
stock bool:Recording_GetTrackInfo(Recording:rec, trackindex, &type, &bool:isFocus, &realid, &skin, &model, &tStart, &tEnd, &frameCount)
{
	if(!Recording_IsValid(rec)) return false;
	new slot = _:rec;
    if(ngrSession[slot][ngLive])
    {
        new meta[11],d[NG_LIMIT];
        if(NG_Query(slot,trackindex,-1,meta,d)<0) return false;
        type=meta[0]; realid=meta[1]; isFocus=(type==TRACK_PLAYER && realid==nRec::recFocusPlayer(slot));
        skin=(type==TRACK_PLAYER)?meta[2]:-1; model=(type==TRACK_VEHICLE)?meta[2]:-1;
        tStart=meta[7]; tEnd=meta[8]; frameCount=meta[9];
        return true;
    }
	if(trackindex < 0 || trackindex >= nRec::recTrackCount(slot)) return false;

	type = nTrack::trkType(slot, trackindex);
	isFocus = nTrack::trkIsFocus(slot, trackindex);
	realid = nTrack::trkRealId(slot, trackindex);
	skin = nTrack::trkSkin(slot, trackindex);
	model = nTrack::trkModel(slot, trackindex);
	tStart = nTrack::trkStart(slot, trackindex);
	tEnd = nTrack::trkEnd(slot, trackindex);
	frameCount = nTrack::trkFrameCount(slot, trackindex);
	return true;
}

/*
	Recording_GetFrame
	Vuelca el frame `frameindex` del track `trackindex` en un struct
	onFoot[PR_OnFootSync] o inCar[PR_InCarSync] segun el tipo de frame.

	Retorna:
		FRAME_TYPE_FOOT / FRAME_TYPE_CAR / FRAME_TYPE_PASSENGER, o -1 si no existe.
*/
stock Recording_GetFrame(Recording:rec, trackindex, frameindex, onFoot[PR_OnFootSync], inCar[PR_InCarSync], &tick, &vehTrackRef, &seat = 0)
{
	if(!Recording_IsValid(rec)) return -1;
	new slot = _:rec;
    if(ngrSession[slot][ngLive])
    {
        new meta[11],d[NG_LIMIT];
        if(frameindex<0) return -1;
        new kind=NG_Query(slot,trackindex,frameindex,meta,d);
        tick=meta[8]; vehTrackRef=meta[10]; seat=0;
        switch(kind)
        {
            case 207: { for(new i;i<_:PR_OnFootSync;i++) onFoot[PR_OnFootSync:i]=d[i]; return FRAME_TYPE_FOOT; }
            case 200: { for(new i;i<_:PR_InCarSync;i++) inCar[PR_InCarSync:i]=d[i]; return FRAME_TYPE_CAR; }
            case 211:
            {
                new pa[PR_PassengerSync];
                for(new i;i<_:PR_PassengerSync;i++) pa[PR_PassengerSync:i]=d[i];
                seat=pa[PR_seatId];
                inCar[PR_vehicleId]=pa[PR_vehicleId];
                inCar[PR_playerHealth]=pa[PR_playerHealth];
                inCar[PR_armour]=pa[PR_playerArmour];
                inCar[PR_weaponId]=pa[PR_weaponId];
                inCar[PR_keys]=pa[PR_keys];
                inCar[PR_lrKey]=pa[PR_lrKey];
                inCar[PR_udKey]=pa[PR_udKey];
                inCar[PR_additionalKey]=pa[PR_additionalKey];
                for(new j;j<3;j++) inCar[PR_position][j]=pa[PR_position][j];
                return FRAME_TYPE_PASSENGER;
            }
        }
        return -1;
    }
	if(trackindex < 0 || trackindex >= nRec::recTrackCount(slot)) return -1;
	if(frameindex < 0 || frameindex >= nTrack::trkFrameCount(slot, trackindex)) return -1;

	tick = nFrame::frTick(slot, trackindex, frameindex);
	vehTrackRef = nFrame::frVehTrackRef(slot, trackindex, frameindex);
	seat = nFrame::frSeat(slot, trackindex, frameindex);

	new type = nFrame::frFrameType(slot, trackindex, frameindex);
	if(type == FRAME_TYPE_FOOT)
	{
		onFoot[PR_position][0] = Float:nFrame::frX(slot, trackindex, frameindex);
		onFoot[PR_position][1] = Float:nFrame::frY(slot, trackindex, frameindex);
		onFoot[PR_position][2] = Float:nFrame::frZ(slot, trackindex, frameindex);
		onFoot[PR_velocity][0] = Float:nFrame::frVX(slot, trackindex, frameindex);
		onFoot[PR_velocity][1] = Float:nFrame::frVY(slot, trackindex, frameindex);
		onFoot[PR_velocity][2] = Float:nFrame::frVZ(slot, trackindex, frameindex);
		onFoot[PR_quaternion][0] = Float:nFrame::frQW(slot, trackindex, frameindex);
		onFoot[PR_quaternion][1] = Float:nFrame::frQX(slot, trackindex, frameindex);
		onFoot[PR_quaternion][2] = Float:nFrame::frQY(slot, trackindex, frameindex);
		onFoot[PR_quaternion][3] = Float:nFrame::frQZ(slot, trackindex, frameindex);
		onFoot[PR_health] = nFrame::frHealth(slot, trackindex, frameindex);
		onFoot[PR_armour] = nFrame::frArmor(slot, trackindex, frameindex);
		onFoot[PR_weaponId] = nFrame::frWeapon(slot, trackindex, frameindex);
		onFoot[PR_specialAction] = nFrame::frSpecialAction(slot, trackindex, frameindex);
		onFoot[PR_keys] = nFrame::frKeys(slot, trackindex, frameindex);
		onFoot[PR_lrKey] = nFrame::frLRKey(slot, trackindex, frameindex);
		onFoot[PR_udKey] = nFrame::frUDKey(slot, trackindex, frameindex);
		onFoot[PR_animationId] = nFrame::frAnimId(slot, trackindex, frameindex);
		onFoot[PR_animationFlags] = nFrame::frAnimFlags(slot, trackindex, frameindex);
		onFoot[PR_additionalKey] = nFrame::frAdditionalKey(slot, trackindex, frameindex);
		onFoot[PR_surfingVehicleId] = nFrame::frSurfingVeh(slot, trackindex, frameindex);
		onFoot[PR_surfingOffsets][0] = Float:nFrame::frSurfingX(slot, trackindex, frameindex);
		onFoot[PR_surfingOffsets][1] = Float:nFrame::frSurfingY(slot, trackindex, frameindex);
		onFoot[PR_surfingOffsets][2] = Float:nFrame::frSurfingZ(slot, trackindex, frameindex);
	}
	else if(type == FRAME_TYPE_CAR)
	{
		inCar[PR_position][0] = Float:nFrame::frX(slot, trackindex, frameindex);
		inCar[PR_position][1] = Float:nFrame::frY(slot, trackindex, frameindex);
		inCar[PR_position][2] = Float:nFrame::frZ(slot, trackindex, frameindex);
		inCar[PR_velocity][0] = Float:nFrame::frVX(slot, trackindex, frameindex);
		inCar[PR_velocity][1] = Float:nFrame::frVY(slot, trackindex, frameindex);
		inCar[PR_velocity][2] = Float:nFrame::frVZ(slot, trackindex, frameindex);
		inCar[PR_quaternion][0] = Float:nFrame::frQW(slot, trackindex, frameindex);
		inCar[PR_quaternion][1] = Float:nFrame::frQX(slot, trackindex, frameindex);
		inCar[PR_quaternion][2] = Float:nFrame::frQY(slot, trackindex, frameindex);
		inCar[PR_quaternion][3] = Float:nFrame::frQZ(slot, trackindex, frameindex);
		inCar[PR_playerHealth] = nFrame::frHealth(slot, trackindex, frameindex);
		inCar[PR_armour] = nFrame::frArmor(slot, trackindex, frameindex);
		inCar[PR_weaponId] = nFrame::frWeapon(slot, trackindex, frameindex);
		inCar[PR_keys] = nFrame::frKeys(slot, trackindex, frameindex);
		inCar[PR_lrKey] = nFrame::frLRKey(slot, trackindex, frameindex);
		inCar[PR_udKey] = nFrame::frUDKey(slot, trackindex, frameindex);
		inCar[PR_vehicleHealth] = Float:nFrame::frVehHealth(slot, trackindex, frameindex);
		inCar[PR_sirenState] = nFrame::frSiren(slot, trackindex, frameindex);
		inCar[PR_additionalKey] = nFrame::frAdditionalKey(slot, trackindex, frameindex);
		inCar[PR_landingGearState] = nFrame::frLandingGear(slot, trackindex, frameindex);
		inCar[PR_trailerId] = nFrame::frTrailerId(slot, trackindex, frameindex);
		inCar[PR_trainSpeed] = Float:nFrame::frTrainSpeed(slot, trackindex, frameindex);
	}
	else // FRAME_TYPE_PASSENGER: reusamos inCar como contenedor
	{
		inCar[PR_position][0] = Float:nFrame::frX(slot, trackindex, frameindex);
		inCar[PR_position][1] = Float:nFrame::frY(slot, trackindex, frameindex);
		inCar[PR_position][2] = Float:nFrame::frZ(slot, trackindex, frameindex);
		inCar[PR_playerHealth] = nFrame::frHealth(slot, trackindex, frameindex);
		inCar[PR_armour] = nFrame::frArmor(slot, trackindex, frameindex);
		inCar[PR_weaponId] = nFrame::frWeapon(slot, trackindex, frameindex);
		inCar[PR_keys] = nFrame::frKeys(slot, trackindex, frameindex);
		inCar[PR_lrKey] = nFrame::frLRKey(slot, trackindex, frameindex);
		inCar[PR_udKey] = nFrame::frUDKey(slot, trackindex, frameindex);
		inCar[PR_additionalKey] = nFrame::frAdditionalKey(slot, trackindex, frameindex);
	}
	return type;
}

/*
	Recording_GetVehFrame
	Vuelca el frame de UNOCCUPIED_SYNC/TRAILER_SYNC de un track TRACK_VEHICLE.
	roll/direction son los vectores de orientacion del paquete (si el frame vino
	de TRAILER_SYNC, salen en {0,0,0}).
*/
stock bool:Recording_GetVehFrame(Recording:rec, trackindex, frameindex, &Float:x, &Float:y, &Float:z, &Float:vx, &Float:vy, &Float:vz, &Float:health, &tick, Float:roll[3], Float:direction[3], Float:turn[3] = {0.0, 0.0, 0.0})
{
	if(!Recording_IsValid(rec)) return false;
	new slot = _:rec;
    if(ngrSession[slot][ngLive])
    {
        if(frameindex<0) return false;
        new meta[11],d[NG_LIMIT];
        new kind=NG_Query(slot,trackindex,frameindex,meta,d,true);
        if(kind<0) return false;
        tick=meta[8];
        if(kind==209)
        {
            new u[PR_UnoccupiedSync];
            for(new i;i<_:PR_UnoccupiedSync;i++) u[PR_UnoccupiedSync:i]=d[i];
            x=u[PR_position][0]; y=u[PR_position][1]; z=u[PR_position][2];
            vx=u[PR_velocity][0]; vy=u[PR_velocity][1]; vz=u[PR_velocity][2];
            health=u[PR_vehicleHealth];
            for(new i;i<3;i++) { roll[i]=u[PR_roll][i]; direction[i]=u[PR_direction][i]; turn[i]=u[PR_angularVelocity][i]; }
        }
        else
        {
            new u[PR_TrailerSync];
            for(new i;i<_:PR_TrailerSync;i++) u[PR_TrailerSync:i]=d[i];
            x=u[PR_position][0]; y=u[PR_position][1]; z=u[PR_position][2];
            vx=u[PR_velocity][0]; vy=u[PR_velocity][1]; vz=u[PR_velocity][2];
            health=1000.0;
            for(new i;i<3;i++) { roll[i]=0.0; direction[i]=0.0; turn[i]=u[PR_angularVelocity][i]; }
        }
        return true;
    }
	if(trackindex < 0 || trackindex >= nRec::recTrackCount(slot)) return false;
	if(frameindex < 0 || frameindex >= nTrack::trkVehFrameCount(slot, trackindex)) return false;

	tick = nVehFrame::vfTick(slot, trackindex, frameindex);
	x = Float:nVehFrame::vfX(slot, trackindex, frameindex);
	y = Float:nVehFrame::vfY(slot, trackindex, frameindex);
	z = Float:nVehFrame::vfZ(slot, trackindex, frameindex);
	vx = Float:nVehFrame::vfVX(slot, trackindex, frameindex);
	vy = Float:nVehFrame::vfVY(slot, trackindex, frameindex);
	vz = Float:nVehFrame::vfVZ(slot, trackindex, frameindex);
	health = Float:nVehFrame::vfHealth(slot, trackindex, frameindex);
	roll[0] = Float:nVehFrame::vfRollX(slot, trackindex, frameindex);
	roll[1] = Float:nVehFrame::vfRollY(slot, trackindex, frameindex);
	roll[2] = Float:nVehFrame::vfRollZ(slot, trackindex, frameindex);
	direction[0] = Float:nVehFrame::vfDirX(slot, trackindex, frameindex);
	direction[1] = Float:nVehFrame::vfDirY(slot, trackindex, frameindex);
	direction[2] = Float:nVehFrame::vfDirZ(slot, trackindex, frameindex);
	turn[0] = Float:nVehFrame::vfTurnX(slot, trackindex, frameindex);
	turn[1] = Float:nVehFrame::vfTurnY(slot, trackindex, frameindex);
	turn[2] = Float:nVehFrame::vfTurnZ(slot, trackindex, frameindex);
	return true;
}

//       _____          _____ _______ _    _ _____  ______
//      / ____|   /\   |  __ \__   __| |  | |  __ \|  ____|
//     | |       /  \  | |__) | | |  | |  | | |__) | |__
//     | |      / /\ \ |  ___/  | |  | |  | |  _  /|  __|
//     | |____ / ____ \| |      | |  | |__| | | \ \| |____
//      \_____/_/    \_\_|      |_|   \____/|_|  \_\______|
//
//

// Busca el track activo y abierto (trkEnd == -1) del tipo y realId dados.
static stock Internal_FindOpenTrackByRealId(recslot, type, realid)
{
	for(new t = 0, count = nRec::recTrackCount(recslot); t < count; t++)
	{
		if(nTrack::trkActive(recslot, t) && nTrack::trkType(recslot, t) == type
			&& nTrack::trkRealId(recslot, t) == realid && nTrack::trkEnd(recslot, t) == -1)
			return t;
	}
	return -1;
}

static stock /* bool: */Internal_IsVehicleOccupied(vehicleid)
{
	for(new i = 0; i < MAX_PLAYERS; i++)
	{
		if(!IsPlayerConnected(i)) continue;
		if(GetPlayerVehicleID(i) == vehicleid) return true;
	}
	return false;
}

stock Recording:Recording_StartSession(const filename[])
{
    return Recording_Start(-1,false,filename);
}
stock bool:Recording_AddPlayer(Recording:rec,playerid)
{
    if(!Recording_IsCapturing(rec) || !IsPlayerConnected(playerid)) return false;
    if(Internal_FindOpenTrackByRealId(_:rec,TRACK_PLAYER,playerid)>=0) return true;
    new Float:x,Float:y,Float:z,Float:a;
    GetPlayerPos(playerid,x,y,z);
    GetPlayerFacingAngle(playerid,a);
    return Internal_OpenTrack(_:rec,TRACK_PLAYER,playerid,false,GetPlayerSkin(playerid),-1,x,y,z,a)>=0;
}
stock bool:Recording_RemovePlayer(Recording:rec,playerid)
{
    if(!Recording_IsCapturing(rec)) return false;
    return Internal_CloseTrack(_:rec,Internal_FindOpenTrackByRealId(_:rec,TRACK_PLAYER,playerid));
}
stock bool:Recording_AddVehicle(Recording:rec,vehicleid)
{
    if(!Recording_IsCapturing(rec) || !IsValidVehicle(vehicleid)) return false;
    if(Internal_FindOpenTrackByRealId(_:rec,TRACK_VEHICLE,vehicleid)>=0) return true;
    new Float:x,Float:y,Float:z,Float:a;
    GetVehiclePos(vehicleid,x,y,z);
    GetVehicleZAngle(vehicleid,a);
    return Internal_OpenTrack(_:rec,TRACK_VEHICLE,vehicleid,false,-1,GetVehicleModel(vehicleid),x,y,z,a)>=0;
}
stock bool:Recording_RemoveVehicle(Recording:rec,vehicleid)
{
    if(!Recording_IsCapturing(rec)) return false;
    return Internal_CloseTrack(_:rec,Internal_FindOpenTrackByRealId(_:rec,TRACK_VEHICLE,vehicleid));
}

public OnPlayerStreamIn(playerid, forplayerid)
{
	for(new r = 0; r < MAX_RECORDINGS; r++)
	{
		if(!nRec::recSlotUsed(r) || !nRec::recCapturing(r)) continue;
		if(nRec::recFocusPlayer(r) != forplayerid) continue;
		if(playerid == forplayerid) continue;

		new Float:px, Float:py, Float:pz;
		GetPlayerPos(playerid, px, py, pz);
		Internal_OpenTrack(r, TRACK_PLAYER, playerid, false, GetPlayerSkin(playerid), -1, px, py, pz);
	}

	#if defined NGR_OnPlayerStreamIn
		return NGR_OnPlayerStreamIn(playerid, forplayerid);
	#else
		return 1;
	#endif
}
#if defined _ALS_OnPlayerStreamIn
	#undef OnPlayerStreamIn
#else
	#define _ALS_OnPlayerStreamIn
#endif
#define OnPlayerStreamIn NGR_OnPlayerStreamIn
#if defined NGR_OnPlayerStreamIn
	forward NGR_OnPlayerStreamIn(playerid, forplayerid);
#endif

public OnPlayerStreamOut(playerid, forplayerid)
{
	for(new r = 0; r < MAX_RECORDINGS; r++)
	{
		if(!nRec::recSlotUsed(r) || !nRec::recCapturing(r)) continue;
		if(nRec::recFocusPlayer(r) != forplayerid) continue;
		if(playerid == forplayerid) continue;

		new t = Internal_FindOpenTrackByRealId(r, TRACK_PLAYER, playerid);
		if(t != -1) Internal_CloseTrack(r, t);
	}

	#if defined NGR_OnPlayerStreamOut
		return NGR_OnPlayerStreamOut(playerid, forplayerid);
	#else
		return 1;
	#endif
}
#if defined _ALS_OnPlayerStreamOut
	#undef OnPlayerStreamOut
#else
	#define _ALS_OnPlayerStreamOut
#endif
#define OnPlayerStreamOut NGR_OnPlayerStreamOut
#if defined NGR_OnPlayerStreamOut
	forward NGR_OnPlayerStreamOut(playerid, forplayerid);
#endif

public OnVehicleStreamIn(vehicleid, forplayerid)
{
	for(new r = 0; r < MAX_RECORDINGS; r++)
	{
		if(!nRec::recSlotUsed(r) || !nRec::recCapturing(r)) continue;
		if(nRec::recFocusPlayer(r) != forplayerid) continue;

		if(!nRec::recIncludeEmptyVehicles(r) && !Internal_IsVehicleOccupied(vehicleid)) continue;

		new Float:vx, Float:vy, Float:vz, Float:vAngle;
		GetVehiclePos(vehicleid, vx, vy, vz);
		GetVehicleZAngle(vehicleid, vAngle);
		Internal_OpenTrack(r, TRACK_VEHICLE, vehicleid, false, -1, GetVehicleModel(vehicleid), vx, vy, vz, vAngle);
	}

	#if defined NGR_OnVehicleStreamIn
		return NGR_OnVehicleStreamIn(vehicleid, forplayerid);
	#else
		return 1;
	#endif
}
#if defined _ALS_OnVehicleStreamIn
	#undef OnVehicleStreamIn
#else
	#define _ALS_OnVehicleStreamIn
#endif
#define OnVehicleStreamIn NGR_OnVehicleStreamIn
#if defined NGR_OnVehicleStreamIn
	forward NGR_OnVehicleStreamIn(vehicleid, forplayerid);
#endif

public OnVehicleStreamOut(vehicleid, forplayerid)
{
	for(new r = 0; r < MAX_RECORDINGS; r++)
	{
		if(!nRec::recSlotUsed(r) || !nRec::recCapturing(r)) continue;
		if(nRec::recFocusPlayer(r) != forplayerid) continue;

		new t = Internal_FindOpenTrackByRealId(r, TRACK_VEHICLE, vehicleid);
		if(t != -1) Internal_CloseTrack(r, t);
	}

	#if defined NGR_OnVehicleStreamOut
		return NGR_OnVehicleStreamOut(vehicleid, forplayerid);
	#else
		return 1;
	#endif
}
#if defined _ALS_OnVehicleStreamOut
	#undef OnVehicleStreamOut
#else
	#define _ALS_OnVehicleStreamOut
#endif
#define OnVehicleStreamOut NGR_OnVehicleStreamOut
#if defined NGR_OnVehicleStreamOut
	forward NGR_OnVehicleStreamOut(vehicleid, forplayerid);
#endif

// Enganche/desenganche de trailer. Abre track del trailer on-demand y registra
// el evento para reproducirlo correctamente.
public OnTrailerUpdate(playerid, vehicleid)
{
	if(g_ActiveCaptureCount > 0)
	{
		new towveh = GetPlayerVehicleID(playerid);
		new trailerid = (towveh != 0) ? GetVehicleTrailer(towveh) : 0;

		for(new r = 0; r < MAX_RECORDINGS; r++)
		{
			if(!nRec::recSlotUsed(r) || !nRec::recCapturing(r)) continue;
            if(!towveh || Internal_FindOpenTrackByRealId(r,TRACK_PLAYER,playerid)<0) continue;
            if(!Recording_AddVehicle(Recording:r,towveh)) continue;
            if(trailerid) Recording_AddVehicle(Recording:r,trailerid);
            new data[1];
            data[0]=trailerid;
            NG_Record(r,Internal_FindOpenTrackByRealId(r,TRACK_VEHICLE,towveh),NG_TOW,data,1,playerid);
        }
	}

	#if defined NGR_OnTrailerUpdate
		return NGR_OnTrailerUpdate(playerid, vehicleid);
	#else
		return 1;
	#endif
}
#if defined _ALS_OnTrailerUpdate
	#undef OnTrailerUpdate
#else
	#define _ALS_OnTrailerUpdate
#endif
#define OnTrailerUpdate NGR_OnTrailerUpdate
#if defined NGR_OnTrailerUpdate
	forward NGR_OnTrailerUpdate(playerid, vehicleid);
#endif

// ============================================================================
// Hooks de sync packets
// ============================================================================

// Pack as little-endian 32-bit words. Keep byte length for an exact tail.
static stock NG_Wire(BitStream:bs,bytes,raw[],base)
{
    if(base+1+(bytes+3)/4>NG_LIMIT) return -1;
    BS_SetReadOffset(bs,0);
    raw[base++]=bytes;
    for(new i;i<bytes/4;i++) BS_ReadValue(bs,PR_UINT32,raw[base++]);
    if(bytes%4)
    {
        new value;
        raw[base]=0;
        for(new i;i<bytes%4;i++)
        {
            BS_ReadValue(bs,PR_UINT8,value);
            raw[base]|=(value & 255) << (8*i);
        }
        base++;
    }
    return base;
}

static stock NG_Reject(playerid,kind)
{
    for(new r;r<MAX_RECORDINGS;r++)
        if(nRec::recCapturing(r) && Internal_FindOpenTrackByRealId(r,TRACK_PLAYER,playerid)>=0)
            if(!ngReject[r]++) printf("[NGR6] rejected malformed %d in %d",kind,r);
    return 1;
}
IPacket:ONFOOT_SYNC(playerid, BitStream:bs)
{
    if(!g_ActiveCaptureCount) return 1;
    new bytes,offset;
    BS_GetNumberOfBytesUsed(bs,bytes);
    if(bytes<69) return NG_Reject(playerid,207);
    BS_GetReadOffset(bs,offset);
    BS_SetReadOffset(bs,8);
    new a[PR_OnFootSync];
    BS_ReadOnFootSync(bs,a);
    new raw[NG_LIMIT];
    for(new j;j<sizeof a;j++) raw[j]=a[PR_OnFootSync:j];
    new rawSize=NG_Wire(bs,bytes,raw,sizeof a);
    BS_SetReadOffset(bs,offset);
    if(rawSize<0) return NG_Reject(playerid,0);
    for(new r;r<MAX_RECORDINGS;r++)
    {
        if(!nRec::recCapturing(r)) continue;
        new t=Internal_FindOpenTrackByRealId(r,TRACK_PLAYER,playerid);
        if(t<0) continue;
        NG_Record(r,t,207,raw,rawSize,-1);
    }
    return 1;
}

IPacket:DRIVER_SYNC(playerid, BitStream:bs)
{
    if(!g_ActiveCaptureCount) return 1;
    new bytes,offset;
    BS_GetNumberOfBytesUsed(bs,bytes);
    if(bytes<64) return NG_Reject(playerid,200);
    BS_GetReadOffset(bs,offset);
    BS_SetReadOffset(bs,8);
    new a[PR_InCarSync];
    BS_ReadInCarSync(bs,a);
    new raw[NG_LIMIT];
    for(new j;j<sizeof a;j++) raw[j]=a[PR_InCarSync:j];
    new rawSize=NG_Wire(bs,bytes,raw,sizeof a);
    BS_SetReadOffset(bs,offset);
    if(rawSize<0) return NG_Reject(playerid,0);
    for(new r;r<MAX_RECORDINGS;r++)
    {
        if(!nRec::recCapturing(r)) continue;
        new t=Internal_FindOpenTrackByRealId(r,TRACK_PLAYER,playerid);
        if(t<0) continue;
        new vehicleSerial=-1;
        if(Recording_AddVehicle(Recording:r,a[PR_vehicleId]))
        {
            new vt=Internal_FindOpenTrackByRealId(r,TRACK_VEHICLE,a[PR_vehicleId]);
            if(vt>=0) vehicleSerial=ngSerial[r][vt];
        }
        NG_Record(r,t,200,raw,rawSize,vehicleSerial);
    }
    return 1;
}

IPacket:PASSENGER_SYNC_PACKET(playerid, BitStream:bs)
{
    if(!g_ActiveCaptureCount) return 1;
    new bytes,offset;
    BS_GetNumberOfBytesUsed(bs,bytes);
    if(bytes<25) return NG_Reject(playerid,211);
    BS_GetReadOffset(bs,offset);
    BS_SetReadOffset(bs,8);
    new a[PR_PassengerSync];
    BS_ReadPassengerSync(bs,a);
    new raw[NG_LIMIT];
    for(new j;j<sizeof a;j++) raw[j]=a[PR_PassengerSync:j];
    new rawSize=NG_Wire(bs,bytes,raw,sizeof a);
    BS_SetReadOffset(bs,offset);
    if(rawSize<0) return NG_Reject(playerid,0);
    for(new r;r<MAX_RECORDINGS;r++)
    {
        if(!nRec::recCapturing(r)) continue;
        new t=Internal_FindOpenTrackByRealId(r,TRACK_PLAYER,playerid);
        if(t<0) continue;
        new vehicleSerial=-1;
        if(Recording_AddVehicle(Recording:r,a[PR_vehicleId]))
        {
            new vt=Internal_FindOpenTrackByRealId(r,TRACK_VEHICLE,a[PR_vehicleId]);
            if(vt>=0) vehicleSerial=ngSerial[r][vt];
        }
        NG_Record(r,t,211,raw,rawSize,vehicleSerial);
    }
    return 1;
}

IPacket:AIM_SYNC_PACKET(playerid, BitStream:bs)
{
    if(!g_ActiveCaptureCount) return 1;
    new bytes,offset;
    BS_GetNumberOfBytesUsed(bs,bytes);
    if(bytes<32) return NG_Reject(playerid,203);
    BS_GetReadOffset(bs,offset);
    BS_SetReadOffset(bs,8);
    new a[PR_AimSync];
    BS_ReadAimSync(bs,a);
    new raw[NG_LIMIT];
    for(new j;j<sizeof a;j++) raw[j]=a[PR_AimSync:j];
    new rawSize=NG_Wire(bs,bytes,raw,sizeof a);
    BS_SetReadOffset(bs,offset);
    if(rawSize<0) return NG_Reject(playerid,0);
    for(new r;r<MAX_RECORDINGS;r++)
    {
        if(!nRec::recCapturing(r)) continue;
        new t=Internal_FindOpenTrackByRealId(r,TRACK_PLAYER,playerid);
        if(t<0) continue;
        NG_Record(r,t,203,raw,rawSize,playerid);
    }
    return 1;
}

IPacket:BULLET_SYNC_PACKET(playerid, BitStream:bs)
{
    if(!g_ActiveCaptureCount) return 1;
    new bytes,offset;
    BS_GetNumberOfBytesUsed(bs,bytes);
    if(bytes<41) return NG_Reject(playerid,206);
    BS_GetReadOffset(bs,offset);
    BS_SetReadOffset(bs,8);
    new a[PR_BulletSync];
    BS_ReadBulletSync(bs,a);
    new raw[NG_LIMIT];
    for(new j;j<sizeof a;j++) raw[j]=a[PR_BulletSync:j];
    new rawSize=NG_Wire(bs,bytes,raw,sizeof a);
    BS_SetReadOffset(bs,offset);
    if(rawSize<0) return NG_Reject(playerid,0);
    for(new r;r<MAX_RECORDINGS;r++)
    {
        if(!nRec::recCapturing(r)) continue;
        new t=Internal_FindOpenTrackByRealId(r,TRACK_PLAYER,playerid);
        if(t<0) continue;
        NG_Record(r,t,206,raw,rawSize,playerid);
    }
    return 1;
}

IPacket:UNOCCUPIED_SYNC(playerid, BitStream:bs)
{
    if(!g_ActiveCaptureCount) return 1;
    new bytes,offset;
    BS_GetNumberOfBytesUsed(bs,bytes);
    if(bytes<68) return NG_Reject(playerid,209);
    BS_GetReadOffset(bs,offset);
    BS_SetReadOffset(bs,8);
    new a[PR_UnoccupiedSync];
    BS_ReadUnoccupiedSync(bs,a);
    new raw[NG_LIMIT];
    for(new j;j<sizeof a;j++) raw[j]=a[PR_UnoccupiedSync:j];
    new rawSize=NG_Wire(bs,bytes,raw,sizeof a);
    BS_SetReadOffset(bs,offset);
    if(rawSize<0) return NG_Reject(playerid,0);
    for(new r;r<MAX_RECORDINGS;r++)
    {
        if(!nRec::recCapturing(r)) continue;
        new t=Internal_FindOpenTrackByRealId(r,TRACK_PLAYER,playerid);
        new id=a[PR_vehicleId];
        new vt=Internal_FindOpenTrackByRealId(r,TRACK_VEHICLE,id);
        if(vt<0)
        {
            if(t<0 && !(nRec::recIncludeEmptyVehicles(r) && IsVehicleStreamedIn(id,nRec::recFocusPlayer(r)))) continue;
            if(!Recording_AddVehicle(Recording:r,id)) { NG_Fail(r,9); continue; }
            vt=Internal_FindOpenTrackByRealId(r,TRACK_VEHICLE,id);
        }
        t=vt;
        NG_Record(r,t,209,raw,rawSize,playerid);
    }
    return 1;
}

IPacket:TRAILER_SYNC(playerid, BitStream:bs)
{
    if(!g_ActiveCaptureCount) return 1;
    new bytes,offset;
    BS_GetNumberOfBytesUsed(bs,bytes);
    if(bytes<55) return NG_Reject(playerid,210);
    BS_GetReadOffset(bs,offset);
    BS_SetReadOffset(bs,8);
    new a[PR_TrailerSync];
    BS_ReadTrailerSync(bs,a);
    new raw[NG_LIMIT];
    for(new j;j<sizeof a;j++) raw[j]=a[PR_TrailerSync:j];
    new rawSize=NG_Wire(bs,bytes,raw,sizeof a);
    BS_SetReadOffset(bs,offset);
    if(rawSize<0) return NG_Reject(playerid,0);
    for(new r;r<MAX_RECORDINGS;r++)
    {
        if(!nRec::recCapturing(r)) continue;
        new t=Internal_FindOpenTrackByRealId(r,TRACK_PLAYER,playerid);
        new id=a[PR_trailerId];
        new vt=Internal_FindOpenTrackByRealId(r,TRACK_VEHICLE,id);
        if(vt<0)
        {
            if(t<0 && !(nRec::recIncludeEmptyVehicles(r) && IsVehicleStreamedIn(id,nRec::recFocusPlayer(r)))) continue;
            if(!Recording_AddVehicle(Recording:r,id)) { NG_Fail(r,9); continue; }
            vt=Internal_FindOpenTrackByRealId(r,TRACK_VEHICLE,id);
        }
        t=vt;
        NG_Record(r,t,210,raw,rawSize,playerid);
    }
    return 1;
}

IPacket:WEAPONS_UPDATE_PACKET(playerid, BitStream:bs)
{
    if(!g_ActiveCaptureCount) return 1;
    new bytes,offset;
    BS_GetNumberOfBytesUsed(bs,bytes);
    if(bytes<5 || (bytes-5)%4 || bytes>57) return NG_Reject(playerid,204);
    BS_GetReadOffset(bs,offset);
    BS_SetReadOffset(bs,8);
    new a[PR_WeaponsUpdate];
    BS_ReadWeaponsUpdate(bs,a);
    new raw[NG_LIMIT];
    for(new j;j<sizeof a;j++) raw[j]=a[PR_WeaponsUpdate:j];
    new rawSize=NG_Wire(bs,bytes,raw,sizeof a);
    BS_SetReadOffset(bs,offset);
    if(rawSize<0) return NG_Reject(playerid,0);
    for(new r;r<MAX_RECORDINGS;r++)
    {
        if(!nRec::recCapturing(r)) continue;
        new t=Internal_FindOpenTrackByRealId(r,TRACK_PLAYER,playerid);
        if(t<0) continue;
        NG_Record(r,t,204,raw,rawSize,playerid);
    }
    return 1;
}

//      _____  _           __     ______          _____ _  __
//     |  __ \| |        /\\ \   / /  _ \   /\   / ____| |/ /
//     | |__) | |       /  \\ \_/ /| |_) | /  \ | |    | ' /
//     |  ___/| |      / /\ \\   / |  _ < / /\ \| |    |  <
//     | |    | |____ / ____ \| |  | |_) / ____ \ |____| . \
//     |_|    |______/_/    \_\_|  |____/_/    \_\_____|_|\_\
//
//

static stock Internal_SpawnTrackGhost(recslot, trackindex)
{
	new bool:ok = false;
	if(nTrack::trkType(recslot, trackindex) == TRACK_PLAYER)
	{
		new Ghost:g = Ghost_Create(
			nTrack::trkSkin(recslot, trackindex),
			nTrack::trkSpawnX(recslot, trackindex), nTrack::trkSpawnY(recslot, trackindex), nTrack::trkSpawnZ(recslot, trackindex), .ownerid=ngOwner[recslot]
		);
		nTrack::trkPlayGhost(recslot, trackindex) = g;
		ok = Ghost_IsValid(g);
	}
	else // TRACK_VEHICLE
	{
		new GhostVehicle:v = Ghost_CreateVehicle(
			nTrack::trkModel(recslot, trackindex),
			nTrack::trkSpawnX(recslot, trackindex), nTrack::trkSpawnY(recslot, trackindex), nTrack::trkSpawnZ(recslot, trackindex),
			.angle = nTrack::trkSpawnAngle(recslot, trackindex), .ownerid=ngOwner[recslot]
		);
		nTrack::trkPlayVehicle(recslot, trackindex) = v;
		ok = Ghost_IsVehicleValid(v);
	}
	nTrack::trkPlaySpawned(recslot, trackindex) = ok;
}

static stock Internal_DespawnTrackGhost(recslot, trackindex)
{
	if(nTrack::trkType(recslot, trackindex) == TRACK_PLAYER)
	{
		new Ghost:g = nTrack::trkPlayGhost(recslot, trackindex);
		if(Ghost_IsValid(g)) Ghost_Destroy(g);
		nTrack::trkPlayGhost(recslot, trackindex) = INVALID_GHOST_ID;
	}
	else
	{
		new GhostVehicle:v = nTrack::trkPlayVehicle(recslot, trackindex);
		if(Ghost_IsVehicleValid(v)) Ghost_DestroyVehicle(v);
		nTrack::trkPlayVehicle(recslot, trackindex) = INVALID_GHOST_VEHICLE_ID;
	}
	nTrack::trkPlaySpawned(recslot, trackindex) = false;
}

// Aplica el frame `frameidx` al ghost del track, resolviendo entrar/salir de
// vehiculo segun haga falta usando el track de vehiculo referenciado.
static stock Internal_ApplyTrackFrame(recslot, trackindex, frameidx)
{
	new Ghost:g = nTrack::trkPlayGhost(recslot, trackindex);
	if(!Ghost_IsValid(g)) return;

	new onFoot[PR_OnFootSync], inCar[PR_InCarSync], tick, vehTrackRef, seat;
	new type = Recording_GetFrame(Recording:recslot, trackindex, frameidx, onFoot, inCar, tick, vehTrackRef, seat);

	if(type == FRAME_TYPE_FOOT)
	{
		if(Ghost_IsInVehicle(g)) Ghost_ExitVehicle(g);
		Ghost_ApplyOnFoot(g, onFoot);
	}
	else if(type == FRAME_TYPE_CAR)
	{
		if(!Ghost_IsInVehicle(g) && vehTrackRef >= 0 && vehTrackRef < nRec::recTrackCount(recslot) && nTrack::trkPlaySpawned(recslot, vehTrackRef))
		{
			new GhostVehicle:v = nTrack::trkPlayVehicle(recslot, vehTrackRef);
			if(Ghost_IsVehicleValid(v)) Ghost_EnterVehicle(g, v);
		}
		if(Ghost_IsInVehicle(g)) Ghost_ApplyInCar(g, inCar);
	}
	else // FRAME_TYPE_PASSENGER
	{
		if(!Ghost_IsInVehicle(g) && vehTrackRef >= 0 && vehTrackRef < nRec::recTrackCount(recslot) && nTrack::trkPlaySpawned(recslot, vehTrackRef))
		{
			new GhostVehicle:v = nTrack::trkPlayVehicle(recslot, vehTrackRef);
			if(Ghost_IsVehicleValid(v)) Ghost_EnterVehicle(g, v, seat);
		}
		if(Ghost_IsPassenger(g))
		{
			new passenger[PR_PassengerSync];
			passenger[PR_driveBy] = nFrame::frDriveBy(recslot, trackindex, frameidx);
			passenger[PR_weaponId] = inCar[PR_weaponId];
			passenger[PR_additionalKey] = inCar[PR_additionalKey];
			passenger[PR_playerHealth] = inCar[PR_playerHealth];
			passenger[PR_playerArmour] = inCar[PR_armour];
			passenger[PR_lrKey] = inCar[PR_lrKey];
			passenger[PR_udKey] = inCar[PR_udKey];
			passenger[PR_keys] = inCar[PR_keys];
			passenger[PR_position][0] = Float:nFrame::frX(recslot, trackindex, frameidx);
			passenger[PR_position][1] = Float:nFrame::frY(recslot, trackindex, frameidx);
			passenger[PR_position][2] = Float:nFrame::frZ(recslot, trackindex, frameidx);
			Ghost_ApplyPassenger(g, passenger);
		}
	}
}

// Obtiene el virtualid del Ghost de jugador mas adecuado para actuar como reportero de fisica.
// Si hay un Ghost valido spawneado en la grabacion, devuelve su virtualid; si no, INVALID_PLAYER_ID.
static stock Internal_FindActiveGhostVid(recslot)
{
	for(new t = 0, count = nRec::recTrackCount(recslot); t < count; t++)
	{
		if(nTrack::trkActive(recslot, t) && nTrack::trkType(recslot, t) == TRACK_PLAYER && nTrack::trkPlaySpawned(recslot, t))
		{
			new Ghost:g = nTrack::trkPlayGhost(recslot, t);
			if(Ghost_IsValid(g))
			{
				new vid = Ghost_GetVirtualId(g);
				if(vid != INVALID_PLAYER_ID) return vid;
			}
		}
	}
	return INVALID_PLAYER_ID;
}

static stock Internal_UpdateTrackPlayback(recslot, trackindex, elapsed)
{
	new tStart = nTrack::trkStart(recslot, trackindex);
	new tEnd = nTrack::trkEnd(recslot, trackindex);

    if(tEnd!=-1 && elapsed>=tEnd && !nTrack::trkPlaySpawned(recslot,trackindex)) return;
	if(!nTrack::trkPlaySpawned(recslot, trackindex))
	{
		if(elapsed < tStart) return;
		Internal_SpawnTrackGhost(recslot, trackindex);
        if(!nTrack::trkPlaySpawned(recslot,trackindex)) return;
	}

	new trackElapsed = elapsed - tStart;

	new Ghost:g = nTrack::trkPlayGhost(recslot, trackindex);
	if(nTrack::trkType(recslot, trackindex) == TRACK_PLAYER)
	{
		new frameCount = nTrack::trkFrameCount(recslot, trackindex);
		new fi = nTrack::trkPlayFrameIdx(recslot, trackindex);
		new aimCount = (Ghost_IsValid(g)) ? nTrack::trkAimCount(recslot, trackindex) : 0;
		new ai = nTrack::trkPlayAimIdx(recslot, trackindex);
		new bulletCount = (Ghost_IsValid(g)) ? nTrack::trkBulletCount(recslot, trackindex) : 0;
		new bi = nTrack::trkPlayBulletIdx(recslot, trackindex);

		// Despacho en orden cronologico estricto (Aim -> Bullet -> Frame en el mismo tick)
		// para evitar que el ped cancele animaciones o se desincronice en combate rapido / C-Bug
		while((fi < frameCount && nFrame::frTick(recslot, trackindex, fi) <= trackElapsed) ||
		      (ai < aimCount && nAimEv::aimTick(recslot, trackindex, ai) <= trackElapsed) ||
		      (bi < bulletCount && nBulletEv::bulTick(recslot, trackindex, bi) <= trackElapsed))
		{
			new tFrame = 0x7FFFFFFF;
			if(fi < frameCount && nFrame::frTick(recslot, trackindex, fi) <= trackElapsed)
			{
				tFrame = nFrame::frTick(recslot, trackindex, fi);
			}
			new tAim = 0x7FFFFFFF;
			if(ai < aimCount && nAimEv::aimTick(recslot, trackindex, ai) <= trackElapsed)
			{
				tAim = nAimEv::aimTick(recslot, trackindex, ai);
			}
			new tBul = 0x7FFFFFFF;
			if(bi < bulletCount && nBulletEv::bulTick(recslot, trackindex, bi) <= trackElapsed)
			{
				tBul = nBulletEv::bulTick(recslot, trackindex, bi);
			}

			if(tAim <= tFrame && tAim <= tBul)
			{
				new aim[PR_AimSync];
				aim[PR_camMode] = nAimEv::aimCamMode(recslot, trackindex, ai);
				aim[PR_camFrontVec][0] = Float:nAimEv::aimFrontX(recslot, trackindex, ai);
				aim[PR_camFrontVec][1] = Float:nAimEv::aimFrontY(recslot, trackindex, ai);
				aim[PR_camFrontVec][2] = Float:nAimEv::aimFrontZ(recslot, trackindex, ai);
				aim[PR_camPos][0] = Float:nAimEv::aimPosX(recslot, trackindex, ai);
				aim[PR_camPos][1] = Float:nAimEv::aimPosY(recslot, trackindex, ai);
				aim[PR_camPos][2] = Float:nAimEv::aimPosZ(recslot, trackindex, ai);
				aim[PR_aimZ] = Float:nAimEv::aimZ(recslot, trackindex, ai);
				aim[PR_camZoom] = nAimEv::aimCamZoom(recslot, trackindex, ai);
				aim[PR_weaponState] = nAimEv::aimWeaponState(recslot, trackindex, ai);
				aim[PR_aspectRatio] = nAimEv::aimAspectRatio(recslot, trackindex, ai);
				Ghost_ApplyAim(g, aim);
				ai++;
			}
			else if(tBul <= tFrame && tBul <= tAim)
			{
				new bullet[PR_BulletSync];
				bullet[PR_hitType] = nBulletEv::bulHitType(recslot, trackindex, bi);
				bullet[PR_hitId] = nBulletEv::bulHitId(recslot, trackindex, bi);
				bullet[PR_origin][0] = Float:nBulletEv::bulOriginX(recslot, trackindex, bi);
				bullet[PR_origin][1] = Float:nBulletEv::bulOriginY(recslot, trackindex, bi);
				bullet[PR_origin][2] = Float:nBulletEv::bulOriginZ(recslot, trackindex, bi);
				bullet[PR_hitPos][0] = Float:nBulletEv::bulHitX(recslot, trackindex, bi);
				bullet[PR_hitPos][1] = Float:nBulletEv::bulHitY(recslot, trackindex, bi);
				bullet[PR_hitPos][2] = Float:nBulletEv::bulHitZ(recslot, trackindex, bi);
				bullet[PR_offsets][0] = Float:nBulletEv::bulOffX(recslot, trackindex, bi);
				bullet[PR_offsets][1] = Float:nBulletEv::bulOffY(recslot, trackindex, bi);
				bullet[PR_offsets][2] = Float:nBulletEv::bulOffZ(recslot, trackindex, bi);
				bullet[PR_weaponId] = nBulletEv::bulWeapon(recslot, trackindex, bi);
				Ghost_ApplyBullet(g, bullet);
				bi++;
			}
			else
			{
				Internal_ApplyTrackFrame(recslot, trackindex, fi);
				fi++;
			}
		}
		nTrack::trkPlayFrameIdx(recslot, trackindex) = fi;
		nTrack::trkPlayAimIdx(recslot, trackindex) = ai;
		nTrack::trkPlayBulletIdx(recslot, trackindex) = bi;
	}
	else
	{
		new frameCount = nTrack::trkFrameCount(recslot, trackindex);
		new fi = nTrack::trkPlayFrameIdx(recslot, trackindex);
		while(fi < frameCount && nFrame::frTick(recslot, trackindex, fi) <= trackElapsed)
		{
			Internal_ApplyTrackFrame(recslot, trackindex, fi);
			fi++;
		}
		nTrack::trkPlayFrameIdx(recslot, trackindex) = fi;
	}

	if(nTrack::trkType(recslot, trackindex) == TRACK_VEHICLE)
	{
		new GhostVehicle:v = nTrack::trkPlayVehicle(recslot, trackindex);
		if(Ghost_IsVehicleValid(v))
		{
			new vehFrameCount = nTrack::trkVehFrameCount(recslot, trackindex);
			new vfi = nTrack::trkPlayVehFrameIdx(recslot, trackindex);
			new Float:vx, Float:vy, Float:vz, Float:vvx, Float:vvy, Float:vvz, Float:vhealth, vtick;
			new Float:vroll[3], Float:vdir[3];
			new Float:vturn[3];
			new bool:hasVehFrame = false;
			new Float:applyX, Float:applyY, Float:applyZ, Float:applyVX, Float:applyVY, Float:applyVZ, Float:applyHealth;
			new Float:applyRoll[3], Float:applyDir[3], Float:applyTurn[3];
			while(vfi < vehFrameCount && Recording_GetVehFrame(Recording:recslot, trackindex, vfi, vx, vy, vz, vvx, vvy, vvz, vhealth, vtick, vroll, vdir, vturn) && vtick <= trackElapsed)
			{
				hasVehFrame = true;
				applyX = vx; applyY = vy; applyZ = vz;
				applyVX = vvx; applyVY = vvy; applyVZ = vvz;
				applyHealth = vhealth;
				applyRoll[0] = vroll[0]; applyRoll[1] = vroll[1]; applyRoll[2] = vroll[2];
				applyDir[0] = vdir[0]; applyDir[1] = vdir[1]; applyDir[2] = vdir[2];
				applyTurn[0] = vturn[0]; applyTurn[1] = vturn[1]; applyTurn[2] = vturn[2];
				vfi++;
			}
			if(hasVehFrame)
			{
				new repId = Internal_FindActiveGhostVid(recslot);
				Ghost_ApplyUnoccupied(v, applyX, applyY, applyZ, applyVX, applyVY, applyVZ, applyHealth, .rollOverride = applyRoll, .directionOverride = applyDir, .reporterVirtualId = repId, .turnOverride = applyTurn);
			}
			nTrack::trkPlayVehFrameIdx(recslot, trackindex) = vfi;

			new trailerCount = nTrack::trkTrailerCount(recslot, trackindex);
			new ti = nTrack::trkPlayTrailerIdx(recslot, trackindex);
			while(ti < trailerCount && nTrailerEv::teTick(recslot, trackindex, ti) <= trackElapsed)
			{
				new towTrackRef = nTrailerEv::teTowTrackRef(recslot, trackindex, ti);
				if(towTrackRef == -1)
				{
					// Desenganche: busca el cabezal en el ultimo evento de enganche.
					if(ti > 0)
					{
						new lastTow = nTrailerEv::teTowTrackRef(recslot, trackindex, ti - 1);
						if(lastTow >= 0 && lastTow < MAX_TRACKS_PER_RECORDING && nTrack::trkPlaySpawned(recslot, lastTow))
						{
							new GhostVehicle:towVeh = nTrack::trkPlayVehicle(recslot, lastTow);
							if(Ghost_IsVehicleValid(towVeh)) Ghost_DetachTrailer(towVeh);
						}
					}
				}
				else if(towTrackRef >= 0 && towTrackRef < MAX_TRACKS_PER_RECORDING && nTrack::trkPlaySpawned(recslot, towTrackRef))
				{
					new GhostVehicle:tow = nTrack::trkPlayVehicle(recslot, towTrackRef);
					if(Ghost_IsVehicleValid(tow)) Ghost_AttachTrailer(tow, v);
				}
				ti++;
			}
			nTrack::trkPlayTrailerIdx(recslot, trackindex) = ti;
		}
	}

	if(tEnd != -1 && elapsed >= tEnd && nTrack::trkPlaySpawned(recslot, trackindex))
	{
		Internal_DespawnTrackGhost(recslot, trackindex);
	}
}

static stock Internal_StopPlaybackBySlot(slot)
{
	for(new t = 0; t < MAX_TRACKS_PER_RECORDING; t++)
	{
		if(nTrack::trkPlaySpawned(slot, t))
		{
			Internal_DespawnTrackGhost(slot, t);
		}
	}
	nRec::recIsPlaying(slot) = false;

	new bool:anyPlaying = false;
	for(new r = 0; r < MAX_RECORDINGS; r++)
	{
		if(nRec::recSlotUsed(r) && nRec::recIsPlaying(r)) { anyPlaying = true; break; }
	}
	if(!anyPlaying && g_PlaybackTimerRunning)
	{
		if(g_PlaybackTimerId != -1) KillTimer(g_PlaybackTimerId);
		g_PlaybackTimerId = -1;
		g_PlaybackTimerRunning = false;
	}
}

forward Internal_PlaybackTick();
public Internal_PlaybackTick()
{
	for(new r = 0; r < MAX_RECORDINGS; r++)
	{
		if(!nRec::recSlotUsed(r) || !nRec::recIsPlaying(r)) continue;

		new elapsed = GetTickCount() - nRec::recPlayStartTick(r);
		new bool:finished = (elapsed >= nRec::recDuration(r));
		if(finished) elapsed = nRec::recDuration(r);

		for(new t = 0, count = nRec::recTrackCount(r); t < count; t++)
		{
			if(nTrack::trkActive(r, t)) Internal_UpdateTrackPlayback(r, t, elapsed);
		}

		if(finished) Internal_StopPlaybackBySlot(r);
	}
	return 1;
}

/*
	Recording_Play
	Arranca la reproduccion de una Recording ya detenida. Crea ghosts
	(jugadores y vehiculos) en el momento exacto en que cada track entra
	en escena y los destruye cuando terminan. Soporta multiples
	reproduciones simultaneas (comparten un unico timer interno).

	Parametros:
		&Recording:rec - Sesion a reproducir (debe estar detenida)

	Retorna:
		true si arranco la reproduccion
		false si es invalida, sigue capturando o ya se esta reproduciendo

	Ejemplo:
		Recording_Play(rec);
*/
stock bool:Recording_Play(Recording:rec, viewer=-1)
{
	if(!Recording_IsValid(rec)) return false;
	if(Recording_IsCapturing(rec)) return false;

	new slot = _:rec;
	if(nRec::recIsPlaying(slot)) return false;
    if(viewer!=-1 && !IsPlayerConnected(viewer)) return false;
    if(ngrSession[slot][ngLive] && (ngrSession[slot][ngLoading] || (ngrSession[slot][ngBad] && !ngrSession[slot][ngRecover]))) return false;
    ngOwner[slot]=viewer;
    if(ngrSession[slot][ngLive]) return NG_PlayFull(rec,viewer)!=0;

	for(new t = 0, count = nRec::recTrackCount(slot); t < count; t++)
	{
		nTrack::trkPlaySpawned(slot, t) = false;
		nTrack::trkPlayGhost(slot, t) = INVALID_GHOST_ID;
		nTrack::trkPlayVehicle(slot, t) = INVALID_GHOST_VEHICLE_ID;
		nTrack::trkPlayFrameIdx(slot, t) = 0;
		nTrack::trkPlayAimIdx(slot, t) = 0;
		nTrack::trkPlayBulletIdx(slot, t) = 0;
		nTrack::trkPlayVehFrameIdx(slot, t) = 0;
		nTrack::trkPlayWeaponIdx(slot, t) = 0;
		nTrack::trkPlayTrailerIdx(slot, t) = 0;
	}

	nRec::recPlayStartTick(slot) = GetTickCount();
	nRec::recIsPlaying(slot) = true;

	if(!g_PlaybackTimerRunning)
	{
		g_PlaybackTimerId = SetTimer("Internal_PlaybackTick", PLAYBACK_TICK_INTERVAL, true);
		g_PlaybackTimerRunning = true;
	}
	return true;
}

/*
	Recording_StopPlayback
	Corta la reproduccion antes de tiempo y destruye todos los ghosts
	activos en ese momento. La Recording NO se destruye y puede volver
	a reproducirse con Recording_Play.
*/
stock bool:Recording_StopPlayback(Recording:rec)
{
	if(!Recording_IsValid(rec)) return false;
	if(!nRec::recIsPlaying(_:rec)) return false;

    if(ngrSession[_:rec][ngLive]) return NG_StopFull(_:rec)!=0;
	Internal_StopPlaybackBySlot(_:rec);
	return true;
}

stock bool:Recording_IsPlaying(Recording:rec)
{
	if(!Recording_IsValid(rec)) return false;
	return nRec::recIsPlaying(_:rec);
}

//      ________   _______   ____  _____ _______
//     |  ____\ \ / /  __ \ / __ \|  __ \__   __|
//     | |__   \ V /| |__) | |  | | |__) | | |
//     |  __|   > < |  ___/| |  | |  _  /  | |
//     | |____ / . \| |    | |__| | | \ \  | |
//     |______/_/ \_\_|     \____/|_|  \_\ |_|
//
//

// Antepone RECORDING_SAVE_FOLDER al nombre de fichero.
static stock Internal_BuildSavePath(dest[], len, const filename[])
{
	dest[0] = EOS;
	format(dest, len, "%s%s", RECORDING_SAVE_FOLDER, filename);
}

// Vuelca 'elementCount' elementos (de 'fieldCount' celdas cada uno) desde un
// buffer malloc'd al fichero, en tandas de COPY_CHUNK_CELLS.
stock bool:Recording_SaveToFile(Recording:rec,const filename[])
{
    if(!Recording_IsComplete(rec)) return false;
    if(!NG_Copy(_:rec,filename))
    {
        if(ngrSession[_:rec][ngTemp])
        {
            ngrSession[_:rec][ngTemp]=false;
            printf("[NGR6] export failed. Kept original at %s",ngrSession[_:rec][ngName]);
        }
        return false;
    }
    return true;
}

// Lee 'savedCount' elementos de un buffer malloc'd desde fichero, en tandas.
// Si el fichero tiene mas elementos de los que soporta este build, salta los
// que sobran con fseek para no desalinear el resto del fichero.
static stock Internal_ReadBufferBlock(File:file,&Alloc:buf,&cap,fieldCount,savedCount,remaining)
{
    if(savedCount<0 || savedCount>remaining/4/fieldCount) return -1;
    if(!savedCount) return 0;
    new total=savedCount*fieldCount;
    buf=malloc(total);
    if(buf==NO_ALLOC) return -1;
    cap=savedCount;
    new tmp[COPY_CHUNK_CELLS];
    for(new pos;pos<total;pos+=sizeof tmp)
    {
        new count=min(sizeof tmp,total-pos);
        if(fblockread(file,tmp,count)!=count) return -1;
        Malloc_SetA(buf,pos,tmp,count);
    }
    return savedCount;
}

/*
	Recording_LoadFromFile
	Carga una Recording previamente guardada con Recording_SaveToFile.
	Queda detenida (no capturando) y lista para Recording_Play o para
	leerla con Recording_GetTrackInfo/Recording_GetFrame.

	Parametros:
		filename[] - Solo el nombre del fichero (ej. "escena1.rec"),
		             sin carpeta. Se busca dentro de RECORDING_SAVE_FOLDER.

	Retorna:
		Recording:id de la sesion cargada
		INVALID_RECORDING_ID si el fichero no existe, no es del formato
		correcto, o no hay slots libres

	Ejemplo:
		new Recording:rec = Recording_LoadFromFile("pelea_2026_08_26.rec");
		if(Recording_IsValid(rec)) Recording_Play(rec);
*/
stock Recording:Recording_LoadFromFile(const filename[],bool:recover=false,bool:deferred=false)
{
    if(!NG_Name(filename)) return INVALID_RECORDING_ID;
	new path[128];
	Internal_BuildSavePath(path, sizeof path, filename);

	new File:file = fopen(path, io_read);
	if(!file) return INVALID_RECORDING_ID;

	new header[8];
	if(fblockread(file, header, sizeof header) != sizeof header) { fclose(file); return INVALID_RECORDING_ID; }
	if(header[0] != RECORDING_FILE_MAGIC) { fclose(file); return INVALID_RECORDING_ID; }
    if(header[1]==NG_VERSION)
    {
        fclose(file);
        new freeSlot=Internal_FindFreeRecordingSlot();
        if(freeSlot==-1) return INVALID_RECORDING_ID;
        return NG_Load(freeSlot,filename,header,recover,deferred);
    }
    if(header[4]<0 || header[5]<0 || header[5]>MAX_TRACKS_PER_RECORDING) { fclose(file); return INVALID_RECORDING_ID; }
	if(header[1] != NG_LEGACY_VERSION) { fclose(file); return INVALID_RECORDING_ID; }

	new slot = Internal_FindFreeRecordingSlot();
	if(slot == -1) { fclose(file); return INVALID_RECORDING_ID; }

	nRec::recSlotUsed(slot) = true;
    NG_Init(slot,filename);
    ngrSession[slot][ngLive]=false;
    nRec::recTrackCount(slot)=0;
    new bool:invalid=false, consumed=32, fileBytes=flength(file);
    fseek(file,32,seek_start);
	nRec::recCapturing(slot) = false;
	nRec::recFocusPlayer(slot) = header[2];
	nRec::recIncludeEmptyVehicles(slot) = bool:header[3];
	nRec::recStartTick(slot) = 0;
	nRec::recDuration(slot) = header[4];
	nRec::recIsPlaying(slot) = false;

	new savedTrackCount = header[5];
	new loadTrackCount = (savedTrackCount > MAX_TRACKS_PER_RECORDING) ? MAX_TRACKS_PER_RECORDING : savedTrackCount;

	for(new t = 0; t < loadTrackCount; t++)
	{
		new trkHeader[15];
		if(fblockread(file, trkHeader, sizeof trkHeader) != sizeof trkHeader) { invalid=true; break; }

		new Float:spawn[4];
        if(fblockread(file,_:spawn,sizeof spawn)!=sizeof spawn || trkHeader[0]<0 || trkHeader[0]>1 || trkHeader[5]<0 || trkHeader[6]<-1 || trkHeader[6]>header[4]) { invalid=true; break; }
        consumed+=76;

		nTrack::trkActive(slot, t) = true;
		nTrack::trkType(slot, t) = trkHeader[0];
		nTrack::trkIsFocus(slot, t) = bool:trkHeader[1];
		nTrack::trkRealId(slot, t) = trkHeader[2];
		nTrack::trkSkin(slot, t) = trkHeader[3];
		nTrack::trkModel(slot, t) = trkHeader[4];
		nTrack::trkStart(slot, t) = trkHeader[5];
		nTrack::trkEnd(slot, t) = trkHeader[6];
		nTrack::trkSpawnX(slot, t) = spawn[0];
		nTrack::trkSpawnY(slot, t) = spawn[1];
		nTrack::trkSpawnZ(slot, t) = spawn[2];
		nTrack::trkSpawnAngle(slot, t) = spawn[3];
		nTrack::trkIsPassenger(slot, t) = bool:trkHeader[10];
		nTrack::trkSeatId(slot, t) = trkHeader[11];

		nTrack::trkFrameCount(slot, t) = Internal_ReadBufferBlock(file, FRAME_BUF[slot][t], FRAME_CAP[slot][t], FRAME_FIELD_COUNT, trkHeader[7], fileBytes-consumed);
        if(nTrack::trkFrameCount(slot, t)<0) { invalid=true; break; }
        consumed+=4*nTrack::trkFrameCount(slot, t)*FRAME_FIELD_COUNT;
		nTrack::trkAimCount(slot, t) = Internal_ReadBufferBlock(file, AIM_BUF[slot][t], AIM_CAP[slot][t], AIM_FIELD_COUNT, trkHeader[8], fileBytes-consumed);
        if(nTrack::trkAimCount(slot, t)<0) { invalid=true; break; }
        consumed+=4*nTrack::trkAimCount(slot, t)*AIM_FIELD_COUNT;
		nTrack::trkBulletCount(slot, t) = Internal_ReadBufferBlock(file, BULLET_BUF[slot][t], BULLET_CAP[slot][t], BULLET_FIELD_COUNT, trkHeader[9], fileBytes-consumed);
        if(nTrack::trkBulletCount(slot, t)<0) { invalid=true; break; }
        consumed+=4*nTrack::trkBulletCount(slot, t)*BULLET_FIELD_COUNT;
		nTrack::trkVehFrameCount(slot, t) = Internal_ReadBufferBlock(file, VEH_FRAME_BUF[slot][t], VEH_FRAME_CAP[slot][t], VEH_FRAME_FIELD_COUNT, trkHeader[12], fileBytes-consumed);
        if(nTrack::trkVehFrameCount(slot, t)<0) { invalid=true; break; }
        consumed+=4*nTrack::trkVehFrameCount(slot, t)*VEH_FRAME_FIELD_COUNT;
		nTrack::trkWeaponCount(slot, t) = Internal_ReadBufferBlock(file, WEAPON_BUF[slot][t], WEAPON_CAP[slot][t], WEAPON_FIELD_COUNT, trkHeader[13], fileBytes-consumed);
        if(nTrack::trkWeaponCount(slot, t)<0) { invalid=true; break; }
        consumed+=4*nTrack::trkWeaponCount(slot, t)*WEAPON_FIELD_COUNT;
		nTrack::trkTrailerCount(slot, t) = Internal_ReadBufferBlock(file, TRAILER_BUF[slot][t], TRAILER_CAP[slot][t], TRAILER_FIELD_COUNT, trkHeader[14], fileBytes-consumed);
        if(nTrack::trkTrailerCount(slot, t)<0) { invalid=true; break; }
        consumed+=4*nTrack::trkTrailerCount(slot, t)*TRAILER_FIELD_COUNT;

		nTrack::trkPlaySpawned(slot, t) = false;
		nTrack::trkPlayGhost(slot, t) = INVALID_GHOST_ID;
		nTrack::trkPlayVehicle(slot, t) = INVALID_GHOST_VEHICLE_ID;
		nTrack::trkPlayFrameIdx(slot, t) = 0;
		nTrack::trkPlayAimIdx(slot, t) = 0;
		nTrack::trkPlayBulletIdx(slot, t) = 0;
		nTrack::trkPlayVehFrameIdx(slot, t) = 0;
		nTrack::trkPlayWeaponIdx(slot, t) = 0;
		nTrack::trkPlayTrailerIdx(slot, t) = 0;
	}

	nRec::recTrackCount(slot) = loadTrackCount;

    if(invalid || flength(file)!=consumed)
    {
        fclose(file);
        new Recording:bad=Recording:slot;
        Recording_Destroy(bad);
        return INVALID_RECORDING_ID;
    }
	fclose(file);
	return Recording:slot;
}

/**
 * [--- REPRODUCCION POR RANGO / SUB-PLAYBACK ---]
 */

// ============================================================================
// REPRODUCCION POR RANGO / SUB-PLAYBACK
// ============================================================================
//  Reproduccion de un SUB-RANGO de una Recording, scopeada a un UNICO
//  jugador (via Ghost_Create/.../ownerid), sin interferir con la captura
//  en curso: solo LEE frames ya escritos en los buffers de la Recording
//  (no los modifica), asi que funciona aunque la Recording siga capturando.
//
//  Incluye TODOS los tracks (jugadores Y vehiculos) que se solapan con la
//  ventana de tiempo pedida (por ejemplo en repeticiones de muerte o cinematicas),
//  no solo el foco - asi se mantiene el entorno completo (ej. otros tiradores
//  o vehiculos en escena).
//
//  Es un sistema PARALELO e independiente de Recording_Play/StopPlayback:
//  no comparte estado ni timer con la reproduccion de round completo.
//
//  FUNCIONES API NATIVAS:
//  - Recording_PlayRange(rec, tStart, tEnd, targetplayer)   -> SubPlayback:id
//  - Recording_PlayRecent(rec, targetplayer, msBefore=5000) -> SubPlayback:id
//  - Recording_StopRange(SubPlayback:sp)                    -> bool
//  - Recording_GetRangeGhost(SubPlayback:sp, realplayerid)  -> Ghost:id
//
//  CONFIGURACION (define antes del #include, junto con las demas):
//    #define MAX_SUBPLAYBACKS       (20)  // Sesiones simultaneas (default: 20)
//    #define MAX_SUBPLAYBACK_TRACKS (20)  // Entidades por sesion (default: 20)
// ============================================================================

#if !defined MAX_SUBPLAYBACKS
	#define MAX_SUBPLAYBACKS            (20)
#endif
#if !defined MAX_SUBPLAYBACK_TRACKS
	#define MAX_SUBPLAYBACK_TRACKS      (20)
#endif

#define INVALID_SUBPLAYBACK_ID (SubPlayback:-1)

// ----------------------------------------------------------------------
//  Datos internos
// ----------------------------------------------------------------------

// Una sesion de reproduccion de rango: que Recording, que ventana de tiempo [spAbsStart,
// spAbsEnd] (ms, relativos al inicio de la Recording original) y para que
// jugador (spViewer) se esta reproduciendo.
enum e_SUBPLAYBACK_DATA
{
	bool:spActive,
	spRecSlot,               // slot (_:Recording) de la Recording fuente
	spViewer,                // playerid que ve esta sesion (scope del ghost)
	spAbsStart,              // ms, inicio de la ventana dentro de la Recording
	spAbsEnd,                // ms, fin de la ventana dentro de la Recording
	spPlayStartTick,         // GetTickCount() de arranque de ESTA sesion
	spSubTrackCount          // cuantos tracks de la Recording entraron en la ventana
};
new NG_SUBPLAYBACK_DATA[MAX_SUBPLAYBACKS][e_SUBPLAYBACK_DATA];

// Un "sub-track" = un track de la Recording original que se solapa con la
// ventana pedida. Cada uno tiene su propio ghost/vehiculo fantasma y sus
// propios indices de reproduccion (independientes de Recording_Play).
enum e_SUB_TRACK
{
	spTrackRef,              // indice del track dentro de la Recording original
	bool:spSpawned,
	Ghost:spGhost,
	GhostVehicle:spVehicle,
	spFrameIdx,
	spAimIdx,
	spBulletIdx,
	spVehFrameIdx
};
static SUB_TRACK_DATA[MAX_SUBPLAYBACKS][MAX_SUBPLAYBACK_TRACKS][e_SUB_TRACK];

#define nSP::%0(%1)      NG_SUBPLAYBACK_DATA[%1][%0]
#define nSPT::%0(%1,%2)  SUB_TRACK_DATA[%1][%2][%0]

static bool:g_SubPlaybackTimerRunning = false;
static g_SubPlaybackTimerId = -1;
#tryinclude "not_ghost_playback.inc"
#if !defined NG_LOADED_not_ghost_playback
    #include "include/not_ghost_playback.inc"
#endif

static stock Internal_FindFreeSPSlot()
{
	for(new i = 0; i < MAX_SUBPLAYBACKS; i++)
	{
		if(!nSP::spActive(i)) return i;
	}
	return -1;
}

// Traduce un indice de track de la Recording ORIGINAL (frVehTrackRef) al
// indice de sub-track DENTRO de esta sesion (spTrackRef).
static stock Internal_FindSPSubByTrackRef(spslot, trackRef)
{
	for(new s = 0, n = nSP::spSubTrackCount(spslot); s < n; s++)
	{
		if(nSPT::spTrackRef(spslot, s) == trackRef) return s;
	}
	return -1;
}

static stock bool:Internal_IsStaleTrackInWindow(recslot, trackindex, tStart, tEnd, dur)
{
	new myType = nTrack::trkType(recslot, trackindex);
	new myRealId = nTrack::trkRealId(recslot, trackindex);
	new myStart = nTrack::trkStart(recslot, trackindex);

	new count = nRec::recTrackCount(recslot);
	for(new t2 = 0; t2 < count; t2++)
	{
		if(t2 == trackindex) continue;
		if(nTrack::trkType(recslot, t2) != myType) continue;
		if(nTrack::trkRealId(recslot, t2) != myRealId) continue;

		new tEndTrack2 = nTrack::trkEnd(recslot, t2);
		if(tEndTrack2 == -1) tEndTrack2 = dur;
		if(tEndTrack2 < tStart || nTrack::trkStart(recslot, t2) > tEnd) continue;

		if(nTrack::trkStart(recslot, t2) > myStart) return true;
	}
	return false;
}

/*
	Recording_PlayRange
	Reproduce el tramo [tStart, tEnd] (ms, relativos al inicio de la
	Recording) SOLO para targetplayer (ghosts privados via .ownerid).
	Incluye todo track (jugador o vehiculo) cuya ventana de vida se
	solape con el rango pedido - asi se ve el entorno completo.

	No requiere que la Recording este detenida: puede seguir capturando
	en paralelo (solo se leen frames ya escritos, nunca se modifican).

	Parametros:
		Recording:rec  - Recording fuente (puede seguir capturando)
		tStart, tEnd   - Ventana en ms, relativa al inicio de la Recording
		targetplayer   - Unico jugador que vera esta reproduccion

	Retorna:
		SubPlayback:id de la sesion creada
		INVALID_SUBPLAYBACK_ID si la Recording es invalida, no hay slots
		libres, el jugador no esta conectado, o la ventana es invalida
*/
stock SubPlayback:NG_OpenRange(Recording:rec, tStart, tEnd, targetplayer)
{
	if(!Recording_IsValid(rec)) return INVALID_SUBPLAYBACK_ID;
	if(targetplayer!=-1 && !IsPlayerConnected(targetplayer)) return INVALID_SUBPLAYBACK_ID;

	new recslot = _:rec;
	new spslot = Internal_FindFreeSPSlot();
	if(spslot == -1) return INVALID_SUBPLAYBACK_ID;

	if(tStart < 0) tStart = 0;
	new dur = Recording_GetDuration(rec);
	if(tEnd > dur) tEnd = dur;
	if(tEnd <= tStart) return INVALID_SUBPLAYBACK_ID;

	nSP::spActive(spslot) = true;
	nSP::spRecSlot(spslot) = recslot;
	nSP::spViewer(spslot) = targetplayer;
	nSP::spAbsStart(spslot) = tStart;
	nSP::spAbsEnd(spslot) = tEnd;
	nSP::spPlayStartTick(spslot) = GetTickCount();
	nSP::spSubTrackCount(spslot) = 0;
    if(++vgGeneration[spslot]>10000000) vgGeneration[spslot]=1;
    if(ngrSession[recslot][ngLive])
    {
        if(ngrSession[recslot][ngLoading] || (ngrSession[recslot][ngBad] && !ngrSession[recslot][ngRecover]) || !NG_Begin(spslot,recslot,tStart))
        {
            NG_End(spslot);
            nSP::spActive(spslot)=false;
            return INVALID_SUBPLAYBACK_ID;
        }
        nSP::spPlayStartTick(spslot)=GetTickCount();
    }
    else
    {

	new count = nRec::recTrackCount(recslot);
	for(new t = 0; t < count && nSP::spSubTrackCount(spslot) < MAX_SUBPLAYBACK_TRACKS; t++)
	{
		new tStartTrack = nTrack::trkStart(recslot, t);
		new tEndTrack = nTrack::trkEnd(recslot, t);
		if(tEndTrack == -1) tEndTrack = dur;

		if(tEndTrack < tStart || tStartTrack > tEnd) continue;
		if(Internal_IsStaleTrackInWindow(recslot, t, tStart, tEnd, dur)) continue;

		new sub = nSP::spSubTrackCount(spslot);
		nSPT::spTrackRef(spslot, sub) = t;
		nSPT::spSpawned(spslot, sub) = false;
		nSPT::spGhost(spslot, sub) = INVALID_GHOST_ID;
		nSPT::spVehicle(spslot, sub) = INVALID_GHOST_VEHICLE_ID;

		new wantElapsed = tStart - tStartTrack;

		new frameCount = nTrack::trkFrameCount(recslot, t);
		new fi = 0;
		while(fi < frameCount && nFrame::frTick(recslot, t, fi) < wantElapsed) fi++;
		nSPT::spFrameIdx(spslot, sub) = fi;

		new aimCount = nTrack::trkAimCount(recslot, t);
		new ai = 0;
		while(ai < aimCount && nAimEv::aimTick(recslot, t, ai) < wantElapsed) ai++;
		nSPT::spAimIdx(spslot, sub) = ai;

		new bulletCount = nTrack::trkBulletCount(recslot, t);
		new bi = 0;
		while(bi < bulletCount && nBulletEv::bulTick(recslot, t, bi) < wantElapsed) bi++;
		nSPT::spBulletIdx(spslot, sub) = bi;

		new vehFrameCount = nTrack::trkVehFrameCount(recslot, t);
		new vfi = 0;
		while(vfi < vehFrameCount && nVehFrame::vfTick(recslot, t, vfi) < wantElapsed) vfi++;
		nSPT::spVehFrameIdx(spslot, sub) = vfi;

		nSP::spSubTrackCount(spslot) = sub + 1;
	}
    }

	if(!g_SubPlaybackTimerRunning)
	{
		g_SubPlaybackTimerId = SetTimer("Internal_SubPlaybackTick", PLAYBACK_TICK_INTERVAL, true);
		g_SubPlaybackTimerRunning = true;
	}
    return SubPlayback:(vgGeneration[spslot]*MAX_SUBPLAYBACKS+spslot);
}
stock SubPlayback:Recording_PlayRange(Recording:rec,tStart,tEnd,targetplayer)
{
    if(!IsPlayerConnected(targetplayer)) return INVALID_SUBPLAYBACK_ID;
    return NG_OpenRange(rec,tStart,tEnd,targetplayer);
}
static stock NG_PlayFull(Recording:rec,viewer)
{
    new SubPlayback:sp=NG_OpenRange(rec,0,Recording_GetDuration(rec),viewer);
    if(sp==INVALID_SUBPLAYBACK_ID) return 0;
    ngLink[_:rec]=_:sp % MAX_SUBPLAYBACKS;
    nRec::recIsPlaying(_:rec)=true;
    return 1;
}
static stock NG_StopFull(r)
{
    if(ngLink[r]<0) return 0;
    Internal_StopSPBySlot(ngLink[r]);
    return 1;
}
stock bool:Recording_IsRangeActive(SubPlayback:sp)
{
    if(_:sp<0) return false;
    new k=_:sp % MAX_SUBPLAYBACKS;
    return nSP::spActive(k) && vgGeneration[k]==_:sp / MAX_SUBPLAYBACKS;
}

/*
	Recording_PlayRecent
	Atajo sobre Recording_PlayRange: reproduce los ultimos 'msBefore' ms
	de una Recording que sigue en curso, solo para targetplayer.
*/
stock SubPlayback:Recording_PlayRecent(Recording:rec, targetplayer, msBefore = 5000)
{
	new dur = Recording_GetDuration(rec);
	new tStart = dur - msBefore;
	if(tStart < 0) tStart = 0;
	return Recording_PlayRange(rec, tStart, dur, targetplayer);
}

/*
	Recording_StopRange
	Corta una reproduccion por rango antes de tiempo y destruye todos los
	ghosts que tuviera activos en ese momento. No afecta a la Recording fuente.
*/
stock bool:Recording_StopRange(SubPlayback:sp)
{
    if(!Recording_IsRangeActive(sp)) return false;
    Internal_StopSPBySlot(_:sp % MAX_SUBPLAYBACKS);


	return true;
}

static stock Internal_SpawnSPGhost(spslot, sub)
{
	new recslot = nSP::spRecSlot(spslot);
	new t = nSPT::spTrackRef(spslot, sub);
	new viewer = nSP::spViewer(spslot);

	if(nTrack::trkType(recslot, t) == TRACK_PLAYER)
	{
		new Ghost:g = Ghost_Create(
			nTrack::trkSkin(recslot, t),
			nTrack::trkSpawnX(recslot, t), nTrack::trkSpawnY(recslot, t), nTrack::trkSpawnZ(recslot, t),
			-1, "", viewer
		);
		nSPT::spGhost(spslot, sub) = g;
		nSPT::spSpawned(spslot, sub) = Ghost_IsValid(g);
	}
	else // TRACK_VEHICLE
	{
		new GhostVehicle:v = Ghost_CreateVehicle(
			nTrack::trkModel(recslot, t),
			nTrack::trkSpawnX(recslot, t), nTrack::trkSpawnY(recslot, t), nTrack::trkSpawnZ(recslot, t),
			.angle = nTrack::trkSpawnAngle(recslot, t), .ownerid = viewer
		);
		nSPT::spVehicle(spslot, sub) = v;
		nSPT::spSpawned(spslot, sub) = Ghost_IsVehicleValid(v);
	}
}

static stock Internal_DespawnSPGhost(spslot, sub)
{
	new recslot = nSP::spRecSlot(spslot);
	new t = nSPT::spTrackRef(spslot, sub);

	if(nTrack::trkType(recslot, t) == TRACK_PLAYER)
	{
		new Ghost:g = nSPT::spGhost(spslot, sub);
		if(Ghost_IsValid(g)) Ghost_Destroy(g);
		nSPT::spGhost(spslot, sub) = INVALID_GHOST_ID;
	}
	else
	{
		new GhostVehicle:v = nSPT::spVehicle(spslot, sub);
		if(Ghost_IsVehicleValid(v)) Ghost_DestroyVehicle(v);
		nSPT::spVehicle(spslot, sub) = INVALID_GHOST_VEHICLE_ID;
	}
	nSPT::spSpawned(spslot, sub) = false;
}

static stock Internal_ApplySPFrame(spslot, sub, frameidx)
{
	new recslot = nSP::spRecSlot(spslot);
	new t = nSPT::spTrackRef(spslot, sub);
	new Ghost:g = nSPT::spGhost(spslot, sub);
	if(!Ghost_IsValid(g)) return;

	new onFoot[PR_OnFootSync], inCar[PR_InCarSync], tick, vehTrackRef, seat;
	new ftype = Recording_GetFrame(Recording:recslot, t, frameidx, onFoot, inCar, tick, vehTrackRef, seat);

	if(ftype == FRAME_TYPE_FOOT)
	{
		if(Ghost_IsInVehicle(g)) Ghost_ExitVehicle(g);
		Ghost_ApplyOnFoot(g, onFoot);
	}
	else if(ftype == FRAME_TYPE_CAR)
	{
		new vehSub = Internal_FindSPSubByTrackRef(spslot, vehTrackRef);
		if(vehSub != -1)
		{
			new GhostVehicle:v = nSPT::spVehicle(spslot, vehSub);
			if(Ghost_IsVehicleValid(v)) Ghost_EnterVehicle(g, v, seat);
		}
		Ghost_ApplyInCar(g, inCar);
	}
	else if(ftype == FRAME_TYPE_PASSENGER)
	{
		new vehSub = Internal_FindSPSubByTrackRef(spslot, vehTrackRef);
		if(vehSub != -1)
		{
			new GhostVehicle:v = nSPT::spVehicle(spslot, vehSub);
			if(Ghost_IsVehicleValid(v)) Ghost_EnterVehicle(g, v, seat);
		}
		if(Ghost_IsPassenger(g))
		{
			new passenger[PR_PassengerSync];
			passenger[PR_driveBy] = nFrame::frDriveBy(recslot, t, frameidx);
			passenger[PR_weaponId] = inCar[PR_weaponId];
			passenger[PR_additionalKey] = inCar[PR_additionalKey];
			passenger[PR_playerHealth] = inCar[PR_playerHealth];
			passenger[PR_playerArmour] = inCar[PR_armour];
			passenger[PR_lrKey] = inCar[PR_lrKey];
			passenger[PR_udKey] = inCar[PR_udKey];
			passenger[PR_keys] = inCar[PR_keys];
			passenger[PR_position][0] = Float:nFrame::frX(recslot, t, frameidx);
			passenger[PR_position][1] = Float:nFrame::frY(recslot, t, frameidx);
			passenger[PR_position][2] = Float:nFrame::frZ(recslot, t, frameidx);
			Ghost_ApplyPassenger(g, passenger);
		}
	}
}

static stock Internal_StopSPBySlot(spslot)
{
    if(ngrSession[nSP::spRecSlot(spslot)][ngLive]) NG_End(spslot);
	for(new s = 0, n = nSP::spSubTrackCount(spslot); s < n; s++)
	{
		if(nSPT::spSpawned(spslot, s)) Internal_DespawnSPGhost(spslot, s);
	}
	nSP::spActive(spslot) = false;

	new bool:anySub = false;
	for(new k = 0; k < MAX_SUBPLAYBACKS; k++)
	{
		if(nSP::spActive(k)) { anySub = true; break; }
	}
	if(!anySub && g_SubPlaybackTimerRunning)
	{
		if(g_SubPlaybackTimerId != -1) KillTimer(g_SubPlaybackTimerId);
		g_SubPlaybackTimerId = -1;
		g_SubPlaybackTimerRunning = false;
	}
}

// Obtiene el virtualid del Ghost de jugador mas adecuado en SubPlayback.
static stock Internal_FindActiveSPGhostVid(k)
{
	new recslot = nSP::spRecSlot(k);
	for(new s = 0, n = nSP::spSubTrackCount(k); s < n; s++)
	{
		new t = nSPT::spTrackRef(k, s);
		if(nTrack::trkType(recslot, t) == TRACK_PLAYER && nSPT::spSpawned(k, s))
		{
			new Ghost:g = nSPT::spGhost(k, s);
			if(Ghost_IsValid(g))
			{
				new vid = Ghost_GetVirtualId(g);
				if(vid != INVALID_PLAYER_ID) return vid;
			}
		}
	}
	return INVALID_PLAYER_ID;
}

forward Internal_SubPlaybackTick();
public Internal_SubPlaybackTick()
{
	for(new k = 0; k < MAX_SUBPLAYBACKS; k++)
	{
		if(!nSP::spActive(k)) continue;

		new recslot = nSP::spRecSlot(k);
		new elapsed = nSP::spAbsStart(k) + (GetTickCount() - nSP::spPlayStartTick(k));
		new bool:finished = (elapsed >= nSP::spAbsEnd(k));
		if(finished) elapsed = nSP::spAbsEnd(k);
        if(ngrSession[recslot][ngLive])
        {
            if(!NG_Advance(k,elapsed,false))
            {
                vgMiss[k]++;
                printf("[NGR6] playback read error %d",recslot);
                finished=true;
            }
            if(finished) Internal_StopSPBySlot(k);
            continue;
        }

		for(new s = 0, n = nSP::spSubTrackCount(k); s < n; s++)
		{
			new t = nSPT::spTrackRef(k, s);
			new tStartTrack = nTrack::trkStart(recslot, t);

            if(nTrack::trkEnd(recslot,t)!=-1 && elapsed>=nTrack::trkEnd(recslot,t) && !nSPT::spSpawned(k,s)) continue;
			if(!nSPT::spSpawned(k, s))
			{
				if(elapsed < tStartTrack) continue;
				Internal_SpawnSPGhost(k, s);
				if(!nSPT::spSpawned(k, s)) continue;
			}

			new trackElapsed = elapsed - tStartTrack;

			new Ghost:g = nSPT::spGhost(k, s);
			if(nTrack::trkType(recslot, t) == TRACK_PLAYER)
			{
				new frameCount = nTrack::trkFrameCount(recslot, t);
				new fi = nSPT::spFrameIdx(k, s);
				new aimCount = (Ghost_IsValid(g)) ? nTrack::trkAimCount(recslot, t) : 0;
				new ai = nSPT::spAimIdx(k, s);
				new bulletCount = (Ghost_IsValid(g)) ? nTrack::trkBulletCount(recslot, t) : 0;
				new bi = nSPT::spBulletIdx(k, s);

				// Despacho en orden cronologico estricto (Aim -> Bullet -> Frame en el mismo tick)
				while((fi < frameCount && nFrame::frTick(recslot, t, fi) <= trackElapsed) ||
				      (ai < aimCount && nAimEv::aimTick(recslot, t, ai) <= trackElapsed) ||
				      (bi < bulletCount && nBulletEv::bulTick(recslot, t, bi) <= trackElapsed))
				{
					new tFrame = 0x7FFFFFFF;
					if(fi < frameCount && nFrame::frTick(recslot, t, fi) <= trackElapsed)
					{
						tFrame = nFrame::frTick(recslot, t, fi);
					}
					new tAim = 0x7FFFFFFF;
					if(ai < aimCount && nAimEv::aimTick(recslot, t, ai) <= trackElapsed)
					{
						tAim = nAimEv::aimTick(recslot, t, ai);
					}
					new tBul = 0x7FFFFFFF;
					if(bi < bulletCount && nBulletEv::bulTick(recslot, t, bi) <= trackElapsed)
					{
						tBul = nBulletEv::bulTick(recslot, t, bi);
					}

					if(tAim <= tFrame && tAim <= tBul)
					{
						new aim[PR_AimSync];
						aim[PR_camMode] = nAimEv::aimCamMode(recslot, t, ai);
						aim[PR_camFrontVec][0] = Float:nAimEv::aimFrontX(recslot, t, ai);
						aim[PR_camFrontVec][1] = Float:nAimEv::aimFrontY(recslot, t, ai);
						aim[PR_camFrontVec][2] = Float:nAimEv::aimFrontZ(recslot, t, ai);
						aim[PR_camPos][0] = Float:nAimEv::aimPosX(recslot, t, ai);
						aim[PR_camPos][1] = Float:nAimEv::aimPosY(recslot, t, ai);
						aim[PR_camPos][2] = Float:nAimEv::aimPosZ(recslot, t, ai);
						aim[PR_aimZ] = Float:nAimEv::aimZ(recslot, t, ai);
						aim[PR_camZoom] = nAimEv::aimCamZoom(recslot, t, ai);
						aim[PR_weaponState] = nAimEv::aimWeaponState(recslot, t, ai);
						aim[PR_aspectRatio] = nAimEv::aimAspectRatio(recslot, t, ai);
						Ghost_ApplyAim(g, aim);
						ai++;
					}
					else if(tBul <= tFrame && tBul <= tAim)
					{
						new bullet[PR_BulletSync];
						bullet[PR_hitType] = nBulletEv::bulHitType(recslot, t, bi);
						bullet[PR_hitId] = nBulletEv::bulHitId(recslot, t, bi);
						bullet[PR_origin][0] = Float:nBulletEv::bulOriginX(recslot, t, bi);
						bullet[PR_origin][1] = Float:nBulletEv::bulOriginY(recslot, t, bi);
						bullet[PR_origin][2] = Float:nBulletEv::bulOriginZ(recslot, t, bi);
						bullet[PR_hitPos][0] = Float:nBulletEv::bulHitX(recslot, t, bi);
						bullet[PR_hitPos][1] = Float:nBulletEv::bulHitY(recslot, t, bi);
						bullet[PR_hitPos][2] = Float:nBulletEv::bulHitZ(recslot, t, bi);
						bullet[PR_offsets][0] = Float:nBulletEv::bulOffX(recslot, t, bi);
						bullet[PR_offsets][1] = Float:nBulletEv::bulOffY(recslot, t, bi);
						bullet[PR_offsets][2] = Float:nBulletEv::bulOffZ(recslot, t, bi);
						bullet[PR_weaponId] = nBulletEv::bulWeapon(recslot, t, bi);
						Ghost_ApplyBullet(g, bullet);
						bi++;
					}
					else
					{
						Internal_ApplySPFrame(k, s, fi);
						fi++;
					}
				}
				nSPT::spFrameIdx(k, s) = fi;
				nSPT::spAimIdx(k, s) = ai;
				nSPT::spBulletIdx(k, s) = bi;
			}
			else
			{
				new frameCount = nTrack::trkFrameCount(recslot, t);
				new fi = nSPT::spFrameIdx(k, s);
				while(fi < frameCount && nFrame::frTick(recslot, t, fi) <= trackElapsed)
				{
					Internal_ApplySPFrame(k, s, fi);
					fi++;
				}
				nSPT::spFrameIdx(k, s) = fi;
			}

			// --- Fisica de vehiculo sin conductor ---
			if(nTrack::trkType(recslot, t) == TRACK_VEHICLE)
			{
				new GhostVehicle:v = nSPT::spVehicle(k, s);
				if(Ghost_IsVehicleValid(v))
				{
					new vehFrameCount = nTrack::trkVehFrameCount(recslot, t);
					new vfi = nSPT::spVehFrameIdx(k, s);
					new Float:vx, Float:vy, Float:vz, Float:vvx, Float:vvy, Float:vvz, Float:vhealth, vtick;
					new Float:vroll[3], Float:vdir[3];
					new Float:vturn[3];
					new bool:hasVehFrame = false;
					new Float:applyX, Float:applyY, Float:applyZ, Float:applyVX, Float:applyVY, Float:applyVZ, Float:applyHealth;
					new Float:applyRoll[3], Float:applyDir[3], Float:applyTurn[3];
					while(vfi < vehFrameCount && Recording_GetVehFrame(Recording:recslot, t, vfi, vx, vy, vz, vvx, vvy, vvz, vhealth, vtick, vroll, vdir, vturn) && vtick <= trackElapsed)
					{
						hasVehFrame = true;
						applyX = vx; applyY = vy; applyZ = vz;
						applyVX = vvx; applyVY = vvy; applyVZ = vvz;
						applyHealth = vhealth;
						applyRoll[0] = vroll[0]; applyRoll[1] = vroll[1]; applyRoll[2] = vroll[2];
						applyDir[0] = vdir[0]; applyDir[1] = vdir[1]; applyDir[2] = vdir[2];
						applyTurn[0] = vturn[0]; applyTurn[1] = vturn[1]; applyTurn[2] = vturn[2];
						vfi++;
					}
					if(hasVehFrame)
					{
						new repId = Internal_FindActiveSPGhostVid(k);
						Ghost_ApplyUnoccupied(v, applyX, applyY, applyZ, applyVX, applyVY, applyVZ, applyHealth, .rollOverride = applyRoll, .directionOverride = applyDir, .reporterVirtualId = repId, .turnOverride = applyTurn);
					}
					nSPT::spVehFrameIdx(k, s) = vfi;
				}
			}

			// Track termino dentro de la ventana -> despawnear su ghost
			new tEndTrack = nTrack::trkEnd(recslot, t);
			if(tEndTrack != -1 && elapsed >= tEndTrack && nSPT::spSpawned(k, s))
			{
				Internal_DespawnSPGhost(k, s);
			}
		}

		if(finished) Internal_StopSPBySlot(k);
	}
	return 1;
}

/*
	Recording_GetRangeGhost
	Devuelve el Ghost: de una entidad dentro de un SubPlayback en curso.
	- Si realplayerid == INVALID_PLAYER_ID, devuelve el ghost del foco original.
	- Si realplayerid != INVALID_PLAYER_ID, busca el ghost cuyo jugador real
	  era realplayerid (por ejemplo, el asesino en un replay de combate).

	Puede devolver INVALID_GHOST_ID si el sub-track todavia no fue spawneado
	(el spawn es progresivo, tick a tick, dentro de Internal_SubPlaybackTick).
*/
stock Ghost:Recording_GetRangeGhost(SubPlayback:sp, realplayerid = INVALID_PLAYER_ID)
{
    if(!Recording_IsRangeActive(sp)) return INVALID_GHOST_ID;
    new spslot=_:sp % MAX_SUBPLAYBACKS;
    if(ngrSession[nSP::spRecSlot(spslot)][ngLive])
    {
        for(new t;t<MAX_TRACKS_PER_RECORDING;t++)
            if(ngrVisual[spslot][t][vgOn] && ngrVisual[spslot][t][vgType]==TRACK_PLAYER && (realplayerid==INVALID_PLAYER_ID || ngrVisual[spslot][t][vgReal]==realplayerid))
                return ngrVisual[spslot][t][vgPlayer];
        return INVALID_GHOST_ID;
    }

	new recslot = nSP::spRecSlot(spslot);

	for(new s = 0, n = nSP::spSubTrackCount(spslot); s < n; s++)
	{
		new t = nSPT::spTrackRef(spslot, s);
		if(nTrack::trkType(recslot, t) == TRACK_PLAYER)
		{
			if(realplayerid == INVALID_PLAYER_ID)
			{
				if(nTrack::trkIsFocus(recslot, t))
				{
					if(!nSPT::spSpawned(spslot, s)) return INVALID_GHOST_ID;
					return nSPT::spGhost(spslot, s);
				}
			}
			else
			{
				if(nTrack::trkRealId(recslot, t) == realplayerid)
				{
					if(!nSPT::spSpawned(spslot, s)) return INVALID_GHOST_ID;
					return nSPT::spGhost(spslot, s);
				}
			}
		}
	}
	return INVALID_GHOST_ID;
}

// # END :D


public Internal_StopSubPlaybacksForRec(recslot)
{
	for(new k = 0; k < MAX_SUBPLAYBACKS; k++)
	{
		if(nSP::spActive(k) && nSP::spRecSlot(k) == recslot)
		{
            Internal_StopSPBySlot(k);
		}
	}
	return 1;
}

//       _____ _      ______          _   _ _    _ _____
//      / ____| |    |  ____|   /\   | \ | | |  | |  __ \
//     | |    | |    | |__     /  \  |  \| | |  | | |__) |
//     | |    | |    |  __|   / /\ \ | . ` | |  | |  ___/
//     | |____| |____| |____ / ____ \| |\  | |__| | |
//      \_____|______|______/_/    \_\_| \_|\____/|_|
//
//

public OnPlayerDisconnect(playerid, reason)
{
	for(new r = 0; r < MAX_RECORDINGS; r++)
	{
        if(nRec::recIsPlaying(r) && ngOwner[r]==playerid) Recording_StopPlayback(Recording:r);
        if(nRec::recCapturing(r) && nRec::recFocusPlayer(r)!=playerid) Recording_RemovePlayer(Recording:r,playerid);
		if(nRec::recSlotUsed(r) && nRec::recCapturing(r) && nRec::recFocusPlayer(r) == playerid)
		{
			new Recording:rHandle = Recording:r;
			Recording_Stop(rHandle);
		}
	}

	for(new k = 0; k < MAX_SUBPLAYBACKS; k++)
	{
		if(nSP::spActive(k) && nSP::spViewer(k) == playerid)
		{
            Internal_StopSPBySlot(k);
		}
	}

	#if defined NGR_OnPlayerDisconnect
		return NGR_OnPlayerDisconnect(playerid, reason);
	#else
		return 1;
	#endif
}
#if defined _ALS_OnPlayerDisconnect
	#undef OnPlayerDisconnect
#else
	#define _ALS_OnPlayerDisconnect
#endif
#define OnPlayerDisconnect NGR_OnPlayerDisconnect
#if defined NGR_OnPlayerDisconnect
	forward NGR_OnPlayerDisconnect(playerid, reason);
#endif


stock Recording_CloseAll()
{
    for(new r;r<MAX_RECORDINGS;r++)
    {
        if(!nRec::recSlotUsed(r)) continue;
        new Recording:rec=Recording:r;
        Recording_Destroy(rec);
    }
    if(ngDrainTimer!=-1) { KillTimer(ngDrainTimer); ngDrainTimer=-1; }
    if(ngFlushTimer!=-1) { KillTimer(ngFlushTimer); ngFlushTimer=-1; }
}
