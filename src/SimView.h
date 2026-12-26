// Draws simulated devices. Rings are drawn as circles, everything else as a grid.
#pragma once

#include <atomic>
#include <memory>
#include <vector>
#include <QString>
#include <QWidget>
#include "ControllerZone.h"
#include "SimController.h"

class QPainter;

struct SimDevice
{
    std::unique_ptr<SimController>  controller;
    std::unique_ptr<ControllerZone> zone;
};

// The first device is always the Apex bars.
std::vector<SimDevice> MakeSimDevices();

class SimView : public QWidget
{
public:
    explicit SimView(std::vector<SimDevice>& devices, QWidget* parent = nullptr);

    // What the bars would show: the current frame after the power limit.
    // Safe to call from any thread.
    std::vector<RGBColor> BarColors() const;

    // The current frame as the effect made it.
    std::vector<RGBColor> EffectColors() const { return devices[0].controller->Snapshot(); }

    void SetCaption(const QString& text) { caption = text; }

    std::atomic<double> max_load{0.10};
    bool                show_limited = false;   // draw what the bars get, not what the effect makes
    bool                all_devices  = false;   // also draw the sample devices

protected:
    void paintEvent(QPaintEvent*) override;

private:
    void PaintBars(QPainter& p);

    std::vector<SimDevice>& devices;
    QString                 caption;
};
