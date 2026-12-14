#pragma once
// Included in namespace media. The worker owns all WinRT and WIC objects.
// Only a scaled pixel buffer crosses to the UI thread.
constexpr UINT CoverReady=WM_APP+6;
struct Cover {
    DWORD* pixels;
    int width,height;
    SIZE source;
    static SIZE scaled(SIZE original,int side) {
        int extent=original.cx>original.cy?original.cx:original.cy;
        if (!extent || side<=0) return {};
        return {MulDiv(original.cx,side,extent),MulDiv(original.cy,side,extent)};
    }
    void clear() {
        if (pixels) HeapFree(GetProcessHeap(),0,pixels);
        *this={};
    }
};
static Cover pendingCover;
// An empty result ("no artwork") is distinct from an already consumed message.
static bool coverWaiting;
static LONG artTicket;
static int artSide;
static void requestArt(int side) {
    AcquireSRWLockExclusive(&lock);
    ++artTicket;
    artSide=side;
    pendingCover.clear();
    coverWaiting=false;
    ReleaseSRWLockExclusive(&lock);
    if (side) {
        InterlockedOr(&changes,Artwork);
        SetEvent(wake);
    }
}
static void decodeCover(Session* s,int side,Cover& out) {
    constexpr GUID streamId={0xc,0,0,{0xc0,0,0,0,0,0,0,0x46}};
    constexpr GUID cls={0xcacaf262,0x9370,0x4615,{0xa1,0x3b,0x9f,0x55,0x39,0xda,0x4c,0x0a}};
    constexpr GUID iid={0xec5ec8a9,0xc395,0x4314,{0x9c,0x77,0x54,0xd7,0xa9,0x35,0xff,0x70}};
    constexpr GUID format={0x6fddc324,0x4e03,0x4bfe,{0xb1,0x85,0x3d,0x77,0x76,0x8d,0xc9,0x0e}};
    Ref<Operation<Properties*>> metadata;
    Ref<Properties> props;
    Ref<ImageRef> ref;
    Ref<Operation<IInspectable*>> open;
    Ref<IInspectable> random;
    Ref<IStream> stream;
    Ref<IWICImagingFactory> factory;
    Ref<IWICBitmapDecoder> decoder;
    Ref<IWICBitmapFrameDecode> frame;
    Ref<IWICBitmapScaler> scaler;
    Ref<IWICFormatConverter> convert;
    UINT w=0,h=0;
    if (FAILED(s->Metadata(metadata.out())) || !finish(metadata.p,props.out()) || !props ||
        FAILED(props->Thumbnail(ref.out())) || !ref || FAILED(ref->Open(open.out())) ||
        !finish(open.p,random.out()) || !random ||
        FAILED(CreateStreamOverRandomAccessStream(random.p,streamId,(void**)stream.out())) ||
        FAILED(CoCreateInstance(cls,nullptr,CLSCTX_INPROC_SERVER,iid,(void**)factory.out())) ||
        FAILED(factory->CreateDecoderFromStream(stream.p,nullptr,WICDecodeMetadataCacheOnDemand,decoder.out())) ||
        FAILED(decoder->GetFrame(0,frame.out())) || FAILED(frame->GetSize(&w,&h)) ||
        !w || !h || w>16384 || h>16384 || w*h>32000000) return;
    SIZE source={LONG(w),LONG(h)};
    SIZE target=Cover::scaled(source,side);
    int width=target.cx,height=target.cy;
    if (!width || !height || FAILED(factory->CreateBitmapScaler(scaler.out())) ||
        FAILED(scaler->Initialize(frame.p,width,height,WICBitmapInterpolationModeFant)) ||
        FAILED(factory->CreateFormatConverter(convert.out())) ||
        FAILED(convert->Initialize(scaler.p,format,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom))) return;
    UINT bytes=width*height*4;
    DWORD* pixels=(DWORD*)HeapAlloc(GetProcessHeap(),0,bytes);
    if (!pixels) return;
    if (FAILED(convert->CopyPixels(nullptr,width*4,bytes,(BYTE*)pixels))) HeapFree(GetProcessHeap(),0,pixels);
    else out={pixels,width,height,source};
}
