// Shows five music effects in turn, always one at a time with clean cuts between them:
// VU Meter (random colors), Party, Flame, white lightning and lightning in random colors.
// MashupDirector decides which one and when, BeatClock finds the beat.
#pragma once

#include <atomic>
#include <QLabel>
#include "AudioLightning.h"
#include "AudioParty/AudioParty.h"
#include "Flame.h"
#include "BeatClock.h"
#include "FlashGuard.h"
#include "MashupDirector.h"
#include "MusicEars.h"
#include "SimController.h"

class AudioMashup : public RGBEffect
{
    Q_OBJECT

public:
    explicit AudioMashup(QWidget* parent = nullptr);
    ~AudioMashup();

    EFFECT_REGISTERER(ClassName(), UI_Name(), CAT_AUDIO, [](){return new AudioMashup;});
    static std::string const ClassName() { return "AudioMashup"; }
    static std::string const UI_Name()   { return "Audio Mashup"; }

    void StepEffect(std::vector<ControllerZone*> zones) override;
    void EffectState(bool enabled) override;
    void LoadCustomSettings(json settings) override;
    json SaveCustomSettings() override;

    // For --playfile.
    int              Showing() const { return showing; }
    const MusicEars& Ears() const    { return ears; }
    bool             Struck() const  { return strike; }
    const BeatClock& Clock() const   { return clock; }
    const MashupDirector& Director() const { return director; }

private:
    enum Part { VU, PARTY, FLAME, WHITE, COLOR, PARTS };     // same order as MashupDirector::Scene

    // A private copy of a zone for each part to draw on.
    struct Canvas
    {
        ControllerZone*                 real;
        std::unique_ptr<SimController>  controller[PARTS];
        std::unique_ptr<ControllerZone> zone[PARTS];
        FlashGuard                      guard[2];   // the first and second half of the LEDs: the two bars
    };

    void        Listen(bool on);
    void        ShareAudioSettings();
    void        Hear(float seconds);
    void        StepPart(int part, const float* signal);
    void        MakeCanvases(const std::vector<ControllerZone*>& zones);

    RGBEffect*                  parts[PARTS];
    std::vector<Canvas>         canvases;
    MashupDirector              director;
    MusicEars                   ears;
    BeatClock                   clock;
    std::vector<float>          samples;
    uint64_t                    heard = 0;                  // position in the sound
    int                         rate = 48000;
    std::atomic<int>            device{-1};

    // Large changes in light start at most three times a second.
    float                       since_flash = 10, since_kick = 10, kick_time = 0.5f;
    float                       punch = 0;                  // jumps up on a beat and falls again
    float                       groove = 0;                 // 1 while there are beats
    float                       meter[2] = {};              // heights of VU Meter and Flame
    bool                        strike = false;             // lightning in this step
    float                       strike_force = 0;
    int                         strikes = 0;

    std::atomic<int>            bass_shown{0}, treble_shown{0}, bpm_shown{0};
    std::atomic<int>            showing{-1};
    QLabel*                     status;

    AudioSettings               audio_settings;
    Audio::AudioSettingsStruct  audio_settings_struct;
};
