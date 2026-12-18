#define NG_LOADED_not_ghost_storage
// Internal module. Include not_ghost_recorder.inc instead.
#if !defined _not_ghost_recorder_included
    #error Include not_ghost_recorder.inc first
#endif
// NGR6. Pages are bounded, the number of pages and historical tracks is not a configuration limit.
#if !defined MAX_SUBPLAYBACKS
    #define MAX_SUBPLAYBACKS (20)
#endif
#if !defined NG_PAGE
    #define NG_PAGE (4096)
#endif
#if !defined NG_SEGMENT_BYTES
    #define NG_SEGMENT_BYTES (536870912)
#endif
#if !defined NG_HISTORY
    #define NG_HISTORY (16)
#endif
#if NG_PAGE < 128 || NG_SEGMENT_BYTES < (NG_PAGE+20)*4 || NG_HISTORY < 1
    #error Invalid NGR6 page, segment or history settings
#endif
#define NG_READERS (MAX_SUBPLAYBACKS+1+MAX_RECORDINGS)
#define NG_QUERY (MAX_SUBPLAYBACKS)
#define NG_LIMIT (64)
#define NG_DONE (0x454E4436)
#define NG_MORE (0x4E585436)
#define NG_PAGE_ID (0x50414736)
#define NG_USER (1000)
#define NG_JOIN (1)
#define NG_LEAVE (2)
#define NG_TOW (3)
#define NG_SIZE (6)
#define NG_VERSION RECORDING_FILE_VERSION

enum NG_STATE {
    bool:ngLive, bool:ngBad, bool:ngLoading, bool:ngRecover, bool:ngTemp, File:ngOut, ngName[128],
    ngUsed, ngBytes, ngPart, ngSeq, ngSaved, ngLost, ngTracks, ngLast,
    ngEpoch, ngTime, ngFirst, ngCount, ngHigh, ngMaxWrite, ngEndPart, ngEndBytes
};
new ngrSession[MAX_RECORDINGS][NG_STATE], ngBuf[MAX_RECORDINGS][NG_PAGE];
new ngSerial[MAX_RECORDINGS][MAX_TRACKS_PER_RECORDING];
new ngInc, ngFlushTimer = -1, ngOwner[MAX_RECORDINGS];
new ngLink[MAX_RECORDINGS] = {-1, ...};
new ngCreates[MAX_RECORDINGS];
enum NG_CURSOR {
    File:gcFile, gcPart, gcOffset, gcAt, gcLen, gcSeq, gcTime,
    gcLeft, gcRec, gcStop, gcStopPart, gcError
};
new ngrCursor[NG_READERS][NG_CURSOR], gcData[NG_READERS][NG_PAGE];
new ngReject[MAX_RECORDINGS];
new ngActive[MAX_RECORDINGS][MAX_TRACKS_PER_RECORDING];
// Each recent checkpoint holds only references to immutable pages.
enum NG_REF { nrPart, nrPage, nrPos };
enum NG_SNAP { nsOpen[NG_REF], nsPose[NG_REF], nsAim[NG_REF], nsTow[NG_REF] };
new ngLatest[MAX_RECORDINGS][MAX_TRACKS_PER_RECORDING][NG_SNAP];
new ngHist[MAX_RECORDINGS][NG_HISTORY][MAX_TRACKS_PER_RECORDING][NG_SNAP];
new ngIndex[MAX_RECORDINGS][NG_HISTORY][5], ngHead[MAX_RECORDINGS];

stock bool:NG_Name(const filename[])
{
    if(!filename[0] || strlen(filename) + strlen(RECORDING_SAVE_FOLDER) > 110 || strfind(filename,"..") != -1) return false;
    for(new i; filename[i]; i++) if(filename[i] < 32 || filename[i] == '/' || filename[i] == 92 || filename[i] == ':' || filename[i] == '*' || filename[i] == '?') return false;
    return true;
}

stock NG_Path(r, part, path[], len)
{
    path[0]=EOS;
    if(part) format(path,len,"%s.%06d",ngrSession[r][ngName],part);
    else format(path,len,"%s",ngrSession[r][ngName]);
}

