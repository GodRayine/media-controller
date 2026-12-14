#pragma once
#include <windowsx.h>

static Snapshot model;
static bool dragging;
static Action pending;
static int hover, pressed;
constexpr int Pin=5, More=6, Title=7;
constexpr int centerX=panelWidth/2, prevX=centerX-72, nextX=centerX+72;
constexpr int pinX=panelWidth-57, moreX=panelWidth-27;
constexpr int titleInset=panelWidth-pinX+19;
constexpr int trackStart=17, trackEnd=panelWidth-trackStart, trackLength=trackEnd-trackStart;
static Tick preview;
static LONG pressedGeneration;
static int scaleWidth=panelWidth;
static int lastPainted=-1;
static HFONT font;
static int px(int v) {return MulDiv(v,scaleWidth,panelWidth);}
static int logical(int v) {return MulDiv(v,panelWidth,scaleWidth);}
static Tick clampTime(Tick t,Tick a,Tick b) {return t<a ? a : (t>b ? b : t);}
static Tick atX(int x) {
    double f=double(x-trackStart)/trackLength;
    f=f<0?0:(f>1?1:f);
    return clampTime(model.first+Tick((model.last-model.first)*f),model.earliest,model.latest);
}
static int progressX() {
    if (model.last<=model.first) return trackStart;
    Tick t=model.position;
    if (dragging) t=preview;
    else if (model.status==4 && model.updated>0) {
        Tick elapsed=nowTicks()-model.updated;
        if (elapsed>0) t+=Tick(elapsed*model.rate);
    }
    t=clampTime(t,model.first,model.last);
    return trackStart+int((t-model.first)*double(trackLength)/(model.last-model.first)+.5);
}
// Logical rectangles are shared by hit testing, focus and MSAA.
static constexpr RECT zones[]={{},
    {prevX-27,66,prevX+27,125},{centerX-30,65,centerX+30,126},{nextX-27,66,nextX+27,125},
    {6,32,panelWidth-5,57},{pinX-16,3,pinX+14,32},{moreX-15,3,moreX+17,32},
    {titleInset,3,panelWidth-titleInset,32}};
static int hit(int x,int y) {
    for (int i=Previous;i<=Seek;++i)
        if (PtInRect(&zones[i],{x,y})) return i;
    return None;
}
static bool enabled(int id) {
    return !pending && model.can(Action(id));
}
static void send(Action a,Tick t=0) {
    if (!enabled(a) || model.generation!=media::generation) return;
    AcquireSRWLockExclusive(&media::lock);
    media::request={a,model.generation,t};
    ReleaseSRWLockExclusive(&media::lock);
    pending=a;
    SetEvent(media::wake);
    InvalidateRect(panel,nullptr,FALSE);
}
static void refresh() {
    AcquireSRWLockShared(&media::lock);
    model=media::published;
    pending=media::request.what;
    ReleaseSRWLockShared(&media::lock);
    if (pressed && (pressedGeneration!=model.generation || !enabled(pressed))) {
        pressed=0; dragging=false;
        if (GetCapture()==panel) ReleaseCapture();
    }
    KillTimer(panel,1);
    if (model.status==4 && model.last>model.first)
        SetTimer(panel,1,UINT(clampTime((model.last-model.first)/(10000*2*trackLength),50,1000)),nullptr);
    InvalidateRect(panel,nullptr,FALSE);
}

static void makeTitleFont(HWND w) {
    if (font) DeleteObject(font);
    int minText=MulDiv(13,GetDpiForWindow(w),96);
    font=CreateFontW(-(px(15)<minText?minText:px(15)),0,0,0,600,0,0,0,DEFAULT_CHARSET,
        0,0,CLEARTYPE_QUALITY,0,L"Segoe UI Semibold");
}
static void layout(HWND w) {
    RECT area;
    GetClientRect(w,&area);
    scaleWidth=area.right;
    makeTitleFont(w);
    InvalidateRect(w,nullptr,FALSE);
}
struct Palette {
    COLORREF paper,ink,teal,faded,line,quiet,mint,rim,passive,activated,hot,glyph,pinHover;
};
constexpr Palette lightPalette={
    RGB(248,251,250), RGB(19,45,50), RGB(0,110,101),
    RGB(159,178,177), RGB(129,148,147), RGB(81,105,106),
    RGB(223,242,238), RGB(191,207,204), RGB(218,229,226),
    RGB(0,75,72), RGB(0,129,115), RGB(255,255,255), RGB(195,232,224)
};
constexpr Palette darkPalette={
    RGB(18,30,34), RGB(234,246,244), RGB(92,222,199),
    RGB(93,117,120), RGB(107,136,139), RGB(173,197,196),
    RGB(34,66,67), RGB(65,91,94), RGB(48,68,72),
    RGB(55,182,163), RGB(131,240,217), RGB(8,38,38), RGB(42,84,82)
};
static Palette colors=lightPalette;
static COLORREF titleColor() {
    return model.session && !model.failure?colors.ink:colors.quiet;
}
static COLORREF iconColor(Action id) {
    if (!model.can(id)) return colors.faded;
    if (pressed==id || pending==id) return colors.activated;
    if (hover==id) return id==PlayPause?colors.hot:colors.teal;
    return id==PlayPause ? colors.teal : colors.ink;
}
#include "drawing.h"
#include "surface.h"
#if STAGE >= 3
#include "settings.h"
#endif
static void paint(HDC dc,RECT area) {
    int saved=SaveDC(dc);
    SelectObject(dc,GetStockObject(NULL_PEN));
    SelectObject(dc,GetStockObject(DC_BRUSH));
    SetDCBrushColor(dc,colors.paper);
    FillRect(dc,&area,(HBRUSH)GetStockObject(DC_BRUSH));
    SetBkMode(dc,TRANSPARENT);
    SelectObject(dc,font);
    if (area.top<px(32)) {
        const wchar_t* name=model.failure?L"Нет доступа к мультимедиа":
            !model.session?L"Ничего не играет":model.title[0]?model.title:L"Без названия";
        SetTextColor(dc,titleColor());
        // Reserve the header controls' width on both sides, including at fractional DPI.
        int inset=px(titleInset);
        RECT label={inset,px(3),scaleWidth-inset,px(32)};
#if STAGE >= 3
        drawHeaderIcons(dc,prefs.pinned,hover==Pin,hover==More || IsWindowVisible(menu),headerDown);
#endif
        DrawTextW(dc,name,-1,&label,DT_SINGLELINE|DT_CENTER|DT_END_ELLIPSIS|DT_NOPREFIX|DT_VCENTER);
    }
    if (area.top<px(58) && area.bottom>=px(32)) {
        lastPainted=progressX();
        drawTimeline(dc,lastPainted);
    }
    if (area.bottom>=px(63)) drawPlayback(dc);

#if STAGE >= 3
    drawFocus(dc);
#endif
    RestoreDC(dc,saved);
}

