#define NG_LOADED_not_ghost_playback
// Internal module. Include not_ghost_recorder.inc instead.
#if !defined _not_ghost_recorder_included
    #error Include not_ghost_recorder.inc first
#endif
// One reader for both full playback and live ranges.
enum NG_GHOST { bool:vgOn, vgType, vgReal, vgSerial, Ghost:vgPlayer, GhostVehicle:vgVehicle, vgRide, vgSeat };
new ngrVisual[MAX_SUBPLAYBACKS][MAX_TRACKS_PER_RECORDING][NG_GHOST];
new vgGeneration[MAX_SUBPLAYBACKS], vgCount[MAX_SUBPLAYBACKS], vgMiss[MAX_SUBPLAYBACKS];

stock NG_Find(k,type,real)
{
    for(new i;i<MAX_TRACKS_PER_RECORDING;i++)
        if(ngrVisual[k][i][vgOn] && ngrVisual[k][i][vgType]==type && ngrVisual[k][i][vgReal]==real) return i;
    return -1;
}
stock NG_Map(k,type,real)
{
    new i=NG_Find(k,type,real);
    if(i==-1) return type==TRACK_PLAYER ? INVALID_PLAYER_ID : INVALID_VEHICLE_ID;
    if(type==TRACK_PLAYER) return Ghost_GetVirtualId(ngrVisual[k][i][vgPlayer]);
    return Ghost_GetVehicleRealId(ngrVisual[k][i][vgVehicle]);
}

stock NG_Remove(k,t)
{
    if(!ngrVisual[k][t][vgOn]) return;
    if(ngrVisual[k][t][vgType]==TRACK_PLAYER)
    {
        if(Ghost_IsValid(ngrVisual[k][t][vgPlayer])) Ghost_Destroy(ngrVisual[k][t][vgPlayer]);
    }
    else
    {
        for(new i;i<MAX_TRACKS_PER_RECORDING;i++)
        {
            if(ngrVisual[k][i][vgOn] && ngrVisual[k][i][vgType]==TRACK_PLAYER && ngrVisual[k][i][vgRide]==t)
            {
                Ghost_ExitVehicle(ngrVisual[k][i][vgPlayer]);
                ngrVisual[k][i][vgRide]=-1;
            }
        }
        if(Ghost_IsVehicleValid(ngrVisual[k][t][vgVehicle])) Ghost_DestroyVehicle(ngrVisual[k][t][vgVehicle]);
    }
    ngrVisual[k][t][vgOn]=false;
}

stock NG_Ride(k,t,id,seat)
{
    new v=NG_Find(k,TRACK_VEHICLE,id),Ghost:g=ngrVisual[k][t][vgPlayer];
    if(v<0) return 0;
    if(ngrVisual[k][t][vgRide]!=v || ngrVisual[k][t][vgSeat]!=seat)
    {
        if(Ghost_IsInVehicle(g)) Ghost_ExitVehicle(g);
        if(!Ghost_EnterVehicle(g,ngrVisual[k][v][vgVehicle],seat)) return 0;
        ngrVisual[k][t][vgRide]=v;
        ngrVisual[k][t][vgSeat]=seat;
    }
    return 1;
}

