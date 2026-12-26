// Lightning that strikes on the beat: a bolt runs down one side, or both on hard beats.
#pragma once

#include <atomic>
#include "AudioColorOptions.h"
#include "AudioSettings.h"
#include "AudioSettingsStruct.h"
#include "AudioSignalProcessor.h"
#include "BeatDetector.h"
#include "EffectRegisterer.h"
#include "RGBEffect.h"

class AudioLightning : public RGBEffect
{
    Q_OBJECT

public:
    explicit AudioLightning(QWidget* parent = nullptr);
    ~AudioLightning();

    EFFECT_REGISTERER(ClassName(), UI_Name(), CAT_AUDIO, [](){return new AudioLightning;});
    static std::string const ClassName() { return "AudioLightning"; }
    static std::string const UI_Name()   { return "Audio Lightning"; }

    void StepEffect(std::vector<ControllerZone*> zones) override;
    void EffectState(bool enabled) override;
    void LoadCustomSettings(json settings) override;
    json SaveCustomSettings() override;

private:
    enum Side { LEFT, RIGHT, BOTH };

    struct Bolt
    {
        Side        side;
        float       reach;          // how far down it goes, 0 to 1
        float       strength;
        float       age = 0;        // seconds
        unsigned    shape;          // makes each bolt uneven in its own way
        RGBColor    color;
    };

    void        Listen(bool on);
    void        Strike();
    float       Light(const Bolt& bolt, float x, float y) const;
    RGBColor    ColorAt(float x, float y) const;

    std::vector<Bolt>           bolts;
    BeatDetector                beats;
    unsigned                    strikes = 0;
    std::atomic<int>            max_per_second{3};
    QSpinBox*                   max_box;

    AudioSettings               audio_settings;
    Audio::AudioSettingsStruct  audio_settings_struct;
    AudioSignalProcessor        audio_signal_processor;
    AudioColorOptions*          color_options;
};
