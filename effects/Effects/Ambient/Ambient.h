/*---------------------------------------------------------*\
| Ambient.h                                                 |
|                                                           |
|   OpenRGB Effects Plugin Ambient Effect                   |
|                                                           |
|   This file is part of the OpenRGB Effects Plugin project |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#pragma once

#include <mutex>
#include <QWidget>
#include <QMouseEvent>
#include "ui_Ambient.h"
#include <array>
#include <atomic>
#include <map>
#include "RGBEffect.h"
#include "EffectRegisterer.h"
#include "RectangleSelector.h"
#include "ScreenCapturer.h"

namespace Ui {
class Ambient;
}

enum AmbientMode{
    SCALED_AVERAGE = 0,
    SCREEN_COPY = 1
};

class Ambient : public RGBEffect
{
    Q_OBJECT

public:
    explicit Ambient(QWidget *parent = nullptr);
    ~Ambient();

    EFFECT_REGISTERER(ClassName(), UI_Name(), CAT_SPECIAL, [](){return new Ambient;});

    static std::string const ClassName() {return "Ambient";}
    static std::string const UI_Name() { return QT_TR_NOOP("Ambient"); }

    void StepEffect(std::vector<ControllerZone*>) override;
    void LoadCustomSettings(json) override;
    json SaveCustomSettings() override;

    // Called for every captured image; also by the self-test.
    void AddImage(const QImage& img);
    void EffectState(bool) override;

private slots:
    void changeEvent(QEvent *event) override;
    void on_select_screen_clicked();
    void on_select_rectangle_clicked();
    void on_left_valueChanged(int);
    void on_top_valueChanged(int);
    void on_width_valueChanged(int);
    void on_height_valueChanged(int);
    void on_mode_currentIndexChanged(int);
    void on_screen_currentIndexChanged(int);
    void on_speed_mode_activated(int);
    void on_smoothness_valueChanged(int);
    void on_follow_flashes_toggled(bool);
    void on_framerate_valueChanged(int);
    void on_crop_stream_stateChanged(int);
    void on_downsample_width_valueChanged(int);
    void on_downsample_height_valueChanged(int);

private:
    Ui::Ambient *ui;
    ScreenCapturer* capturer = nullptr;
    RectangleSelectorOverlay* rectangle_selector_overlay = nullptr;

    int screen_index = -1;
    AmbientMode mode = SCALED_AVERAGE;

    void UpdateSelection();
    void SetDynamicStrings();
    void UpdateCrop();
    void SyncSpeedMode();
    bool capturer_crops = false;

    // What each LED shows before brightness, temperature and tint
    typedef std::array<float, 3> Light;
    std::map<ControllerZone*, std::vector<Light>> lights;
    std::atomic<bool> follow_flashes{true};
    RGBColor Smooth(Light& light, RGBColor color);

    unsigned int left = 0;
    unsigned int top = 0;
    unsigned int width = 1;
    unsigned int height = 1;
    unsigned int smoothness = 80;
    unsigned int framerate = 60;
    unsigned int downsample_width = 160;
    unsigned int downsample_height = 90;
    bool custom_downsample_set = false;
    bool crop_stream = false;
    QString restore_token;

    QImage image;
    std::mutex lock;
};
