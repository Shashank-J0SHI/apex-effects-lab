#include <cmath>
#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include "Audio/AudioManager.h"
#include "AudioLightning.h"
#include "ColorUtils.h"
#include "OpenRGBEffectSettings.h"

REGISTER_EFFECT(AudioLightning);

AudioLightning::AudioLightning(QWidget* parent) : RGBEffect(parent)
{
    EffectDetails.EffectName        = UI_Name();
    EffectDetails.EffectClassName   = ClassName();
    EffectDetails.EffectDescription = "Lightning strikes on the beat. Speed sets how fast each strike fades.";
    EffectDetails.MinSpeed          = 1;
    EffectDetails.MaxSpeed          = 100;
    EffectDetails.MinSlider2Val     = 1;
    EffectDetails.MaxSlider2Val     = 100;
    EffectDetails.Slider2Name       = "Sensitivity";
    EffectDetails.SupportsRandom    = false;
    EffectDetails.HasCustomSettings = true;
    SetSpeed(40);
    SetSlider2Val(60);

    // More than about three flashes a second can trigger seizures in some people.
    max_box = new QSpinBox;
    max_box->setRange(1, 10);
    max_box->setValue(max_per_second);
    connect(max_box, &QSpinBox::valueChanged, this, [this](int value){ max_per_second = value; });

    QPushButton* audio_button = new QPushButton("Audio settings");
    connect(audio_button, &QPushButton::clicked, this, [this]{ audio_settings.show(); });

    QGridLayout* grid = new QGridLayout(this);
    grid->addWidget(audio_button, 0, 0, 1, 2);
    grid->addWidget(new QLabel("Most strikes per second (above 3 can be unsafe for some people)"), 1, 0);
    grid->addWidget(max_box, 1, 1);
    color_options = new AudioColorOptions(this);

    audio_settings_struct = OpenRGBEffectSettings::globalSettings.audio_settings;
    audio_signal_processor.SetNormalization(&audio_settings_struct);
    connect(&audio_settings, &AudioSettings::NormalizationChanged, this, [this]{ audio_signal_processor.SetNormalization(&audio_settings_struct); });
    connect(&audio_settings, &AudioSettings::AudioDeviceChanged, this, [this](int device)
    {
        if(EffectEnabled) Listen(false);
        audio_settings_struct.audio_device = device;
        if(EffectEnabled) Listen(true);
    });
    audio_settings.SetSettings(&audio_settings_struct);
}

AudioLightning::~AudioLightning()
{
    if(EffectEnabled) Listen(false);
}

void AudioLightning::Listen(bool on)
{
    int device = audio_settings_struct.audio_device;
    if(device < 0) return;
    on ? AudioManager::get()->RegisterClient(device, this) : AudioManager::get()->UnRegisterClient(device, this);
}

void AudioLightning::EffectState(bool enabled)
{
    if(enabled != EffectEnabled) Listen(enabled);
    EffectEnabled = enabled;
}

void AudioLightning::Strike()
{
    Bolt bolt;
    bool hard     = beats.jump > 1.5f;
    bolt.side     = hard ? BOTH : rand() % 2 ? RIGHT : LEFT;
    bolt.reach    = hard ? 1.f : 0.6f + 0.4f * rand() / RAND_MAX;
    bolt.strength = hard ? 1.f : 0.8f;
    bolt.shape    = rand();

    // Chosen colors take turns, one per strike.
    int count     = std::max(1, color_options->Count());
    bolt.color    = color_options->Active() ? color_options->Gradient(count > 1 ? float(strikes % count) / (count - 1) : 0)
                                            : ToRGBColor(255, 255, 255);
    strikes++;
    bolts.push_back(bolt);
}

float AudioLightning::Light(const Bolt& bolt, float x, float y) const
{
    const float run_time = 0.05f;       // seconds from top to bottom
    float fade = bolt.strength * std::exp(-bolt.age * (2 + 0.12f * Speed));
    float glow = 0.1f * fade;           // the sky lights up a little everywhere

    bool here = bolt.side == BOTH || (x < 0.5f) == (bolt.side == LEFT);
    if(!here || y > bolt.reach || y > bolt.age / run_time) return glow;

    unsigned part = bolt.shape + unsigned(y * 24) * 2654435761u;
    part ^= part >> 15;
    return fade * (0.55f + 0.45f * (part % 256) / 255.f);
}

RGBColor AudioLightning::ColorAt(float x, float y) const
{
    RGBColor color = 0;
    for(const Bolt& bolt : bolts) color = ColorUtils::Lighten(color, ColorUtils::Enlight(bolt.color, Light(bolt, x, y)));
    return color;
}

void AudioLightning::StepEffect(std::vector<ControllerZone*> zones)
{
    const float seconds = 1.f / FPS;

    audio_signal_processor.Process(FPS, &audio_settings_struct);
    color_options->Step();

    for(Bolt& bolt : bolts) bolt.age += seconds;
    bolts.erase(std::remove_if(bolts.begin(), bolts.end(), [this](const Bolt& b){ return b.age * (2 + 0.12f * Speed) > 6; }), bolts.end());

    float bass = 0;
    for(int i = 0; i < 24; i++) bass += audio_signal_processor.Data().fft_fltr[i] / 24;
    if(beats.Step(bass, seconds, Slider2Val, max_per_second)) Strike();

    for(ControllerZone* zone : zones)
    {
        zone_type type = zone->type();
        if(type == ZONE_TYPE_MATRIX || type == ZONE_TYPE_MATRIX_LOOP_X || type == ZONE_TYPE_MATRIX_LOOP_Y)
        {
            int width = zone->matrix_map_width(), height = zone->matrix_map_height();
            for(int i = 0; i < width * height; i++)
            {
                unsigned int led = zone->map()[i];
                if(led == 0xFFFFFFFF) continue;
                float x = (i % width + 0.5f) / width, y = (i / width + 0.5f) / height;
                zone->SetLED(led, ColorAt(x, zone->reverse ? 1 - y : y), Brightness, Temperature, Tint);
            }
        }
        else
        {
            // On strips the bolt runs along the strip, and its two halves are the two sides.
            int count = zone->leds_count();
            for(int i = 0; i < count; i++)
            {
                float x = (i + 0.5f) / count, y = std::abs(x - 0.5f) * 2;
                zone->SetLED(i, ColorAt(zone->reverse ? 1 - x : x, y), Brightness, Temperature, Tint);
            }
        }
    }
}

json AudioLightning::SaveCustomSettings()
{
    return {{"max_per_second", max_per_second.load()}, {"color_options", color_options->Save()}, {"audio_settings", audio_settings_struct}};
}

void AudioLightning::LoadCustomSettings(json settings)
{
    if(settings.contains("max_per_second")) max_box->setValue(settings["max_per_second"]);
    if(settings.contains("color_options"))  color_options->Load(settings["color_options"]);
    if(settings.contains("audio_settings"))
    {
        audio_settings_struct = settings["audio_settings"];
        audio_settings.SetSettings(&audio_settings_struct);
    }
}
