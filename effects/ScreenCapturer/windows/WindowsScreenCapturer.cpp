/*---------------------------------------------------------*\
| WindowsScreenCapturer.cpp                                 |
|                                                           |
|   OpenRGB Effects Plugin Windows Screen Capturer          |
|                                                           |
|   This file is part of the OpenRGB Effects Plugin project |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include "OpenRGBEffectsPlugin.h"
#include "WindowsScreenCapturer.h"
#include "DxScreenGrabber.h"
#include <QGuiApplication>
#include <QPixmap>

#ifdef _WIN32
#include <Windows.h>
#endif

WindowsScreenCapturer::WindowsScreenCapturer() : ScreenCapturer() {}

WindowsScreenCapturer::~WindowsScreenCapturer()
{
    continue_capture = false;

    if(capture_thread != nullptr)
    {
        capture_thread->join();
        delete capture_thread;
        capture_thread = nullptr;
    }
}

void WindowsScreenCapturer::SetScreen(int screen_index)
{
    QList<QScreen*> screens = QGuiApplication::screens();

    if(screen_index >= 0 && screen_index < screens.size())
    {
        screen = screens[screen_index];
    }
    else
    {
        screen = nullptr;
    }

    std::lock_guard<std::mutex> guard(settings_mutex);
    monitor = nullptr;
    if(screen != nullptr)
    {
        // Qt keeps a screen's top left corner in real pixels.
        QPoint corner = screen->geometry().topLeft();
        monitor = MonitorFromPoint({ corner.x() + 1, corner.y() + 1 }, MONITOR_DEFAULTTONULL);
    }
    version++;
}

void WindowsScreenCapturer::Start()
{
    if(capture_thread == nullptr)
    {
        continue_capture = true;
        capture_thread = new std::thread(&WindowsScreenCapturer::CaptureThreadFunction, this);
    }
}

void WindowsScreenCapturer::Stop()
{
    if(capture_thread != nullptr)
    {
        LOG_VERBOSE("[WindowsScreenCapturer] Stopping capture thread...");
        continue_capture = false;
        capture_thread->join();
        delete capture_thread;
        capture_thread = nullptr;
    }
}

void WindowsScreenCapturer::SetDownsampleSize(unsigned int width, unsigned int height)
{
    std::lock_guard<std::mutex> guard(settings_mutex);
    min_size = QSize(width, height);
    version++;
}

bool WindowsScreenCapturer::SetCrop(QRect value)
{
    std::lock_guard<std::mutex> guard(settings_mutex);
    crop = value;
    version++;
    return true;
}

// Ordinary sleeps can be up to 15 ms late, most of a frame at 50 images a second.
static void SleepPrecisely(HANDLE timer, std::chrono::steady_clock::duration time)
{
    LARGE_INTEGER due;
    due.QuadPart = -std::chrono::duration_cast<std::chrono::nanoseconds>(time).count() / 100;
    if(timer != nullptr && due.QuadPart < 0 && SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE))
    {
        WaitForSingleObject(timer, 1000);
    }
    else
    {
        std::this_thread::sleep_for(time);
    }
}

void WindowsScreenCapturer::CaptureThreadFunction()
{
    using clock = std::chrono::steady_clock;

    LOG_VERBOSE("[WindowsScreenCapturer] Thread started");

    HANDLE              timer           = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    DxScreenGrabber     grabber;
    bool                have_image      = false;
    unsigned int        opened_version  = 0;
    clock::time_point   retry_at;
    clock::time_point   next            = clock::now();     // fixed schedule, so small delays do not add up

    while(continue_capture)
    {
        next = std::max(next + std::chrono::microseconds(1000000 / std::max(1u, framerate)), clock::now());

        void*           wanted_monitor;
        QRect           wanted_crop;
        QSize           wanted_size;
        unsigned int    wanted_version;
        {
            std::lock_guard<std::mutex> guard(settings_mutex);
            wanted_monitor = monitor;
            wanted_crop    = crop;
            wanted_size    = min_size;
            wanted_version = version;
        }

        if(wanted_monitor == nullptr || screen == nullptr)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            continue;
        }

        if(wanted_version != opened_version)
        {
            grabber.Close();
            opened_version = wanted_version;
            retry_at       = clock::time_point();
        }

        /*-------------------------------------------------*\
        | DirectX loses access on resolution changes, lock  |
        | screens and similar. Try again now and then       |
        \*-------------------------------------------------*/
        if(!grabber.IsOpen() && !force_gdi && clock::now() >= retry_at)
        {
            have_image = false;
            if(!grabber.Open(wanted_monitor, wanted_crop, wanted_size))
            {
                retry_at = clock::now() + std::chrono::seconds(2);
            }
        }

        DxScreenGrabber::Result result = DxScreenGrabber::FAILED;
        if(grabber.IsOpen())
        {
            QImage image;
            result = grabber.Grab(image);
            if(result == DxScreenGrabber::NEW_IMAGE)
            {
                have_image = true;
                emit OnImage(image);
            }
            else if(result == DxScreenGrabber::NO_CHANGE)
            {
                unchanged++;
            }
            else if(result == DxScreenGrabber::FAILED)
            {
                grabber.Close();
            }
        }

        /*-------------------------------------------------*\
        | The older method, also used until the first       |
        | DirectX image arrives                             |
        \*-------------------------------------------------*/
        if(result != DxScreenGrabber::NEW_IMAGE && !have_image)
        {
            QImage image = grabWindow(0).toImage();
            emit OnImage(wanted_crop.isEmpty() ? image : image.copy(wanted_crop));
        }

        SleepPrecisely(timer, std::max<clock::duration>(next - clock::now(), std::chrono::milliseconds(1)));
    }

    if(timer != nullptr) CloseHandle(timer);

    LOG_VERBOSE("[WindowsScreenCapturer] Thread ended");
}