stock NG_Apply(k,p,bool:priming)
{
    new kind=gcData[k][p+1],t=gcData[k][p+2],viewer=nSP::spViewer(k);
    #if defined NG_ON_PACKET
        if(kind>=200 && kind<NG_USER)
        {
            new base=NG_Length(kind),pos=p+NG_SIZE+base;
            if(gcData[k][p+5]>base)
            {
                new bytes=gcData[k][pos],wire[NG_LIMIT];
                for(new j;j<(bytes+3)/4;j++) wire[j]=gcData[k][pos+1+j];
                NG_ON_PACKET(Recording:ngrCursor[k][gcRec],viewer,gcData[k][p],kind,gcData[k][p+3],wire,bytes,priming);
            }
        }
    #endif
    if(kind>=NG_USER || kind==204)
    {
        #if defined NG_ON_EVENT
            new payload[NG_LIMIT], len=NG_Take(k,p,payload);
            NG_ON_EVENT(Recording:ngrCursor[k][gcRec],viewer,gcData[k][p],kind-NG_USER,gcData[k][p+4],payload,len,priming);
        #endif
        return 1;
    }
    if(kind==NG_JOIN)
    {
        new meta[7];
        NG_Take(k,p,meta);
        NG_Remove(k,t);
        ngrVisual[k][t][vgType]=meta[0];
        ngrVisual[k][t][vgReal]=meta[1];
        ngrVisual[k][t][vgSerial]=gcData[k][p+3];
        ngrVisual[k][t][vgRide]=-1;
        if(meta[0]==TRACK_PLAYER)
        {
            ngrVisual[k][t][vgPlayer]=Ghost_Create(meta[2],Float:meta[3],Float:meta[4],Float:meta[5],.ownerid=viewer);
            ngrVisual[k][t][vgOn]=Ghost_IsValid(ngrVisual[k][t][vgPlayer]);
        }
        else
        {
            ngrVisual[k][t][vgVehicle]=Ghost_CreateVehicle(meta[2],Float:meta[3],Float:meta[4],Float:meta[5],.angle=Float:meta[6],.ownerid=viewer);
            ngrVisual[k][t][vgOn]=Ghost_IsVehicleValid(ngrVisual[k][t][vgVehicle]);
        }
        return _:ngrVisual[k][t][vgOn];
    }
    if(!ngrVisual[k][t][vgOn] || ngrVisual[k][t][vgSerial]!=gcData[k][p+3]) return 0;
    if(kind==NG_LEAVE) { NG_Remove(k,t); return 1; }
    new Ghost:g=ngrVisual[k][t][vgPlayer],GhostVehicle:v=ngrVisual[k][t][vgVehicle];
    if(ngrVisual[k][t][vgType]==TRACK_VEHICLE)
    {
        if(kind==NG_TOW)
        {
            new trailer=gcData[k][p+NG_SIZE];
            if(!trailer) return _:Ghost_DetachTrailer(v);
            new sub=NG_Find(k,TRACK_VEHICLE,trailer);
            if(sub<0) return 0;
            return _:Ghost_AttachTrailer(v,ngrVisual[k][sub][vgVehicle]);
        }
        new rep=NG_Map(k,TRACK_PLAYER,gcData[k][p+4]);
        if(kind==209)
        {
            new a[PR_UnoccupiedSync], raw[sizeof a];
            NG_Take(k,p,raw);
            for(new j;j<sizeof a;j++) a[PR_UnoccupiedSync:j]=raw[j];
            new Float:turnVec[3];
            for(new j;j<3;j++) turnVec[j]=a[PR_angularVelocity][j];
            new Float:uRoll[3],Float:uDir[3];
            for(new j;j<3;j++) { uRoll[j]=a[PR_roll][j]; uDir[j]=a[PR_direction][j]; }
            Ghost_ApplyUnoccupied(v,a[PR_position][0],a[PR_position][1],a[PR_position][2],a[PR_velocity][0],a[PR_velocity][1],a[PR_velocity][2],a[PR_vehicleHealth],.rollOverride = uRoll, .directionOverride = uDir,.reporterVirtualId=rep,.turnOverride = turnVec);
            return 1;
        }
        if(kind==210)
        {
            new a[PR_TrailerSync], raw[sizeof a];
            NG_Take(k,p,raw);
            for(new j;j<sizeof a;j++) a[PR_TrailerSync:j]=raw[j];
            new Float:w=a[PR_quaternion][0],Float:x=a[PR_quaternion][1],Float:y=a[PR_quaternion][2],Float:z=a[PR_quaternion][3];
            new Float:roll[3],Float:dir[3];
            roll[0]=1.0-2.0*(y*y+z*z);
            roll[1]=2.0*(x*y+w*z);
            roll[2]=2.0*(x*z-w*y);
            dir[0]=2.0*(x*y-w*z);
            dir[1]=1.0-2.0*(x*x+z*z);
            dir[2]=2.0*(y*z+w*x);
            new Float:turnVec[3];
            for(new j;j<3;j++) turnVec[j]=a[PR_angularVelocity][j];
            Ghost_ApplyUnoccupied(v,a[PR_position][0],a[PR_position][1],a[PR_position][2],a[PR_velocity][0],a[PR_velocity][1],a[PR_velocity][2],.rollOverride=roll,.directionOverride=dir,.reporterVirtualId=rep,.turnOverride = turnVec);
            return 1;
        }
        return 0;
    }
    switch(kind)
    {
        case 207:
        {
            new a[PR_OnFootSync], raw[sizeof a];
            NG_Take(k,p,raw);
            for(new j;j<sizeof a;j++) a[PR_OnFootSync:j]=raw[j];
            if(Ghost_IsInVehicle(g)) Ghost_ExitVehicle(g);
            ngrVisual[k][t][vgRide]=-1;
            if(a[PR_surfingVehicleId] && a[PR_surfingVehicleId]!=INVALID_VEHICLE_ID)
                a[PR_surfingVehicleId]=NG_Map(k,TRACK_VEHICLE,a[PR_surfingVehicleId]);
            return _:Ghost_ApplyOnFoot(g,a);
        }
        case 200:
        {
            new a[PR_InCarSync], raw[sizeof a];
            NG_Take(k,p,raw);
            for(new j;j<sizeof a;j++) a[PR_InCarSync:j]=raw[j];
            if(!NG_Ride(k,t,a[PR_vehicleId],0)) return 0;
            if(a[PR_trailerId]) a[PR_trailerId]=NG_Map(k,TRACK_VEHICLE,a[PR_trailerId]);
            return _:Ghost_ApplyInCar(g,a);
        }
        case 211:
        {
            new a[PR_PassengerSync], raw[sizeof a];
            NG_Take(k,p,raw);
            for(new j;j<sizeof a;j++) a[PR_PassengerSync:j]=raw[j];
            if(!NG_Ride(k,t,a[PR_vehicleId],a[PR_seatId])) return 0;
            return _:Ghost_ApplyPassenger(g,a);
        }
        case 203:
        {
            new a[PR_AimSync], raw[sizeof a];
            NG_Take(k,p,raw);
            for(new j;j<sizeof a;j++) a[PR_AimSync:j]=raw[j];
            return _:Ghost_ApplyAim(g,a);
        }
        case 206:
        {
            if(priming) return 1;
            new a[PR_BulletSync], raw[sizeof a];
            NG_Take(k,p,raw);
            for(new j;j<sizeof a;j++) a[PR_BulletSync:j]=raw[j];
            switch(a[PR_hitType])
            {
                case 1: a[PR_hitId]=NG_Map(k,TRACK_PLAYER,a[PR_hitId]);
                case 2: a[PR_hitId]=NG_Map(k,TRACK_VEHICLE,a[PR_hitId]);
                default: a[PR_hitId]=INVALID_PLAYER_ID;
            }
            return _:Ghost_ApplyBullet(g,a);
        }
    }
    return 0;
}

