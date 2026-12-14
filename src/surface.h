#pragma once

// Top-down BGRA for UpdateLayeredWindow. One reusable backing surface per
// visible window. The progress timer updates only its dirty rectangle.
struct Surface {
    HDC dc;
    HBITMAP image, original;
    DWORD* bits;
    SIZE size;

    void release() {
        if (dc && original) SelectObject(dc,original);
        if (image) DeleteObject(image);
        if (dc) DeleteDC(dc);
        *this={};
    }
    bool allocate(int w,int h) {
        release();
        if (w<=0 || h<=0) return false;
        BITMAPINFO info={};
        auto& b=info.bmiHeader;
        b.biSize=sizeof(b); b.biWidth=w; b.biHeight=-h;
        b.biPlanes=1; b.biBitCount=32;
        dc=CreateCompatibleDC(nullptr);
        image=CreateDIBSection(dc,&info,DIB_RGB_COLORS,(void**)&bits,nullptr,0);
        if (dc && image) original=(HBITMAP)SelectObject(dc,image);
        if (!original) {release(); return false;}
        size={w,h};
        return true;
    }

    // Sample only pixels touched by the circular arc. Whole pixels are cheap.
    static unsigned coverage(int x,int y,int r) {
        if (x*x+y*y>=r*r) return 0;
        if ((x+1)*(x+1)+(y+1)*(y+1)<=r*r) return 64;
        unsigned n=0;
        for (int j=1;j<16;j+=2) for (int i=1;i<16;i+=2) {
            int dx=x*16+i,dy=y*16+j;
            n+=dx*dx+dy*dy<=r*r*256;
        }
        return n;
    }
    static DWORD blend(DWORD base,DWORD edge,unsigned inner,unsigned outer) {
        // Outer coverage includes the border. Store premultiplied components.
        unsigned stroke=outer-inner;
        DWORD rb=(((base&0xff00ff)*inner+(edge&0xff00ff)*stroke+0x200020)>>6)&0xff00ff;
        DWORD g=(((base&0x00ff00)*inner+(edge&0x00ff00)*stroke+0x002000)>>6)&0x00ff00;
        DWORD alpha=((base>>24)*inner+(edge>>24)*stroke+32)>>6;
        return (alpha<<24)|rb|g;
    }
    static DWORD tint(COLORREF color,unsigned alpha) {
        return (alpha<<24)|(((GetRValue(color)*alpha+127)/255)<<16)|
               (((GetGValue(color)*alpha+127)/255)<<8)|((GetBValue(color)*alpha+127)/255);
    }
    // ClearType assumes a solid backing. As the wallpaper shows through, blend
    // its RGB subpixel coverage toward a single coverage value, keeping the
    // same glyph metrics and stroke weight instead of switching fonts.
    void softenSubpixels(RECT a,unsigned alpha,DWORD paper) {
        int bottom=extra+px(32);
        if (a.top<extra) a.top=extra;
        if (alpha>=180 || a.top>=bottom) return;
        if (bottom>a.bottom) bottom=a.bottom;
        int inset=px(titleZone().left);
        int left=a.left>inset?a.left:inset;
        int right=a.right<size.cx-inset?a.right:size.cx-inset;
        DWORD ink=tint(titleColor(),255)&0xffffff;
        auto intensity=[](DWORD rgb) {
            return int(((rgb>>16)&255)+2*((rgb>>8)&255)+(rgb&255));
        };
        int base=intensity(paper),range=intensity(ink)-base;
        if (!range) return;
        unsigned strength=(180-alpha)*64/179;
        for (int y=a.top;y<bottom;y++) {
            DWORD* row=bits+y*size.cx;
            for (int x=left;x<right;x++) {
                DWORD rgb=row[x]&0xffffff;
                if (rgb==paper || rgb==ink) continue;
                int coverage=(intensity(rgb)-base)*64/range;
                if (coverage<0) coverage=0;
                if (coverage>64) coverage=64;
                DWORD gray=blend(ink,paper,coverage,64);
                row[x]=blend(gray,rgb,strength,64);
            }
        }
    }
    void applyBackground(RECT a,unsigned alpha) {
        DWORD background=tint(colors.paper,alpha);
        const DWORD key=(GetRValue(colors.paper)<<16)|(GetGValue(colors.paper)<<8)|GetBValue(colors.paper);
        softenSubpixels(a,alpha,key);
        for (int y=a.top;y<a.bottom;y++) {
            DWORD* row=bits+y*size.cx;
            for (int x=a.left;x<a.right;x++) {
                DWORD rgb=row[x]&0xffffff;
                row[x]=(alpha<255 && rgb==key)?background:(rgb|0xff000000);
            }
        }
        // Fade a contrasting keyline in over highly transparent backgrounds.
        // Weight it by the adjacent glyph's coverage to avoid jagged outlines.
        if (alpha>=180) return;
        // Use the largest channel difference so every system accent, including
        // saturated reds and blues, keeps its edges on transparent backgrounds.
        auto distance=[key](DWORD pixel)->unsigned {
            unsigned result=0;
            for (int shift=0;shift<24;shift+=8) {
                int diff=int((pixel>>shift)&255)-int((key>>shift)&255);
                unsigned d=diff<0?-diff:diff;
                if (d>result) result=d;
            }
            return result;
        };
        auto weight=[distance](DWORD pixel)->unsigned {
            if ((pixel>>24)!=255) return 0;
            return distance(pixel);
        };
        int stride=size.cx;
        for (int y=a.top;y<a.bottom;y++) {
            if (!y || y==size.cy-1) continue;
            DWORD* row=bits+y*stride;
            for (int x=a.left;x<a.right;x++) {
                if (!x || x==stride-1 || row[x]!=background) continue;
                unsigned v=weight(row[x-1])+weight(row[x+1])+
                           weight(row[x-stride])+weight(row[x+stride]);
                if (v>228) v=228;
                if (v) row[x]=tint(colors.paper,alpha+(180-alpha)*v/228);
            }
        }
        // Ease out the matte without a sudden change in stroke weight at 30%.
        for (int y=a.top;y<a.bottom;y++) {
            DWORD* row=bits+y*stride;
            for (int x=a.left;x<a.right;x++) {
                DWORD p=row[x];
                if ((p>>24)!=255) continue;
                unsigned level=distance(p);
                if (level>=72) continue;
                unsigned drop=(72-level)*75/72;
                drop=(drop*(180-alpha)+89)/179;
                row[x]=p-tint(colors.paper,drop);
            }
        }
    }
    void roundCorners(int radius,int border,unsigned opacity) {
        int w=size.cx,h=size.cy;
        if (radius>w/2) radius=w/2;
        if (radius>h/2) radius=h/2;
        if (radius<=0) return;
        if (border>radius) border=radius;
        DWORD edge=tint(colors.rim,opacity);
        for (int i=0;i<border;i++) {
            for (int x=radius;x<w-radius;x++) bits[w*i+x]=bits[w*(h-1-i)+x]=edge;
            for (int y=radius;y<h-radius;y++) bits[w*y+i]=bits[w*y+w-1-i]=edge;
        }
        for (int y=0;y<radius;y++) for (int x=0;x<radius;x++) {
            int dx=radius-1-x,dy=radius-1-y;
            unsigned inside=coverage(dx,dy,radius-border);
            if (inside==64) continue;
            unsigned alpha=border?coverage(dx,dy,radius):inside;
            int offsets[]={y*w+x,y*w+w-1-x,(h-1-y)*w+x,(h-y)*w-1-x};
            for (int index:offsets) bits[index]=blend(bits[index],edge,inside,alpha);
        }
    }

#if defined(FIXTURE) || defined(INTEGRATION)
    // Capture the same premultiplied pixels passed to Windows, with alpha intact.
    bool capture(HWND w) const {
        UpdateWindow(w);
        if (!bits || !(GetWindowLongPtrW(w,GWL_EXSTYLE)&WS_EX_LAYERED)) return false;
        HANDLE file=CreateFileW(L".build\\fixture.bgra",GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,0,nullptr);
        if (file==INVALID_HANDLE_VALUE) return false;
        DWORD bytes=size.cx*size.cy*4,n=0;
        bool ok=WriteFile(file,bits,bytes,&n,nullptr) && n==bytes;
        CloseHandle(file);
        return ok;
    }
#endif

