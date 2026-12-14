// Standalone deterministic media source. No connection to Windows playback.
static DWORD WINAPI worker(void*) {
    Snapshot data={};
    data.session=true;
    data.play=data.pause=data.next=data.prev=data.seek=1;
    data.rate=1;
    data.status=4;
    data.latest=data.last=240*second;
    data.position=100*second;
    HANDLE waits[]={stop,wake};
    int index=0;
    for (;;) {
        data.generation=generation;
        data.updated=nowTicks();
        lstrcpyW(data.title,index==5 ? L"Sayonara" : index==0 ? L"Северное сияние" :
            L"Длинное название трека для проверки размещения и подсказки");
        if (index==2) {
            Snapshot empty={}; empty.generation=data.generation;
            publish(empty);
        } else if (index==3) {
            Snapshot live=data; live.seek=live.prev=0; live.latest=live.last=0;
            publish(live);
        } else publish(data);
#if STAGE >= 3
        if (InterlockedAnd(&changes,~Artwork)&Artwork) {
            AcquireSRWLockExclusive(&lock);
            coverWaiting=true;
            PostMessageW(panel,CoverReady,artTicket,data.generation);
            ReleaseSRWLockExclusive(&lock);
        }
#endif
        if (WaitForMultipleObjects(2,waits,FALSE,INFINITE)!=WAIT_OBJECT_0+1) break;
        AcquireSRWLockExclusive(&lock);
        Request cmd=request;
        request.what=None;
        ReleaseSRWLockExclusive(&lock);
        if (cmd.generation!=generation) continue;
        if (cmd.what==None && (cmd.target>=2 && cmd.target<=5)) {
            index=cmd.target==4?0:int(cmd.target);
            InterlockedIncrement(&generation);
            continue;
        }
        switch(cmd.what) {
        case PlayPause: data.status=data.status==4 ? 5 : 4; break;
        case Previous: case Next:
            index+=cmd.what==Next ? 1 : -1;
            data.position=0;
            InterlockedIncrement(&generation);
            break;
        case Seek: data.position=cmd.target; break;
        default: break;
        }
    }
    return 0;
}
