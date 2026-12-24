// Shared WIC thumbnail decoder for browser cards.
    if(data.size()<16||data.size()>maxImage)return {};
    GUID format{};
    if(data.starts_with("\xff\xd8\xff"))format=GUID_ContainerFormatJpeg;
    else if(data.starts_with("\x89PNG\r\n\x1a\n"))format=GUID_ContainerFormatPng;
    else if(data.starts_with("RIFF")&&data.compare(8,4,"WEBP")==0)format=GUID_ContainerFormatWebp;
    else return {};
    ComPtr<IWICImagingFactory> f;
    ComPtr<IWICStream> s;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICBitmapScaler> scaler;
    ComPtr<IWICFormatConverter> cv;
    UINT w=0,h=0;
    if(FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&f)))||
       FAILED(f->CreateStream(&s)) || FAILED(s->InitializeFromMemory((BYTE*)data.data(),DWORD(data.size())))||
       FAILED(f->CreateDecoder(format,nullptr,&decoder)) || FAILED(decoder->Initialize(s.Get(),WICDecodeMetadataCacheOnDemand))||
       FAILED(decoder->GetFrame(0,&frame))||FAILED(frame->GetSize(&w,&h))||
       !w||!h||w>4096||h>4096||uint64_t(w)*h>12000000)return {};
    auto im=std::make_shared<Photo>();
    unsigned scale=std::max({w,h,320u});
    im->w=std::max(1u,w*320/scale); im->h=std::max(1u,h*320/scale);
    im->pixels.resize(im->w*im->h);
    if(FAILED(f->CreateBitmapScaler(&scaler))||
       FAILED(scaler->Initialize(frame.Get(),im->w,im->h,WICBitmapInterpolationModeLinear))||
       FAILED(f->CreateFormatConverter(&cv))||
       FAILED(cv->Initialize(scaler.Get(),GUID_WICPixelFormat32bppPBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom))||
       FAILED(cv->CopyPixels(nullptr,4*im->w,UINT(im->pixels.size()*4),(BYTE*)im->pixels.data())))return {};
    return im;