stock NG_Fail(r, code)
{
    if(!ngrSession[r][ngBad])
    {
        ngrSession[r][ngBad] = true;
        printf("[NGR6] INCOMPLETE %s error=%d confirmed=%d",ngrSession[r][ngName],code,ngrSession[r][ngSaved]);
        #if defined NG_ON_ERROR
            NG_ON_ERROR(Recording:r,code,ngrSession[r][ngSaved]);
        #endif
    }
    ngrSession[r][ngLost] = ngrSession[r][ngSeq]-ngrSession[r][ngSaved];
    if(code==7 || code==8 || code==9) ngrSession[r][ngLost]++;
    return 0;
}

stock NG_Hash(const data[], n)
{
    new h = 0x811C9DC5;
    for(new i; i<n; ++i) h = (h ^ data[i]) * 16777619;
    return h;
}

stock NG_NewPart(r)
{
    new path[144], hd[8];
    NG_Path(r,ngrSession[r][ngPart],path,sizeof path);
    if(fexist(path)) return NG_Fail(r,1);
    new File:f = fopen(path,io_write);
    if(!f) return NG_Fail(r,2);
    ngrSession[r][ngOut] = f;
    hd[0]=RECORDING_FILE_MAGIC;
    hd[1]=NG_VERSION;
    hd[2]=nRec::recFocusPlayer(r);
    hd[3]=_:nRec::recIncludeEmptyVehicles(r);
    hd[4]=ngrSession[r][ngPart];
    hd[5]=ngrSession[r][ngSaved];
    hd[6]=ngrSession[r][ngFirst];
    hd[7]=NG_Hash(hd,7);
    if(fblockwrite(f,hd,8)!=8) return NG_Fail(r,3);
    ngrSession[r][ngBytes]=32;
    return 1;
}

stock NG_Mark(r, kind)
{
    new tail[6];
    tail[0]=kind;
    tail[1]=ngrSession[r][ngSaved];
    tail[2]=Recording_GetDuration(Recording:r);
    tail[3]=ngrSession[r][ngTracks];
    tail[4]=ngrSession[r][ngPart];
    tail[5]=NG_Hash(tail,5);
    new ok=fblockwrite(ngrSession[r][ngOut],tail,6);
    fclose(ngrSession[r][ngOut]);
    ngrSession[r][ngOut]=File:0;
    if(ok!=6) return NG_Fail(r,4);
    return 1;
}

// A small FIFO moves page writes out of packet handlers during normal play.
// A full queue drains its oldest page before admitting more data.
#if !defined NG_QUEUE_PAGES
    #define NG_QUEUE_PAGES (3)
#endif
#if NG_QUEUE_PAGES < 1
    #error NG_QUEUE_PAGES must be positive
#endif
new ngQueue[MAX_RECORDINGS][NG_QUEUE_PAGES][NG_PAGE];
new ngQueueHeader[MAX_RECORDINGS][NG_QUEUE_PAGES][6];
new ngQueueHead[MAX_RECORDINGS], ngQueued[MAX_RECORDINGS], ngQueuedBytes[MAX_RECORDINGS];
new ngDrainTimer=-1, ngRoundRobin;

stock NG_Drain(r)
{
    if(ngrSession[r][ngBad]) return 0;
    if(!ngQueued[r]) return 1;
    new q=ngQueueHead[r],started=GetTickCount(),n=ngQueueHeader[r][q][1];
    new File:f=ngrSession[r][ngOut];
    if(!f || fblockwrite(f,ngQueueHeader[r][q],6)!=6 || fblockwrite(f,ngQueue[r][q],n)!=n)
        return NG_Fail(r,5);
    ngQueuedBytes[r]-=(n+6)*4;
    ngrSession[r][ngSaved]+=ngQueueHeader[r][q][3];
    ngrSession[r][ngMaxWrite]=max(ngrSession[r][ngMaxWrite],GetTickCount()-started);
    ngQueueHead[r]=(q+1)%NG_QUEUE_PAGES;
    ngQueued[r]--;
    return 1;
}

forward NG_DrainTick();
public NG_DrainTick()
{
    new active;
    for(new r;r<MAX_RECORDINGS;r++) if(nRec::recCapturing(r)) active++;
    if(!active)
    {
        if(ngDrainTimer!=-1) KillTimer(ngDrainTimer);
        ngDrainTimer=-1;
        return 1;
    }
    new started=GetTickCount();
    for(new i;i<MAX_RECORDINGS;i++)
    {
        new r=ngRoundRobin;
        ngRoundRobin=(ngRoundRobin+1)%MAX_RECORDINGS;
        if(!ngQueued[r] || !nRec::recCapturing(r) || ngrSession[r][ngBad]) continue;
        NG_Drain(r);
        if(GetTickCount()-started>=2) break;
    }
    return 1;
}