#ifdef _WIN32
extern QPixmap qt_pixmapFromWinHBITMAP(HBITMAP bitmap, int format = 0);

QPixmap WindowsScreenCapturer::grabWindow(quintptr window) const
{

    QRect screenGeometry;
    int xIn = 0;
    int yIn = 0;
    QSize windowSize;
    HWND hwnd = reinterpret_cast<HWND>(window);
    if (hwnd)
    {
        RECT r;
        GetClientRect(hwnd, &r);
        windowSize = QSize(r.right - r.left, r.bottom - r.top);
    }
    else
    {
        hwnd = GetDesktopWindow();
        screenGeometry = screen->geometry();
        xIn = screenGeometry.x();
        yIn = screenGeometry.y();
        windowSize = screenGeometry.size();
        windowSize.setWidth((int)(windowSize.width() * screen->devicePixelRatio()));
        windowSize.setHeight((int)(windowSize.height() * screen->devicePixelRatio()));
    }
    int width = windowSize.width();
    int height = windowSize.height();

    // Create and setup bitmap
    HDC display_dc = GetDC(nullptr);
    HDC bitmap_dc = CreateCompatibleDC(display_dc);
    HBITMAP bitmap = CreateCompatibleBitmap(display_dc, width, height);
    HGDIOBJ null_bitmap = SelectObject(bitmap_dc, bitmap);

    // copy data
    HDC window_dc = GetDC(hwnd);
    // remove CAPTUREBLT!!
    BitBlt(bitmap_dc, 0, 0, width, height, window_dc, xIn, yIn, SRCCOPY);

    // clean up all but bitmap
    ReleaseDC(hwnd, window_dc);
    SelectObject(bitmap_dc, null_bitmap);
    DeleteDC(bitmap_dc);
    const QPixmap pixmap = qt_pixmapFromWinHBITMAP(bitmap);
    DeleteObject(bitmap);
    ReleaseDC(nullptr, display_dc);

    return pixmap;
}
#endif
