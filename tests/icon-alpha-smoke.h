// Real Shell/WIC/native-HICON/GPU comparisons, using private temporary fixtures.
namespace IconAlphaFixture {
void Save(IWICImagingFactory* wic,const IconPixels& pixels,const std::filesystem::path& path) {
    ComPtr<IWICBitmap> source; ComPtr<IWICFormatConverter> converted;
    ComPtr<IWICStream> stream; ComPtr<IWICBitmapEncoder> encoder; ComPtr<IWICBitmapFrameEncode> frame;
    Check(SUCCEEDED(wic->CreateBitmapFromMemory(pixels.width,pixels.height,GUID_WICPixelFormat32bppPBGRA,
        pixels.stride,UINT(pixels.data.size()),const_cast<BYTE*>(pixels.data.data()),&source)) &&
        SUCCEEDED(wic->CreateFormatConverter(&converted)) && SUCCEEDED(converted->Initialize(source.Get(),
        GUID_WICPixelFormat32bppBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom)) &&
        SUCCEEDED(wic->CreateStream(&stream)) && SUCCEEDED(stream->InitializeFromFilename(path.c_str(),GENERIC_WRITE)) &&
        SUCCEEDED(wic->CreateEncoder(GUID_ContainerFormatPng,nullptr,&encoder)) &&
        SUCCEEDED(encoder->Initialize(stream.Get(),WICBitmapEncoderNoCache)) &&
        SUCCEEDED(encoder->CreateNewFrame(&frame,nullptr)) && SUCCEEDED(frame->Initialize(nullptr)),"icon alpha PNG encoder");
    auto format=GUID_WICPixelFormat32bppBGRA;
    Check(SUCCEEDED(frame->SetSize(pixels.width,pixels.height)) && SUCCEEDED(frame->SetPixelFormat(&format)) &&
        SUCCEEDED(frame->WriteSource(converted.Get(),nullptr)) && SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit()),
        "icon alpha PNG write");
}
void Valid(const IconPixels& pixels) {
    Check(pixels.Ready(),"missing icon alpha pixels");
    for(UINT y=0;y<pixels.height;++y) for(UINT x=0;x<pixels.width;++x) {
        const auto* p=pixels.data.data()+y*pixels.stride+x*4;
        Check(p[0]<=p[3] && p[1]<=p[3] && p[2]<=p[3],"Shell image was mislabeled premultiplied: RGB exceeds alpha");
    }
}
IconPixels Read(ViewState& state,ID2D1Bitmap1* surface) {
    const auto size=surface->GetPixelSize(); ComPtr<ID2D1Bitmap1> cpu;
    const auto props=D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_CPU_READ|D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
        surface->GetPixelFormat());
    Check(SUCCEEDED(state.target->CreateBitmap(size,nullptr,0,&props,&cpu)) &&
        SUCCEEDED(cpu->CopyFromBitmap(nullptr,surface,nullptr)),"icon alpha GPU readback");
    D2D1_MAPPED_RECT map{}; Check(SUCCEEDED(cpu->Map(D2D1_MAP_OPTIONS_READ,&map)),"icon alpha GPU map");
    IconPixels pixels; pixels.width=size.width; pixels.height=size.height; pixels.stride=size.width*4;
    pixels.data.resize(size_t(pixels.stride)*pixels.height);
    for(UINT y=0;y<pixels.height;++y) memcpy(pixels.data.data()+y*pixels.stride,map.bits+y*map.pitch,pixels.stride);
    cpu->Unmap(); return pixels;
}
}