stock NG_Queue(r)
{
    if(ngrSession[r][ngBad]) return 0;
    new n=ngrSession[r][ngUsed];
    if(!n) return 1;
    if(ngQueued[r]>=NG_QUEUE_PAGES && !NG_Drain(r)) return 0;
    new q=(ngQueueHead[r]+ngQueued[r])%NG_QUEUE_PAGES;
    new h[6];
    h[0]=NG_PAGE_ID;
    h[1]=n;
    h[2]=ngrSession[r][ngSeq]-ngrSession[r][ngCount];
    h[3]=ngrSession[r][ngCount];
    h[4]=ngrSession[r][ngTime];
    h[5]=NG_Hash(ngBuf[r],n) ^ NG_Hash(h,5);
    ngQueueHeader[r][q]=h;
    ngQueue[r][q]=ngBuf[r];
    ngQueued[r]++;
    ngQueuedBytes[r]+=(n+6)*4;
    ngrSession[r][ngBytes]+=(n+6)*4;
    ngrSession[r][ngCount]=0;
    ngrSession[r][ngUsed]=0;
    if(ngDrainTimer==-1) ngDrainTimer=SetTimer("NG_DrainTick",15,true);
    return 1;
}

stock NG_Flush(r)
{
    if(!NG_Queue(r)) return 0;
    while(ngQueued[r]) if(!NG_Drain(r)) return 0;
    new File:f=ngrSession[r][ngOut],started=GetTickCount();
    if(!f) return NG_Fail(r,6);
    fseek(f,0,seek_end);
    if(flength(f)!=ngrSession[r][ngBytes]) return NG_Fail(r,6);
    ngrSession[r][ngMaxWrite]=max(ngrSession[r][ngMaxWrite],GetTickCount()-started);
    return 1;
}


stock NG_Checkpoint(r, ms)
{
    new j=ngHead[r];
    ngIndex[r][j][0]=ms+1;
    ngIndex[r][j][1]=ngrSession[r][ngPart];
    ngIndex[r][j][2]=ngrSession[r][ngBytes];
    ngIndex[r][j][3]=ngrSession[r][ngSaved];
    ngIndex[r][j][4]=nRec::recTrackCount(r);
    for(new t;t<nRec::recTrackCount(r);t++) ngHist[r][j][t]=ngLatest[r][t];
    ngHead[r]=(j+1)%NG_HISTORY;
}

forward NG_FlushTick();
public NG_FlushTick()
{
    new busy;
    for(new r;r<MAX_RECORDINGS;r++)
    {
        if(!ngrSession[r][ngLive] || !nRec::recCapturing(r) || ngrSession[r][ngBad]) continue;
        busy++;
        if(NG_Flush(r)) NG_Checkpoint(r,Recording_GetDuration(Recording:r));
    }
    if(!busy && ngFlushTimer!=-1) { KillTimer(ngFlushTimer); ngFlushTimer=-1; }
    return 1;
}