stock NG_Advance(k,until,bool:priming)
{
    while(ngrCursor[k][gcFile])
    {
        if(ngrCursor[k][gcAt]>=ngrCursor[k][gcLen])
        {
            new status=NG_Page(k);
            if(status<0) return 0;
            if(!status) return 1;
        }
        new p=ngrCursor[k][gcAt];
        if(gcData[k][p]>until) return 1;
        ngrCursor[k][gcAt]+=NG_SIZE+gcData[k][p+5];
        if(!NG_Apply(k,p,priming)) vgMiss[k]++;
        else vgCount[k]++;
    }
    return 0;
}

stock NG_Begin(k,r,start)
{
    if(nRec::recCapturing(r) && !NG_Flush(r)) return 0;
    NG_Reset(k,r);
    vgMiss[k]=0;
    vgCount[k]=0;
    new best=-1,ts;
    for(new i;i<NG_HISTORY;i++)
    {
        if(ngIndex[r][i][0]>ts && ngIndex[r][i][0]<=start)
        {
            best=i;
            ts=ngIndex[r][i][0];
        }
    }
    if(best!=-1)
    {
        for(new field;field<_:NG_SNAP;field+=_:NG_REF)
        {
            for(new t;t<ngIndex[r][best][4];t++)
            {
                new part=ngHist[r][best][t][NG_SNAP:field];
                new off=ngHist[r][best][t][NG_SNAP:(field+1)];
                new pos=ngHist[r][best][t][NG_SNAP:(field+2)];
                if(!off) continue;
                if(!NG_Seek(k,part,off) || NG_Page(k,false,true)!=1 || pos>=ngrCursor[k][gcLen]) return 0;
                if(!NG_Apply(k,pos,true)) vgMiss[k]++;
            }
        }
        ngrCursor[k][gcLen]=0;
        ngrCursor[k][gcTime]=0;
        ngrCursor[k][gcSeq]=ngIndex[r][best][3];
        if(!NG_Seek(k,ngIndex[r][best][1],ngIndex[r][best][2])) return 0;
    }
    else if(!NG_Seek(k,0,32)) return 0;
    return NG_Advance(k,start-1,true);
}

stock NG_End(k)
{
    new r=ngrCursor[k][gcRec];
    NG_Shut(k);
    for(new t;t<MAX_TRACKS_PER_RECORDING;t++) NG_Remove(k,t);
    if(ngLink[r]==k)
    {
        ngLink[r]=-1;
        nRec::recIsPlaying(r)=false;
    }
    #if defined NG_ON_PLAYBACK_END
        NG_ON_PLAYBACK_END(Recording:r,nSP::spViewer(k),vgCount[k],vgMiss[k]);
    #endif
    if(vgMiss[k]) printf("[NGR6] reader %d applied=%d missed=%d",k,vgCount[k],vgMiss[k]);
}

