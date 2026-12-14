#pragma once
#include <roapi.h>
#include <winstring.h>

// The slots below follow Windows.Media.winmd, Windows.Media.Control.
// Only methods used by the panel have callable signatures. No C++ runtime.
namespace abi {
using Tick = long long;
struct AsyncInfo : IInspectable {
    virtual HRESULT Id(UINT*) = 0;
    virtual HRESULT Status(int*) = 0;
    virtual HRESULT Error(HRESULT*) = 0;
    virtual HRESULT Cancel() = 0;
    virtual HRESULT Close() = 0;
};
template<class T> struct Operation : IInspectable {
    virtual HRESULT SetCompleted(IUnknown*) = 0;
    virtual HRESULT Completed(IUnknown**) = 0;
    virtual HRESULT Results(T*) = 0;
};
template<class T> struct Ref {
    T* p = nullptr;
    Ref() = default;
    Ref(const Ref&) = delete;
    Ref& operator=(const Ref&) = delete;
    ~Ref() {reset();}
    void reset(){if(p) p->Release(); p = nullptr;}
    T** out(){reset(); return &p;}
    T* operator->() const {return p;}
    explicit operator bool() const {return p != nullptr;}
};
struct ImageRef : IInspectable {
    virtual HRESULT Open(Operation<IInspectable*>**) = 0;
};
struct Properties : IInspectable {
    virtual HRESULT Title(HSTRING*) = 0;
    virtual void unusedSubtitle()=0;
    virtual void unusedAlbumArtist()=0;
    virtual void unusedArtist()=0;
    virtual void unusedAlbumTitle()=0;
    virtual void unusedTrackNumber()=0;
    virtual void unusedGenres()=0;
    virtual void unusedAlbumCount()=0;
    virtual void unusedType()=0;
    virtual HRESULT Thumbnail(ImageRef**) = 0;
};
struct Timeline : IInspectable {
    virtual HRESULT Start(Tick*) = 0;
    virtual HRESULT End(Tick*) = 0;
    virtual HRESULT MinSeek(Tick*) = 0;
    virtual HRESULT MaxSeek(Tick*) = 0;
    virtual HRESULT Position(Tick*) = 0;
    virtual HRESULT LastUpdated(Tick*) = 0;
};
#define SLOT(name) virtual void unused_##name() = 0
#define FLAG(name) virtual HRESULT name(boolean*) = 0
struct Controls : IInspectable {
    FLAG(Play); FLAG(Pause); SLOT(Stop); SLOT(Record); SLOT(Forward); SLOT(Rewind);
    FLAG(Next); FLAG(Prev); SLOT(Up); SLOT(Down); FLAG(Toggle);
    SLOT(Shuffle); SLOT(Repeat); SLOT(Rate); FLAG(Seek);
};
struct RateRef : IInspectable {virtual HRESULT Value(double*) = 0;};
struct Playback : IInspectable {
    virtual HRESULT Capabilities(Controls**) = 0;
    virtual HRESULT Status(int*) = 0;
    SLOT(Type); SLOT(Repeat);
    virtual HRESULT Rate(RateRef**) = 0;
};
using Result = Operation<boolean>;
#define COMMAND(name) virtual HRESULT name(Result**) = 0
#define EVENT_PAIR(name) virtual HRESULT On##name(IUnknown*,Tick*) = 0; \
                         virtual HRESULT Off##name(Tick) = 0
struct Session : IInspectable {
    SLOT(App);
    virtual HRESULT Metadata(Operation<Properties*>**) = 0;
    virtual HRESULT Times(Timeline**) = 0;
    virtual HRESULT State(Playback**) = 0;
    COMMAND(Play); COMMAND(Pause); SLOT(Stop); SLOT(Record); SLOT(Forward); SLOT(Rewind);
    COMMAND(Next); COMMAND(Prev); SLOT(Up); SLOT(Down); COMMAND(Toggle);
    SLOT(Repeat); SLOT(Rate); SLOT(Shuffle);
    virtual HRESULT Seek(Tick,Result**) = 0;
    EVENT_PAIR(Time); EVENT_PAIR(Playback); EVENT_PAIR(Track);
};
struct Sessions : IInspectable {
    virtual HRESULT GetAt(UINT,Session**) = 0;
    virtual HRESULT Size(UINT*) = 0;
};
struct Manager : IInspectable {
    virtual HRESULT Current(Session**) = 0;
    virtual HRESULT All(Sessions**) = 0;
    EVENT_PAIR(Current);
};
struct Factory : IInspectable {
    virtual HRESULT Request(Operation<Manager*>**) = 0;
};
#undef SLOT
#undef FLAG
#undef COMMAND
#undef EVENT_PAIR
constexpr GUID managerStatics = {0x2050c4ee,0x11a0,0x57de,{0xae,0xd7,0xc9,0x7c,0x70,0x33,0x82,0x45}};
constexpr GUID asyncInfo = {0x36,0,0,{0xc0,0,0,0,0,0,0,0x46}};
constexpr GUID unknown = {0,0,0,{0xc0,0,0,0,0,0,0,0x46}};
constexpr GUID agile = {0x94ea2b94,0xe9cc,0x49e0,{0xc0,0xff,0xee,0x64,0xca,0x8f,0x5b,0x90}};
// Windows.Foundation.TypedEventHandler<sender, args> parameterized IIDs
constexpr GUID currentEvent = {0x228bd0ed,0x1fa2,0x5e9b,{0xa6,0xec,0x42,0x56,0x61,0x73,0x10,0x3b}};
constexpr GUID trackEvent = {0x0f2ce2b7,0xafa7,0x5ed0,{0x8c,0xb6,0x8c,0x40,0xcf,0x9b,0x3a,0x5f}};
constexpr GUID playbackEvent = {0x2bdf1426,0xd41f,0x5896,{0x89,0x7f,0xef,0xc0,0xb0,0xfa,0x73,0x92}};
constexpr GUID timeEvent = {0xe8bf62af,0xfac1,0x5fff,{0x90,0x53,0x0b,0xf1,0x91,0xae,0x77,0x7e}};
}