stock NG_Record(r,t,kind,const data[],n,actor=-1)
{
    new ms=GetTickCount()-nRec::recStartTick(r);
    if(ngrSession[r][ngBad]) { ngrSession[r][ngLost]++; return 0; }
    if(n<0 || n>NG_LIMIT || ms<0) return NG_Fail(r,7);
    if(ngrSession[r][ngUsed]+n+NG_SIZE>NG_PAGE && !NG_Queue(r)) { ngrSession[r][ngLost]++; return 0; }
    if(!ngrSession[r][ngUsed] && ngrSession[r][ngBytes]>NG_SEGMENT_BYTES-4*(NG_PAGE+12))
    {
        if(!NG_Flush(r) || !NG_Mark(r,NG_MORE)) { ngrSession[r][ngLost]++; return 0; }
        ngrSession[r][ngPart]++;
        if(!NG_NewPart(r)) { ngrSession[r][ngLost]++; return 0; }
    }
    new pos=ngrSession[r][ngUsed], i=pos;
    if(t>=0)
    {
        new ptr[NG_REF];
        ptr[nrPart]=ngrSession[r][ngPart];
        ptr[nrPage]=ngrSession[r][ngBytes];
        ptr[nrPos]=pos;
        switch(kind)
        {
            case NG_JOIN: ngLatest[r][t][nsOpen]=ptr;
            case NG_LEAVE: for(new j;j<_:NG_SNAP;j++) ngLatest[r][t][NG_SNAP:j]=0;
            case 207,200,211,209,210: ngLatest[r][t][nsPose]=ptr;
            case 203: ngLatest[r][t][nsAim]=ptr;
            case NG_TOW: ngLatest[r][t][nsTow]=ptr;
        }
    }
    ngBuf[r][i++]=ms;
    ngBuf[r][i++]=kind;
    ngBuf[r][i++]=t;
    ngBuf[r][i++]=(t>=0)?ngSerial[r][t]:-1;
    ngBuf[r][i++]=actor;
    ngBuf[r][i++]=n;
    for(new j;j<n;j++) ngBuf[r][i++]=data[j];
    ngrSession[r][ngUsed]=i;
    ngrSession[r][ngHigh]=max(i+ngQueuedBytes[r]/4,ngrSession[r][ngHigh]);
    ngrSession[r][ngTime]=ms;
    ngrSession[r][ngCount]++;
    if(++ngrSession[r][ngSeq]==0) ngrSession[r][ngEpoch]++;
    return 1;
}

stock bool:Recording_Event(Recording:rec,code,const payload[],size=sizeof payload)
{
    if(!Recording_IsCapturing(rec) || !ngrSession[_:rec][ngLive] || code<0 || code>cellmax-NG_USER || size<0 || size>NG_LIMIT) return false;
    return NG_Record(_:rec,-1,NG_USER+code,payload,size)!=0;
}

stock Recording_GetRejected(Recording:rec)
{
    if(!Recording_IsValid(rec)) return 0;
    new r=_:rec;
    return ngReject[r];
}

stock Recording_GetStats(Recording:rec,&received,&confirmed,&pending,&failed,&peakBytes,&maxWriteMs)
{
    if(!Recording_IsValid(rec) || !ngrSession[_:rec][ngLive]) return 0;
    new r=_:rec;
    confirmed=ngrSession[r][ngSaved];
    pending=ngrSession[r][ngBad]?0:ngrSession[r][ngSeq]-ngrSession[r][ngSaved];
    failed=ngrSession[r][ngLost];
    received=confirmed+pending+failed;
    peakBytes=4*ngrSession[r][ngHigh];
    maxWriteMs=ngrSession[r][ngMaxWrite];
    return 1;
}

stock Recording_GetSequence(Recording:rec,&high,&low)
{
    if(!Recording_IsValid(rec) || !ngrSession[_:rec][ngLive]) return 0;
    high=ngrSession[_:rec][ngEpoch];
    low=ngrSession[_:rec][ngSeq];
    return 1;
}

stock NG_Init(r,const filename[])
{
    for(new i;i<_:NG_STATE;i++) ngrSession[r][NG_STATE:i]=0;
    for(new i;i<NG_HISTORY;i++) ngIndex[r][i][0]=0;
    ngQueueHead[r]=0; ngQueued[r]=0; ngQueuedBytes[r]=0;
    ngCreates[r]=0;
    ngHead[r]=0;
    ngReject[r]=0;
    ngLink[r]=-1;
    for(new t;t<MAX_TRACKS_PER_RECORDING;t++)
    {
        ngActive[r][t]=0;
        for(new i;i<_:NG_SNAP;i++) ngLatest[r][t][NG_SNAP:i]=0;
    }
    ngrSession[r][ngLive]=true;
    ngrSession[r][ngFirst]=gettime() ^ GetTickCount() ^ (++ngInc);
    ngrSession[r][ngTemp]=!filename[0];
    if(!filename[0]) format(ngrSession[r][ngName],128,"%sghost_%d_%d_%d.part",RECORDING_SAVE_FOLDER,gettime(),GetTickCount(),ngInc);
    else format(ngrSession[r][ngName],128,"%s%s",RECORDING_SAVE_FOLDER,filename);
}