static void cancelPress() {
    pressed=None;
    dragging=false;
    if (GetCapture()==panel) ReleaseCapture();
    InvalidateRect(panel,nullptr,FALSE);
}
static bool handlePanel(HWND w,UINT msg,WPARAM wp,LPARAM lp,LRESULT& result) {
    result=0;
    int x=logical(GET_X_LPARAM(lp)), y=logical(GET_Y_LPARAM(lp));
    switch(msg) {
    case WM_SIZE: if (wp!=SIZE_MINIMIZED) layout(w); return true;
    case WM_ERASEBKGND: result=1; return true;
#ifdef FIXTURE
    case WM_APP+12: result=panelSurface.capture(w); return true;
#endif
    case WM_PRINT: case WM_PAINT: case WM_PRINTCLIENT:
#if STAGE >= 3
        panelSurface.render(w,msg,wp,px(21),1,paint,prefs.transparency);
#else
        panelSurface.render(w,msg,wp,px(21),1,paint);
#endif
        return true;
    case MediaEvent: refresh(); return true;
    case WM_TIMER:
        if (wp==1 && !dragging) {
            int p=progressX();
            if (p!=lastPainted && lastPainted>=0) {
                int left=p<lastPainted?p:lastPainted, right=p>lastPainted?p:lastPainted;
                RECT r={px(left-12),px(32),px(right+12),px(58)};
                InvalidateRect(w,&r,FALSE);
            }
        }
        return true;
    case WM_MOUSEMOVE: {
        int id=hit(x,y);
        if (id!=hover || dragging) {
            hover=id;
#ifndef FIXTURE // Synthetic moves do not move the real OS cursor.
            TRACKMOUSEEVENT track={sizeof(track),TME_LEAVE,w,0};
            TrackMouseEvent(&track);
#endif
            if (dragging) {
                preview=atX(x);
                RECT trackArea={px(5),px(32),px(panelWidth-5),px(58)};
                InvalidateRect(w,&trackArea,FALSE);
            } else InvalidateRect(w,nullptr,FALSE);
        }
        SetCursor(LoadCursorW(nullptr,enabled(id)||dragging?IDC_HAND:IDC_ARROW));
        return true;
    }
    case WM_MOUSELEAVE:
        hover=0;
        InvalidateRect(w,nullptr,FALSE);
        return true;
    case WM_LBUTTONDOWN: {
        int id=hit(x,y);
        if (!id) {
#if STAGE >= 3
            if (prefs.pinned) return true;
#endif
            SendMessageW(w,WM_NCLBUTTONDOWN,HTCAPTION,GetMessagePos());
        } else if (enabled(id)) {
            pressed=id;
            pressedGeneration=model.generation;
            if (id==Seek) {
                dragging=true;
                preview=atX(x);
#if STAGE >= 3
                seekTip(x);
#endif
            }
            SetCapture(w);
            InvalidateRect(w,nullptr,FALSE);
        }
        return true;
    }
    case WM_LBUTTONUP: {
        int id=pressed;
        bool valid=pressedGeneration==model.generation && (dragging||hit(x,y)==id);
        cancelPress();
        if (id && valid) send(Action(id),id==Seek?atX(x):0);
        return true;
    }
    case WM_CAPTURECHANGED: case WM_CANCELMODE:
        if (pressed) cancelPress();
        return true;
    case WM_KEYDOWN:
        if (wp==VK_ESCAPE) cancelPress();
        return true;
    case WM_POWERBROADCAST:
        if (wp==PBT_APMRESUMEAUTOMATIC) {
            InterlockedIncrement(&media::generation);
            InterlockedOr(&media::changes,media::Source);
            SetEvent(media::wake);
        }
        return false;
    default: return false;
    }
}
#if STAGE >= 3
#include "interaction.h"

#include "accessibility.h"
#endif
