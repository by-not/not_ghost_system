// Standalone open.mp regression. Run on an isolated server with scriptfiles/replays/.
#define YSI_YES_HEAP_MALLOC
#define YSI_NO_VERSION_CHECK
#define NG_SEGMENT_BYTES (524288)
#define NG_ON_PACKET RegressionPacket
#define NG_ON_EVENT RegressionEvent
#define NG_ON_PLAYBACK_END RegressionEnd
#include <a_samp>
#include <Pawn.RakNet>
#include <YSI_Coding/y_malloc>
#include "not_ghost_npc.inc"
#include "not_ghost_recorder.inc"

native NPC_Create(const name[]);
new subject, packets, markers, errors, expected, actual, omitted;
new Recording:archive = INVALID_RECORDING_ID;
new clip[64];

stock RegressionPacket(Recording:rec,viewer,ms,kind,serial,const raw[],bytes,bool:priming)
{
    if(rec!=archive || viewer!=subject || ms<0 || kind!=207 || serial!=0 || priming || bytes!=69 || (raw[0]&255)!=207) errors++;
    new keys=((raw[1]>>>8)&65535);
    if(keys!=packets++) errors++;
}
stock RegressionEvent(Recording:rec,viewer,ms,code,actor,const data[],size,bool:priming)
{
    if(rec!=archive || viewer!=subject || ms<0 || code!=17 || actor!=-1 || size!=1 || priming || data[0]!=markers++) errors++;
}
stock RegressionEnd(Recording:rec,viewer,applied,missed)
{
    if(rec!=archive || viewer!=subject) errors++;
    actual=applied;
    omitted=missed;
}
main()
{
    subject=NPC_Create("GhostRegression");
    SetTimer("RegressionRun",300,false);
}
forward RegressionRun();
public RegressionRun()
{
    if(!IsPlayerConnected(subject)) return print("BENCH FAIL no NPC slot");
    format(clip,sizeof clip,"regression_%d_%d.rec",gettime(),GetTickCount());
    archive=Recording_StartSession(clip);
    if(!Recording_AddPlayer(archive,subject)) return print("BENCH FAIL start");
    new sync[PR_OnFootSync],data[1];
    sync[PR_quaternion][0]=1.0;
    for(new i;i<24000;i++)
    {
        new BitStream:bs=BS_New();
        sync[PR_keys]=i;
        BS_WriteValue(bs,PR_UINT8,207);
        BS_WriteOnFootSync(bs,sync);
        BS_SetReadOffset(bs,3);
        pr_ip_ONFOOT_SYNC(subject,bs);
        new cursor;
        BS_GetReadOffset(bs,cursor);
        if(cursor!=3) errors++;
        BS_Delete(bs);
        if(i%100==0)
        {
            data[0]=i/100;
            if(!Recording_Event(archive,17,data)) errors++;
        }
    }
    for(new j;j<105;j++)
    {
        if(!Recording_RemovePlayer(archive,subject) || !Recording_AddPlayer(archive,subject)) errors++;
    }
    if(!Recording_Stop(archive) || !Recording_IsComplete(archive)) return print("BENCH FAIL stop");
    new received,pending,failed,peak,wt;
    Recording_GetStats(archive,received,expected,pending,failed,peak,wt);
    if(received!=24452 || received!=expected || pending || failed || Recording_GetRejected(archive)) errors++;
    Recording_Destroy(archive);
    archive=Recording_LoadFromFile(clip,false,true);
    SetTimer("RegressionLoad",25,false);
    return 1;
}
forward RegressionLoad();
public RegressionLoad()
{
    new result=Recording_CheckLoad(archive,8);
    if(!result) return SetTimer("RegressionLoad",25,false);
    if(result<0) return print("BENCH FAIL load");
    if(Recording_GetTrackCount(archive)!=106) errors++;
    new type,bool:focus,realid,skin,model,fromMs,toMs,frames,hi,lo;
    if(!Recording_GetTrackInfo(archive,0,type,focus,realid,skin,model,fromMs,toMs,frames) || frames!=24000 || realid!=subject) errors++;
    if(!Recording_GetSequence(archive,hi,lo) || hi || lo!=expected) errors++;
    new Float:pos[7],Float:roll[3],Float:dir[3],vt;
    if(Recording_GetVehFrame(archive,0,0,pos[0],pos[1],pos[2],pos[3],pos[4],pos[5],pos[6],vt,roll,dir)) errors++;
    new foot[PR_OnFootSync],car[PR_InCarSync],tick,veh;
    if(Recording_GetFrame(archive,0,23999,foot,car,tick,veh)!=FRAME_TYPE_FOOT || foot[PR_keys]!=23999) errors++;
    if(!Recording_Play(archive,subject)) return print("BENCH FAIL playback");
    SetTimer("RegressionFinish",100,false);
    return 1;
}
forward RegressionFinish();
public RegressionFinish()
{
    if(Recording_IsPlaying(archive)) return SetTimer("RegressionFinish",100,false);
    if(actual!=expected || omitted || packets!=24000 || markers!=240) errors++;
    printf("BENCH done packets=%d markers=%d confirmed=%d applied=%d missed=%d errors=%d",packets,markers,expected,actual,omitted,errors);
    Recording_Destroy(archive);
    return 1;
}