stock NG_Seal(r)
{
    if(!ngrSession[r][ngOut]) return 0;
    if(!NG_Flush(r)) { fclose(ngrSession[r][ngOut]); ngrSession[r][ngOut]=File:0; return 0; }
    ngrSession[r][ngEndPart]=ngrSession[r][ngPart];
    ngrSession[r][ngEndBytes]=ngrSession[r][ngBytes];
    return NG_Mark(r,NG_DONE);
}

stock NG_Copy(r,const filename[])
{
    if(ngrSession[r][ngBad] || !NG_Name(filename)) return 0;
    new dest[144],src[144],tmp[1024];
    for(new p;p<=ngrSession[r][ngEndPart];p++)
    {
        NG_Path(r,p,src,sizeof src);
        if(p) format(dest,sizeof dest,"%s%s.%06d",RECORDING_SAVE_FOLDER,filename,p);
        else format(dest,sizeof dest,"%s%s",RECORDING_SAVE_FOLDER,filename);
        if(!strcmp(src,dest)) return 1;
        if(fexist(dest)) return 0;
        new File:a=fopen(src,io_read);
        if(!a) return 0;
        new File:b=fopen(dest,io_write);
        if(!b) { fclose(a); return 0; }
        new left=flength(a)/4;
        while(left>0)
        {
            new count=min(left,sizeof tmp);
            if(fblockread(a,tmp,count)!=count || fblockwrite(b,tmp,count)!=count) break;
            left-=count;
        }
        fclose(a);
        fclose(b);
        if(left) return 0;
    }
    return 1;
}

stock NG_Shut(k)
{
    if(ngrCursor[k][gcFile]) fclose(ngrCursor[k][gcFile]);
    ngrCursor[k][gcFile]=File:0;
}
stock NG_Reset(k,r)
{
    NG_Shut(k);
    for(new i;i<_:NG_CURSOR;i++) ngrCursor[k][NG_CURSOR:i]=0;
    ngrCursor[k][gcRec]=r;
    ngrCursor[k][gcPart]=-1;
    ngrCursor[k][gcStopPart]=ngrSession[r][ngEndPart];
    ngrCursor[k][gcStop]=ngrSession[r][ngEndBytes];
    if(nRec::recCapturing(r))
    {
        ngrCursor[k][gcStopPart]=ngrSession[r][ngPart];
        ngrCursor[k][gcStop]=ngrSession[r][ngBytes];
    }
}
stock NG_Seek(k,part,offset)
{
    if(part!=ngrCursor[k][gcPart] || !ngrCursor[k][gcFile])
    {
        NG_Shut(k);
        new path[144];
        NG_Path(ngrCursor[k][gcRec],part,path,sizeof path);
        ngrCursor[k][gcFile]=fopen(path,io_read);
        if(!ngrCursor[k][gcFile]) return 0;
        ngrCursor[k][gcPart]=part;
    }
    fseek(ngrCursor[k][gcFile],offset,seek_start);
    ngrCursor[k][gcOffset]=offset;
    return 1;
}
stock NG_Length(kind)
{
    switch(kind)
    {
        case NG_JOIN: return 7;
        case NG_LEAVE: return 0;
        case NG_TOW: return 1;
        case 207: return _:PR_OnFootSync;
        case 200: return _:PR_InCarSync;
        case 211: return _:PR_PassengerSync;
        case 209: return _:PR_UnoccupiedSync;
        case 210: return _:PR_TrailerSync;
        case 203: return _:PR_AimSync;
        case 206: return _:PR_BulletSync;
        case 204: return _:PR_WeaponsUpdate;
    }
    return -1;
}

