/*---------------------------------------------------------*\
| Ambient.cpp                                               |
|                                                           |
|   OpenRGB Effects Plugin Ambient Effect                   |
|                                                           |
|   This file is part of the OpenRGB Effects Plugin project |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include "Ambient.h"
#include <QDebug>
#include "ColorUtils.h"
#include "OpenRGBEffectSettings.h"
#include "QtScreenCapturer.h"

#ifdef __linux__
#include "WaylandScreenCapturer.h"
#elif _WIN32
#include "WindowsScreenCapturer.h"
#endif

REGISTER_EFFECT(Ambient);

/*---------------------------------------------------------*\
| Capture rate and smoothness for different uses. The last  |
| entry of the box, Custom, is for any other combination    |
\*---------------------------------------------------------*/
struct SpeedMode
{
    const char* name;
    int         framerate;
    int         smoothness;
};

static const SpeedMode SPEED_MODES[] =
{
    { "Power saver - 30 fps, for battery and films",    30, 70 },
    { "Balanced - 45 fps, for everyday use",            45, 60 },
    { "Fast - 60 fps, for games and action",            60, 50 },
};
static const int BALANCED = 1;

Ambient::Ambient(QWidget *parent) :
    RGBEffect(parent),
    ui(new Ui::Ambient)
{
    ui->setupUi(this);

    SetDynamicStrings();
    EffectDetails.EffectClassName   = ClassName();
    EffectDetails.HasCustomSettings = true;
    EffectDetails.SupportsRandom = false;

    ui->select_screen->hide();
    ui->crop_frame->hide();

#ifdef __linux__
    bool isWayland = qgetenv("XDG_SESSION_TYPE") == "wayland";

    if(isWayland)
    {
        capturer = new WaylandScreenCapturer();

        ui->select_rectangle->hide();
        ui->screen_label->hide();
        ui->screen->hide();        
        ui->select_screen->show();
    }
#elif _WIN32
    capturer = new WindowsScreenCapturer();
#endif

    if(capturer == nullptr)
    {
        capturer = new QtScreenCapturer();
    }

    int initial_fps = OpenRGBEffectSettings::globalSettings.fpscapture;
    if(initial_fps <= 0 || initial_fps > 60)
    {
        initial_fps = 30;
    }
    for(const SpeedMode& speed_mode : SPEED_MODES)
    {
        ui->speed_mode->addItem(speed_mode.name);
    }
    ui->speed_mode->addItem("Custom");
    ui->framerate->setValue(initial_fps);
    ui->smoothness->setValue(SPEED_MODES[BALANCED].smoothness);
    SyncSpeedMode();
    capturer->SetFrameRate(initial_fps);

    ui->downsample_width->setValue(downsample_width);
    ui->downsample_height->setValue(downsample_height);
    capturer->SetDownsampleSize(downsample_width, downsample_height);

    rectangle_selector_overlay = new RectangleSelectorOverlay(this);

    connect(rectangle_selector_overlay, &RectangleSelectorOverlay::SelectionUpdated, [=](QRect rect){
        ui->left->setValue(rect.left());
        ui->top->setValue(rect.top());
        ui->width->setValue(rect.width());
        ui->height->setValue(rect.height());
    });

    QList<QScreen*> screens = QGuiApplication::screens();

    for(QScreen* screen: screens)
    {
        ui->screen->addItem(screen->name());
    }

    connect(capturer, &ScreenCapturer::OnImage, [this](const QImage& img){ AddImage(img); });

    connect(capturer, &ScreenCapturer::OnError, [&](const ScreenCapturerError& err, const QString& message){
        qDebug() << "ScreenCapturer::OnError" << err << message;
    });

    capturer->SetScreen(0);

    connect(capturer, &ScreenCapturer::OnRestoreTokenProvided,[&](const QString token){
        qDebug() << "[Ambient] capturer provided a restore token";
        restore_token = token;
    });
}

