#pragma once
// Append fields so older settings files retain their original layout.
struct Settings {
    DWORD magic;
    LONG x,y,zoom,pinned,top,transparency,theme;
};
static Settings prefs={0x3143504d,0,0,100,0,0,0,0};
#include "theme.h"
static int max(int a,int b){return a>b?a:b;}
static int min(int a,int b){return a<b?a:b;}
static wchar_t storePath[MAX_PATH];
static HWND menu,tip;
static Surface menuSurface,tipSurface;
static HFONT menuFont,captionFont,tipFont;
static bool menuKeys;
static int menuButtonDown=-1,menuHot=-1;
static int headerDown;
static bool restored;
enum MenuItem { AlwaysOnTop, Zoom, Transparency, Theme, QuitApp, ItemCount };
static int menuFocus,dragSlider,sliderHot;
static int menuDpi,menuWidth;
static bool closingMenu;
static bool menuOpen() {return !closingMenu && IsWindowVisible(menu);}
static void positionMenu(bool opening);
static bool motionEnabled() {
    BOOL enabled=TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&enabled,0);
    return enabled!=FALSE;
}
static int keyFocus;
static int mp(int v){return MulDiv(v,menuDpi,96);}
static int bound(int x,int a,int b){return x<a?a:x>b?b:x;}

