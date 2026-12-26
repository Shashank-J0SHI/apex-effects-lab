#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <wrl/client.h>
#include "DxScreenGrabber.h"

using Microsoft::WRL::ComPtr;

struct DxScreenGrabber::Private
{
    ComPtr<ID3D11Device>                device;
    ComPtr<ID3D11DeviceContext>         context;
    ComPtr<IDXGIOutputDuplication>      duplication;
    ComPtr<ID3D11Texture2D>             mips;       // the screen and its smaller copies
    ComPtr<ID3D11ShaderResourceView>    mips_view;
    ComPtr<ID3D11Texture2D>             readback;   // the one small copy the CPU reads
    D3D11_BOX                           box;
    UINT                                level;
    UINT                                width, height;
};

DxScreenGrabber::DxScreenGrabber()  {}
DxScreenGrabber::~DxScreenGrabber() {}

void DxScreenGrabber::Close()        { d.reset(); }
bool DxScreenGrabber::IsOpen() const { return d != nullptr; }

static ComPtr<IDXGIOutput1> FindOutput(HMONITOR monitor, ComPtr<IDXGIAdapter1>& adapter)
{
    ComPtr<IDXGIFactory1> factory;
    if(FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return nullptr;

    for(UINT a = 0; factory->EnumAdapters1(a, adapter.ReleaseAndGetAddressOf()) == S_OK; a++)
    {
        ComPtr<IDXGIOutput> output;
        for(UINT o = 0; adapter->EnumOutputs(o, output.ReleaseAndGetAddressOf()) == S_OK; o++)
        {
            DXGI_OUTPUT_DESC desc;
            ComPtr<IDXGIOutput1> output1;
            if(SUCCEEDED(output->GetDesc(&desc)) && desc.Monitor == monitor && SUCCEEDED(output.As(&output1))) return output1;
        }
    }
    return nullptr;
}

bool DxScreenGrabber::Open(void* monitor, QRect crop, QSize min_size)
{
    Close();
    auto p = std::make_unique<Private>();

    ComPtr<IDXGIAdapter1> adapter;
    ComPtr<IDXGIOutput1>  output = FindOutput((HMONITOR)monitor, adapter);
    if(!output) return false;

    if(FAILED(D3D11CreateDevice(adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                                nullptr, 0, D3D11_SDK_VERSION, &p->device, nullptr, &p->context)))  return false;
    if(FAILED(output->DuplicateOutput(p->device.Get(), &p->duplication)))                           return false;

    // Rotated screens arrive unrotated; leave those to the older method.
    DXGI_OUTDUPL_DESC desc;
    p->duplication->GetDesc(&desc);
    if(desc.ModeDesc.Format != DXGI_FORMAT_B8G8R8A8_UNORM)                                          return false;
    if(desc.Rotation != DXGI_MODE_ROTATION_IDENTITY && desc.Rotation != DXGI_MODE_ROTATION_UNSPECIFIED) return false;

    QRect screen(0, 0, desc.ModeDesc.Width, desc.ModeDesc.Height);
    QRect area = crop.isEmpty() ? screen : crop.intersected(screen);
    if(area.isEmpty()) return false;
    p->box = { (UINT)area.left(), (UINT)area.top(), 0, (UINT)area.left() + area.width(), (UINT)area.top() + area.height(), 1 };

    // Each level is half the size of the one before. Take the smallest that is still big enough.
    p->level  = 0;
    p->width  = area.width();
    p->height = area.height();
    while((int)p->width / 2 >= std::max(1, min_size.width()) && (int)p->height / 2 >= std::max(1, min_size.height()))
    {
        p->width  /= 2;
        p->height /= 2;
        p->level++;
    }

    D3D11_TEXTURE2D_DESC t = {};
    t.Width            = area.width();
    t.Height           = area.height();
    t.MipLevels        = p->level + 1;
    t.ArraySize        = 1;
    t.Format           = DXGI_FORMAT_B8G8R8A8_UNORM;
    t.SampleDesc.Count = 1;
    t.BindFlags        = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    t.MiscFlags        = D3D11_RESOURCE_MISC_GENERATE_MIPS;
    if(FAILED(p->device->CreateTexture2D(&t, nullptr, &p->mips)))                                   return false;
    if(FAILED(p->device->CreateShaderResourceView(p->mips.Get(), nullptr, &p->mips_view)))          return false;

    t.Width          = p->width;
    t.Height         = p->height;
    t.MipLevels      = 1;
    t.Usage          = D3D11_USAGE_STAGING;
    t.BindFlags      = 0;
    t.MiscFlags      = 0;
    t.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    if(FAILED(p->device->CreateTexture2D(&t, nullptr, &p->readback)))                               return false;

    d = std::move(p);
    return true;
}

DxScreenGrabber::Result DxScreenGrabber::Grab(QImage& image)
{
    if(!d) return FAILED;

    DXGI_OUTDUPL_FRAME_INFO info;
    ComPtr<IDXGIResource>   resource;
    HRESULT hr = d->duplication->AcquireNextFrame(0, &info, &resource);
    if(hr == DXGI_ERROR_WAIT_TIMEOUT) return NO_CHANGE;
    if(FAILED(hr))                    return FAILED;

    // Zero means that only the mouse pointer moved.
    ComPtr<ID3D11Texture2D> screen;
    bool changed = info.LastPresentTime.QuadPart != 0 && SUCCEEDED(resource.As(&screen));
    if(changed) d->context->CopySubresourceRegion(d->mips.Get(), 0, 0, 0, 0, screen.Get(), 0, &d->box);
    screen.Reset();
    resource.Reset();
    if(FAILED(d->duplication->ReleaseFrame())) return FAILED;
    if(!changed) return NO_CHANGE;

    if(d->level) d->context->GenerateMips(d->mips_view.Get());
    d->context->CopySubresourceRegion(d->readback.Get(), 0, 0, 0, 0, d->mips.Get(), d->level, nullptr);

    D3D11_MAPPED_SUBRESOURCE map;
    if(FAILED(d->context->Map(d->readback.Get(), 0, D3D11_MAP_READ, 0, &map))) return FAILED;
    image = QImage((const uchar*)map.pData, d->width, d->height, map.RowPitch, QImage::Format_RGB32).copy();
    d->context->Unmap(d->readback.Get(), 0);
    return NEW_IMAGE;
}
