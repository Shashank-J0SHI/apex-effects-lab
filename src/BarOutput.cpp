#include <chrono>
#include <memory>
#include <windows.h>
#include <hidsdi.h>
#include <setupapi.h>
#include <tlhelp32.h>
#include "BarOutput.h"

typedef std::shared_ptr<void> Handle;

static Handle Own(HANDLE h)
{
    return Handle(h == INVALID_HANDLE_VALUE ? nullptr : h, [](void* p){ if(p) CloseHandle(p); });
}

static bool OtherLightingAppRunning()
{
    Handle snap = Own(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
    if(!snap) return true;      // cannot tell, so do not risk it
    PROCESSENTRY32W e = { sizeof(e) };
    for(BOOL ok = Process32FirstW(snap.get(), &e); ok; ok = Process32NextW(snap.get(), &e))
    {
        for(const wchar_t* name : {L"Apex Light.exe", L"OpenRGB.exe", L"Skydimo.exe"})
            if(!_wcsicmp(e.szExeFile, name)) return true;
    }
    return false;
}

// Other products share this USB ID, so the names and report size must match too.
static bool IsBars(HANDLE h)
{
    HIDD_ATTRIBUTES a = { sizeof(a) };
    wchar_t maker[64] = {}, product[64] = {};
    if(!HidD_GetAttributes(h, &a) || a.VendorID != 0x1A86 || a.ProductID != 0xE316)             return false;
    if(!HidD_GetManufacturerString(h, maker, sizeof(maker) - 2) || wcscmp(maker, L"ARGB"))      return false;
    if(!HidD_GetProductString(h, product, sizeof(product) - 2) || wcscmp(product, L"SAL-061"))  return false;

    PHIDP_PREPARSED_DATA data;
    HIDP_CAPS caps = {};
    if(!HidD_GetPreparsedData(h, &data)) return false;
    HidP_GetCaps(data, &caps);
    HidD_FreePreparsedData(data);
    return caps.UsagePage == 0xFF00 && caps.Usage == 1 && caps.OutputReportByteLength == sizeof(BarProtocol::Packet);
}

static std::vector<std::wstring> FindBars()
{
    std::vector<std::wstring> found;
    GUID guid;
    HidD_GetHidGuid(&guid);
    HDEVINFO list = SetupDiGetClassDevsW(&guid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if(list == INVALID_HANDLE_VALUE) return found;

    SP_DEVICE_INTERFACE_DATA item = { sizeof(item) };
    for(DWORD i = 0; SetupDiEnumDeviceInterfaces(list, nullptr, &guid, i, &item); i++)
    {
        alignas(8) char buffer[2048];
        auto* detail   = (SP_DEVICE_INTERFACE_DETAIL_DATA_W*)buffer;
        detail->cbSize = sizeof(*detail);
        if(!SetupDiGetDeviceInterfaceDetailW(list, &item, detail, sizeof(buffer), nullptr, nullptr)) continue;

        // Skip other devices by path, without opening them.
        std::wstring path = detail->DevicePath;
        for(wchar_t& c : path) c = towlower(c);
        if(path.find(L"vid_1a86&pid_e316") == std::wstring::npos) continue;

        // No access rights: enough to read the name, not to write.
        Handle h = Own(CreateFileW(detail->DevicePath, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr));
        if(h && IsBars(h.get())) found.push_back(detail->DevicePath);
    }
    SetupDiDestroyDeviceInfoList(list);
    return found;
}

static bool WriteFrame(HANDLE h, HANDLE event, const BarProtocol::Frame& frame)
{
    for(const BarProtocol::Packet& p : frame)
    {
        OVERLAPPED o = {};
        o.hEvent = event;
        ResetEvent(event);
        DWORD sent = 0;
        if(!WriteFile(h, p.data(), (DWORD)p.size(), nullptr, &o) && GetLastError() != ERROR_IO_PENDING) return false;
        if(WaitForSingleObject(event, 500) != WAIT_OBJECT_0)
        {
            CancelIo(h);
            GetOverlappedResult(h, &o, &sent, TRUE);
            return false;
        }
        if(!GetOverlappedResult(h, &o, &sent, FALSE) || sent != p.size()) return false;
    }
    return true;
}

std::string BarOutput::Start(Source source)
{
    Stop();
    if(OtherLightingAppRunning()) return "Close Apex Light or OpenRGB first.";

    std::vector<std::wstring> bars = FindBars();
    if(bars.empty())    return "The SAL-061 bars were not found.";
    if(bars.size() > 1) return "More than one pair of bars was found.";

    // Not sharing write access keeps a second program from sending at the same time.
    Handle device = Own(CreateFileW(bars[0].c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                                    OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr));
    Handle event  = Own(CreateEventW(nullptr, TRUE, FALSE, nullptr));
    if(!device || !event)       return "The bars could not be opened. Another program may be using them.";
    if(!IsBars(device.get()))   return "The device changed while opening it.";

    StartWith(source, [device, event](const BarProtocol::Frame& frame){ return WriteFrame(device.get(), event.get(), frame); });
    return "";
}

void BarOutput::StartWith(Source source, Writer writer)
{
    Stop();
    {
        std::lock_guard<std::mutex> guard(error_mutex);
        error.clear();
    }
    stopping = false;
    running  = true;
    worker   = std::thread(&BarOutput::Run, this, source, writer);
}

void BarOutput::Stop()
{
    stopping = true;
    if(worker.joinable()) worker.join();
}

std::string BarOutput::Error()
{
    std::lock_guard<std::mutex> guard(error_mutex);
    return error;
}

void BarOutput::Run(Source source, Writer writer)
{
    using clock = std::chrono::steady_clock;
    const std::vector<RGBColor> black(BarProtocol::LEDS, 0);
    const char*                 why  = nullptr;
    clock::time_point           next = clock::now();

    // Every frame is sent even if unchanged; the bars go back to their own effect otherwise.
    for(unsigned int n = 1, black_left = 10; !why && black_left; n++)
    {
        bool stop = stopping;
        if(stop) black_left--;

        if(!writer(BarProtocol::Encode(stop ? black : BarProtocol::Limit(source(), MAX_LOAD))))
            why = "The bars stopped accepting data, so sending was stopped.";
        else if(n % 120 == 0 && OtherLightingAppRunning())
            why = "Another lighting app was started, so sending was stopped.";

        // After a delay, carry on from now instead of rushing to catch up.
        next = std::max(next + std::chrono::microseconds(16667), clock::now());
        std::this_thread::sleep_until(next);
    }
    if(why)
    {
        std::lock_guard<std::mutex> guard(error_mutex);
        error = why;
    }
    running = false;
}