    template<typename Paint>
    void render(HWND w,UINT msg,WPARAM wp,int radius,int border,Paint draw,int transparency=0,[[maybe_unused]] bool mainPanel=false) {
        PAINTSTRUCT ps={};
        bool printing=msg!=WM_PAINT;
        HDC target=printing?(HDC)wp:BeginPaint(w,&ps);
        RECT r; GetClientRect(w,&r);
        bool resize=!dc || r.right!=size.cx || r.bottom!=size.cy;
        if (!printing && !(GetWindowLongPtrW(w,GWL_EXSTYLE)&WS_EX_LAYERED)) {
            draw(target,ps.rcPaint);
        } else if (!resize || allocate(r.right,r.bottom)) {
            RECT a=ps.rcPaint;
            bool strip=!printing && !resize && a.top>=radius && a.bottom<=size.cy-radius &&
                       a.left>=border && a.right<=size.cx-border && !IsRectEmpty(&a);
            if (!strip) a=r;
            int saved=SaveDC(dc);
            IntersectClipRect(dc,a.left,a.top,a.right,a.bottom);
            draw(dc,a);
            RestoreDC(dc,saved);
            GdiFlush();
            // A completely zero alpha would make the drag area click-through.
            unsigned opacity=transparency==100?1:255-(255*transparency+50)/100;
            applyBackground(a,opacity);
#if STAGE >= 3
            // Composite after background transparency so even pure paper-colored
            // artwork stays opaque. Reveal by clipping, never stretching.
            if (mainPanel && cover.pixels && !strip && displayedCover.cx>0 &&
                displayedCover.cy>0 && displayedCover.cx<=size.cx) {
                int width=displayedCover.cx,height=displayedCover.cy;
                int left=(size.cx-width)/2, r=px(12);
                if (r>width/2) r=width/2;
                if (r>height/2) r=height/2;
                int visible=size.cy-compactHeight-px(40);
                if (visible>height) visible=height;
                // While zooming, keep showing the current frame until WIC finishes.
                bool exact=width==cover.width && height==cover.height;
                for (int y=0;y<visible;y++) {
                    DWORD* row=bits+(px(36)+y)*size.cx+left;
                    const DWORD* src=cover.pixels+(exact?y:y*cover.height/height)*cover.width;
                    int dy=r-1-(y<visible/2?y:visible-1-y);
                    for (int x=0;x<width;x++) {
                        int dx=r-1-(x<width/2?x:width-1-x);
                        DWORD pixel=src[exact?x:x*cover.width/width]|0xff000000;
                        row[x]=dx>=0 && dy>=0?blend(pixel,row[x],coverage(dx,dy,r),64):pixel;
                    }
                }
            }
#endif
            if (!strip) roundCorners(radius,border,opacity);
            BLENDFUNCTION alpha={AC_SRC_OVER,0,255,AC_SRC_ALPHA};
            POINT zero={};
            if (printing) {
                GdiAlphaBlend(target,0,0,size.cx,size.cy,dc,0,0,size.cx,size.cy,alpha);
            } else if (!UpdateLayeredWindow(w,nullptr,nullptr,&size,dc,&zero,0,&alpha,ULW_ALPHA)) {
                // Keep the controls usable if composition is unavailable.
                SetWindowLongPtrW(w,GWL_EXSTYLE,GetWindowLongPtrW(w,GWL_EXSTYLE)&~WS_EX_LAYERED);
                BitBlt(target,0,0,size.cx,size.cy,dc,0,0,SRCCOPY);
            }
        } else if (target && r.right>0 && r.bottom>0) {
            SetWindowLongPtrW(w,GWL_EXSTYLE,GetWindowLongPtrW(w,GWL_EXSTYLE)&~WS_EX_LAYERED);
            draw(target,r);
        }
        if (!printing) EndPaint(w,&ps);
    }
};
static Surface panelSurface;