Ambient::~Ambient()
{
    capturer->Stop();
    delete capturer;
    delete rectangle_selector_overlay;
    delete ui;
}

void Ambient::changeEvent(QEvent *event)
{
    if(event->type() == QEvent::LanguageChange)
    {
        ui->retranslateUi(this);
        SetDynamicStrings();
    }
}

void Ambient::on_speed_mode_activated(int index)
{
    if(index >= 0 && index < (int)std::size(SPEED_MODES))
    {
        ui->framerate->setValue(SPEED_MODES[index].framerate);
        ui->smoothness->setValue(SPEED_MODES[index].smoothness);
    }
    SyncSpeedMode();
}

void Ambient::SyncSpeedMode()
{
    int index = 0;
    while(index < (int)std::size(SPEED_MODES)
       && (SPEED_MODES[index].framerate != ui->framerate->value() || SPEED_MODES[index].smoothness != ui->smoothness->value()))
    {
        index++;
    }
    ui->speed_mode->setCurrentIndex(index);
}

void Ambient::UpdateCrop()
{
    capturer_crops = capturer->SetCrop(crop_stream ? QRect(left, top, width, height) : QRect());
}

void Ambient::AddImage(const QImage& img)
{
    if(!img.isNull())
    {
        if(!custom_downsample_set && img.width() > 0 && img.height() > 0)
        {
            custom_downsample_set = true;
            QSize targetSize = QSize(img.width(), img.height()).scaled(160, 160, Qt::KeepAspectRatio);
            downsample_width = targetSize.width();
            downsample_height = targetSize.height();
            QMetaObject::invokeMethod(this, [this]()
            {
                ui->downsample_width->setValue(downsample_width);
                ui->downsample_height->setValue(downsample_height);
            }, Qt::QueuedConnection);
            capturer->SetDownsampleSize(downsample_width, downsample_height);
        }

        lock.lock();

        if(crop_stream && !capturer_crops)
        {
            QImage cropped = img.copy(QRect(left,top,width,height));
            if(cropped.width() > (int)downsample_width || cropped.height() > (int)downsample_height)
            {
                image = cropped.scaled(downsample_width, downsample_height, Qt::KeepAspectRatio, Qt::FastTransformation);
            }
            else
            {
                image = std::move(cropped);
            }
        }
        else
        {
            if(img.width() > (int)downsample_width || img.height() > (int)downsample_height)
            {
                image = img.scaled(downsample_width, downsample_height, Qt::KeepAspectRatio, Qt::FastTransformation);
            }
            else
            {
                image = img;
            }
        }

        lock.unlock();
    }
}

void Ambient::SetDynamicStrings()
{
    EffectDetails.EffectName        = tr(UI_Name().c_str()).toStdString();
    EffectDetails.EffectDescription = tr("Takes a portion of the screen and reflect it to your devices").toStdString();
    ui->mode->clear();
    ui->mode->addItems({
                           tr("Scaled average"),
                           tr("Screen copy"),
                       });
}

void Ambient::EffectState(const bool state)
{
    EffectEnabled = state;

    if(state)
    {
        qDebug() << "[Ambient] Start capturer";
        capturer->Start();
    }
    else
    {
        capturer->Stop();
    }
}