// 1 = validated page, 0 = end marker, -1 = corrupt or incomplete.
stock NG_Page(k, bool:scan=false, bool:randomAccess=false)
{
    new h[6],r=ngrCursor[k][gcRec],File:f=ngrCursor[k][gcFile];
    if(!scan && ngrCursor[k][gcPart]==ngrCursor[k][gcStopPart] && ngrCursor[k][gcOffset]>=ngrCursor[k][gcStop]) return 0;
    if(!f || fblockread(f,h,6)!=6) return -1;
    if(h[0]==NG_MORE || h[0]==NG_DONE)
    {
        if(h[5]!=NG_Hash(h,5) || h[1]!=ngrCursor[k][gcSeq] || h[2]<ngrCursor[k][gcTime] || h[4]!=ngrCursor[k][gcPart] || flength(f)!=ngrCursor[k][gcOffset]+24) return -1;
        if(h[0]==NG_DONE)
        {
            if(scan)
            {
                if(h[3]!=ngrSession[r][ngTracks]) return -1;
                nRec::recDuration(r)=h[2];
            }
            return 0;
        }
        if(!NG_Seek(k,ngrCursor[k][gcPart]+1,0)) return -1;
        f=ngrCursor[k][gcFile];
        new hd[8];
        if(fblockread(f,hd,8)!=8 || hd[0]!=RECORDING_FILE_MAGIC || hd[1]!=NG_VERSION || hd[4]!=ngrCursor[k][gcPart] || hd[5]!=ngrCursor[k][gcSeq] || hd[6]!=ngrSession[r][ngFirst] || hd[7]!=NG_Hash(hd,7)) return -1;
        ngrCursor[k][gcOffset]=32;
        if(fblockread(f,h,6)!=6) return -1;
    }
    new n=h[1];
    if(h[0]!=NG_PAGE_ID || n<NG_SIZE || n>NG_PAGE || (!randomAccess && h[2]!=ngrCursor[k][gcSeq])) return -1;
    if(fblockread(f,gcData[k],n)!=n || (NG_Hash(gcData[k],n)^NG_Hash(h,5))!=h[5]) return -1;
    new pos,count,last=randomAccess?0:ngrCursor[k][gcTime];
    while(pos<n)
    {
        if(n-pos<NG_SIZE) return -1;
        new tm=gcData[k][pos],kind=gcData[k][pos+1],t=gcData[k][pos+2],len=gcData[k][pos+5];
        if(tm<last || len<0 || len>NG_LIMIT || len>n-pos-NG_SIZE) return -1;
        if(kind<NG_USER)
        {
            new base=NG_Length(kind);
            if(t<0 || t>=MAX_TRACKS_PER_RECORDING || base<0 || len<base) return -1;
            if(len!=base)
            {
                new bytes=gcData[k][pos+NG_SIZE+base];
                if(kind<200 || bytes<=0 || bytes>NG_LIMIT*4 || base+1+(bytes+3)/4!=len) return -1;
            }
            if(kind==NG_JOIN && (gcData[k][pos+6]<0 || gcData[k][pos+6]>1)) return -1;
        }
        else if(t!=-1) return -1;
        last=tm;
        count++;
        pos+=NG_SIZE+len;
    }
    if(count!=h[3] || last!=h[4]) return -1;
    if(scan)
    {
        for(pos=0;pos<n;pos+=NG_SIZE+gcData[k][pos+5])
        {
            new kind=gcData[k][pos+1],t=gcData[k][pos+2],serial=gcData[k][pos+3];
            if(t<0) continue;
            if(kind==NG_JOIN)
            {
                if(ngActive[r][t] || serial!=ngrSession[r][ngTracks]) return -1;
                ngrSession[r][ngTracks]++;
                ngActive[r][t]=serial+1;
            }
            else if(!ngActive[r][t] || ngActive[r][t]!=serial+1) return -1;
            if(kind==NG_LEAVE) ngActive[r][t]=0;
        }
    }
    ngrCursor[k][gcSeq]=h[2]+count;
    ngrCursor[k][gcTime]=last;
    ngrCursor[k][gcAt]=0;
    ngrCursor[k][gcLen]=n;
    ngrCursor[k][gcOffset]+=4*(6+n);
    return 1;
}