static void TestIconAlphaQuality(const std::wstring& fixture) {
    using namespace IconAlphaFixture;
    ComPtr<IWICImagingFactory> wic;
    Check(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&wic))),"icon alpha WIC");
    const auto empty=std::filesystem::path(fixture)/L"icon-alpha-empty";
    Check(std::filesystem::create_directory(empty),"icon alpha private folder");
    ViewState state;
    IconJob job; job.path=empty.wstring(); job.pixelSize=256; job.token=state.background->iconGeneration.load();
    HRESULT status=E_FAIL;
    const auto actual=LoadShellItemIcon(wic.Get(),job,state.background->iconProviders[0],&status);
    Check(SUCCEEDED(status),"real Shell image-factory icon"); Valid(actual);

    // A separate native HICON path provides a trusted alpha reference for the
    // same empty-folder artwork, without assuming a particular Windows theme.
    SHFILEINFOW info{};
    Check(SHGetFileInfoW(empty.c_str(),0,&info,sizeof(info),SHGFI_SYSICONINDEX)!=0,"native folder index");
    ComPtr<IImageList> list; HICON rawIcon=nullptr;
    Check(SUCCEEDED(SHGetImageList(SHIL_JUMBO,IID_PPV_ARGS(&list))) &&
        SUCCEEDED(list->GetIcon(info.iIcon,ILD_TRANSPARENT,&rawIcon)),"native folder HICON");
    const auto nativeIcon=DecodeShellIcon(wic.Get(),rawIcon); DestroyIcon(rawIcon); Valid(nativeIcon);
    // Factory/list artwork can differ after other Shell requests. Validate
    // conversion against independent GDI bytes of the factory's own HBITMAP,
    // rather than assuming two providers selected identical artwork.
    ComPtr<IShellItemImageFactory> referenceFactory; HBITMAP referenceBitmap=nullptr;
    Check(SUCCEEDED(SHCreateItemFromParsingName(empty.c_str(),nullptr,IID_PPV_ARGS(&referenceFactory))) &&
        SUCCEEDED(referenceFactory->GetImage({256,256},SIIGBF(SIIGBF_ICONONLY|SIIGBF_BIGGERSIZEOK),&referenceBitmap)),
        "native bitmap alpha reference");
    BITMAP dimensions{};
    Check(GetObjectW(referenceBitmap,sizeof(dimensions),&dimensions)==sizeof(dimensions),"native bitmap dimensions");
    IconPixels native; native.width=UINT(dimensions.bmWidth); native.height=UINT(abs(dimensions.bmHeight));native.stride=native.width*4;
    native.data.resize(size_t(native.stride)*native.height);
    BITMAPINFO bitmapInfo{};bitmapInfo.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    bitmapInfo.bmiHeader.biWidth=LONG(native.width);bitmapInfo.bmiHeader.biHeight=-LONG(native.height);
    bitmapInfo.bmiHeader.biPlanes=1;bitmapInfo.bmiHeader.biBitCount=32;
    HDC dc=CreateCompatibleDC(nullptr);
    const auto lines=GetDIBits(dc,referenceBitmap,0,native.height,native.data.data(),&bitmapInfo,DIB_RGB_COLORS);
    DeleteDC(dc);DeleteObject(referenceBitmap);Check(lines==int(native.height),"native bitmap bytes");
    auto* bytes=native.data.data();
    for(size_t i=0;i<native.data.size();i+=4) for(int c=0;c<3;++c)
        bytes[i+c]=BYTE((UINT(bytes[i+c])*bytes[i+3]+127)/255);
    Valid(native);
    Check(actual.width==native.width && actual.height==native.height,"native folder comparison dimensions");
    size_t partial=0;
    for(UINT y=0;y<actual.height;++y) for(UINT x=0;x<actual.width;++x) {
        const auto* a=actual.data.data()+y*actual.stride+x*4;
        const auto* b=native.data.data()+y*native.stride+x*4;
        partial+=b[3]>0 && b[3]<255;
        for(int channel=0;channel<4;++channel)
            Check(abs(int(a[channel])-int(b[channel]))<=1,"factory icon edges differ from native HICON pixels");
    }
    Check(partial>100,"native icon alpha comparison did not exercise antialiased edges/shadows");

    // Transparent PNG thumbnails take the same factory import path. Compare
    // against the WIC decoder so no already-premultiplied byte is darkened twice.
    IconPixels image; image.width=image.height=64; image.stride=256; image.data.resize(64*256);
    for(UINT y=0;y<64;++y) for(UINT x=0;x<64;++x) {
        auto* p=image.data.data()+y*image.stride+x*4;
        const BYTE alpha=BYTE((x*255)/63); p[3]=alpha;
        p[0]=BYTE(alpha*20/255); p[1]=BYTE(alpha*80/255); p[2]=alpha;
    }
    const auto png=std::filesystem::path(fixture)/L"icon-alpha.png"; Save(wic.Get(),image,png);
    ComPtr<IWICBitmapDecoder> decoder; ComPtr<IWICBitmapFrameDecode> frame;
    Check(SUCCEEDED(wic->CreateDecoderFromFilename(png.c_str(),nullptr,GENERIC_READ,WICDecodeMetadataCacheOnLoad,&decoder)) &&
        SUCCEEDED(decoder->GetFrame(0,&frame)),"transparent PNG reference");
    const auto expected=DecodeIconPixels(wic.Get(),frame.Get());
    job.path=png.wstring(); job.extension=L".png"; job.pixelSize=64; job.allowThumbnail=true;
    const auto thumbnail=LoadShellItemIcon(wic.Get(),job,state.background->iconProviders[0],&status); Valid(thumbnail);
    Check(thumbnail.thumbnailWidth==64 && thumbnail.thumbnailHeight==64,"transparent PNG thumbnail dimensions");
    for(UINT y=8;y<56;++y) for(UINT x=8;x<56;++x) {
        const auto* a=thumbnail.data.data()+y*thumbnail.stride+x*4;
        const auto* b=expected.data.data()+y*expected.stride+x*4;
        for(int channel=0;channel<4;++channel)
            Check(abs(int(a[channel])-int(b[channel]))<=1,"transparent thumbnail fringed or was premultiplied twice");
    }

    const auto factoryBefore=g_writeFactory;
    if(!g_writeFactory) Check(SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
        reinterpret_cast<IUnknown**>(g_writeFactory.GetAddressOf()))),"icon alpha fonts");
    state.hwnd=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,L"STATIC",L"private icon alpha GPU",
        WS_POPUP,-32000,-32000,768,300,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    state.frameHwnd=state.nativeHwnd=state.activeTabHost=state.hwnd;
    state.visible=state.inScope=state.detailsViewActive=true;
    Check(state.hwnd && EnsureTarget(state),"icon alpha target");
    auto props=D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED));
    ComPtr<ID2D1Bitmap1> surface;
    Check(SUCCEEDED(state.target->CreateBitmap(D2D1::SizeU(768,300),nullptr,0,&props,&surface)),"icon alpha surface");
    state.target->SetTarget(surface.Get()); state.paintWidth=768;
    IconRecord loaded,reference; loaded.pixels=actual; reference.pixels=native;
    Check(UploadIconBitmap(state,loaded) && UploadIconBitmap(state,reference),"icon alpha upload");
    const auto draw=[&](IconRecord& icon,float size,bool rtl,float opacity,unsigned background) {
        state.iconPx=size; state.rtlLayout=rtl;
        state.target->BeginDraw(); state.target->Clear(Packed(background));
        Check(DrawCachedIcon(state,icon,20,20,opacity),"icon alpha shared draw");
        Check(SUCCEEDED(state.target->EndDraw()),"icon alpha draw completion");
        return Read(state,surface.Get());
    };
    for(float size:{24.f,48.f,96.f,160.f,192.f,256.f}) for(bool rtl:{false,true})
        for(float opacity:{1.f,.5f}) for(unsigned background:{0x181818u,0xFFFFFFu}) {
            const auto a=draw(loaded,size,rtl,opacity,background);
            const auto b=draw(reference,size,rtl,opacity,background);
            for(size_t i=0;i<a.data.size();++i)
                Check(abs(int(a.data[i])-int(b.data[i]))<=1,"GPU icon edges differ from native source on dark/light/Cut/DPI sizes");
        }
    // Optional review artifact: actual old interpretation, corrected loader,
    // and independent native bitmap, with the same geometry and GPU filter.
    wchar_t preview[MAX_PATH]{};
    if(GetEnvironmentVariableW(L"GPU_OVERLAY_ICON_ALPHA_PREVIEW",preview,ARRAYSIZE(preview))) {
        ComPtr<IShellItemImageFactory> item; HBITMAP raw=nullptr; ComPtr<IWICBitmap> wrong;
        Check(SUCCEEDED(SHCreateItemFromParsingName(empty.c_str(),nullptr,IID_PPV_ARGS(&item))) &&
            SUCCEEDED(item->GetImage({256,256},SIIGBF(SIIGBF_ICONONLY|SIIGBF_BIGGERSIZEOK),&raw)),"old alpha preview source");
        const auto imported=wic->CreateBitmapFromHBITMAP(raw,nullptr,WICBitmapUsePremultipliedAlpha,&wrong); DeleteObject(raw);
        Check(SUCCEEDED(imported),"old alpha preview import");
        IconRecord old; old.pixels=DecodeIconPixels(wic.Get(),wrong.Get()); Check(UploadIconBitmap(state,old),"old alpha preview upload");
        state.iconPx=192; state.rtlLayout=false;
        ComPtr<IDWriteTextFormat> label;
        Check(SUCCEEDED(g_writeFactory->CreateTextFormat(L"Segoe UI",nullptr,DWRITE_FONT_WEIGHT_NORMAL,
            DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,20,L"en-US",&label)),"alpha preview labels");
        state.target->BeginDraw(); state.target->Clear(Packed(0x181818)); state.brush->SetColor(Packed(0xFFFFFF));
        const wchar_t* labels[]={L"Before",L"Corrected",L"Native bitmap reference"};
        IconRecord* records[]={&old,&loaded,&reference};
        for(int column=0;column<3;++column) {
            const auto box=D2D1::RectF(float(column*256+12),8,float((column+1)*256),40);
            state.target->DrawTextW(labels[column],UINT32(wcslen(labels[column])),label.Get(),box,state.brush.Get());
            DrawCachedIcon(state,*records[column],column*256.f+20,48);
        }
        Check(SUCCEEDED(state.target->EndDraw()),"alpha preview render"); Save(wic.Get(),Read(state,surface.Get()),preview);
    }
    DropTarget(state); DestroyWindow(state.hwnd); g_writeFactory=factoryBefore;
    frame.Reset(); decoder.Reset(); list.Reset();
    Check(DeleteFileW(png.c_str()) && RemoveDirectoryW(empty.c_str()),"private icon alpha fixture cleanup");
    std::cout<<"PASS: real Shell straight-alpha icons match independent native bitmap texels; HICON alpha valid; transparent PNG alpha applied once; GPU dark/light, LTR/RTL, Cut and 24..256px edges\n";
}

