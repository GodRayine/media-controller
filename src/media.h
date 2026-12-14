#pragma once
#include "control_abi.h"
#if STAGE >= 3
#include <wincodec.h>
extern "C" HRESULT WINAPI CreateStreamOverRandomAccessStream(IUnknown*,REFIID,void**);
#endif

using abi::Tick;
constexpr Tick second = 10000000;
enum Action { None, Previous, PlayPause, Next, Seek };
struct Snapshot {
    wchar_t title[512];
    Tick first, last, earliest, latest, position, updated;
    double rate;
    LONG generation;
    int status;
    boolean play, pause, prev, next, toggle, seek;
    bool session, failure, rejected;
    bool can(Action a) const {
        switch (a) {
        case Previous: return prev;
        case Next: return next;
        case PlayPause: return status != 0 && status != 2 &&
            ((status == 4 ? pause : play) || toggle);
        case Seek: return seek && latest > earliest && last > first;
        default: return false;
        }
    }
};
[[maybe_unused]] static Tick nowTicks() {
    FILETIME t;
    GetSystemTimeAsFileTime(&t);
    return (Tick(t.dwHighDateTime)<<32) | t.dwLowDateTime;
}

namespace media {
using namespace abi;
static HANDLE stop, wake, thread;
static SRWLOCK lock;
static Snapshot published;
struct Request { Action what; LONG generation; Tick target; };
static Request request;
static volatile LONG generation, changes;
enum Update {Source = 1, Track = 2, State = 4, Artwork = 8};

struct Listener : IUnknown {
    const GUID& type;
    LONG bit;
    volatile LONG refs = 1;
    constexpr Listener(const GUID& guid, LONG flag) : type(guid), bit(flag) {}
    HRESULT QueryInterface(REFIID id, void** out) override {
        *out = nullptr;
        if (!(id==unknown || id==agile || id==type)) return E_NOINTERFACE;
        *out = this;
        AddRef();
        return S_OK;
    }
    ULONG AddRef() override {return InterlockedIncrement(&refs);}
    ULONG Release() override {return InterlockedDecrement(&refs);}
    virtual HRESULT Invoke(IInspectable*,IInspectable*) {
        if (bit!=State) InterlockedIncrement(&generation);
        InterlockedOr(&changes,bit);
        SetEvent(wake);
        return S_OK;
    }
};

template<class T> bool finish(Operation<T>* op, T* value) {
    Ref<AsyncInfo> info;
    if (!op || FAILED(op->QueryInterface(asyncInfo,(void**)info.out()))) return false;
    ULONGLONG until = GetTickCount64()+3000;
    int status = 0;
    while (SUCCEEDED(info->Status(&status)) && status==0) {
        if (WaitForSingleObject(stop,8)!=WAIT_TIMEOUT || GetTickCount64()>=until) {
            info->Cancel();
            return false;
        }
    }
    bool ok = status==1 && SUCCEEDED(op->Results(value));
    info->Close();
    return ok;
}

#if STAGE >= 3
#include "artwork.h"
#endif

static bool connect(Manager** manager) {
    constexpr wchar_t name[] = L"Windows.Media.Control.GlobalSystemMediaTransportControlsSessionManager";
    HSTRING_HEADER header;
    HSTRING id = nullptr;
    Ref<Factory> factory;
    Ref<Operation<Manager*>> op;
    return SUCCEEDED(WindowsCreateStringReference(name,ARRAYSIZE(name)-1,&header,&id)) &&
           SUCCEEDED(RoGetActivationFactory(id,managerStatics,(void**)factory.out())) &&
           SUCCEEDED(factory->Request(op.out())) && finish(op.p,manager) && *manager;
}

static bool readTitle(Session* s, Snapshot& data) {
    Ref<Operation<Properties*>> op;
    Ref<Properties> props;
    HSTRING text = nullptr;
    data.title[0] = 0;
    if (FAILED(s->Metadata(op.out())) || !finish(op.p,props.out()) || !props ||
        FAILED(props->Title(&text))) return false;
    lstrcpynW(data.title,WindowsGetStringRawBuffer(text,nullptr),ARRAYSIZE(data.title));
    WindowsDeleteString(text);
    return true;
}

static bool readState(Session* s, Snapshot& data) {
    Ref<Playback> info;
    Ref<Controls> controls;
    Ref<RateRef> rate;
    Ref<Timeline> time;
    data.play=data.pause=data.toggle=data.prev=data.next=data.seek=0;
    data.first=data.last=data.earliest=data.latest=data.position=data.updated=0;
    data.rate=1;
    data.status=0;
    if (FAILED(s->State(info.out())) || !info || FAILED(info->Status(&data.status))) return false;
    if (SUCCEEDED(info->Rate(rate.out())) && rate) rate->Value(&data.rate);
    if (SUCCEEDED(info->Capabilities(controls.out())) && controls) {
        controls->Play(&data.play); controls->Pause(&data.pause);
        controls->Toggle(&data.toggle); controls->Next(&data.next);
        controls->Prev(&data.prev); controls->Seek(&data.seek);
    }
    if (SUCCEEDED(s->Times(time.out())) && time) {
        time->Start(&data.first); time->End(&data.last);
        time->Position(&data.position); time->LastUpdated(&data.updated);
        time->MinSeek(&data.earliest); time->MaxSeek(&data.latest);
        if (data.last<=data.first && data.latest>data.earliest) {
            data.first=data.earliest; data.last=data.latest;
        }
        if (data.earliest<data.first) data.earliest=data.first;
        if (data.latest>data.last) data.latest=data.last;
    }
    return true;
}

static bool execute(Session* s, Snapshot& data, Request r) {
    if (!data.can(r.what) || r.generation!=generation) return false;
    Ref<Result> op;
    HRESULT hr = E_FAIL;
    switch (r.what) {
    case Previous: hr=s->Prev(op.out()); break;
    case Next: hr=s->Next(op.out()); break;
    case PlayPause:
        if (data.status==4 && data.pause) hr=s->Pause(op.out());
        else if (data.status!=4 && data.play) hr=s->Play(op.out());
        else if (data.toggle) hr=s->Toggle(op.out());
        break;
    case Seek:
        if (r.target>=data.earliest && r.target<=data.latest)
            hr=s->Seek(r.target,op.out());
        break;
    default: break;
    }
    boolean accepted=0;
    return SUCCEEDED(hr) && finish(op.p,&accepted) && accepted;
}

static void publish(const Snapshot& data) {
    AcquireSRWLockExclusive(&lock);
    published=data;
    ReleaseSRWLockExclusive(&lock);
    PostMessageW(panel,MediaEvent,0,0);
#ifdef PROBE
    // Avoid recording the user's title or application.
    wchar_t note[160];
    wsprintfW(note,L"session=%d error=%d title=%d status=%d length=%d seek=%d play=%d pause=%d",
        int(data.session),int(data.failure),int(data.title[0]!=0),data.status,
        int(data.last>data.first),int(data.can(Seek)),data.play,data.pause);
#ifdef FIXTURE
    wsprintfW(note,L"test %d %d %d",data.generation,data.status,int(data.position/second));
#elif defined(INTEGRATION)
    wsprintfW(note,L"test %d %d %d %d",data.generation,data.status,int(data.position/second),int(data.can(Seek)));
#endif
    SetWindowTextW(panel,note);
#endif
}

// The callback objects must outlive any pending invocation, including at shutdown.
static Listener current(currentEvent,Source), track(trackEvent,Track);
static Listener playback(playbackEvent,State), timeline(timeEvent,State);
#ifdef INTEGRATION
static constexpr wchar_t testName[]=L"Закат над горами · 4291.";
static HRESULT testSource(Manager* mgr,Session** selected) {
    Ref<Sessions> list;
    UINT n=0;
    if (FAILED(mgr->All(list.out())) || !list || FAILED(list->Size(&n))) return E_FAIL;
    for (UINT i=0;i<n;++i) {
        Ref<Session> candidate;
        Snapshot check={};
        if (SUCCEEDED(list->GetAt(i,candidate.out())) && candidate &&
            readTitle(candidate.p,check) && CompareStringOrdinal(check.title,ARRAYSIZE(testName)-1,testName,ARRAYSIZE(testName)-1,FALSE)==CSTR_EQUAL) {
            *selected=candidate.p;
            (*selected)->AddRef();
            return S_OK;
        }
    }
    return E_FAIL;
}
#endif

static void run() {
    Ref<Manager> manager;
    Ref<Session> session;
    Tick t0=0,t1=0,t2=0,t3=0;
    bool watching=false, attached=false, fallback=false;
    auto detach = [&](){
        if (session) {
            if (t1) session->OffTrack(t1);
            if (t2) session->OffPlayback(t2);
            if (t3) session->OffTime(t3);
        }
        t1=t2=t3=0;
        session.reset();
        attached=false;
    };
    Snapshot data = {};
    HANDLE waits[] = {stop,wake};
    InterlockedOr(&changes,Source);
    for (;;) {
        LONG flags=InterlockedExchange(&changes,0);
        LONG observed=generation;
        if (!manager) {
            if (connect(manager.out())) {
                watching=SUCCEEDED(manager->OnCurrent(&current,&t0));
                flags |= Source;
            }
        }
        if (flags & Source) {
            detach();
            data={};
#ifdef INTEGRATION
            data.failure=!manager || FAILED(testSource(manager.p,session.out()));
#else
            data.failure=!manager || FAILED(manager->Current(session.out()));
#endif
            data.session=bool(session);
            if (session) {
                bool a=SUCCEEDED(session->OnTrack(&track,&t1));
                bool b=SUCCEEDED(session->OnPlayback(&playback,&t2));
                bool c=SUCCEEDED(session->OnTime(&timeline,&t3));
                attached=a && b && c;
                flags |= Track;
            }
        }
        data.generation=observed;
        data.rejected=false;
        AcquireSRWLockExclusive(&lock);
#if STAGE >= 3
        LONG ticket=artTicket;
        int side=artSide;
#endif
        Request cmd=request;
        request.what=None;
        ReleaseSRWLockExclusive(&lock);
        if (session) {
            if (flags & Track) readTitle(session.p,data);
            data.failure=!readState(session.p,data);
            if (cmd.what!=None && !data.failure && cmd.generation==observed) {
                data.rejected=!execute(session.p,data,cmd);
                readState(session.p,data);
            }
        }
        if (observed==generation && !(changes & (Source|Track))) publish(data);
#if STAGE >= 3
        if ((flags & (Source|Track|Artwork)) && side && observed==generation) {
            Cover frame={};
            if (session) decodeCover(session.p,side,frame);
            AcquireSRWLockExclusive(&lock);
            if (ticket==artTicket && observed==generation) {
                pendingCover.clear();
                pendingCover=frame;
                frame={};
                coverWaiting=true;
                PostMessageW(panel,CoverReady,ticket,observed);
            }
            ReleaseSRWLockExclusive(&lock);
            frame.clear();
        }
#endif
        fallback=!watching || data.failure || (session && !attached);
        DWORD wait=WaitForMultipleObjects(2,waits,FALSE,fallback ? 2000 : INFINITE);
        if (wait==WAIT_TIMEOUT) {
            if (data.failure && manager) {
                if (watching) manager->OffCurrent(t0);
                manager.reset(); watching=false;
            }
            InterlockedIncrement(&generation);
            InterlockedOr(&changes,Source);
            continue;
        }
        if (wait!=WAIT_OBJECT_0+1) break;
    }
    detach();
    if (watching) manager->OffCurrent(t0);
}
#ifdef FIXTURE
#include "../tests/fixture.h"
#else
static DWORD WINAPI worker(void*) {
    if (SUCCEEDED(RoInitialize(RO_INIT_MULTITHREADED))) {
        run();
        RoUninitialize();
    } else {
        Snapshot data={};
        data.failure=true;
        publish(data);
    }
    return 0;
}
#endif
} // namespace media

static void beginMedia() {
    media::stop=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    media::wake=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    media::thread=CreateThread(nullptr,0,media::worker,nullptr,0,nullptr);
}
static void endMedia() {
    SetEvent(media::stop);
    WaitForSingleObject(media::thread,3500);
    // The process terminates immediately after the worker leaves.
}