void Ambient::StepEffect(std::vector<ControllerZone*> controller_zones)
{
    if(controller_zones.empty())
    {
        return;
    }

    if(width == 0 || height == 0)
    {
        for(ControllerZone* controller_zone : controller_zones)
        {
            controller_zone->SetAllZoneLEDs(0, Brightness, Temperature, Tint);
        }

        return;
    }

    if(image.isNull())
    {
        return;
    }

    lock.lock();

    switch (mode) {

    case SCALED_AVERAGE:
    {
        QImage scaled_internal = image.scaled(1, 1, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);

        RGBColor color = ColorUtils::fromQColor(scaled_internal.pixelColor(0,0));

        for(ControllerZone* controller_zone : controller_zones)
        {
            std::vector<Light>& zone_lights = lights[controller_zone];
            zone_lights.resize(controller_zone->leds_count());
            if(zone_lights.empty())
            {
                continue;
            }
            RGBColor smoothed = Smooth(zone_lights[0], color);
            std::fill(zone_lights.begin(), zone_lights.end(), zone_lights[0]);
            controller_zone->SetAllZoneLEDs(smoothed, Brightness, Temperature, Tint);
        }

        break;
    }

    case SCREEN_COPY:
    {
        for(ControllerZone* controller_zone : controller_zones)
        {
            unsigned int leds_count = controller_zone->leds_count();
            bool reverse = controller_zone->reverse;
            std::vector<Light>& zone_lights = lights[controller_zone];
            zone_lights.resize(leds_count);

            if((controller_zone->type() == ZONE_TYPE_SINGLE)
            || (controller_zone->type() == ZONE_TYPE_LINEAR)
            || (controller_zone->type() == ZONE_TYPE_LINEAR_LOOP))
            {
                unsigned int            width   = controller_zone->leds_count();
                unsigned int            height  = 1;

                QImage scaled = image.scaled(width, height);

                for(unsigned int i = 0; i < width; i++)
                {
                    QColor color = scaled.pixelColor(reverse ? leds_count - i - 1 : i, 0);

                    controller_zone->SetLED(i, Smooth(zone_lights[i], ColorUtils::fromQColor(color)), Brightness, Temperature, Tint);
                }

            }
            else if((controller_zone->type() == ZONE_TYPE_MATRIX)
                 || (controller_zone->type() == ZONE_TYPE_MATRIX_LOOP_X)
                 || (controller_zone->type() == ZONE_TYPE_MATRIX_LOOP_Y))
            {
                unsigned int            width   = controller_zone->matrix_map_width();
                unsigned int            height  = controller_zone->matrix_map_height();
                const unsigned int *    map     = controller_zone->map();

                QImage scaled = image.scaled(width, height);            

                for(unsigned int h = 0; h < height; h++)
                {
                    for(unsigned int w = 0; w <  width; w++)
                    {
                        QColor color = scaled.pixelColor(reverse ? width - w - 1: w, h);

                        unsigned int led_num = map[h * width + w];

                        if(led_num >= leds_count)
                        {
                            continue;
                        }


                        controller_zone->SetLED(led_num, Smooth(zone_lights[led_num], ColorUtils::fromQColor(color)), Brightness, Temperature, Tint);
                    }
                }
            }
        }

        break;
    }
    }

    lock.unlock();
}

RGBColor Ambient::Smooth(Light& light, RGBColor color)
{
    const Light target = { (float)RGBGetRValue(color), (float)RGBGetGValue(color), (float)RGBGetBValue(color) };

    float step   = 0.01f * (100 - smoothness);
    float change = 0;
    float rise   = 0;

    for(int c = 0; c < 3; c++)
    {
        change = std::max(change, std::abs(target[c] - light[c]));
        rise  += target[c] - light[c];
    }

    /*-----------------------------------------------------*\
    | Small changes stay smooth. Large ones, such as        |
    | flashes, appear at once and fade a little slower so   |
    | that a single bright frame is still seen              |
    \*-----------------------------------------------------*/
    if(follow_flashes)
    {
        float fast   = rise > 0 ? 1.f : 0.7f;
        float amount = std::clamp((change - 40) / 60, 0.f, 1.f);
        step = std::max(step, step + (fast - step) * amount);
    }

    for(int c = 0; c < 3; c++)
    {
        light[c] += (target[c] - light[c]) * step;
    }

    return ToRGBColor((unsigned char)std::lround(light[0]), (unsigned char)std::lround(light[1]), (unsigned char)std::lround(light[2]));
}