// A folder preview that arrives black-plated (the Shell thumbnail cache's
// copy, seen on C:\Users from 144 px and C:\Windows\appcompat from 96 px) is
// restored to the folder's own art, exactly. The art is the Shell's own for
// a private folder; the plated copy is that art flattened onto black, as the
// cache returns it. A square picture framed in another colour (a folder's
// own picture) stays, and neither it nor transparent art asks for other art.
static void TestOpaqueFolderPreviewReplaced(const std::wstring& fixture) {
    ComPtr<IWICImagingFactory> wic;
    Check(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&wic))),"WIC");
    const auto folder=std::filesystem::path(fixture)/L"opaque-folder-preview";
    Check(std::filesystem::create_directories(folder),"PRECONDITION: private folder");
    ComPtr<IImageList> list; int side=0,tall=0;
    Check(SUCCEEDED(SHGetImageList(SHIL_JUMBO,IID_PPV_ARGS(&list))) && SUCCEEDED(list->GetIconSize(&side,&tall)) && side>0,
        "PRECONDITION: the Shell's jumbo icon size");
    ViewState state;
    IconJob job; job.path=folder.wstring(); job.folderPreview=true; job.pixelSize=UINT(side);
    job.token=state.background->iconGeneration.load();
    HRESULT status=E_FAIL;
    const auto art=LoadShellItemIcon(wic.Get(),job,state.background->iconProviders[0],&status);
    Check(SUCCEEDED(status) && art.Ready() && art.data[3]==0,"PRECONDITION: the folder's own art is not transparent at its corner");
    auto plated=art; // Flattened onto black: premultiplied color kept, every pixel opaque.
    for(size_t i=3;i<plated.data.size();i+=4) plated.data[i]=255;
    int fetched=0;
    const auto iconArt=[&] { ++fetched; return art; };
    auto out=ReplaceOpaqueFolderPreview(IconPixels(plated),UINT(side),iconArt,job.path);
    Check(fetched==1 && out.width==art.width && out.height==art.height &&
          std::equal(art.data.begin(),art.data.end(),out.data.begin()),"a black-plated folder preview was not restored to its art");
    auto picture=plated; // A square picture framed in white.
    for(size_t i=0;i<picture.data.size();i+=4) if(art.data[i+3]==0) picture.data[i]=picture.data[i+1]=picture.data[i+2]=255;
    fetched=0;
    out=ReplaceOpaqueFolderPreview(IconPixels(picture),UINT(side),iconArt,job.path);
    Check(fetched==0 && out.data[3]==255,"a folder's own square picture lost its image");
    out=ReplaceOpaqueFolderPreview(IconPixels(art),UINT(side),iconArt,job.path);
    Check(fetched==0 && out.data[3]==0,"transparent art asked for other art");
    std::cout<<"PASS: a black-plated folder preview is restored to the folder's transparent art\n";
}

