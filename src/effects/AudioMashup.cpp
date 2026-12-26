#include <cmath>
#include <QGridLayout>
#include <QPushButton>
#include <QTimer>
#include "Audio/AudioManager.h"
#include "AudioMashup.h"
#include "ColorUtils.h"
#include "OpenRGBEffectSettings.h"

REGISTER_EFFECT(AudioMashup);

AudioMashup::AudioMashup(QWidget* parent) : RGBEffect(parent)
{
    EffectDetails.EffectName        = UI_Name();
    EffectDetails.EffectClassName   = ClassName();
    EffectDetails.EffectDescription = "Shows VU Meter, Party, Flame and two kinds of lightning in turn. Changes with the beat and the parts of the song.";
    EffectDetails.MinSlider2Val     = 4;
    EffectDetails.MaxSlider2Val     = 64;
    EffectDetails.Slider2Name       = "Scene length (beats)";
    EffectDetails.SupportsRandom    = false;
    EffectDetails.HasCustomSettings = true;
    SetSlider2Val(16);

    parts[VU]     = new AudioVUMeter(this);
    parts[PARTY]  = new AudioParty(this);
    parts[FLAME]  = new Flame(this);
    parts[WHITE]  = new AudioLightning(this);
    parts[COLOR] = new AudioLightning(this);
    for(RGBEffect* part : parts) part->hide();

    const json random_colors = {{"mode", (int)AudioColorOptions::RANDOM}, {"seconds", 2}};
    parts[VU]->LoadCustomSettings({{"color_options", random_colors}});

    // Beats turn Party's colors. Its movement would slide a dark wave over both bars.
    parts[PARTY]->LoadCustomSettings({{"motion_zone_stop", 0}, {"color_zone_stop", 256}});
    parts[PARTY]->SetSlider2Val(25);

    // Hear() decides when lightning strikes, and keeps that within the flash limit.
    parts[COLOR]->LoadCustomSettings({{"color_options", random_colors}, {"max_per_second", 3}});
    parts[WHITE]->LoadCustomSettings({{"max_per_second", 3}});

    status = new QLabel;
    QPushButton* audio_button = new QPushButton("Sound device");
    connect(audio_button, &QPushButton::clicked, this, [this]{ audio_settings.show(); });
    QGridLayout* grid = new QGridLayout(this);
    grid->addWidget(status, 0, 0);
    grid->addWidget(audio_button, 1, 0);

    QTimer* timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this]
    {
        const char* names[] = { "VU Meter", "Party", "Flame", "White lightning", "Colored lightning" };
        int scene = showing;
        if(scene < 0)
        {
            std::vector<char*> devices = AudioManager::get()->GetAudioDevices();
            int                index   = device;
            status->setText("No sound from " + (index >= 0 && index < (int)devices.size() ? QString::fromUtf8(devices[index]) : QString("the sound device")));
            return;
        }
        auto dots = [](int count){ return QString(count, QChar(0x25CF)) + QString(5 - count, QChar(0x25CB)); };
        status->setText(QString("Now showing: ") + names[scene] + (bpm_shown > 0 ? QString("   %1 beats a minute").arg((int)bpm_shown) : QString()) + "\nBass " + dots(bass_shown) + "   Treble " + dots(treble_shown));
    });
    timer->start(100);

    audio_settings_struct = OpenRGBEffectSettings::globalSettings.audio_settings;
    device = audio_settings_struct.audio_device;
    connect(&audio_settings, &AudioSettings::AudioDeviceChanged, this, [this](int chosen)
    {
        if(EffectEnabled) Listen(false);
        audio_settings_struct.audio_device = chosen;
        device = chosen;
        if(EffectEnabled) Listen(true);
        ShareAudioSettings();
    });
    audio_settings.SetSettings(&audio_settings_struct);
    ShareAudioSettings();
}

AudioMashup::~AudioMashup()
{
    if(EffectEnabled) Listen(false);
}

// Only the mashup itself starts the sound capture; the parts get what StepPart gives them.
void AudioMashup::Listen(bool on)
{
    int index = audio_settings_struct.audio_device;
    if(index < 0) return;
    on ? AudioManager::get()->RegisterClient(index, this) : AudioManager::get()->UnRegisterClient(index, this);
}

void AudioMashup::ShareAudioSettings()
{
    for(RGBEffect* part : parts) part->LoadCustomSettings({{"audio_settings", audio_settings_struct}});
}