static RECT workArea(RECT pos) {
    MONITORINFO info={};
    info.cbSize=sizeof(info);
    GetMonitorInfoW(MonitorFromRect(&pos,MONITOR_DEFAULTTONEAREST),&info);
    return info.rcWork;
}
static void fit(RECT& r) {
    RECT work=workArea(r);
    int w=r.right-r.left, h=r.bottom-r.top;
    r.left=bound(r.left,work.left,max(work.left,work.right-w));
    r.top=bound(r.top,work.top,max(work.top,work.bottom-h));
    r.right=r.left+w;
    r.bottom=r.top+h;
}
static int lift,startExtra,targetExtra;
static float startReveal;
static ULONGLONG animationStart;
static constexpr UINT animationTimer=7,zoomArtTimer=10;
static void saveSettings() {
    if (!storePath[0]) return;
    RECT r;
    GetWindowRect(panel,&r);
    prefs.x=r.left; prefs.y=r.top+lift;
    HANDLE file=CreateFileW(storePath,GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if (file!=INVALID_HANDLE_VALUE) {
        DWORD n;
        WriteFile(file,&prefs,sizeof(prefs),&n,nullptr);
        CloseHandle(file);
    }
}
// Keep the compact panel anchored. Lift it only as far as the work area requires.
static void resizePanel(int width) {
    RECT r;
    GetWindowRect(panel,&r);
    int h=compactHeight+extra;
    int anchor=r.top+lift;
    r.top=anchor;
    r.right=r.left+width; r.bottom=r.top+h;
    fit(r);
    lift=extra?max(0,min(extra,anchor-r.top)):0;
    SetWindowPos(panel,nullptr,r.left,r.top,width,h,SWP_NOACTIVATE|SWP_NOZORDER);
    // Keep the track under the pointer until the drag ends.
    if (menu && menuOpen() && !dragSlider) positionMenu(false);
    InvalidateRect(panel,nullptr,FALSE);
}
static void animateCover() {
    float t=float(GetTickCount64()-animationStart)/190.f;
    if (t>=1) {t=1;KillTimer(panel,animationTimer);}
    t=t*t*(3-2*t);
    extra=int(startExtra+(targetExtra-startExtra)*t+.5f);
    reveal=startReveal+((expanded?1.f:0.f)-startReveal)*t;
    if (!expanded && t>=1) {
        media::requestArt(0);
        cover.clear();
    }
    resizePanel(scaleWidth);
}
static void changeExtent(int height) {
    startExtra=extra; targetExtra=height;
    startReveal=reveal;
    animationStart=GetTickCount64();
    if (!motionEnabled() || !SetTimer(panel,animationTimer,15,nullptr)) animationStart-=190;
    animateCover();
}
static int coverSide(int width) {
    RECT r; GetWindowRect(panel,&r);
    RECT work=workArea(r);
    int margin=MulDiv(17,width,panelWidth);
    return max(1,min(min(width-2*margin,1536),work.bottom-work.top-compactHeight-MulDiv(40,width,panelWidth)));
}
static void sizePanel(int dpi) {
    int w=MulDiv(panelWidth,dpi*prefs.zoom,9600);
    compactHeight=MulDiv(panelHeight,dpi*prefs.zoom,9600);
    KillTimer(panel,animationTimer);
    KillTimer(panel,zoomArtTimer);
    reveal=expanded?1:0;
    if (expanded) {
        int margin=MulDiv(40,w,panelWidth);
        int side=coverSide(w);
        displayedCover=media::Cover::scaled(cover.source,side);
        if (side!=media::artSide) {
            // Avoid requesting and decoding the same image on each slider tick.
            if (!SetTimer(panel,zoomArtTimer,100,nullptr)) media::requestArt(side);
        }
        extra=cover.pixels?displayedCover.cy+margin:MulDiv(68,w,panelWidth);
    } else {extra=0;cover.clear();if (media::artSide) media::requestArt(0);}
    targetExtra=extra;
    resizePanel(w);
}
static void toggleCover() {
    expanded=!expanded;
    if (expanded) {
        int side=coverSide(scaleWidth);
        if (cover.pixels) {
            // Reverse a closing animation without blanking or decoding twice.
            changeExtent(displayedCover.cy+px(40));
            if (side!=media::artSide) media::requestArt(side);
            NotifyWinEvent(EVENT_OBJECT_STATECHANGE,panel,OBJID_CLIENT,8);
            return;
        }
        loading=model.session;
        media::requestArt(side);
        // Wait for the actual aspect ratio before growing to the full height.
        if (loading) {
            if (!SetTimer(panel,8,140,nullptr)) changeExtent(px(68));
        } else changeExtent(px(68));
    } else {
        KillTimer(panel,8);
        KillTimer(panel,zoomArtTimer);
        loading=false;
        changeExtent(0);
    }
    NotifyWinEvent(EVENT_OBJECT_STATECHANGE,panel,OBJID_CLIENT,8);
}
static void togglePin() {
    prefs.pinned=!prefs.pinned;
    saveSettings();
    InvalidateRect(panel,nullptr,FALSE);
}
static void applyTop() {
    SetWindowPos(panel,prefs.top?HWND_TOPMOST:HWND_NOTOPMOST,0,0,0,0,
                 SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
}
static void hideTip() {
    KillTimer(panel,4);
    if (tip) ShowWindow(tip,SW_HIDE);
    tipSurface.release();
}
static wchar_t hint[550];
static void showTip(const wchar_t* text,int x,int y) {
    if (!tip || !text || !*text || menuOpen()) return;
    RECT p; GetWindowRect(panel,&p);
    RECT work=workArea(p);
    int margin=MulDiv(8,GetDpiForWindow(panel),96);
    lstrcpynW(hint,text,ARRAYSIZE(hint));
    HDC dc=GetDC(tip);
    HFONT old=(HFONT)SelectObject(dc,tipFont);
    RECT content={0,0,min(450,work.right-work.left-2*margin),0};
    DrawTextW(dc,hint,-1,&content,DT_CALCRECT|DT_WORDBREAK|DT_NOPREFIX|DT_EDITCONTROL);
    SelectObject(dc,old);
    ReleaseDC(tip,dc);
    int width=content.right+margin*2,height=content.bottom+margin;
    int left=p.left+px(x)-width/2, top=p.top+px(y)-height-margin;
    if (hover==Title || y>0) top+=extra;
    if (top<work.top) top=p.top+px(y==31 ? 56 : y+15)+margin;
    RECT r={left,top,left+width,top+height}; fit(r);
    SetWindowPos(tip,HWND_TOP,r.left,r.top,width,height,SWP_NOACTIVATE|SWP_SHOWWINDOW);
    InvalidateRect(tip,nullptr,FALSE);
    UpdateWindow(tip);
}
static void seekTip(int x) {
    if (!model.can(Seek)) return;
    int s=int((atX(x)-model.first)/second);
    wchar_t t[40];
    if (s>=3600) wsprintfW(t,L"%d:%02d:%02d",s/3600,s/60%60,s%60);
    else wsprintfW(t,L"%d:%02d",s/60,s%60);
    showTip(t,bound(x,trackStart,trackEnd),31);
}
static void hoverHint() {
    switch(hover) {
    case Art: showTip(expanded?L"Скрыть обложку":L"Показать обложку",27,0); break;
    case Title: showTip(model.title,centerX,0); break;
    case Previous: showTip(L"Предыдущий трек",prevX,63); break;
    case Next: showTip(L"Следующий трек",nextX,63); break;
    case PlayPause: showTip(model.status==4 ? L"Пауза" : L"Воспроизвести",centerX,63); break;
    case Pin: showTip(prefs.pinned?L"Открепить позицию":L"Закрепить позицию",pinX,0); break;
    case More: showTip(L"Настройки",moreX,0); break;
    }
}
static void setZoom(int v) {
    int z=bound(v,75,150);
    if (z==prefs.zoom) return;
    prefs.zoom=z;
    sizePanel(GetDpiForWindow(panel));
    InvalidateRect(menu,nullptr,FALSE);
}
static void setSlider(int item,int v) {
    if (item==Zoom) {setZoom(v);return;}
    if (item!=Transparency) return;
    v=bound(v,0,100);
    if (v==prefs.transparency) return;
    prefs.transparency=v;
    InvalidateRect(panel,nullptr,FALSE);
    InvalidateRect(menu,nullptr,FALSE);
}
static void slide(int x) {
    int lo=dragSlider==Zoom?75:0, span=dragSlider==Zoom?75:100;
    setSlider(dragSlider,lo+MulDiv(x-mp(18),span,menuWidth-2*mp(18)));
}
static int sliderAt(int y) {
    if (y>=mp(72) && y<=mp(97)) return Zoom;
    if (y>=mp(144) && y<=mp(169)) return Transparency;
    return 0;
}
static constexpr int exitTop=232, menuHeight=exitTop+45;
static constexpr int menuButtons[]={AlwaysOnTop,Theme,QuitApp};
static int buttonAt(int x,int y) {
    if (x<0 || x>=menuWidth || y<0 || y>=mp(menuHeight)) return -1;
    if (y>=mp(exitTop)) return QuitApp;
    return y<mp(42)?AlwaysOnTop:y>=mp(188)?Theme:-1;
}
static void refreshTheme() {
    updateColors();
    InvalidateRect(panel,nullptr,FALSE);
    if (menu && IsWindowVisible(menu)) InvalidateRect(menu,nullptr,FALSE);
    if (tip && IsWindowVisible(tip)) InvalidateRect(tip,nullptr,FALSE);
}
static void chooseTheme(int direction) {
    constexpr int modes[]={FollowWindows,ForceDark,ForceLight};
    int current=prefs.theme==ForceDark?1:prefs.theme==ForceLight?2:0;
    prefs.theme=modes[(current+direction+3)%3];
    refreshTheme();
    NotifyWinEvent(EVENT_OBJECT_VALUECHANGE,menu,OBJID_CLIENT,Theme+1);
    saveSettings();
}
static void activateButton(int item,bool previous=false) {
    if (item==QuitApp) {
        PostMessageW(panel,ExitEvent,0,0);
        return;
    }
    if (item==Theme) {
        chooseTheme(previous?-1:1);
        return;
    } else if (item==AlwaysOnTop) {
        prefs.top=!prefs.top;
        applyTop();
    }
    saveSettings();
}
static void paintMenu(HDC dc) {
    RECT r={0,0,menuWidth,mp(menuHeight)};
    const int units=MulDiv(menuWidth,96,menuDpi);
    const int iconX=units-35;
    int saved=SaveDC(dc);
    SelectObject(dc,menuFont);
    SelectObject(dc,GetStockObject(NULL_PEN));
    SelectObject(dc,GetStockObject(DC_BRUSH));
    SetDCBrushColor(dc,colors.paper);
    FillRect(dc,&r,(HBRUSH)GetStockObject(DC_BRUSH));
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,colors.ink);
    for (int item : menuButtons) {
        int dy=item==QuitApp?exitTop:item==Theme?188:0;
        COLORREF back=menuButtonDown==item?colors.passive:menuHot==item?colors.hover:colors.paper;
        if (back!=colors.paper) {
            SetDCBrushColor(dc,back);
            RoundRect(dc,mp(6),mp(5+dy),menuWidth-mp(6),mp(40+dy),mp(16),mp(16));
        }
        RECT top={mp(16),mp(5+dy),menuWidth-mp(57),mp(40+dy)};
        const wchar_t* caption=item==QuitApp?L"Выход":item==Theme?L"Тема":L"Поверх всех окон";
        DrawTextW(dc,caption,-1,&top,DT_SINGLELINE|DT_VCENTER);
        if (item==Theme) {
            RECT value={menuWidth-mp(147),top.top,menuWidth-mp(40),top.bottom};
            SetTextColor(dc,highContrast?colors.ink:colors.accent);
            DrawTextW(dc,themeName(),-1,&value,DT_SINGLELINE|DT_CENTER|DT_VCENTER);
            SetTextColor(dc,colors.ink);
            for (int side=-1;side<=1;side+=2) {
                int cx=units-(side<0?160:27);
                raster(dc,cx-7,dy+14,cx+7,dy+31,[=](float x,float y)->COLORREF {
                    x=(x-cx)*side; y=absf(y-dy-22.5f);
                    return y<5.4f && absf(x+y-2.5f)<1.35f ? colors.ink : back;
                },96,menuDpi);
            }
            continue;
        }
        if (item==QuitApp) {
            raster(dc,iconX-11,dy+11,iconX+11,dy+34,[=](float x,float y)->COLORREF {
                x-=iconX; y-=dy+22.5f;
                float r=sq(x)+sq(y-1);
                bool arc=r>=sq(6.4f) && r<=sq(8.3f) && (y>0 || absf(x)>3);
                return arc || pill(x,y+5,1,4.5f,1) ? colors.ink : back;
            },96,menuDpi);
            continue;
        }
        bool on=prefs.top;
        raster(dc,iconX-23,10+dy,iconX+23,35+dy,[=](float x,float y)->COLORREF {
            x-=iconX; y-=22.5f+dy;
            if (sq(x-(on?8:-8))+sq(y)<sq(on?7.5f:6.5f))
                return on?colors.glyph:colors.quiet;
            if (!on && pill(x,y,17,9,9)) return back;
            if (pill(x,y,18.5f,10.5f,10.5f)) return on?colors.accent:colors.quiet;
            return back;
        },96,menuDpi);
    }
    SetDCBrushColor(dc,colors.passive);
    RECT divider={mp(16),mp(44),menuWidth-mp(16),mp(44)+1};
    FillRect(dc,&divider,(HBRUSH)GetStockObject(DC_BRUSH));
    for (int item=Zoom; item<=Transparency; ++item) {
        bool zoom=item==Zoom;
        int offset=zoom?0:72;
        int percent=zoom?prefs.zoom:prefs.transparency;
        if (!zoom) {
            OffsetRect(&divider,0,mp(offset));
            SetDCBrushColor(dc,colors.passive);
            FillRect(dc,&divider,(HBRUSH)GetStockObject(DC_BRUSH));
        }
        SelectObject(dc,menuFont);
        SetTextColor(dc,colors.ink);
        RECT row={mp(16),mp(49+offset),menuWidth-mp(16),mp(73+offset)};
        DrawTextW(dc,zoom?L"Масштаб":L"Прозрачность фона",-1,&row,DT_SINGLELINE|DT_VCENTER);
        wchar_t value[12]; wsprintfW(value,L"%d%%",percent);
        SetTextColor(dc,highContrast?colors.ink:colors.accent);
        DrawTextW(dc,value,-1,&row,DT_SINGLELINE|DT_RIGHT|DT_VCENTER);
        float span=units-36.f;
        float pos=18+span*(zoom?(percent-75)/75.f:percent/100.f);
        raster(dc,6,73+offset,units-6,96+offset,[=](float x,float y)->COLORREF {
            y-=84+offset;
            float d=sq(x-pos)+sq(y);
            int radius=dragSlider==item?9:sliderHot==item?8:7;
            if (d<sq(2.6f)) return colors.glyph;
            if (d<sq(radius)) return dragSlider==item?colors.activated:colors.accent;
            if (d<sq(radius+1.5f)) return colors.paper;
            if (!pill(x-units*.5f,y,span*.5f,2.5f,2.5f)) return colors.paper;
            if (zoom && absf(x-(18+span/3))<1.f) return colors.paper;
            return x<pos?colors.accent:colors.line;
        },96,menuDpi);
        SelectObject(dc,captionFont);
        SetTextColor(dc,colors.quiet);
        RECT ends={mp(15),mp(94+offset),menuWidth-mp(15),mp(114+offset)};
        DrawTextW(dc,zoom?L"75%":L"0%",-1,&ends,DT_SINGLELINE|DT_VCENTER);
        DrawTextW(dc,zoom?L"150%":L"100%",-1,&ends,DT_SINGLELINE|DT_RIGHT|DT_VCENTER);
    }
    SetDCBrushColor(dc,colors.passive);
    OffsetRect(&divider,0,mp(72));
    FillRect(dc,&divider,(HBRUSH)GetStockObject(DC_BRUSH));
    divider.top=mp(exitTop);
    divider.bottom=divider.top+1;
    FillRect(dc,&divider,(HBRUSH)GetStockObject(DC_BRUSH));
    if (menuKeys) {
        int dy=menuFocus==Transparency?72:0;
        RECT f={mp(6),mp(menuFocus?47+dy:5),menuWidth-mp(6),mp(menuFocus?114+dy:40)};
        if (menuFocus==Theme) f={mp(6),mp(193),menuWidth-mp(6),mp(228)};
        if (menuFocus==QuitApp) f={mp(6),mp(exitTop+5),menuWidth-mp(6),mp(exitTop+40)};
        outline(dc,f,mp(16),colors.accent,mp(2));
    }
    RestoreDC(dc,saved);
}
enum class MenuSide { Below, Above, Right, Left };
struct MenuPlacement {
    POINT origin;
    MenuSide side;
    int inset; // Distance from the resting edge to the panel's midline.
};
static MenuPlacement placeMenu(RECT p,RECT work,int height,int gap) {
    int width=p.right-p.left;
    int x=p.left,y=p.bottom+gap;
    MenuSide side=MenuSide::Below;
    if (y+height>work.bottom) {
        if (p.top-gap-height>=work.top) {
            side=MenuSide::Above;
            y=p.top-gap-height;
        } else {
            // If all four sides are cramped, use the larger horizontal space.
            bool right=p.right+gap+width<=work.right ||
                (p.left-gap-width<work.left && work.right-p.right>=p.left-work.left);
            side=right?MenuSide::Right:MenuSide::Left;
            x=right?p.right+gap:p.left-width-gap;
            y=p.top;
        }
    }
    x=bound(x,work.left,max(work.left,work.right-width));
    y=bound(y,work.top,max(work.top,work.bottom-height));
    int cx=p.left+width/2,cy=p.top+(p.bottom-p.top)/2;
    int inset=side==MenuSide::Below ? y-cy :
              side==MenuSide::Above ? cy-(y+height) :
              side==MenuSide::Right ? x-cx : cx-(x+width);
    return {{x,y},side,max(0,inset)};
}

static constexpr UINT menuTimer=1;
static constexpr int openMs=175,closeMs=140;
static MenuPlacement placement;
#ifdef INTEGRATION
static int testWorkHeight;
#endif
static LONGLONG slideStart;
static bool sliding;
static float hiddenFraction,slideFrom;
static int slideMs;
// Use a precise monotonic clock. The timer only exists while
// the menu moves and never changes the system-wide timer resolution.
static LARGE_INTEGER slideFrequency;
static LONGLONG slideTime() {
    LARGE_INTEGER ticks;
    QueryPerformanceCounter(&ticks);
    return ticks.QuadPart;
}
static HANDLE slideTimer;
static LONGLONG framePeriod,nextFrame;
static bool scheduleFrame() {
    LONGLONG now=slideTime();
    // Keep deadlines relative to the start, skipping any missed refreshes.
    nextFrame+=((now-nextFrame)/framePeriod+1)*framePeriod;
    LARGE_INTEGER delay;
    delay.QuadPart=-(nextFrame-now)*10000000/slideFrequency.QuadPart;
    return SetWaitableTimer(slideTimer,&delay,0,nullptr,nullptr,FALSE)!=FALSE;
}
static bool startFrameTimer() {
    MONITORINFOEXW monitor={};
    monitor.cbSize=sizeof(monitor);
    DEVMODEW mode={};
    mode.dmSize=sizeof(mode);
    int hz=60;
    if (GetMonitorInfoW(MonitorFromWindow(panel,MONITOR_DEFAULTTONEAREST),&monitor) &&
        EnumDisplaySettingsW(monitor.szDevice,ENUM_CURRENT_SETTINGS,&mode) && mode.dmDisplayFrequency>1)
        hz=bound(mode.dmDisplayFrequency,30,360);
    QueryPerformanceFrequency(&slideFrequency);
    framePeriod=slideFrequency.QuadPart/hz;
    slideStart=nextFrame=slideTime();
    slideTimer=CreateWaitableTimerExW(nullptr,nullptr,CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                     TIMER_MODIFY_STATE|SYNCHRONIZE);
    if (slideTimer) {
        if (scheduleFrame()) return true;
        CloseHandle(slideTimer);
        slideTimer=nullptr;
    }
    return SetTimer(menu,menuTimer,15,nullptr)!=0;
}
static void restoreMenuOwner() {
    if (!GetWindow(menu,GW_OWNER)) SetWindowLongPtrW(menu,GWLP_HWNDPARENT,(LONG_PTR)panel);
}
static void stopSlide() {
    if (slideTimer) {
        CloseHandle(slideTimer);
        slideTimer=nullptr;
    } else if (sliding) KillTimer(menu,menuTimer);
    sliding=false;
    if (closingMenu) {
        SetWindowLongPtrW(menu,GWL_EXSTYLE,GetWindowLongPtrW(menu,GWL_EXSTYLE)&~WS_EX_TRANSPARENT);
        closingMenu=false;
    }
}
static void finishSlide() {
    if (closingMenu) {
        ShowWindow(menu,SW_HIDE);
        stopSlide();
        restoreMenuOwner();
        menuSurface.release();
        return;
    }
    stopSlide();
    hiddenFraction=0;
    POINT pt=placement.origin;
    SetWindowPos(menu,HWND_TOP,pt.x,pt.y,menuWidth,mp(menuHeight),SWP_NOACTIVATE|SWP_SHOWWINDOW);
    InvalidateRect(menu,nullptr,FALSE);
    UpdateWindow(menu);
    restoreMenuOwner();
}
static void slideFrame() {
    // Clip the moving bitmap at the panel's midline. Once the whole menu
    // clears that line it continues to its original position at full size.
    float t=float(slideTime()-slideStart)*1000.f/(slideMs*slideFrequency.QuadPart);
    if (t>=1 && closingMenu) {finishSlide();return;}
    if (t>1) t=1;
    float ease=t*t*(3-2*t);
    hiddenFraction=closingMenu ? slideFrom+(1-slideFrom)*ease : slideFrom*(1-ease);
    SIZE visible=menuSurface.size;
    POINT dest=placement.origin,src={};
    bool vertical=placement.side==MenuSide::Below || placement.side==MenuSide::Above;
    LONG& length=vertical?visible.cy:visible.cx;
    int shift=int((length-1+placement.inset)*hiddenFraction+.5f);
    int crop=max(0,shift-placement.inset);
    length-=crop;
    switch (placement.side) {
    case MenuSide::Below: dest.y-=shift-crop;src.y=crop;break;
    case MenuSide::Above: dest.y+=shift;break;
    case MenuSide::Right: dest.x-=shift-crop;src.x=crop;break;
    case MenuSide::Left: dest.x+=shift;break;
    }
    BLENDFUNCTION blend={AC_SRC_OVER,0,BYTE(255-int(255*hiddenFraction*hiddenFraction)),AC_SRC_ALPHA};
    if (!UpdateLayeredWindow(menu,nullptr,&dest,&visible,menuSurface.dc,&src,0,&blend,ULW_ALPHA)) {
        finishSlide();
        return;
    }
    if (!shift && !closingMenu) {
        hiddenFraction=0;
        stopSlide();
        restoreMenuOwner();
    }
}
static void startSlide(float from) {
    slideFrom=from;
    slideMs=int(closingMenu?closeMs*(1-from):openMs*from);
    sliding=slideMs>0 && startFrameTimer();
    if (!sliding) {finishSlide();return;}
    // Windows keeps an owned popup above its owner. Detach only for the
    // transition so the panel, including its translucent areas, composites last.
    SetWindowLongPtrW(menu,GWLP_HWNDPARENT,0);
    if (GetWindow(menu,GW_OWNER) ||
        !SetWindowPos(menu,panel,0,0,0,0,SWP_NOACTIVATE|SWP_NOMOVE|SWP_NOSIZE)) {
        finishSlide();
        return;
    }
    slideFrame();
}
static void positionMenu(bool opening) {
    // On a quick second click reverse from the last frame actually shown.
    float from=closingMenu?hiddenFraction:1.f;
    stopSlide();
    RECT p; GetWindowRect(panel,&p);
    menuWidth=p.right-p.left;
    int height=mp(menuHeight);
    RECT work=workArea(p);
#ifdef INTEGRATION
    // Exercise side placement on a tall display without moving the taskbar.
    if (testWorkHeight) work.bottom=min(work.bottom,work.top+testWorkHeight);
#endif
    placement=placeMenu(p,work,height,mp(5));
    if (opening && motionEnabled() && (GetWindowLongPtrW(menu,GWL_EXSTYLE)&WS_EX_LAYERED) &&
        ((menuSurface.size.cx==menuWidth && menuSurface.size.cy==height) || menuSurface.allocate(menuWidth,height))) {
        paintMenu(menuSurface.dc);
        GdiFlush();
        menuSurface.applyBackground({0,0,menuWidth,height},255);
        menuSurface.roundCorners(mp(16),1,255);
        startSlide(from);
        ShowWindow(menu,SW_SHOWNOACTIVATE);
        return;
    }
    finishSlide();
}

static void closeMenu() {
    if (!menuOpen()) return;
    stopSlide();
    closingMenu=true;
    if (dragSlider) {dragSlider=0; ReleaseCapture(); saveSettings();}
    menuButtonDown=-1;
    if (GetCapture()==menu) ReleaseCapture();
    InvalidateRect(panel,nullptr,FALSE);
    // Reuse the last full surface. Clicks should reach the window underneath.
    LONG_PTR style=GetWindowLongPtrW(menu,GWL_EXSTYLE);
    if (menuSurface.dc && (style&WS_EX_LAYERED) && motionEnabled()) {
        SetWindowLongPtrW(menu,GWL_EXSTYLE,style|WS_EX_TRANSPARENT);
        startSlide(hiddenFraction);
    } else finishSlide();
}
static LRESULT accessibleWindow(HWND w,WPARAM wp,LPARAM lp);
static LRESULT CALLBACK popupProc(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
    if (w==menu && msg==WM_GETOBJECT) return accessibleWindow(w,wp,lp);
#ifdef FIXTURE
    if (msg==WM_APP+12) return (w==menu?menuSurface:tipSurface).capture(w);
#endif
    if (msg==WM_ERASEBKGND) return 1;
    if (msg==WM_DESTROY) {
        if (w==menu) stopSlide();
        (w==menu?menuSurface:tipSurface).release();
        return 0;
    }
    if (w==menu && sliding) {
        if (msg==WM_WINDOWPOSCHANGING) {
            // Activation must not raise the moving popup over the panel.
            auto pos=(WINDOWPOS*)lp;
            if (!(pos->flags&SWP_NOZORDER)) pos->hwndInsertAfter=panel;
        }
        if (msg==WM_TIMER && wp==menuTimer && !slideTimer) {slideFrame();return 0;}
        if (msg==WM_PAINT) {ValidateRect(w,nullptr);return 0;}
        if (msg==WM_LBUTTONDOWN || msg==WM_MOUSEMOVE) return 0;
        if (closingMenu && (msg==WM_KEYDOWN || msg==WM_LBUTTONUP)) return 0;
        if (msg==WM_KEYDOWN && wp!=VK_ESCAPE) finishSlide();
    }
#ifdef FIXTURE
    if (msg==WM_MOUSEMOVE && InSendMessageEx(nullptr)==ISMEX_NOSEND) return 0;
#endif
    if (msg==WM_PAINT || msg==WM_PRINT || msg==WM_PRINTCLIENT) {
        if (w==menu) {
            menuSurface.render(w,msg,wp,mp(16),1,[](HDC dc,RECT){paintMenu(dc);});
        } else {
            int m=MulDiv(8,GetDpiForWindow(panel),96);
            tipSurface.render(w,msg,wp,m,0,[m](HDC dc,RECT r) {
                SetDCBrushColor(dc,colors.ink);
                FillRect(dc,&r,(HBRUSH)GetStockObject(DC_BRUSH));
                SetTextColor(dc,colors.paper); SetBkMode(dc,TRANSPARENT);
                SelectObject(dc,tipFont);
                InflateRect(&r,-m,-m/2);
                DrawTextW(dc,hint,-1,&r,DT_WORDBREAK|DT_NOPREFIX|DT_EDITCONTROL);
            });
        }
        return 0;
    }
    if (w==tip && msg==WM_NCHITTEST) return HTTRANSPARENT;
    if (w==menu) {
        int x=GET_X_LPARAM(lp), y=GET_Y_LPARAM(lp);
        switch (msg) {
        case WM_ACTIVATE: if (LOWORD(wp)==WA_INACTIVE) closeMenu(); return 0;
        case WM_CLOSE: closeMenu(); return 0;
        case WM_LBUTTONDOWN:
            menuKeys=false;
            if (buttonAt(x,y)>=0) {
                menuFocus=menuButtonDown=buttonAt(x,y);
                SetCapture(w);
            } else if (int slider=sliderAt(y)) {
                menuFocus=dragSlider=slider; SetCapture(w); slide(x);
            }
            InvalidateRect(w,nullptr,FALSE); return 0;
        case WM_MOUSEMOVE: {
            int overButton=buttonAt(x,y);
            int overTrack=sliderAt(y);
            if (dragSlider) slide(x);
            if (menuHot!=overButton || sliderHot!=overTrack) {
                menuHot=overButton; sliderHot=overTrack;
                TRACKMOUSEEVENT track={sizeof(track),TME_LEAVE,w,0};
                TrackMouseEvent(&track);
                InvalidateRect(w,nullptr,FALSE);
            }
            SetCursor(LoadCursorW(nullptr,overButton>=0||overTrack||dragSlider?IDC_HAND:IDC_ARROW));
            return 0;
        }
        case WM_MOUSELEAVE:
            menuHot=-1; sliderHot=0;
            InvalidateRect(w,nullptr,FALSE);
            return 0;
        case WM_LBUTTONUP: case WM_CAPTURECHANGED: case WM_CANCELMODE:
            if (menuButtonDown>=0 || dragSlider) {
                int item=menuButtonDown;
                bool resized=dragSlider==Zoom;
                bool clicked=item>=0 && msg==WM_LBUTTONUP && buttonAt(x,y)==item;
                if (dragSlider && msg==WM_LBUTTONUP) slide(x);
                if (dragSlider) saveSettings();
                dragSlider=0; menuButtonDown=-1;
                if (GetCapture()==w) ReleaseCapture();
                if (resized) positionMenu(false);
                if (clicked) activateButton(item,x>=menuWidth-mp(180) && x<menuWidth-mp(140));
                InvalidateRect(w,nullptr,FALSE);
            }
            return 0;
        case WM_KEYDOWN:
            menuKeys=true;
            if (wp==VK_ESCAPE) {
                closeMenu(); SetForegroundWindow(panel); SetFocus(panel);
                keyFocus=More; InvalidateRect(panel,nullptr,FALSE);
            }
            else if (wp==VK_TAB) menuFocus=(menuFocus+(GetKeyState(VK_SHIFT)<0?ItemCount-1:1))%ItemCount;
            else if (wp==VK_LEFT || wp==VK_RIGHT || wp==VK_HOME || wp==VK_END) {
                if (menuFocus==Theme) {
                    if (wp==VK_LEFT || wp==VK_RIGHT) chooseTheme(wp==VK_LEFT?-1:1);
                    return 0;
                }
                if (menuFocus==QuitApp) return 0;
                if (!menuFocus) menuFocus=Zoom;
                int value=menuFocus==Zoom?prefs.zoom:prefs.transparency;
                setSlider(menuFocus,wp==VK_HOME?0:wp==VK_END?150:value+(wp==VK_LEFT?-1:1));
                saveSettings();
            } else if ((wp==VK_SPACE || wp==VK_RETURN) && (menuFocus!=Zoom && menuFocus!=Transparency)) {
                if (!(lp & (1L<<30))) activateButton(menuFocus);
            }
            InvalidateRect(w,nullptr,FALSE);
            return 0;
        }
    }
    return DefWindowProcW(w,msg,wp,lp);
}

static void openMenu(bool keyboard) {
    hideTip();
    menuKeys=keyboard;
    menuFocus=sliderHot=dragSlider=0;
    menuHot=menuButtonDown=-1;
    menuDpi=GetDpiForWindow(panel);
    if (menuFont) DeleteObject(menuFont);
    if (captionFont) DeleteObject(captionFont);
    menuFont=CreateFontW(-mp(14),0,0,0,600,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI Semibold");
    captionFont=CreateFontW(-mp(12),0,0,0,400,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
    positionMenu(true);
    SetForegroundWindow(menu);
    SetFocus(menu);
    InvalidateRect(panel,nullptr,FALSE);
    InvalidateRect(menu,nullptr,FALSE);
    UpdateWindow(menu);
}

static void drawFocus(HDC dc) {
    if (GetFocus()!=panel || !keyFocus) return;
    RECT b=zones[keyFocus];
    if (keyFocus==PlayPause) b={centerX-32,63,centerX+32,127};
    if (keyFocus==Previous || keyFocus==Next) {
        int c=keyFocus==Previous?prevX:nextX;
        b={c-24,71,c+24,119};
    }
    if (keyFocus==Art) b={13,4,41,32};
    if (keyFocus==More) b={moreX-14,4,moreX+14,32};
    if (keyFocus==Pin) b={pinX-14,4,pinX+14,32};
    RECT r={px(b.left),px(b.top),px(b.right),px(b.bottom)};
    outline(dc,r,px(b.bottom-b.top),colors.accent,max(2,px(2)));
}
static void loadSettings() {
#ifdef FIXTURE
    lstrcpyW(storePath,L".build\\fixture-settings.bin");
#elif !defined(PROBE)
    DWORD len=GetEnvironmentVariableW(L"LOCALAPPDATA",storePath,MAX_PATH);
    if (len && len<MAX_PATH-36) {
        lstrcatW(storePath,L"\\MediaPanel");
        CreateDirectoryW(storePath,nullptr);
        lstrcatW(storePath,L"\\settings.bin");
    } else storePath[0]=0;
#endif
    if (storePath[0]) {
        HANDLE file=CreateFileW(storePath,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
        if (file!=INVALID_HANDLE_VALUE) {
            Settings s={}; DWORD n;
            if (ReadFile(file,&s,sizeof(s),&n,nullptr) &&
                (n==sizeof(s) || n==sizeof(s)-sizeof(LONG) || n==sizeof(s)-2*sizeof(LONG)) && s.magic==prefs.magic &&
                s.theme>=0 && s.theme<=3 && s.transparency>=0 && s.transparency<=100 &&
                s.zoom>=75 && s.zoom<=150 && (s.top & ~1)==0 && (s.pinned & ~1)==0 &&
                s.x>-100000 && s.x<100000 && s.y>-100000 && s.y<100000) {
                prefs=s;
                if (prefs.theme==1) prefs.theme=0; // Old light/dark flag now follows Windows.
                restored=true;
            }
            CloseHandle(file);
        }
    }
}
static void initSettings() {
    updateColors();
    WNDCLASSW cls={};
    cls.hInstance=GetModuleHandleW(nullptr);
    cls.lpfnWndProc=popupProc;
    cls.lpszClassName=L"MediaPanel.Popup";
    cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    RegisterClassW(&cls);
    menu=CreateWindowExW(WS_EX_LAYERED|WS_EX_TOOLWINDOW,cls.lpszClassName,L"Настройки",WS_POPUP,
        0,0,0,0,panel,nullptr,cls.hInstance,nullptr);
    tip=CreateWindowExW(WS_EX_LAYERED|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_TRANSPARENT,cls.lpszClassName,
        L"",WS_POPUP,0,0,0,0,panel,nullptr,cls.hInstance,nullptr);
    tipFont=CreateFontW(-MulDiv(13,GetDpiForWindow(panel),96),0,0,0,400,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
}
