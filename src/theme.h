#pragma once

// Keep the settings layout compatible with the original 0/1 theme flag.
enum ThemeMode { FollowWindows=0, ForceDark=2, ForceLight=3 };
static const wchar_t* themeName() {
    return prefs.theme==ForceDark?L"Тёмная":prefs.theme==ForceLight?L"Светлая":L"Системная";
}
struct SystemTheme {
    bool dark;
    COLORREF accent, lighter[3], darker[3];
};
static bool highContrast;
#ifdef FIXTURE
constexpr SystemTheme defaultTestTheme={false,RGB(108,116,144),
    {RGB(130,138,162),RGB(188,196,208),RGB(221,229,235)},
    {RGB(84,90,119),RGB(54,58,87),RGB(19,21,50)}};
static SystemTheme testTheme=defaultTestTheme;
static SystemTheme windowsTheme() {return testTheme;}
#else
static SystemTheme windowsTheme() {
    DWORD light=1,bytes=sizeof(light);
    RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 L"AppsUseLightTheme",RRF_RT_REG_DWORD,nullptr,&light,&bytes);
    SystemTheme theme={};
    theme.dark=!light;
    // Explorer stores the Windows accent ramp as seven RGBX entries,
    // lightest first. Fall back to the system selection colour if absent.
    DWORD ramp[8]={};
    bytes=sizeof(ramp);
    if (RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Accent",
                     L"AccentPalette",RRF_RT_REG_BINARY,nullptr,ramp,&bytes)==ERROR_SUCCESS && bytes>=28) {
        theme.accent=ramp[3]&0xffffff;
        for (int i=0;i<3;i++) {
            theme.lighter[i]=ramp[2-i]&0xffffff;
            theme.darker[i]=ramp[4+i]&0xffffff;
        }
    } else theme.accent=GetSysColor(COLOR_HIGHLIGHT);
    return theme;
}
#endif

static COLORREF mixColor(COLORREF a,COLORREF b,int percent) {
    auto channel=[percent](int x,int y){return (x*(100-percent)+y*percent+50)/100;};
    return RGB(channel(GetRValue(a),GetRValue(b)),channel(GetGValue(a),GetGValue(b)),
               channel(GetBValue(a),GetBValue(b)));
}
// Linear sRGB approximation for contrast checks, without a math runtime.
static float luminance(COLORREF c) {
    auto linear=[](int v) {
        float s=v/255.f;
        return s*(s*(s*.305306f+.682171f)+.012523f);
    };
    return .2126f*linear(GetRValue(c))+.7152f*linear(GetGValue(c))+.0722f*linear(GetBValue(c));
}
static bool legible(COLORREF a,COLORREF b) {
    float x=luminance(a)+.05f,y=luminance(b)+.05f;
    // Leave room for the tinted hover surface and the unfilled track.
    return x>5.9f*y || y>5.9f*x;
}
static void updateColors() {
    HIGHCONTRASTW hc={};
    hc.cbSize=sizeof(hc);
    highContrast=SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(hc),&hc,0) &&
                 (hc.dwFlags&HCF_HIGHCONTRASTON);
    if (highContrast) {
        COLORREF bg=GetSysColor(COLOR_WINDOW),fg=GetSysColor(COLOR_WINDOWTEXT);
        COLORREF accent=GetSysColor(COLOR_HIGHLIGHT),gray=GetSysColor(COLOR_GRAYTEXT);
        colors={bg,fg,accent,gray,gray,fg,bg,fg,gray,accent,accent,GetSysColor(COLOR_HIGHLIGHTTEXT),bg};
        return;
    }
    SystemTheme theme=windowsTheme();
    bool dark=prefs.theme==FollowWindows?theme.dark:prefs.theme==ForceDark;
    COLORREF base=dark?RGB(28,28,28):RGB(250,250,250);
    COLORREF bg=mixColor(base,theme.accent,dark?5:3);
    COLORREF fg=dark?RGB(248,248,248):RGB(24,24,24);
    COLORREF glyph=dark?RGB(8,8,8):RGB(255,255,255);
    COLORREF accent=theme.accent;
    // Prefer a real Windows swatch. Custom colours can require more contrast.
    for (int i=0;i<3;i++) {
        COLORREF shade=dark?theme.lighter[i]:theme.darker[i];
        if (legible(accent,bg)) break;
        if (shade && (dark?luminance(shade)>luminance(accent):luminance(shade)<luminance(accent)))
            accent=shade;
    }
    for (int p=10;p<=100 && !legible(accent,bg);p+=10) accent=mixColor(theme.accent,fg,p);
    COLORREF hover=mixColor(bg,accent,12);
    colors={bg,fg,accent,mixColor(bg,fg,35),mixColor(bg,fg,34),mixColor(bg,fg,72),
            hover,mixColor(bg,fg,23),mixColor(bg,fg,14),mixColor(accent,fg,28),
            mixColor(accent,fg,14),glyph,mixColor(bg,accent,21)};
}
