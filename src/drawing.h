#pragma once
// Render each icon in small tiles into the shared window surface.
static DWORD pixels[512]; // UI thread only, shared by every shape
template<typename Sample>
static void raster(HDC dc,int left,int top,int right,int bottom,Sample sample,int units=panelWidth,int widthPx=0) {
    BITMAPINFO info={};
    auto& head=info.bmiHeader;
    head.biSize=sizeof(head); head.biPlanes=1; head.biBitCount=32;
    if (!widthPx) widthPx=scaleWidth;
    const float step=float(units)/widthPx;
    left=MulDiv(left,widthPx,units);
    right=MulDiv(right,widthPx,units);
    top=MulDiv(top,widthPx,units);
    bottom=MulDiv(bottom,widthPx,units);
    RECT clip;
    if (GetClipBox(dc,&clip)==NULLREGION) return;
    if (left<clip.left) left=clip.left;
    if (top<clip.top) top=clip.top;
    if (right>clip.right) right=clip.right;
    if (bottom>clip.bottom) bottom=clip.bottom;
    for (int l=left;l<right;l+=256) {
        int width=right-l;
        if (width>256) width=256;
        int rows=512/width;
        for (int t=top;t<bottom;t+=rows) {
            int height=bottom-t;
            if (height>rows) height=rows;
            DWORD* out=pixels;
            for (int y=0;y<height;++y) for (int x=0;x<width;++x) {
                unsigned red=8,green=8,blue=8;
                for (int i=0;i<4;i++) for (int j=0;j<4;j++) {
                    COLORREF c=sample((l+x+.125f+i*.25f)*step,(t+y+.125f+j*.25f)*step);
                    red+=GetRValue(c); green+=GetGValue(c); blue+=GetBValue(c);
                }
                *out++=((red>>4)<<16)|((green>>4)<<8)|(blue>>4);
            }
            head.biWidth=width; head.biHeight=-height;
            SetDIBitsToDevice(dc,l,t,width,height,0,0,0,height,pixels,&info,DIB_RGB_COLORS);
        }
    }
}
static float sq(float x) {return x*x;}
static float absf(float x) {return x<0?-x:x;}
static float plus(float x) {return x>0?x:0;}
static bool pill(float x,float y,float halfWidth,float halfHeight,float radius) {
    return sq(plus(absf(x)-halfWidth+radius))+sq(plus(absf(y)-halfHeight+radius))<=sq(radius);
}
// Rounded triangle with its flat side at zero, pointing toward positive x.
static bool arrow(float x,float y) {
    y=absf(y);
    if (x>=0 && y<=10.5f-x*(10.5f/16.f)) return true;
    if (x<0 && y<=10.5f) return x>=-2;
    float t=(x*16.f-(y-10.5f)*10.5f)/(256.f+110.25f);
    t=t<0?0:t>1?1:t;
    return sq(x-16*t)+sq(y-10.5f*(1-t))<=4;
}
[[maybe_unused]] static void outline(HDC dc,RECT r,int d,COLORREF color,int thickness) {
    HPEN pen=CreatePen(PS_SOLID,thickness,color);
    HPEN old=(HPEN)SelectObject(dc,pen);
    HBRUSH oldBrush=(HBRUSH)SelectObject(dc,GetStockObject(NULL_BRUSH));
    RoundRect(dc,r.left,r.top,r.right,r.bottom,d,d);
    SelectObject(dc,oldBrush);
    SelectObject(dc,old);
    DeleteObject(pen);
}
static void drawPlayback(HDC dc) {
    COLORREF center=iconColor(PlayPause);
    raster(dc,centerX-30,65,centerX+30,125,[=](float x,float y)->COLORREF {
        x-=centerX; y-=95;
        int radius=pressed==PlayPause?26:28;
        if (sq(x)+sq(y)>sq(radius)) return colors.paper;
        bool glyph=model.status==4 ? pill(absf(x)-6,y,3,11,2) : arrow(x+5.5f,y);
        return glyph?colors.glyph:center;
    });
    for (int i=0;i<=1;i++) {
        Action id=i?Next:Previous;
        COLORREF c=iconColor(id);
        bool down=pressed==id, over=enabled(id) && hover==id;
        int cx=i?nextX:prevX;
        raster(dc,cx-23,72,cx+23,118,[=](float x,float y)->COLORREF {
            x-=cx; y-=95;
            if (i) x=-x;
            float k=down?1.27f:1.13f;
            if (pill(x*k+10,y*k,2.4f,13,2.4f) || arrow(10.5f-x*k,y*k)) return c;
            if ((over || down) && sq(x)+sq(y)<sq(21)) return down?colors.rim:colors.hover;
            return colors.paper;
        });
    }
}
static COLORREF trackSample(float x,float y,float p,float radius,bool canSeek,
                            bool available,bool down) {
    COLORREF color=down?colors.activated:colors.accent;
    if (canSeek) {
        float d=sq(x-p)+sq(y);
        if (d<sq(3.f)) return colors.glyph;
        if (d<sq(radius)) return color;
        if (d<sq(radius+1.5f)) return colors.paper;
    }
    if (!pill(x-centerX,y,trackLength*.5f,3,3)) return colors.paper;
    if (!available) return colors.passive;
    return x<p?color:colors.line;
}
static void drawTimeline(HDC dc,int p) {
    bool canSeek=model.can(Seek);
    bool available=model.last>model.first;
    int radius=dragging?10:hover==Seek?9:8;
    raster(dc,5,32,panelWidth-5,56,[=](float x,float y) {
        return trackSample(x,y-44,p,float(radius),canSeek,available,dragging || pending==Seek);
    });
}
#if STAGE >= 3
static void drawHeaderIcons(HDC dc,bool pinned,bool overPin,bool overMore,int down) {
    raster(dc,13,4,41,32,[=](float x,float y)->COLORREF {
        x=absf(x-27); y-=18;
        float slope=1-2*reveal;
        float t=(x-5-(y+2.25f*slope)*.9f*slope)/(1+.81f*sq(slope));
        t=t>0?0:t<-5?-5:t;
        if (sq(x-5-t)+sq(y+(2.25f+.9f*t)*slope)<1.45f) return expanded?colors.accent:colors.ink;
        if ((hover==Art || down==Art) && sq(x)+sq(y)<sq(12.5f)) return down==Art?colors.rim:colors.hover;
        return colors.paper;
    });
    raster(dc,pinX-14,4,pinX+14,32,[=](float x,float y)->COLORREF {
        x-=pinX; y-=18;
        float u=pinned?absf(x):absf(.8f*x+.6f*y),v=pinned?y:.8f*y-.6f*x;
        float outer=v<-2?3.8f:v<1?3.8f+(v+2)*.89f:6.47f;
        bool shape=(u<4.8f && v>=-7.9f && v<-6.2f) ||
                   (u<outer && v>=-6.2f && v<2.8f &&
                      (pinned || v>1.1f || u>outer-1.8f)) ||
                   (u<.9f && v>=2.8f && v<8.4f);
        if (shape) return pinned?colors.accent:colors.ink;
        if ((overPin || pinned || down==Pin) && sq(x)+sq(y)<sq(12.5f))
            return down==Pin ? colors.rim : (pinned && overPin?colors.pinHover:colors.hover);
        return colors.paper;
    });
    raster(dc,moreX-14,4,moreX+14,32,[=](float x,float y)->COLORREF {
        x=absf(x-moreX); y-=18;
        if (sq(x<3.5f?x:x-7)+sq(y)<3.8f) return colors.ink;
        if ((overMore || down==More) && sq(x)+sq(y)<sq(12.5f)) return down==More?colors.rim:colors.hover;
        return colors.paper;
    });
}
#endif