void Ambient::LoadCustomSettings(json settings)
{
    if(settings.contains("left"))           ui->left->setValue(settings["left"]);
    if(settings.contains("top"))            ui->top->setValue(settings["top"]);
    if(settings.contains("width"))          ui->width->setValue(settings["width"]);
    if(settings.contains("height"))         ui->height->setValue(settings["height"]);
    if(settings.contains("mode"))           ui->mode->setCurrentIndex(settings["mode"]);
    if(settings.contains("screen_index"))   ui->screen->setCurrentIndex(settings["screen_index"]);
    if(settings.contains("smoothness"))     ui->smoothness->setValue(settings["smoothness"]);
    if(settings.contains("framerate"))      ui->framerate->setValue(settings["framerate"]);
    if(settings.contains("follow_flashes")) ui->follow_flashes->setChecked(settings["follow_flashes"]);
    if(settings.contains("crop_stream"))    ui->crop_stream->setChecked(settings["crop_stream"]);
    if(settings.contains("downsample_width"))
    {
        ui->downsample_width->setValue(settings["downsample_width"]);
        custom_downsample_set = true;
    }
    if(settings.contains("downsample_height"))
    {
        ui->downsample_height->setValue(settings["downsample_height"]);
        custom_downsample_set = true;
    }

    if(settings.contains("restore_token"))
    {
        restore_token = QString::fromStdString(settings["restore_token"]);
        capturer->SetToken(restore_token);
    }
}

json Ambient::SaveCustomSettings()
{
    json settings;

    settings["left"]              = left;
    settings["top"]               = top;
    settings["height"]            = height;
    settings["width"]             = width;
    settings["mode"]              = mode;
    settings["screen_index"]      = screen_index;
    settings["smoothness"]        = smoothness;
    settings["framerate"]         = framerate;
    settings["follow_flashes"]    = follow_flashes.load();
    settings["downsample_width"]  = downsample_width;
    settings["downsample_height"] = downsample_height;
    settings["restore_token"]     = restore_token.toStdString();
    settings["crop_stream"]       = crop_stream;

    return settings;
}

void Ambient::on_left_valueChanged(int value)
{
    left = value;
    UpdateCrop();
}

void Ambient::on_top_valueChanged(int value)
{
    top = value;
    UpdateCrop();
}

void Ambient::on_width_valueChanged(int value)
{
    width = value;
    UpdateCrop();
}

void Ambient::on_height_valueChanged(int value)
{
    height = value;
    UpdateCrop();
}

void Ambient::on_mode_currentIndexChanged(int value)
{
    mode = static_cast<AmbientMode>(value);
}

void Ambient::on_screen_currentIndexChanged(int value)
{
    screen_index = value;
    capturer->SetScreen(screen_index);
}

void Ambient::on_select_rectangle_clicked()
{
    rectangle_selector_overlay->StartSelection(screen_index);
}

void Ambient::on_select_screen_clicked()
{
    capturer->Init("", EffectEnabled);
}

void Ambient::on_follow_flashes_toggled(bool value)
{
    follow_flashes = value;
}

void Ambient::on_smoothness_valueChanged(int value)
{
    smoothness = value;
    SyncSpeedMode();
}

void Ambient::on_framerate_valueChanged(int value)
{
    framerate = value;
    capturer->SetFrameRate(framerate);
    SyncSpeedMode();
}

void Ambient::on_crop_stream_stateChanged(int value)
{
    crop_stream = value;
    UpdateCrop();
    ui->crop_frame->setVisible(value);
}

void Ambient::on_downsample_width_valueChanged(int value)
{
    downsample_width = value;
    custom_downsample_set = true;
    capturer->SetDownsampleSize(downsample_width, downsample_height);
}

void Ambient::on_downsample_height_valueChanged(int value)
{
    downsample_height = value;
    custom_downsample_set = true;
    capturer->SetDownsampleSize(downsample_width, downsample_height);
}
