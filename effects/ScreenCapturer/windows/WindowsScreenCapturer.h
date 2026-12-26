/*---------------------------------------------------------*\
| WindowsScreenCapturer.h                                   |
|                                                           |
|   OpenRGB Effects Plugin Windows Screen Capturer          |
|                                                           |
|   This file is part of the OpenRGB Effects Plugin project |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#pragma once

#include "ScreenCapturer.h"
#include <atomic>
#include <mutex>
#include <thread>
#include <QScreen>
#include <QPixmap>

class WindowsScreenCapturer : public ScreenCapturer
{
public:
    WindowsScreenCapturer();
    ~WindowsScreenCapturer();

    void Start() override;
    void Stop() override;
    void SetScreen(int) override;
    void SetDownsampleSize(unsigned int width, unsigned int height) override;
    bool SetCrop(QRect) override;

    // For the benchmark: use only the older method.
    static inline std::atomic<bool> force_gdi{false};
    static inline std::atomic<int>  unchanged{0};       // checks that found nothing new on screen

private:
    void CaptureThreadFunction();
    std::thread* capture_thread = nullptr;
    std::atomic<bool> continue_capture{false};
    QScreen* screen = nullptr;

    // Set by the UI, read by the capture thread. A new version makes it start over.
    std::mutex                  settings_mutex;
    void*                       monitor = nullptr;
    QRect                       crop;
    QSize                       min_size = QSize(160, 90);
    unsigned int                version = 0;

    QPixmap grabWindow(quintptr window) const;
};