void AudioMashup::EffectState(bool enabled)
{
    if(enabled != EffectEnabled)
    {
        // Pick up changes made in the audio settings window since last time.
        if(enabled) ShareAudioSettings();
        Listen(enabled);
    }
    EffectEnabled = enabled;
}

void AudioMashup::MakeCanvases(const std::vector<ControllerZone*>& zones)
{
    bool same = zones.size() == canvases.size();
    for(size_t i = 0; same && i < zones.size(); i++)
    {
        same = canvases[i].real == zones[i] && canvases[i].zone[0]->leds_count() == zones[i]->leds_count()
                                            && canvases[i].zone[0]->type() == zones[i]->type();
    }
    if(same) return;

    canvases.clear();
    for(ControllerZone* real : zones)
    {
        RGBController_Setup setup = {};
        setup.zones.resize(1);
        setup.zones[0].type       = real->type();
        setup.zones[0].leds_count = real->leds_count();
        if(real->type() == ZONE_TYPE_MATRIX || real->type() == ZONE_TYPE_MATRIX_LOOP_X || real->type() == ZONE_TYPE_MATRIX_LOOP_Y)
        {
            setup.zones[0].matrix_map.Set(real->matrix_map_height(), real->matrix_map_width(), (unsigned int*)real->map());
        }

        Canvas canvas;
        canvas.real = real;
        for(int p = 0; p < PARTS; p++)
        {
            canvas.controller[p] = std::make_unique<SimController>(setup);
            canvas.zone[p]       = std::make_unique<ControllerZone>(canvas.controller[p].get(), 0, false, 100, true, false);
        }
        canvases.push_back(std::move(canvas));
    }
}

// Turns the sound of this step into a scene, pumping and lightning.
void AudioMashup::Hear(float seconds)
{
    if(const std::vector<float>* sound = AudioSignalProcessor::test_sound)
    {
        rate = 48000;
        size_t from = std::min<size_t>(heard, sound->size()), to = std::min(from + size_t(rate * seconds), sound->size());
        samples.assign(sound->begin() + from, sound->begin() + to);
        heard = to;
    }
    else if(AudioSignalProcessor::test_signal)
    {
        // The self-test's made-up sound: a 60 Hz tone with noise.
        rate = 48000;
        samples.resize(size_t(rate * seconds));
        for(float& sample : samples) sample = AudioSignalProcessor::test_level * (0.3f * std::sin(6.2831853f * 60 * (heard++ % 48000) / rate) + 0.1f * (rand() % 2001 - 1000) / 1000.f);
    }
    else AudioManager::get()->NewSamples(device, heard, samples, rate);
    ears.Step(samples, rate, seconds);

    const bool kick = ears.bass.hit, clap = ears.clap.hit;
    since_flash += seconds;
    since_kick  += seconds;

    // A clap must not use up the light change that the next kick needs.
    bool kick_soon = since_kick < 1 && kick_time - since_kick < 0.34f && kick_time - since_kick > -0.05f;
    bool flash     = since_flash >= 0.34f && (kick || (clap && !kick_soon));
    if(kick)
    {
        if(since_kick < 1) kick_time += (since_kick - kick_time) * 0.3f;
        since_kick = 0;
    }
    if(flash)
    {
        since_flash = 0;
        punch       = std::max(punch, 0.5f + 0.5f * std::max(ears.bass.force, ears.clap.force));
    }

    punch *= std::exp(-seconds / 0.18f);
    groove = std::clamp(groove + (since_flash < 1.2f ? seconds / 0.3f : -seconds), 0.f, 1.f);

    // The meters jump only on a beat. Between beats they rise gently.
    const float target[2] = { 0.1f + 0.9f * std::max({ears.clap.swing, ears.treble.swing * 0.8f, ears.bass.swing * 0.6f}),
                              0.1f + 0.9f * std::max(ears.bass.swing * 0.6f, std::min(1.f, punch)) };
    for(int i = 0; i < 2; i++)
    {
        float up = since_flash < 0.07f ? 1.f : seconds * 0.5f;
        meter[i] += target[i] > meter[i] ? std::min(up, target[i] - meter[i]) : (target[i] - meter[i]) * std::min(1.f, seconds / 0.16f);
    }

    // The clock counts through missing beats. Until it is sure, real beats are counted.
    clock.Step(ears.starts);
    const bool beat = clock.trust > 0.25f ? clock.beat : flash || (since_flash > 1 && clock.beat);
    director.Step({ears.bass.level, ears.treble.level, ears.loud, kick, clap, ears.treble.hit, &ears.spectra}, beat, seconds, Slider2Val);

    // A new lightning scene opens with a strike. Every fourth strike and strong claps hit both bars.
    const bool lightning = director.scene == MashupDirector::WHITE || director.scene == MashupDirector::COLOR;
    strike = lightning && (flash || (director.changed && since_flash > 0.07f));
    if(director.changed) strikes = 0;
    if(strike) strike_force = strikes++ % 4 == 0 || ears.clap.force > 0.8f ? 1.f : 0.6f;

    bpm_shown    = clock.trust > 0.25f ? (int)std::lround(60 / clock.period) : 0;
    showing      = director.presence > 0 ? (int)director.scene : -1;
    bass_shown   = (int)std::lround(ears.bass.swing * 5);
    treble_shown = (int)std::lround(ears.treble.swing * 5);
}

