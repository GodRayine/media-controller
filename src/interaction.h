#pragma once
static int headerHit(int x,int y) {
    for(int id=Pin;id<=Title;++id) if (PtInRect(&zones[id],{x,y})) return id;
    return 0;
}
static void keyboardTab() {
    constexpr int order[]={Pin,More,Seek,Previous,PlayPause,Next};
    int dir=GetKeyState(VK_SHIFT)<0?-1:1;
    int pos=dir>0?-1:0;
    for (int i=0;i<6;i++) if (order[i]==keyFocus) pos=i;
    do {pos=(pos+dir+6)%6;} while (order[pos]<Pin && !enabled(order[pos]));
    keyFocus=order[pos];
    InvalidateRect(panel,nullptr,FALSE);
}
static bool settingsMessage(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
    static bool dismiss;
    if (!panel) return false;
    int x=logical(GET_X_LPARAM(lp)),y=logical(GET_Y_LPARAM(lp));
    int control=headerHit(x,y);
    switch(msg) {
    case WM_DPICHANGED: {
        RECT r=*(RECT*)lp;
        SetWindowPos(w,nullptr,r.left,r.top,0,0,SWP_NOACTIVATE|SWP_NOZORDER|SWP_NOSIZE);
        sizePanel(HIWORD(wp));
        if (tipFont) DeleteObject(tipFont);
        tipFont=CreateFontW(-MulDiv(13,HIWORD(wp),96),0,0,0,400,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
        return true;
    }
    case WM_SETTINGCHANGE: case WM_DISPLAYCHANGE:
        sizePanel(GetDpiForWindow(w));
        saveSettings(); break;
    case WM_EXITSIZEMOVE: saveSettings(); break;
    case WM_MOVING: case WM_ENTERSIZEMOVE: hideTip(); break;
    case WM_SYSCOMMAND: if (prefs.pinned && (wp & 0xfff0)==SC_MOVE) return true; break;
    case WM_MOUSEACTIVATE: dismiss=IsWindowVisible(menu); break;
    case WM_LBUTTONDOWN:
        hideTip(); keyFocus=0;
        if (control==Pin || control==More) {
            headerDown=control;
            InvalidateRect(w,nullptr,FALSE);
            SetCapture(w);
            return true;
        }
        dismiss=false;
        break;
    case WM_LBUTTONUP:
        hideTip();
        if (headerDown) {
            bool clicked=headerDown==control;
            headerDown=0;
            InvalidateRect(w,nullptr,FALSE);
            ReleaseCapture();
            if (clicked && control==Pin) togglePin();
            if (clicked && control==More && !dismiss) openMenu(false);
            dismiss=false;
            return true;
        }
        break;
    case WM_CANCELMODE: case WM_CAPTURECHANGED:
        if (headerDown) {headerDown=0; InvalidateRect(w,nullptr,FALSE);}
        hideTip(); break;
    case WM_MOUSELEAVE: if (!dragging) hideTip(); break;
    case WM_MOUSEMOVE: {
        int id=dragging?Seek:control?control:hit(x,y);
        if (id!=hover) {
            hideTip();
            if (id && id!=Seek) SetTimer(w,4,450,nullptr);
        }
        if (id==Seek) seekTip(x);
        if (control && !dragging) {
            if (hover!=id) {
                hover=id;
#ifndef FIXTURE // Synthetic moves do not move the real OS cursor.
                TRACKMOUSEEVENT track={sizeof(track),TME_LEAVE,w,0};
                TrackMouseEvent(&track);
#endif
                InvalidateRect(w,nullptr,FALSE);
            }
            SetCursor(LoadCursorW(nullptr,id==Title?IDC_ARROW:IDC_HAND));
            return true;
        }
        break;
    }
    case WM_TIMER:
        if (wp==4) {KillTimer(w,4); hoverHint();return true;}
        if (wp==5) {KillTimer(w,5);hideTip();return true;}
        break;
    case MediaEvent: {
        LONG old=model.generation;
        refresh();
        if (model.generation!=old) hideTip();
        if (model.rejected) {
            showTip(L"Плеер отклонил команду",centerX,0);
            SetTimer(w,5,1700,nullptr);
        }
        return true;
    }
    case WM_KILLFOCUS: keyFocus=0; hideTip(); InvalidateRect(w,nullptr,FALSE);break;
    case WM_KEYDOWN:
        if (wp==VK_TAB) {keyboardTab(); return true;}
        if (wp==VK_ESCAPE) {hideTip();keyFocus=0;break;}
        if (keyFocus==Seek && enabled(Seek) && (wp==VK_LEFT || wp==VK_RIGHT)) {
            Tick t=model.position;
            if (model.status==4 && model.updated) t+=Tick((nowTicks()-model.updated)*model.rate);
            send(Seek,clampTime(t+(wp==VK_LEFT?-5:5)*second,model.earliest,model.latest));
            return true;
        }
        if ((wp==VK_SPACE || wp==VK_RETURN) && !(lp&(1L<<30))) {
            if (keyFocus==Pin) togglePin();
            else if (keyFocus==More) openMenu(true);
            else if (keyFocus!=Seek) send(keyFocus?Action(keyFocus):PlayPause);
            return true;
        }
        break;
    }
    return false;
}
