#pragma once
// Append fields so older settings files retain their original layout.
struct Settings {
    DWORD magic;
    LONG x,y,zoom,pinned,top,transparency,dark;
};
static Settings prefs={0x3143504d,0,0,100,0,0,0,0};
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
enum MenuItem { AlwaysOnTop, Zoom, Transparency, DarkTheme, QuitApp, ItemCount };
static int menuFocus,dragSlider,sliderHot;
static int menuDpi;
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
static void saveSettings() {
    if (!storePath[0]) return;
    RECT r;
    GetWindowRect(panel,&r);
    prefs.x=r.left; prefs.y=r.top;
    HANDLE file=CreateFileW(storePath,GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if (file!=INVALID_HANDLE_VALUE) {
        DWORD n;
        WriteFile(file,&prefs,sizeof(prefs),&n,nullptr);
        CloseHandle(file);
    }
}
static void sizePanel(int dpi) {
    RECT r;
    GetWindowRect(panel,&r);
    int w=MulDiv(panelWidth,dpi*prefs.zoom,9600);
    int h=MulDiv(panelHeight,dpi*prefs.zoom,9600);
    r.right=r.left+w; r.bottom=r.top+h;
    fit(r);
    SetWindowPos(panel,nullptr,r.left,r.top,w,h,SWP_NOACTIVATE|SWP_NOZORDER);
    InvalidateRect(panel,nullptr,FALSE);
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
    if (!tip || !text || !*text || IsWindowVisible(menu)) return;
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
    setSlider(dragSlider,lo+MulDiv(x-mp(18),span,mp(206)-mp(18)));
}
static int sliderAt(int y) {
    if (y>=mp(72) && y<=mp(97)) return Zoom;
    if (y>=mp(144) && y<=mp(169)) return Transparency;
    return 0;
}
static constexpr int exitTop=232, menuHeight=exitTop+45;
static constexpr int menuButtons[]={AlwaysOnTop,DarkTheme,QuitApp};
static int buttonAt(int x,int y) {
    if (x<0 || x>=mp(224) || y<0 || y>=mp(menuHeight)) return -1;
    if (y>=mp(exitTop)) return QuitApp;
    return y<mp(42)?AlwaysOnTop:y>=mp(188)?DarkTheme:-1;
}
static void activateButton(int item) {
    if (item==QuitApp) {
        PostMessageW(panel,ExitEvent,0,0);
        return;
    }
    if (item==DarkTheme) {
        prefs.dark=!prefs.dark;
        colors=prefs.dark?darkPalette:lightPalette;
        InvalidateRect(panel,nullptr,FALSE);
        NotifyWinEvent(EVENT_OBJECT_STATECHANGE,menu,OBJID_CLIENT,DarkTheme+1);
    } else if (item==AlwaysOnTop) {
        prefs.top=!prefs.top;
        applyTop();
    }
    saveSettings();
}
static void paintMenu(HDC dc) {
    RECT r; GetClientRect(menu,&r);
    int saved=SaveDC(dc);
    SelectObject(dc,menuFont);
    SelectObject(dc,GetStockObject(NULL_PEN));
    SelectObject(dc,GetStockObject(DC_BRUSH));
    SetDCBrushColor(dc,colors.paper);
    FillRect(dc,&r,(HBRUSH)GetStockObject(DC_BRUSH));
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,colors.ink);
    for (int item : menuButtons) {
        int dy=item==QuitApp?exitTop:item==DarkTheme?188:0;
        COLORREF back=menuButtonDown==item?colors.passive:menuHot==item?colors.mint:colors.paper;
        if (back!=colors.paper) {
            SetDCBrushColor(dc,back);
            RoundRect(dc,mp(6),mp(5+dy),mp(218),mp(40+dy),mp(16),mp(16));
        }
        RECT top={mp(16),mp(5+dy),mp(167),mp(40+dy)};
        const wchar_t* caption=item==QuitApp?L"Выход":item==DarkTheme?L"Тёмная тема":L"Поверх всех окон";
        DrawTextW(dc,caption,-1,&top,DT_SINGLELINE|DT_VCENTER);
        if (item==QuitApp) {
            raster(dc,178,dy+11,200,dy+34,[=](float x,float y)->COLORREF {
                x-=189; y-=dy+22.5f;
                float r=sq(x)+sq(y-1);
                bool arc=r>=sq(6.4f) && r<=sq(8.3f) && (y>0 || absf(x)>3);
                return arc || pill(x,y+5,1,4.5f,1) ? colors.ink : back;
            },96,menuDpi);
            continue;
        }
        bool on=item==DarkTheme?prefs.dark:prefs.top;
        raster(dc,166,10+dy,212,35+dy,[=](float x,float y)->COLORREF {
            y-=22.5f+dy;
            if (sq(x-(on?197:181))+sq(y)<sq(on?7.5f:6.5f))
                return on?colors.glyph:colors.quiet;
            if (!on && pill(x-189,y,17,9,9)) return back;
            if (pill(x-189,y,18.5f,10.5f,10.5f)) return on?colors.teal:colors.quiet;
            return back;
        },96,menuDpi);
    }
    SetDCBrushColor(dc,colors.passive);
    RECT divider={mp(16),mp(44),mp(208),mp(44)+1};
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
        RECT row={mp(16),mp(49+offset),mp(208),mp(73+offset)};
        DrawTextW(dc,zoom?L"Масштаб":L"Прозрачность фона",-1,&row,DT_SINGLELINE|DT_VCENTER);
        wchar_t value[12]; wsprintfW(value,L"%d%%",percent);
        SetTextColor(dc,colors.teal);
        DrawTextW(dc,value,-1,&row,DT_SINGLELINE|DT_RIGHT|DT_VCENTER);
        float pos=18+(zoom?(percent-75)*(188.f/75):percent*1.88f);
        raster(dc,6,73+offset,218,96+offset,[=](float x,float y)->COLORREF {
            y-=84+offset;
            float d=sq(x-pos)+sq(y);
            int radius=dragSlider==item?9:sliderHot==item?8:7;
            if (d<sq(2.6f)) return colors.paper;
            if (d<sq(radius)) return dragSlider==item?colors.activated:colors.teal;
            if (d<sq(radius+1.5f)) return colors.paper;
            if (!pill(x-112,y,94,2.5f,2.5f)) return colors.paper;
            if (zoom && absf(x-(18+188.f/3))<1.f) return colors.paper;
            return x<pos?colors.teal:colors.line;
        },96,menuDpi);
        SelectObject(dc,captionFont);
        SetTextColor(dc,colors.quiet);
        RECT ends={mp(15),mp(94+offset),mp(209),mp(114+offset)};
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
        RECT f={mp(6),mp(menuFocus?47+dy:5),mp(218),mp(menuFocus?114+dy:40)};
        if (menuFocus==DarkTheme) f={mp(6),mp(193),mp(218),mp(228)};
        if (menuFocus==QuitApp) f={mp(6),mp(exitTop+5),mp(218),mp(exitTop+40)};
        outline(dc,f,mp(16),colors.teal,mp(2));
    }
    RestoreDC(dc,saved);
}
static void closeMenu() {
    if (dragSlider) {dragSlider=0; ReleaseCapture(); saveSettings();}
    menuButtonDown=-1;
    if (GetCapture()==menu) ReleaseCapture();
    ShowWindow(menu,SW_HIDE);
    menuSurface.release();
    InvalidateRect(panel,nullptr,FALSE);
}
static LRESULT accessibleWindow(HWND w,WPARAM wp,LPARAM lp);
static LRESULT CALLBACK popupProc(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
    if (w==menu && msg==WM_GETOBJECT) return accessibleWindow(w,wp,lp);
#ifdef FIXTURE
    if (msg==WM_APP+12) return (w==menu?menuSurface:tipSurface).capture(w);
#endif
    if (msg==WM_ERASEBKGND) return 1;
    if (msg==WM_DESTROY) {
        (w==menu?menuSurface:tipSurface).release();
        return 0;
    }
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
                bool clicked=item>=0 && msg==WM_LBUTTONUP && buttonAt(x,y)==item;
                if (dragSlider && msg==WM_LBUTTONUP) slide(x);
                if (dragSlider) saveSettings();
                dragSlider=0; menuButtonDown=-1;
                if (GetCapture()==w) ReleaseCapture();
                if (clicked) activateButton(item);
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
                if (menuFocus==DarkTheme || menuFocus==QuitApp) return 0;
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
    RECT p; GetWindowRect(panel,&p);
    int width=mp(224),height=mp(menuHeight);
    int y=p.bottom+mp(5);
    if (y+height>workArea(p).bottom) y=p.top-height-mp(5);
    RECT r={p.right-width,y,p.right,y+height};
    fit(r);
    SetWindowPos(menu,HWND_TOP,r.left,r.top,width,height,SWP_SHOWWINDOW);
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
    if (keyFocus==More) b={moreX-14,4,moreX+14,32};
    if (keyFocus==Pin) b={pinX-14,4,pinX+14,32};
    RECT r={px(b.left),px(b.top),px(b.right),px(b.bottom)};
    outline(dc,r,px(b.bottom-b.top),colors.teal,max(2,px(2)));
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
                (s.dark & ~1)==0 && s.transparency>=0 && s.transparency<=100 &&
                s.zoom>=75 && s.zoom<=150 && (s.top & ~1)==0 && (s.pinned & ~1)==0 &&
                s.x>-100000 && s.x<100000 && s.y>-100000 && s.y<100000) {
                prefs=s;
                colors=prefs.dark?darkPalette:lightPalette;
                restored=true;
            }
            CloseHandle(file);
        }
    }
}
static void initSettings() {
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