// Above its cached size the Shell can serve a folder preview as its 256 px
// art centred on a larger transparent canvas (measured: 224 px of art on a
// 768 px canvas for 288-768 px requests). The padded copy here is the Shell's
// own art for a private folder, placed as the Shell places it. It is replaced
// by the folder's icon-only art at the request; art filling its canvas, and
// a smaller unpadded bitmap, stay and fetch nothing.
static void TestPaddedFolderPreviewReplaced(const std::wstring& fixture) {
    ComPtr<IWICImagingFactory> wic;
    Check(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&wic))),"WIC");
    const auto folder=std::filesystem::path(fixture)/L"padded-folder-preview";
    Check(std::filesystem::create_directories(folder),"PRECONDITION: private folder");
    ViewState state;
    const auto load=[&](UINT side,bool preview) {
        IconJob job; job.path=folder.wstring(); job.folderPreview=preview; job.pixelSize=side;
        job.token=state.background->iconGeneration.load();
        HRESULT status=E_FAIL;
        auto pixels=LoadShellItemIcon(wic.Get(),job,state.background->iconProviders[0],&status);
        Check(SUCCEEDED(status) && pixels.Ready(),"PRECONDITION: the Shell's art for a private folder");
        return pixels;
    };
    constexpr UINT cached=256,requested=768;
    const auto art=load(cached,true);
    const auto large=load(requested,false); // Icon-only art at the request.
    Check(art.width==cached && large.width==requested,"PRECONDITION: art at the requested sizes");
    IconPixels padded; padded.width=padded.height=requested; padded.stride=requested*4;
    padded.data.assign(size_t(padded.stride)*requested,0);
    const UINT offset=(requested-cached)/2;
    for(UINT y=0;y<cached;++y)
        std::copy_n(art.data.begin()+ptrdiff_t(size_t(y)*art.stride),size_t(cached)*4,
            padded.data.begin()+ptrdiff_t(size_t(y+offset)*padded.stride+size_t(offset)*4));
    int fetched=0;
    const auto iconArt=[&] { ++fetched; return large; };
    auto out=ReplacePaddedFolderPreview(IconPixels(padded),requested,requested,iconArt,folder.wstring());
    Check(fetched==1 && out.width==large.width && out.height==large.height &&
          std::equal(large.data.begin(),large.data.end(),out.data.begin()),"a padded folder preview kept its small art");
    fetched=0;
    out=ReplacePaddedFolderPreview(IconPixels(large),requested,requested,iconArt,folder.wstring());
    Check(fetched==0 && out.width==requested,"art filling its canvas asked for other art");
    out=ReplacePaddedFolderPreview(IconPixels(art),cached,requested,iconArt,folder.wstring());
    Check(fetched==0 && out.width==cached,"an unpadded smaller preview asked for other art");
    std::cout<<"PASS: a folder preview padded on a larger canvas is replaced by the folder's icon art\n";
}