// -1 incomplete, 0 validation pending, 1 ready. A failed handle must be destroyed.
stock Recording_CheckLoad(Recording:rec,pages=2)
{
    if(!Recording_IsValid(rec)) return -1;
    new r=_:rec,k=NG_QUERY+1+r;
    if(!ngrSession[r][ngLive]) return 1;
    if(!ngrSession[r][ngLoading]) return (ngrSession[r][ngBad] && !ngrSession[r][ngRecover]) ? -1 : 1;
    while(pages-->0)
    {
        new result=NG_Page(k,true);
        if(result==1)
        {
            ngrSession[r][ngEndPart]=ngrCursor[k][gcPart];
            ngrSession[r][ngEndBytes]=ngrCursor[k][gcOffset];
            if(ngrCursor[k][gcSeq]>=0 && ngrSession[r][ngSeq]<0) ngrSession[r][ngEpoch]++;
            ngrSession[r][ngSaved]=ngrCursor[k][gcSeq];
            ngrSession[r][ngSeq]=ngrCursor[k][gcSeq];
            ngrSession[r][ngTime]=ngrCursor[k][gcTime];
            ngCreates[r]=ngrSession[r][ngTracks];
            continue;
        }
        NG_Shut(k);
        ngrSession[r][ngLoading]=false;
        if(result<0)
        {
            ngrSession[r][ngBad]=true;
            ngrSession[r][ngTracks]=ngCreates[r];
            nRec::recDuration(r)=ngrSession[r][ngTime];
            if(!ngrSession[r][ngRecover] || !ngrSession[r][ngEndBytes]) { ngrSession[r][ngRecover]=false; return -1; }
            printf("[NGR6] recovered incomplete prefix %s: %d events",ngrSession[r][ngName],ngrSession[r][ngSaved]);
        }
        return 1;
    }
    return 0;
}

stock Recording:NG_Load(r,const filename[],const hd[],bool:recover,bool:deferred)
{
    if(hd[7]!=NG_Hash(hd,7) || hd[4] || hd[5]) return INVALID_RECORDING_ID;
    NG_Init(r,filename);
    ngrSession[r][ngFirst]=hd[6];
    ngrSession[r][ngRecover]=recover;
    nRec::recFocusPlayer(r)=hd[2];
    nRec::recIncludeEmptyVehicles(r)=bool:hd[3];
    nRec::recTrackCount(r)=0;
    nRec::recDuration(r)=0;
    nRec::recCapturing(r)=false;
    nRec::recIsPlaying(r)=false;
    new k=NG_QUERY+1+r;
    NG_Reset(k,r);
    if(!NG_Seek(k,0,32)) { ngrSession[r][ngLive]=false; return INVALID_RECORDING_ID; }
    nRec::recSlotUsed(r)=true;
    ngrSession[r][ngLoading]=true;
    if(!deferred && Recording_CheckLoad(Recording:r,cellmax)<1)
    {
        ngrSession[r][ngLive]=false;
        nRec::recSlotUsed(r)=false;
        return INVALID_RECORDING_ID;
    }
    return Recording:r;
}

stock bool:Recording_IsComplete(Recording:rec)
{
    if(!Recording_IsValid(rec) || Recording_IsCapturing(rec)) return false;
    return !ngrSession[_:rec][ngLive] || (!ngrSession[_:rec][ngBad] && !ngrSession[_:rec][ngLoading]);
}

stock NG_Take(k,p,dest[])
{
    new n=gcData[k][p+5], kind=gcData[k][p+1];
    if(kind<NG_USER) n=NG_Length(kind);
    for(new j;j<n;j++) dest[j]=gcData[k][p+NG_SIZE+j];
    return n;
}
stock NG_Query(r,serial,idx,meta[],data[],bool:vehicle=false)
{
    if(serial<0 || serial>=ngrSession[r][ngTracks] || (nRec::recCapturing(r) && !NG_Flush(r))) return -1;
    new k=NG_QUERY,result=-1;
    NG_Reset(k,r);
    if(!NG_Seek(k,0,32)) return -1;
    meta[8]=-1;
    meta[9]=0;
    while(NG_Page(k)==1)
    {
        for(new p;p<ngrCursor[k][gcLen];p+=NG_SIZE+gcData[k][p+5])
        {
            if(gcData[k][p+3]!=serial) continue;
            new kind=gcData[k][p+1];
            if(kind==NG_JOIN)
            {
                NG_Take(k,p,meta);
                meta[7]=gcData[k][p];
                if(idx<0) result=1;
            }
            if(kind==NG_LEAVE) meta[8]=gcData[k][p];
            if(vehicle ? (kind==209 || kind==210) : (kind==207 || kind==200 || kind==211))
            {
                if(meta[9]++==idx)
                {
                    NG_Take(k,p,data);
                    meta[8]=gcData[k][p]-meta[7];
                    meta[10]=gcData[k][p+4];
                    NG_Shut(k);
                    return kind;
                }
            }
        }
    }
    NG_Shut(k);
    return result;
}

