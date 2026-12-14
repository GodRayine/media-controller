#pragma once
#include <oleacc.h>

// MSAA is loaded only if an accessibility client requests the control tree.

namespace access {
static decltype(&SysAllocString) allocate;
static decltype(&LresultFromObject) marshal;
static constexpr GUID iidAccess={0x618736e0,0x3c3d,0x11cf,{0x81,0x0c,0x00,0xaa,0x00,0x38,0x9b,0x71}};
static constexpr GUID iidDispatch={0x20400,0,0,{0xc0,0,0,0,0,0,0,0x46}};

struct Controls final : IAccessible {
    bool popup;
    volatile LONG count=1;
    constexpr Controls(bool isMenu): popup(isMenu) {}
    HWND window() const {return popup?menu:panel;}
    int size() const {return popup?int(ItemCount):8;}
    static constexpr int idOrder[9]={0,Title,Pin,More,Seek,Previous,PlayPause,Next,Art};
    int number(VARIANT v) const {
        return v.vt==VT_I4 && v.lVal>=0 && v.lVal<=size()?v.lVal:-1;
    }
    int id(VARIANT v) const {int n=number(v); return popup || n<0?n:idOrder[n];}
    static HRESULT string(BSTR* out,const wchar_t* t) {
        *out=t?allocate(t):nullptr;
        return !t?S_FALSE:*out?S_OK:E_OUTOFMEMORY;
    }
    static HRESULT integer(VARIANT* v,int value) {
        v->vt=VT_I4; v->lVal=value;
        return S_OK;
    }
    HRESULT QueryInterface(REFIID guid,void** out) override {
        *out=nullptr;
        if (!(guid==abi::unknown || guid==iidDispatch || guid==iidAccess)) return E_NOINTERFACE;
        *out=this; AddRef();
        return S_OK;
    }
    ULONG AddRef() override {return InterlockedIncrement(&count);}
    ULONG Release() override {return InterlockedDecrement(&count);}
    HRESULT GetTypeInfoCount(UINT* n) override {*n=0;return S_OK;}
    HRESULT GetTypeInfo(UINT,LCID,ITypeInfo**) override {return E_NOTIMPL;}
    HRESULT GetIDsOfNames(REFIID,LPOLESTR*,UINT,LCID,DISPID*) override {return E_NOTIMPL;}
    HRESULT Invoke(DISPID,REFIID,LCID,WORD,DISPPARAMS*,VARIANT*,EXCEPINFO*,UINT*) override {return E_NOTIMPL;}
    HRESULT get_accParent(IDispatch** p) override {*p=nullptr;return S_FALSE;}
    HRESULT get_accChildCount(LONG* p) override {*p=size();return S_OK;}
    HRESULT get_accChild(VARIANT,IDispatch** p) override {*p=nullptr;return S_FALSE;}
    HRESULT get_accName(VARIANT v,BSTR* out) override {
        int n=id(v);
        if (n<0) return E_INVALIDARG;
        if (popup) {
            const wchar_t* names[]={L"Настройки",L"Поверх всех окон",L"Масштаб",L"Прозрачность фона",L"Тема",L"Выход"};
            return string(out,names[n]);
        }
        const wchar_t* names[]={L"Медиапульт",L"Предыдущий трек",
            model.status==4?L"Пауза":L"Воспроизвести",L"Следующий трек",L"Позиция воспроизведения",
            L"Закрепить позицию",L"Настройки",model.failure?L"Нет доступа к мультимедиа":
            !model.session?L"Ничего не играет":model.title[0]?model.title:L"Без названия",
            expanded?L"Скрыть обложку":L"Показать обложку"};
        return string(out,names[n]);
    }
    HRESULT get_accValue(VARIANT v,BSTR* out) override {
        wchar_t text[40];
        if (popup && id(v)==Theme+1) return string(out,themeName());
        if (popup && (id(v)==2 || id(v)==3)) wsprintfW(text,L"%d%%",id(v)==2?prefs.zoom:prefs.transparency);
        else if (!popup && id(v)==Seek && model.last>model.first)
            wsprintfW(text,L"%d%%",MulDiv(progressX()-trackStart,100,trackLength));
        else return string(out,nullptr);
        return string(out,text);
    }
    HRESULT get_accRole(VARIANT v,VARIANT* out) override {
        int n=id(v);
        if (n<0) return E_INVALIDARG;
        return integer(out,n==0?ROLE_SYSTEM_CLIENT:
            (popup?n==1:n==Pin)?ROLE_SYSTEM_CHECKBUTTON:(popup?(n==2 || n==3):n==Seek)?ROLE_SYSTEM_SLIDER:
            n==Title?ROLE_SYSTEM_STATICTEXT:ROLE_SYSTEM_PUSHBUTTON);
    }
    HRESULT get_accState(VARIANT v,VARIANT* out) override {
        int n=id(v);
        if (n<0) return E_INVALIDARG;
        int state=n && n!=Title ? STATE_SYSTEM_FOCUSABLE:0;
        if (!IsWindowVisible(window())) state|=STATE_SYSTEM_INVISIBLE;
        if (!popup && n>=Previous && n<=Seek && !enabled(n)) state|=STATE_SYSTEM_UNAVAILABLE;
        if (n==(popup?1:Pin) && (popup?prefs.top:prefs.pinned)) state|=STATE_SYSTEM_CHECKED;
        if (!popup && n==Art) state|=expanded?STATE_SYSTEM_EXPANDED:STATE_SYSTEM_COLLAPSED;
        if (GetFocus()==window() && n==(popup?menuFocus+1:keyFocus)) state|=STATE_SYSTEM_FOCUSED;
        return integer(out,state);
    }
    HRESULT get_accFocus(VARIANT* out) override {
        if (GetFocus()!=window()) {out->vt=VT_EMPTY;return S_FALSE;}
        if (popup) return integer(out,menuFocus+1);
        for (int i=1;i<=8;++i) if (idOrder[i]==keyFocus) return integer(out,i);
        return integer(out,0);
    }
    HRESULT get_accSelection(VARIANT* out) override {out->vt=VT_EMPTY;return S_FALSE;}
    HRESULT get_accDescription(VARIANT,BSTR* out) override {return string(out,nullptr);}
    HRESULT get_accHelp(VARIANT,BSTR* out) override {return string(out,nullptr);}
    HRESULT get_accHelpTopic(BSTR* out,VARIANT,LONG* topic) override {*topic=0;return string(out,nullptr);}
    HRESULT get_accKeyboardShortcut(VARIANT,BSTR* out) override {return string(out,nullptr);}
    HRESULT get_accDefaultAction(VARIANT v,BSTR* out) override {
        int n=id(v);
        return string(out,n<=0||n==Title||(popup?(n==2 || n==3):n==Seek)?nullptr:L"Нажать");
    }
    HRESULT accSelect(LONG flags,VARIANT v) override {
        int n=id(v);
        if (!(flags&SELFLAG_TAKEFOCUS) || n<=0 || n==Title) return S_FALSE;
        if (popup) {menuFocus=n-1; menuKeys=true;} else keyFocus=n;
        SetFocus(window());
        InvalidateRect(window(),nullptr,FALSE);
        return S_OK;
    }
    RECT bounds(int n) const {
        RECT r; GetWindowRect(window(),&r);
        if (!n) return r;
        if (popup) {
            if (n==1) r.bottom=r.top+mp(42);
            else if (n==2) {r.bottom=r.top+mp(116); r.top+=mp(42);}
            else if (n==3) {r.bottom=r.top+mp(188); r.top+=mp(116);}
            else if (n==Theme+1) {r.bottom=r.top+mp(exitTop); r.top+=mp(188);}
            else r.top+=mp(exitTop);
        } else {
            RECT a=n==Title?titleZone():zones[n];
            if (n<=Seek || n==Title) r.top+=extra;
            r={r.left+px(a.left),r.top+px(a.top),r.left+px(a.right),r.top+px(a.bottom)};
        }
        return r;
    }
    HRESULT accLocation(LONG* x,LONG* y,LONG* w,LONG* h,VARIANT v) override {
        if (id(v)<0) return E_INVALIDARG;
        RECT r=bounds(id(v));
        *x=r.left; *y=r.top; *w=r.right-r.left; *h=r.bottom-r.top;
        return S_OK;
    }
    HRESULT accHitTest(LONG x,LONG y,VARIANT* out) override {
        for (int i=size();i>=0;i--) {
            RECT r=bounds(popup?i:idOrder[i]);
            if (PtInRect(&r,{x,y})) return integer(out,i);
        }
        out->vt=VT_EMPTY;return S_FALSE;
    }
    HRESULT accNavigate(LONG,VARIANT,VARIANT* out) override {out->vt=VT_EMPTY;return S_FALSE;}
    HRESULT accDoDefaultAction(VARIANT v) override {
        int n=id(v);
        if (n<=0 || n==Title || (popup?(n==2 || n==3):n==Seek)) return S_FALSE;
        if (!popup && n<=Seek && !enabled(n)) return S_FALSE;
        RECT r=bounds(n);
        POINT pt={(r.left+r.right)/2,(r.top+r.bottom)/2};
        ScreenToClient(window(),&pt);
        PostMessageW(window(),WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(pt.x,pt.y));
        PostMessageW(window(),WM_LBUTTONUP,0,MAKELPARAM(pt.x,pt.y));
        return S_OK;
    }
    HRESULT put_accName(VARIANT,BSTR) override {return E_NOTIMPL;}
    HRESULT put_accValue(VARIANT,BSTR) override {return E_NOTIMPL;}
};
static Controls controls(false),options(true);
}
static LRESULT accessibleWindow(HWND w,WPARAM wp,LPARAM lp) {
    using namespace access;
    if (LONG(lp)!=OBJID_CLIENT) return DefWindowProcW(w,WM_GETOBJECT,wp,lp);
    if (!marshal) {
        HMODULE com=LoadLibraryExW(L"ole32.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        auto init=com?(decltype(&CoInitializeEx))(void*)GetProcAddress(com,"CoInitializeEx"):nullptr;
        if (!init || FAILED(init(nullptr,COINIT_APARTMENTTHREADED))) return 0;
        HMODULE ole=LoadLibraryExW(L"oleacc.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        HMODULE automation=LoadLibraryExW(L"oleaut32.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (automation) allocate=(decltype(allocate))(void*)GetProcAddress(automation,"SysAllocString");
        if (allocate && ole) marshal=(decltype(marshal))(void*)GetProcAddress(ole,"LresultFromObject");
    }
    return marshal?marshal(iidAccess,wp,w==menu?&options:&controls):0;
}
