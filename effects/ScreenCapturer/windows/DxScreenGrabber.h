// Copies the screen with DirectX and shrinks it on the graphics card.
// Added for Effects Lab; not part of the upstream plugin.
#pragma once

#include <memory>
#include <QImage>
#include <QRect>
#include <QSize>

class DxScreenGrabber
{
public:
    enum Result { NEW_IMAGE, NO_CHANGE, FAILED };

    DxScreenGrabber();
    ~DxScreenGrabber();

    // monitor is an HMONITOR. crop is in screen pixels; empty means the whole screen.
    // The image keeps its shape and is at least min_size, if the screen is that large.
    bool    Open(void* monitor, QRect crop, QSize min_size);
    void    Close();
    bool    IsOpen() const;

    // After FAILED, call Open again. Use from one thread only.
    Result  Grab(QImage& image);

private:
    struct Private;
    std::unique_ptr<Private> d;
};