// Runs one part with the sound values that suit it.
void AudioMashup::StepPart(int part, const float* signal)
{
    std::vector<ControllerZone*> targets;
    for(Canvas& canvas : canvases)
    {
        canvas.zone[part]->reverse = canvas.real->reverse;
        targets.push_back(canvas.zone[part].get());
    }
    AudioSignalProcessor::prepared = signal;
    parts[part]->SetFPS(FPS);
    parts[part]->StepEffect(targets);
    AudioSignalProcessor::prepared = nullptr;
}

void AudioMashup::StepEffect(std::vector<ControllerZone*> zones)
{
    Hear(1.f / FPS);
    MakeCanvases(zones);

    // The meters add up 32 of the values to get their height. Lightning looks for a jump.
    float signal[256];
    auto  play = [&](int part, float value){ std::fill(signal, signal + 256, value); StepPart(part, signal); };
    const int part = director.scene;
    if(part == VU)    play(VU, meter[0] / 32);
    if(part == FLAME) play(FLAME, meter[1] / 32);
    if(part == PARTY)
    {
        // Party turns its colors by the size of a step from one value to the next. They jump on
        // the beat: some colors look much brighter, so a change in between would be another flash.
        std::fill(signal, signal + 256, 0.f);
        std::fill(signal, signal + 8, 0.015f + 0.65f * std::pow(std::min(1.f, punch), 6.f));
        StepPart(PARTY, signal);
    }
    // Lightning also runs unseen, so that old bolts are gone when it is shown again.
    play(WHITE, part == WHITE && strike ? strike_force : 0.3f);
    play(COLOR, part == COLOR && strike ? strike_force : 0.3f);

    // Party has no beat of its own, so it is pumped here. Without beats it stays even.
    const float pump  = 1.4f * (1 - groove) + (0.5f + 1.4f * std::min(1.f, punch)) * groove;
    const float light_part = director.presence * (part == PARTY ? pump : 1);

    for(Canvas& canvas : canvases)
    {
        int                   count = canvas.real->leds_count();
        std::vector<RGBColor> frame(count);
        for(int i = 0; i < count; i++)
        {
            RGBColor c    = canvas.zone[part]->GetLED(i);
            auto     byte = [&](int v){ return (unsigned char)std::clamp(v * light_part, 0.f, 255.f); };
            frame[i] = ToRGBColor(byte(RGBGetRValue(c)), byte(RGBGetGValue(c)), byte(RGBGetBValue(c)));
        }

        for(int half = 0; half < 2; half++)
        {
            int   from = half * count / 2, to = (half + 1) * count / 2;
            float light = 0, red = 0;
            for(int i = from; i < to; i++)
            {
                light += (0.2126f * RGBGetRValue(frame[i]) + 0.7152f * RGBGetGValue(frame[i]) + 0.0722f * RGBGetBValue(frame[i])) / 255 / (to - from);
                red   += RGBGetRValue(frame[i]) / 255.f / (to - from);
            }
            float part = canvas.guard[half].Step(light, red, 1.f / FPS);
            for(int i = from; i < to; i++) canvas.real->SetLED(i, part < 1 ? ColorUtils::Enlight(frame[i], part) : frame[i], Brightness, Temperature, Tint);
        }
    }
}

json AudioMashup::SaveCustomSettings()
{
    return {{"audio_settings", audio_settings_struct}};
}

void AudioMashup::LoadCustomSettings(json settings)
{
    if(settings.contains("audio_settings"))
    {
        audio_settings_struct = settings["audio_settings"];
        device = audio_settings_struct.audio_device;
        audio_settings.SetSettings(&audio_settings_struct);
        ShareAudioSettings();
    }
}
