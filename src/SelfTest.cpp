#include <set>
#include <QComboBox>
#include <QCoreApplication>
#include <deque>
#include <cmath>
#include <QDeadlineTimer>
#include <QElapsedTimer>
#include <QFile>
#include <QGridLayout>
#include <QTemporaryDir>
#include <QTextStream>
#include <QThread>
#include "EffectInfo.h"
#include "Ambient/Ambient.h"
#include "Audio/AudioManager.h"
#include "Audio/AudioSignalProcessor.h"
#include "AudioColorOptions.h"
#include "AudioLightning.h"
#include "AudioMashup.h"
#include "BarOutput.h"
#include "ColorUtils.h"
#include "EffectListManager.h"
#include "EffectManager.h"
#include "MainWindow.h"
#include "ScriptEffect.h"
#include "SelfTest.h"

struct Run
{
    std::string                         name;
    RGBEffect*                          effect;
    std::unique_ptr<OpenRGBEffectPage>  page;
    std::vector<SimDevice>              devices;
    std::unique_ptr<SimController>      split;
    std::vector<ControllerZone>         segments;
    std::set<std::vector<RGBColor>>     looks;
    bool                                lit = false;
};

static void AddSegmentedStrip(Run& run)
{
    run.split.reset(SimController::Strip("Split strip", 30, ZONE_TYPE_LINEAR));
    RGBController_Setup setup = {};
    setup.name = "Split strip";
    setup.zones.push_back(run.split->GetZone(0));
    for(unsigned int start : {0u, 12u})
    {
        segment s;
        s.type       = ZONE_TYPE_LINEAR;
        s.start_idx  = start;
        s.leds_count = start ? 18 : 12;
        setup.zones[0].segments.push_back(s);
    }
    run.split->Configure(setup);
    for(int i = 0; i < 2; i++) run.segments.emplace_back(run.split.get(), 0, i == 1, 100, true, true, i);
}

// A 2x2 GIF that cycles red, green, blue.
static QByteArray TestGif()
{
    QByteArray gif("GIF89a\x02\x00\x02\x00\xF6\x00\x00", 13);
    QByteArray palette(128 * 3, '\0');
    palette[0] = palette[4] = palette[8] = char(255);
    gif += palette;
    gif += QByteArray("\x21\xFF\x0BNETSCAPE2.0\x03\x01\x00\x00\x00", 19);
    for(char color = 0; color < 3; color++)
    {
        gif += QByteArray("\x21\xF9\x04\x00\x14\x00\x00\x00", 8);
        gif += QByteArray("\x2C\x00\x00\x00\x00\x02\x00\x02\x00\x00", 10);
        gif += QByteArray("\x07\x06\x80", 3) + QByteArray(4, color) + QByteArray("\x81\x00", 2);
    }
    return gif + ';';
}

// Input for effects that show nothing until the user configures them.
static json SettingsFor(const std::string& name, const QString& gif_path)
{
    const json colors = { 0x0000FF, 0x00FF00, 0xFF0000 };

    if(name == "CustomMarquee" || name == "Sequence") return {{"colors", colors}};
    if(name == "CustomBlink")   return {{"interval", 200}, {"pattern_list", {"Blink 1", "Marquee 1"}}};
    if(name == "GIFPlayer")     return {{"fileName", gif_path.toStdString()}};
    if(name == "Shaders")       return {{"shader_name", "rainbow.fs"}};
    if(name == "Layers")
    {
        json layer = CreateEffect("RainbowWave", "")->ToJson();
        return {{"groups", {{{"composer_fn", 0}, {"layers", {{{"composer_fn", 0}, {"effect_settings", layer}}}}}}}};
    }
    return json();
}

enum class Expect { Animated, Lit, Dark, NeedsSound, NeedsScreen };

static Expect Expected(const std::string& name)
{
    if(name == "SingleColor" || name == "Mask")                         return Expect::Lit;
    if(name == "LightsOff")                                             return Expect::Dark;
    if(name == "Ambient")                                               return Expect::NeedsScreen;
    if(name.find("Audio") != std::string::npos || name == "Flame")                         return Expect::NeedsSound;
    return Expect::Animated;
}

static void Pump(int ms)
{
    for(QDeadlineTimer end(ms); !end.hasExpired(); QThread::msleep(5)) QCoreApplication::processEvents();
}

static int TestScripts(QTextStream& out)
{
    struct Case { const char* what; const char* code; bool loads; };
    const Case cases[] =
    {
        { "valid script loads",        "function get_color() return rgb(1,2,3) end",  true  },
        { "syntax error is reported",  "function get_color(",                         false },
        { "endless loop is stopped",   "while true do end",                           false },
        { "no os access",              "os.execute('echo hi')",                       false },
        { "no io access",              "io.open('x')",                                false },
        { "no require",                "require('x')",                                false },
        { "no dofile",                 "dofile('x')",                                 false },
        { "out-of-range args are safe","rgb(-5,999,1e300) hsv(-1e300,0/0,5) audio_peak(-9,9999)", true },
    };
    int          failed = 0;
    ScriptEffect effect;
    for(const Case& c : cases)
    {
        bool ok = effect.RunScript(c.code).empty() == c.loads;
        failed += !ok;
        out << (ok ? "ok    " : "FAIL  ") << "script: " << c.what << "\n";
    }
    return failed;
}

static int TestBarLimit(QTextStream& out)
{
    int failed = 0;
    for(RGBColor color : {ToRGBColor(255,255,255), ToRGBColor(255,0,0), ToRGBColor(10,200,90), ToRGBColor(3,2,1), (RGBColor)0})
    {
        for(double limit : {0.0, 0.05, 0.25, 1.0})
        {
            std::vector<RGBColor> before(BarProtocol::LEDS, color), after = BarProtocol::Limit(before, limit);
            bool ok = BarProtocol::Load(after) <= limit && (BarProtocol::Load(before) > limit || after == before);
            if(!ok) out << "FAIL  bar power limit " << limit << " color " << color << "\n";
            failed += !ok;
        }
    }
    if(!failed) out << "ok    bar power limit is never exceeded\n";
    return failed;
}

// Uses a fake device: nothing here opens the real bars.
static int TestBarOutput(QTextStream& out)
{
    const std::vector<RGBColor> white(BarProtocol::LEDS, 0xFFFFFF), black(BarProtocol::LEDS, 0);
    const BarProtocol::Frame    limited = BarProtocol::Encode(BarProtocol::Limit(white, BarOutput::MAX_LOAD));
    const BarProtocol::Frame    off     = BarProtocol::Encode(black);
    int  failed = 0;
    auto check  = [&](const char* what, bool ok)
    {
        failed += !ok;
        out << (ok ? "ok    " : "FAIL  ") << "bar output: " << what << "\n";
    };

    std::vector<BarProtocol::Frame> sent;
    BarOutput bars;
    check("off until started", !bars.Running());

    bars.StartWith([&]{ return white; }, [&](const BarProtocol::Frame& f){ sent.push_back(f); return true; });
    QThread::msleep(1000);
    bars.Stop();
    size_t count = sent.size(), colored = std::count(sent.begin(), sent.end(), limited);
    check("full white is cut to the hard limit", colored > 0 && colored + 10 == count);
    check("ends with 10 black frames", count > 10 && std::count(sent.end() - 10, sent.end(), off) == 10);
    check("at most 60 frames a second", count <= 72);
    QThread::msleep(100);
    check("nothing is sent after stopping", sent.size() == count && !bars.Running() && bars.Error().empty());

    int writes = 0;
    bars.StartWith([&]{ return white; }, [&](const BarProtocol::Frame&){ return ++writes < 3; });
    QThread::msleep(300);
    check("stops at the first failed write", writes == 3 && !bars.Running() && !bars.Error().empty());
    return failed;
}

// Ambient's speed modes must set the capture rate and smoothness, and follow changes to them.
static int TestSpeedModes(QTextStream& out)
{
    std::unique_ptr<RGBEffect> effect(CreateEffect("Ambient", "Ambient"));
    QComboBox*                 box = effect->findChild<QComboBox*>("speed_mode");
    auto is = [&](int index, int framerate, int smoothness)
    {
        json s = effect->SaveCustomSettings();
        return box->currentIndex() == index && s["framerate"] == framerate && s["smoothness"] == smoothness;
    };

    bool ok = box && box->count() == 4 && is(1, 45, 60);
    if(ok)
    {
        emit box->activated(0);
        ok &= is(0, 30, 70);
        emit box->activated(2);
        ok &= is(2, 60, 50);
        effect->LoadCustomSettings({{"smoothness", 80}});
        ok &= is(3, 60, 80);
        effect->LoadCustomSettings({{"framerate", 45}, {"smoothness", 60}});
        ok &= is(1, 45, 60);
    }
    out << (ok ? "ok    " : "FAIL  ") << "Ambient speed modes\n";
    return !ok;
}

// Feeds Ambient made-up flashes in memory, as a 60 Hz screen would show them. Nothing flashes for real.
static int TestFlashes(QTextStream& out)
{
    Ambient ambient;
    std::unique_ptr<SimController> bars(SimController::Bars());
    ControllerZone zone(bars.get(), 0, false, 100, true, false);
    QImage white(160, 90, QImage::Format_RGB32), black(160, 90, QImage::Format_RGB32), grey(160, 90, QImage::Format_RGB32);
    white.fill(Qt::white);
    black.fill(Qt::black);
    grey.fill(QColor(120, 120, 120));

    struct Swing { int low, high; double limited_low, limited_high; };
    auto play = [&](int on, int off, double limit)
    {
        for(int i = 0; i < 60; i++) { ambient.AddImage(black); ambient.StepEffect({&zone}); }
        Swing s = { 255, 0, 1, 0 };
        for(int i = 0; i < 60; i++)
        {
            ambient.AddImage(i % (on + off) < on ? white : black);
            ambient.StepEffect({&zone});
            if(i < on + off) continue;
            std::vector<RGBColor> leds(BarProtocol::LEDS);
            for(unsigned int l = 0; l < leds.size(); l++) leds[l] = bars->GetColor(l);
            int    level   = RGBGetRValue(leds[0]);
            double limited = BarProtocol::Load(BarProtocol::Limit(leds, limit));
            s = { std::min(s.low, level), std::max(s.high, level), std::min(s.limited_low, limited), std::max(s.limited_high, limited) };
        }
        return s;
    };

    int failed = 0;
    for(int smoothness : {70, 60, 50})
        for(bool follow : {false, true})
        {
            ambient.LoadCustomSettings({{"smoothness", smoothness}, {"follow_flashes", follow}});
            Swing strobe = play(3, 3, 0.10), single = play(1, 11, 0.10), higher = play(3, 3, 0.50);
            bool  ok     = !follow || (strobe.high > 245 && strobe.low < 40 && single.high > 245);
            failed += !ok;
            out << (ok ? "ok    " : "FAIL  ") << "flashes: smoothness " << smoothness << (follow ? " following" : " plain    ")
                << "  10 a second " << strobe.low << "-" << strobe.high << "  one frame peak " << single.high
                << "  sent at 10% limit " << QString::number(strobe.limited_low * 100, 'f', 0) << "-" << QString::number(strobe.limited_high * 100, 'f', 0)
                << "%, at 50% limit " << QString::number(higher.limited_low * 100, 'f', 0) << "-" << QString::number(higher.limited_high * 100, 'f', 0) << "%\n";
        }

    // Small changes must still be smoothed, and Brightness must scale the result exactly.
    ambient.LoadCustomSettings({{"smoothness", 60}, {"follow_flashes", true}, {"mode", 1}});
    for(int i = 0; i < 60; i++) { ambient.AddImage(grey); ambient.StepEffect({&zone}); }
    grey.fill(QColor(140, 140, 140));
    ambient.AddImage(grey);
    ambient.StepEffect({&zone});
    int  soft = RGBGetRValue(bars->GetColor(0));
    ambient.SetBrightness(50);
    for(int i = 0; i < 60; i++) ambient.StepEffect({&zone});
    int  half = RGBGetRValue(bars->GetColor(0));
    bool ok   = soft > 122 && soft < 135 && half == 70;
    failed += !ok;
    out << (ok ? "ok    " : "FAIL  ") << "flashes: small changes stay smooth (" << soft << "), half brightness is exact (" << half << ")\n";
    return failed;
}

static int TestAudioLightning(QTextStream& out)
{
    int  failed = 0;
    auto check  = [&](const char* what, bool ok)
    {
        failed += !ok;
        out << (ok ? "ok    " : "FAIL  ") << "Audio Lightning: " << what << "\n";
    };

    // 10 s at 60 steps a second: a bass hit that dies away, repeated.
    auto count = [](int steps_between, float height, float max_per_second)
    {
        BeatDetector beats;
        int          found = 0;
        for(int i = 0; i < 600; i++) found += beats.Step(0.05f + height * std::pow(0.8f, i % steps_between), 1 / 60.f, 60, max_per_second);
        return found;
    };
    int normal = count(30, 0.5f, 3), fast = count(6, 0.5f, 3), steady = count(600, 0, 3);
    check("finds every beat at 120 a minute", normal >= 19 && normal <= 20);
    check("never strikes more often than allowed", fast > 10 && fast <= 30);
    check("a steady hum is not a beat", steady <= 1);

    AudioLightning effect;
    std::unique_ptr<SimController> bars(SimController::Bars());
    ControllerZone zone(bars.get(), 0, false, 100, true, false);
    auto level = [&](unsigned int led){ RGBColor c = bars->GetColor(led); return (int)std::max({RGBGetRValue(c), RGBGetGValue(c), RGBGetBValue(c)}); };
    const unsigned int left_top = BarProtocol::LEDS_PER_BAR - 1, right_top = BarProtocol::LEDS_PER_BAR;

    AudioSignalProcessor::test_signal = true;
    AudioSignalProcessor::test_level  = 0.f;
    int quiet = 0;
    for(int i = 0; i < 120; i++) { effect.StepEffect({&zone}); quiet = std::max(quiet, level(left_top)); }
    check("dark when it is silent", quiet == 0);

    AudioSignalProcessor::test_level = 1.f;
    bool strike = false, top_first = false;
    for(int i = 0; i < 1200; i++)
    {
        effect.StepEffect({&zone});
        strike    |= std::max(level(left_top), level(right_top)) > 80;
        top_first |= (level(left_top) > 80 && level(0) < 40) || (level(right_top) > 80 && level(BarProtocol::LEDS - 1) < 40);
    }
    check("strikes when there is a beat", strike);
    check("bolts start at the top", top_first);

    AudioSignalProcessor::test_level = 0.f;
    for(int i = 0; i < 180; i++) effect.StepEffect({&zone});
    check("fades to dark afterwards", level(left_top) == 0 && level(right_top) == 0 && level(0) == 0);

    AudioSignalProcessor::test_signal = false;
    AudioSignalProcessor::test_level  = 1.f;
    return failed;
}

// Counts flashes the way web accessibility rules do: a rise and a fall of at
// least 10% of full light. Three or fewer in any second is considered safe.
struct FlashCounter
{
    void Step(double level, double now, double swing)
    {
        if(first) { low = high = level; first = false; }
        if(rising) { high = std::max(high, level); if(level < high - swing) { Turn(now); low  = level; } }
        else       { low  = std::min(low, level);  if(level > low + swing)  { Turn(now); high = level; } }
        while(!turns.empty() && turns.front() < now - 1) turns.pop_front();
        worst = std::max(worst, (int)turns.size() / 2);
    }

    int worst = 0;      // flashes in the worst second

private:
    void Turn(double now) { turns.push_back(now); rising = !rising; }

    std::deque<double>  turns;
    double              low = 0, high = 0;
    bool                first = true, rising = false;
};

// A made-up drum machine. Times are in beats; volume scales everything.
struct Drums
{
    bool  kick = false, clap = false, hat = false, pad = false, drone = false;
    float volume = 1, bpm = 120;
    double now = 0;                 // seconds
    float last_noise = 0, last_edge = 0;

    std::vector<float> Next(int count)
    {
        std::vector<float> out(count);
        for(float& sample : out)
        {
            double beat  = now * bpm / 60;
            float  noise = (rand() % 2001 - 1000) / 1000.f, edge = noise - last_noise, hiss = edge - last_edge;
            last_noise = noise;
            last_edge  = edge;
            auto   since = [&](double every, double offset){ double t = std::fmod(beat - offset, every); return t < 0 ? 9.f : float(t * 60 / bpm); };
            float  k = since(1, 0), c = since(2, 1), h = since(0.5, 0.25), x = 0;
            if(kick)  x += 0.6f * std::exp(-k / 0.1f) * std::sin(6.2831853f * (55 * k + 3 * (1 - std::exp(-k / 0.02f))));
            if(clap)  x += 0.35f * std::exp(-c / 0.06f) * noise;
            if(hat)   x += 0.05f * std::exp(-h / 0.03f) * hiss;
            if(pad)   x += 0.05f * (std::sin(6.2831853f * std::fmod(220 * now, 1.0)) + std::sin(6.2831853f * std::fmod(330 * now, 1.0)));
            if(drone) x += 0.2f * std::sin(6.2831853f * std::fmod(45 * now, 1.0));
            sample = x * volume;
            now   += 1 / 48000.0;
        }
        return out;
    }
};

static int TestMusicEars(QTextStream& out)
{
    int failed = 0;
    struct Hits { int bass = 0, clap = 0, treble = 0; };
    // 20 s at 120 beats a minute: 40 kicks, 20 claps, 80 hats. The first 2 s are not counted.
    auto count = [](Drums drums)
    {
        MusicEars ears;
        Hits      hits;
        for(int i = 0; i < 1320; i++)
        {
            ears.Step(drums.Next(800), 48000, 1 / 60.f);
            if(i < 120) continue;
            hits.bass += ears.bass.hit; hits.clap += ears.clap.hit; hits.treble += ears.treble.hit;
        }
        return hits;
    };
    auto check = [&](const QString& what, Hits h, bool ok)
    {
        failed += !ok;
        out << (ok ? "ok    " : "FAIL  ") << "sound: " << what << " (bass " << h.bass << ", clap " << h.clap << ", treble " << h.treble << ")\n";
    };
    auto near_to = [](int n, int want){ return std::abs(n - want) <= 1 + want / 20; };

    Drums d;
    d.kick = true;
    Hits h = count(d);
    check("40 kicks are bass, not treble", h, near_to(h.bass, 40) && h.treble <= 2);
    d.drone = true;
    h = count(d);
    check("40 kicks over a steady bass tone", h, near_to(h.bass, 40));
    d = Drums(); d.hat = true;
    h = count(d);
    check("80 hats are treble, not bass", h, near_to(h.treble, 80) && h.bass <= 2);
    d = Drums(); d.clap = d.pad = true;
    h = count(d);
    check("20 claps over a melody", h, near_to(h.clap, 20) && h.bass <= 2);
    for(float volume : {1.f, 0.1f, 0.01f})
    {
        d = Drums(); d.kick = d.clap = d.hat = d.pad = true; d.volume = volume;
        h = count(d);
        check(QString("all drums at volume %1%").arg(volume * 100), h, near_to(h.bass, 40) && near_to(h.clap, 20) && h.treble >= 60 && h.treble <= 104);
    }
    d = Drums(); d.pad = d.drone = true;
    h = count(d);
    check("a steady sound has no hits", h, h.bass + h.clap + h.treble <= 2);
    return failed;
}

static int TestAudioMashup(QTextStream& out)
{
    int  failed = 0;
    auto check  = [&](const QString& what, bool ok)
    {
        failed += !ok;
        out << (ok ? "ok    " : "FAIL  ") << "Audio Mashup: " << what << "\n";
    };

    // Tempo: a drum loop at different speeds. The clock may only be off by 2%.
    for(int bpm : {80, 100, 120, 128, 140, 174})
    {
        MusicEars ears;
        BeatClock clock;
        Drums     loop;
        loop.kick = loop.clap = loop.hat = loop.pad = true;
        loop.bpm  = bpm;
        int beats = 0, on_time = 0;
        for(int i = 0; i < 30 * 60; i++)
        {
            ears.Step(loop.Next(800), 48000, 1 / 60.f);
            clock.Step(ears.starts);
            if(i < 600 || !clock.beat) continue;
            double off = loop.now * bpm / 60;
            off = std::abs(off - std::round(off)) * 60 / bpm;
            beats++;
            on_time += off < 0.06;
        }
        float heard = 60 / clock.period;
        check(QString("tempo %1 heard as %2, %3 of %4 beats on time").arg(bpm).arg(heard, 0, 'f', 1).arg(on_time).arg(beats),
              std::abs(heard - bpm) < bpm * 0.02f && on_time > beats * 0.9f);
    }

    // A made-up dance track through the whole analysis, at three volumes.
    // 15 s full, 8 s without drums, then the drop. All repeated 4 times.
    for(float volume : {1.f, 0.1f, 0.01f})
    {
        MusicEars      ears;
        BeatClock      clock;
        MashupDirector director;
        Drums          track;
        track.volume = volume;
        float shown[5] = {}, worst_drop = 0, worst_break = 0, longest = 0, held = 0, drop = 9, stop = 9;
        int   changes = 0, silent = 0, steps = 0, repeats = 0;
        for(int i = 0; i < 4 * 38 * 60; i++)
        {
            float t     = std::fmod(i / 60.f, 38.f);
            bool  drums = t < 15 || t >= 23;
            track.kick = track.clap = track.drone = drums;
            track.pad  = track.hat = true;
            ears.Step(track.Next(800), 48000, 1 / 60.f);
            clock.Step(ears.starts);
            director.Step({ears.bass.level, ears.treble.level, ears.loud, ears.bass.hit, ears.clap.hit, ears.treble.hit, &ears.spectra},
                          clock.trust > 0.25f ? clock.beat : ears.bass.hit, 1 / 60.f, 16);
            shown[director.scene]++;
            steps++;
            changes += director.changed;
            held     = director.changed ? 0 : held + 1 / 60.f;
            longest  = std::max(longest, held);
            if(i > 60) silent += director.presence < 1;
            if(t < 0.01f) drop = stop = 9;
            if((director.scene == MashupDirector::VU || director.scene == MashupDirector::PARTY) && t >= 15.5f && t < 23) stop = std::min(stop, t - 15);
            if(director.changed && director.reason == MashupDirector::DROP && t >= 23)            drop = std::min(drop, t - 23);
            if(t > 37.98f) { worst_drop = std::max(worst_drop, drop); worst_break = std::max(worst_break, stop); }
        }
        float least = *std::min_element(shown, shown + 5) * 100 / steps, most = *std::max_element(shown, shown + 5) * 100 / steps;
        check(QString("track at volume %1%: calm scene %2 s into the break, drop after %3 s").arg(volume * 100).arg(worst_break, 0, 'f', 1).arg(worst_drop, 0, 'f', 2), worst_break < 2 && worst_drop < 0.6f && silent == 0);
        check(QString("every effect gets a turn: %1% to %2% of the time, %3 changes, longest %4 s").arg(least, 0, 'f', 0).arg(most, 0, 'f', 0).arg(changes).arg(longest, 0, 'f', 1), least >= 8 && most <= 40 && longest < 12);
    }

    // The same loop for 3 minutes, and only a melody without any drums.
    for(bool drums : {true, false})
    {
        const char*               what = drums ? "an unchanging loop" : "a melody without drums";
        Drums                     track;
        track.kick = track.clap = track.hat = drums;
        track.pad  = true;
        const std::vector<float>  sound = track.Next(48000 * 180);
        AudioSignalProcessor::test_sound = &sound;
        AudioMashup    mashup;
        std::unique_ptr<SimController> pair(SimController::Bars());
        ControllerZone both(pair.get(), 0, false, 100, true, false);
        int            shown[5] = {}, dark = 0;
        for(int i = 0; i < 180 * 60; i++)
        {
            mashup.StepEffect({&both});
            if(i < 60) continue;
            int light = 0;
            for(unsigned int l = 0; l < BarProtocol::LEDS; l++) light = std::max<int>({light, (int)RGBGetRValue(pair->GetColor(l)), (int)RGBGetGValue(pair->GetColor(l)), (int)RGBGetBValue(pair->GetColor(l))});
            if(mashup.Showing() >= 0) shown[mashup.Showing()]++;
            dark = light < 5 ? dark + 1 : 0;
            if(dark > 60) break;
        }
        AudioSignalProcessor::test_sound = nullptr;
        QStringList text;
        for(int s : shown) text << QString::number(s / 108.0, 'f', 0) + "%";
        bool fair = *std::max_element(shown, shown + 5) < 10800 * (drums ? 0.35 : 0.5) && *std::min_element(shown, shown + (drums ? 5 : 3)) > 10800 * 0.08;
        check(QString("%1 rotates (VU, Party, Flame, white, colored: %2)").arg(what, text.join(" ")), fair);
        check(QString("%1 is never dark for a second").arg(what), dark <= 60);
    }

    // Flashing on the bars, with steady beats and with a burst of noise. Slow, normal and absurd speeds.
    for(int bpm : {60, 128, 175, 300, 480})
    {
        AudioMashup    mashup;
        std::unique_ptr<SimController> pair(SimController::Bars());
        ControllerZone both(pair.get(), 0, false, 100, true, false);
        FlashCounter   counters[4];
        AudioSignalProcessor::test_signal = true;
        for(int i = 0; i < 60 * 60; i++)
        {
            double t = i / 60.0;
            AudioSignalProcessor::test_level = std::fmod(t * bpm / 60, 1.0) < 0.25 ? 1.f : 0.f;
            mashup.StepEffect({&both});
            for(int bar = 0; bar < 2; bar++)
            {
                double light = 0, red = 0;
                for(unsigned int l = 0; l < BarProtocol::LEDS_PER_BAR; l++)
                {
                    RGBColor c = pair->GetColor(bar * BarProtocol::LEDS_PER_BAR + l);
                    light += 0.2126 * RGBGetRValue(c) + 0.7152 * RGBGetGValue(c) + 0.0722 * RGBGetBValue(c);
                    red   += RGBGetRValue(c);
                }
                counters[bar * 2].Step(light / 255 / BarProtocol::LEDS_PER_BAR, t, 0.10);
                counters[bar * 2 + 1].Step(red / 255 / BarProtocol::LEDS_PER_BAR, t, 0.20);
            }
        }
        int light = std::max(counters[0].worst, counters[2].worst), red = std::max(counters[1].worst, counters[3].worst);
        check(QString("%1 beats a minute flash at most 3 times a second (light %2, red %3)").arg(bpm).arg(light).arg(red), std::max(light, red) <= 3);
    }

    // A drum track with every sound: no scene may go dark while it plays.
    {
        Drums track;
        track.kick = track.clap = track.hat = track.pad = true;
        const std::vector<float> sound = track.Next(48000 * 60);
        AudioSignalProcessor::test_signal = false;
        AudioSignalProcessor::test_sound  = &sound;
        AudioMashup    mashup;
        std::unique_ptr<SimController> pair(SimController::Bars());
        ControllerZone both(pair.get(), 0, false, 100, true, false);
        int            darkest[5] = {255, 255, 255, 255, 255};
        std::set<int>  hues;
        for(int i = 0; i < 60 * 60; i++)
        {
            mashup.StepEffect({&both});
            int scene = mashup.Showing(), brightest = 0;
            for(unsigned int l = 0; l < BarProtocol::LEDS; l++)
            {
                RGBColor c = pair->GetColor(l);
                brightest = std::max({ brightest, (int)RGBGetRValue(c), (int)RGBGetGValue(c), (int)RGBGetBValue(c) });
            }
            if(i < 60 || scene < 0) continue;
            darkest[scene] = std::min(darkest[scene], brightest);
            QColor middle(RGBGetRValue(pair->GetColor(12)), RGBGetGValue(pair->GetColor(12)), RGBGetBValue(pair->GetColor(12)));
            if(scene == MashupDirector::PARTY && middle.value() > 60) hues.insert(middle.hue() / 60);
        }
        AudioSignalProcessor::test_sound = nullptr;
        check(QString("never dark while music plays (darkest VU %1, Party %2, Flame %3 of 255)").arg(darkest[0]).arg(darkest[1]).arg(darkest[2]), std::min({darkest[0], darkest[1], darkest[2]}) > 40);
        check(QString("Party changes its colors (%1 of 6 color groups)").arg(hues.size()), hues.size() >= 4);
    }

    AudioMashup effect;
    std::unique_ptr<SimController> bars(SimController::Bars()), strip(SimController::Strip("Strip", 30, ZONE_TYPE_LINEAR));
    ControllerZone zone(bars.get(), 0, false, 100, true, false), strip_zone(strip.get(), 0, false, 100, true, false);
    auto brightest = [&]
    {
        int high = 0;
        for(SimController* c : {bars.get(), strip.get()})
            for(unsigned int i = 0; i < c->GetLEDCount(); i++)
                high = std::max<int>({high, (int)RGBGetRValue(c->GetColor(i)), (int)RGBGetGValue(c->GetColor(i)), (int)RGBGetBValue(c->GetColor(i))});
        return high;
    };

    AudioSignalProcessor::test_signal = true;
    AudioSignalProcessor::test_level  = 0.f;
    int quiet = 0;
    for(int i = 0; i < 120; i++) { effect.StepEffect({&zone, &strip_zone}); quiet = std::max(quiet, brightest()); }
    AudioSignalProcessor::test_level  = 1.f;
    int lit = 0;
    QElapsedTimer time;
    time.start();
    for(int i = 0; i < 1800; i++) { effect.StepEffect({&zone, &strip_zone}); lit += brightest() > 60; }
    double ms = time.nsecsElapsed() / 1e6 / 1800;
    AudioSignalProcessor::test_level  = 0.f;
    for(int i = 0; i < 300; i++) effect.StepEffect({&zone, &strip_zone});
    check("dark in silence, before and after", quiet == 0 && brightest() == 0);
    check(QString("lit while music plays (%1% of the time)").arg(lit * 100 / 1800), lit > 1500);
    check(QString("fast enough (%1 ms of the 16.7 ms per frame)").arg(ms, 0, 'f', 2), ms < 5);
    check("never writes outside the LEDs", bars->BadWrites() == 0 && strip->BadWrites() == 0);
    AudioSignalProcessor::test_signal = false;
    AudioSignalProcessor::test_level  = 1.f;
    return failed;
}

// At low volume the VU Meter must light only the top of the bars, and Flame only the bottom.
static int TestFlame(QTextStream& out)
{
    EffectManager* manager = EffectManager::Get();
    AudioSignalProcessor::test_signal = true;
    AudioSignalProcessor::test_level  = 0.04f;

    RGBColor bottom[2] = {}, top[2] = {};
    json     default_colors;
    for(int flame = 0; flame < 2; flame++)
    {
        const char*               name   = flame ? "Flame" : "AudioVUMeter";
        RGBEffect*                effect = CreateEffect(name, name);
        OpenRGBEffectPage         page(nullptr, effect);
        if(flame) default_colors = effect->SaveCustomSettings()["color_options"];
        effect->LoadCustomSettings({{"color_options", {{"mode", 0}}}});
        std::unique_ptr<SimController> bars(SimController::Bars());
        ControllerZone            zone(bars.get(), 0, false, 100, true, false);
        manager->Assign({&zone}, effect);
        manager->SetEffectActive(effect);
        Pump(1000);
        manager->SetEffectUnActive(effect);
        manager->RemoveMapping(effect);
        std::vector<RGBColor> leds = bars->Snapshot();
        bottom[flame] = leds[0];            // the left bar runs from bottom to top
        top[flame]    = leds[BarProtocol::LEDS_PER_BAR - 1];
    }
    AudioSignalProcessor::test_signal = false;
    AudioSignalProcessor::test_level  = 1.f;

    bool ok = top[0] && !bottom[0] && bottom[1] && !top[1] && bottom[1] == top[0];
    ok &= default_colors["mode"] == 1 && default_colors["colors"].size() == 3 && default_colors["colors"][0] == ToRGBColor(255, 0, 0);
    out << (ok ? "ok    " : "FAIL  ") << "Flame is the VU Meter upside down, with fire colors\n";
    return !ok;
}

// Runs the audio effects on a made-up signal and checks the colors that reach the LEDs.
static int TestAudioColors(QTextStream& out)
{
    const RGBColor red = ToRGBColor(255, 0, 0), green = ToRGBColor(0, 255, 0), blue = ToRGBColor(0, 0, 255);
    const char*    names[] = { "AudioBubbles", "AudioParty", "AudioSine", "AudioStar", "AudioSync", "AudioVUMeter", "AudioVisualizer", "Flame", "AudioLightning" };
    EffectManager* manager = EffectManager::Get();
    int            failed  = 0;

    struct Item
    {
        RGBEffect*                         effect;
        std::unique_ptr<OpenRGBEffectPage> page;
        std::vector<SimDevice>             devices = MakeSimDevices();
        bool lit = false, pure_blue = true, no_blue = true, reddish = false, greenish = false, bluish = false;
    };

    AudioSignalProcessor::test_signal = true;
    for(const char* mode : {"default", "blue", "red+green", "random"})
    {
        std::string        what = mode;
        std::vector<Item>  items;
        for(const char* name : names)
        {
            Item item;
            item.effect = CreateEffect(name, name);
            item.page   = std::make_unique<OpenRGBEffectPage>(nullptr, item.effect);

            json options = {{"mode", what == "default" ? 0 : what == "random" ? 2 : 1}, {"seconds", 1}};
            std::vector<RGBColor> colors = what == "blue" ? std::vector<RGBColor>{blue, blue} : std::vector<RGBColor>{red, green};
            options["colors"] = colors;
            json settings = {{"color_options", options}, {"color_change_speed", 100}};
            if(std::string(name) == "AudioBubbles" && what != "default") settings["colors"] = colors;
            item.effect->LoadCustomSettings(settings);
            item.effect->SetSlider2Val(50);

            json saved = item.effect->SaveCustomSettings()["color_options"];
            if(saved["seconds"] != 1 || (std::string(name) != "AudioBubbles" && saved != options))
            {
                failed++;
                out << "FAIL  audio colors: " << name << " did not keep its settings\n";
            }
            items.push_back(std::move(item));
        }
        for(Item& item : items)
        {
            std::vector<ControllerZone*> zones;
            for(SimDevice& d : item.devices) zones.push_back(d.zone.get());
            manager->Assign(zones, item.effect);
            manager->SetEffectActive(item.effect);
        }
        for(QDeadlineTimer end(4000); !end.hasExpired();)
        {
            Pump(50);
            for(Item& item : items)
                for(SimDevice& d : item.devices)
                    for(RGBColor c : d.controller->Snapshot())
                    {
                        int r = RGBGetRValue(c), g = RGBGetGValue(c), b = RGBGetBValue(c);
                        item.lit       |= c != 0;
                        item.pure_blue &= r == g && b >= r;                 // white flashes are allowed
                        item.no_blue   &= b <= std::min(r, g) + 2;
                        item.reddish   |= r > g + 60 && r > b + 60;
                        item.greenish  |= g > r + 60 && g > b + 60;
                        item.bluish    |= b > r + 60;
                    }
        }
        for(size_t i = 0; i < items.size(); i++)
        {
            Item& item = items[i];
            manager->SetEffectUnActive(item.effect);
            manager->RemoveMapping(item.effect);
            bool ok = item.lit;
            if(what == "default" || what == "random") ok &= !(item.pure_blue && item.bluish);
            if(what == "blue")      ok &= item.pure_blue && item.bluish;
            if(what == "red+green") ok &= item.no_blue && item.reddish && item.greenish;
            failed += !ok;
            out << (ok ? "ok    " : "FAIL  ") << "audio colors: " << names[i] << " " << mode;
            if(!ok) out << " lit=" << item.lit << " pure_blue=" << item.pure_blue << " no_blue=" << item.no_blue
                        << " red=" << item.reddish << " green=" << item.greenish << " blue=" << item.bluish;
            out << "\n";
            item.page.reset();
        }
        out.flush();
    }
    AudioSignalProcessor::test_signal = false;

    // Random colors must be strong: never almost white, cyan or yellow, also where two of them blend.
    int            pale = 0, yellow = 0;
    std::set<int>  hues;
    for(int i = 0; i < 5000; i++)
    {
        hsv_t hsv = ColorUtils::RandomHSVColor();
        pale   += ColorUtils::LooksPale(RGBColor(hsv2rgb(&hsv)));
        yellow += hsv.hue > 40 && hsv.hue < 90;
        hues.insert(hsv.hue / 30);
    }
    for(int i = 0; i < 2000; i++)
    {
        QWidget            box;
        new QGridLayout(&box);
        AudioColorOptions* pair = new AudioColorOptions(&box);
        pair->Load({{"mode", 2}});
        pair->Step();
        for(int p = 0; p <= 20; p++) pale += ColorUtils::LooksPale(pair->Gradient(p / 20.f));
    }
    failed += pale || yellow || hues.size() < 7;
    out << (pale || yellow || hues.size() < 7 ? "FAIL  " : "ok    ") << "random colors are never pale (" << pale << " pale, " << yellow << " yellow, " << hues.size() << " of 12 hue groups used)\n";

    // Random colors must change by themselves, and stay steady in between.
    QWidget            host;
    new QGridLayout(&host);
    AudioColorOptions* options = new AudioColorOptions(&host);
    options->Load({{"mode", 2}, {"seconds", 1}});
    options->Step();
    RGBColor first = options->Gradient(0);
    QThread::msleep(500);
    options->Step();
    bool steady = options->Gradient(0) == first;
    std::set<RGBColor> later;
    for(int i = 0; i < 30; i++)
    {
        QThread::msleep(100);
        options->Step();
        later.insert(options->Gradient(0));
    }
    bool ok = steady && later.size() > 2;
    failed += !ok;
    out << (ok ? "ok    " : "FAIL  ") << "audio colors: random colors change on time\n";
    return failed;
}

static int TestWindow(QTextStream& out)
{
    int  failed = 0;
    auto check  = [&](const char* what, bool ok)
    {
        failed += !ok;
        out << (ok ? "ok    " : "FAIL  ") << "window: " << what << "\n";
        out.flush();
    };

    QStringList missing;
    for(auto& [category, effects] : EffectListManager::get()->GetCategorizedEffects())
        for(const effect_names& effect : effects)
            if(EffectSummary(QString::fromStdString(effect.classname)).isEmpty()) missing << QString::fromStdString(effect.classname);
    check("every effect has a description", missing.isEmpty());
    if(!missing.isEmpty()) out << "      missing: " << missing.join(", ") << "\n";

    MainWindow window;
    check("starts without sending, at 10% power", !window.SendingToBars() && window.PowerLimit() == 10);

    // Settings must come back after visiting another effect, and go away on Reset.
    const std::vector<RGBColor> green = { ToRGBColor(0, 255, 0) };
    window.SelectEffect("SingleColor");
    window.Current()->SetBrightness(40);
    window.Current()->SetUserColors(green);
    window.SelectEffect("Flame");
    window.Current()->SetSpeed(window.Current()->GetSpeed() + 1);
    window.SelectEffect("SingleColor");
    check("remembers settings", window.Current()->GetBrightness() == 40 && window.Current()->GetUserColors() == green);
    window.ResetEffect();
    check("Reset restores the defaults", window.Current()->GetBrightness() == 100 && window.Current()->GetUserColors() != green);

    window.Filter("fire");
    check("search finds descriptions", window.VisibleEffects().contains("Flame") && window.VisibleEffects().size() < 5);
    window.Filter("");
    int        before = window.VisibleEffects().size();
    RGBEffect* same   = window.Current();
    window.SetFavorite("Flame", true);
    check("favorites come first", window.VisibleEffects().size() == before + 1 && window.VisibleEffects().first() == "Flame");
    check("changing favorites keeps the effect running", window.Current() == same);
    window.SetFavorite("Flame", false);
    check("favorites can be removed", window.VisibleEffects().size() == before);
    check("still not sending", !window.SendingToBars());

    // Settings on disk, in a temporary folder. The sound device is found again by name.
    QTemporaryDir      folder;
    std::vector<char*> sounds = AudioManager::get()->GetAudioDevices();
    int                last   = (int)sounds.size() - 1;
    Memory             saved;
    saved.on_disk     = true;
    saved.file        = folder.filePath("window.json").toStdString();
    saved.favorites   = {"Flame"};
    saved.last_effect = "Ambient";
    saved.settings["Flame"] = {{"Brightness", 55}, {"CustomSettings", {{"audio_settings", {{"audio_device", last}}}}}};
    saved.Save();

    Memory loaded;
    loaded.on_disk = true;
    loaded.file    = saved.file;
    loaded.Load();
    check("settings survive a restart", loaded.favorites == saved.favorites && loaded.last_effect == "Ambient" && loaded.settings["Flame"]["Brightness"] == 55
          && (last < 0 || std::string(sounds[loaded.settings["Flame"]["CustomSettings"]["audio_settings"]["audio_device"].get<int>()]) == sounds[last]));

    { QFile damaged(QString::fromStdString(saved.file)); damaged.open(QIODevice::WriteOnly); damaged.write("{ not json"); }
    Memory empty;
    empty.on_disk = true;
    empty.file    = saved.file;
    empty.Load();
    check("a damaged file is ignored", empty.favorites.empty() && empty.settings.empty());
    return failed;
}

int RunSelfTest(const QString& report_path, bool only_sound)
{
    QFile file(report_path);
    if(!file.open(QIODevice::WriteOnly | QIODevice::Text)) return -1;
    QTextStream out(&file);

    if(only_sound)
    {
        int bad = TestMusicEars(out) + TestAudioMashup(out);
        out << "failed=" << bad << "\n";
        return bad;
    }

    int              failed = TestScripts(out) + TestBarLimit(out) + TestBarOutput(out) + TestAudioColors(out) + TestFlame(out) + TestSpeedModes(out) + TestFlashes(out) + TestAudioLightning(out) + TestMusicEars(out) + TestAudioMashup(out) + TestWindow(out);
    EffectManager*   manager = EffectManager::Get();
    std::vector<effect_names> all;
    for(auto& [category, effects] : EffectListManager::get()->GetCategorizedEffects())
        all.insert(all.end(), effects.begin(), effects.end());

    QTemporaryDir temp;
    QString       gif_path = temp.filePath("test.gif");
    {
        QFile gif(gif_path);
        if(gif.open(QIODevice::WriteOnly)) gif.write(TestGif());
    }

    // Small groups: effects share one lock, so running all at once starves them.
    const size_t group = 8;
    for(size_t first = 0; first < all.size(); first += group)
    {
        std::vector<std::unique_ptr<Run>> runs;
        for(size_t i = first; i < std::min(first + group, all.size()); i++)
        {
            // Flushed so a crash names the effect that caused it.
            out << "start " << QString::fromStdString(all[i].classname) << "\n";
            out.flush();

            auto run = std::make_unique<Run>();
            run->name    = all[i].classname;
            run->effect  = CreateEffect(all[i].classname, all[i].ui_name);
            json settings = SettingsFor(run->name, gif_path);
            if(!settings.is_null()) run->effect->LoadCustomSettings(settings);
            // The page applies slider limits and defaults, as in the real app.
            run->page    = std::make_unique<OpenRGBEffectPage>(nullptr, run->effect);
            run->devices = MakeSimDevices();
            AddSegmentedStrip(*run);

            std::vector<ControllerZone*> zones;
            for(SimDevice& d : run->devices) zones.push_back(d.zone.get());
            for(ControllerZone& z : run->segments) zones.push_back(&z);
            manager->Assign(zones, run->effect);
            manager->SetEffectActive(run->effect);
            runs.push_back(std::move(run));
        }

        for(QDeadlineTimer end(4000); !end.hasExpired();)
        {
            Pump(100);
            for(auto& run : runs)
            {
                std::vector<RGBColor> look;
                for(SimDevice& d : run->devices)
                    for(RGBColor c : d.controller->Snapshot())
                    {
                        look.push_back(c);
                        run->lit |= c != 0;
                    }
                run->looks.insert(look);
            }
        }

        for(auto& run : runs)
        {
            manager->SetEffectUnActive(run->effect);
            manager->RemoveMapping(run->effect);

            unsigned int frames = run->devices[0].controller->Frames();
            unsigned int bad    = run->split->BadWrites();
            for(SimDevice& d : run->devices) bad += d.controller->BadWrites();
            Expect want     = Expected(run->name);
            bool   animated = run->lit && run->looks.size() > 1;
            bool   ok       = frames > 0 && bad == 0 &&
                              (want != Expect::Animated || animated) &&
                              (want != Expect::Lit || run->lit) &&
                              (want != Expect::Dark || !run->lit);
            const char* note = want == Expect::NeedsSound  ? "  (output not judged: needs sound)"  :
                               want == Expect::NeedsScreen ? "  (output not judged: shows screen)" : "";
            failed += !ok;
            out << (ok ? "ok    " : "FAIL  ") << QString::fromStdString(run->name).leftJustified(24)
                << " frames=" << QString::number(frames).leftJustified(5)
                << " looks="  << QString::number(run->looks.size()).leftJustified(4)
                << (run->lit ? " lit  " : " dark ") << " out_of_range=" << bad << note << "\n";
            out.flush();
            run->page.reset();
        }
    }
    out << "effects=" << all.size() << " failed=" << failed << "\n";
    return failed;
}

/*---------------------------------------------------------*\
| Safety test: what each effect would send to the bars      |
\*---------------------------------------------------------*/

// Reads a frame back from its bytes. Returns false if the bars would not understand it.
static bool Decode(const BarProtocol::Frame& frame, std::vector<RGBColor>& colors)
{
    colors.assign(BarProtocol::LEDS, 0);
    for(int n = 0; n < 3; n++)
    {
        const BarProtocol::Packet& p = frame[n];
        if(p[0] != 1 || p[1] != n * 20 || p[2] != 0 || p[63] != BarProtocol::Crc8(p.data(), 63)) return false;
        for(unsigned int i = 0; i < 20; i++)
        {
            RGBColor c = ToRGBColor(p[4 + i * 3], p[3 + i * 3], p[5 + i * 3]);
            if(n * 20 + i < BarProtocol::LEDS) colors[n * 20 + i] = c;
            else if(c)                         return false;
        }
    }
    const BarProtocol::Packet& show = frame[3];
    return show[0] == 1 && show[1] == 0xFF && show[2] == 0xFF && show[3] == BarProtocol::LEDS && show[4] == 0 && show[60] == BarProtocol::Crc8(show.data(), 60);
}

int RunSafetyTest(const QString& report_path, int part, int parts)
{
    QFile file(report_path);
    if(!file.open(QIODevice::WriteOnly | QIODevice::Text)) return -1;
    QTextStream out(&file);

    struct Case
    {
        std::string                         name;
        bool                                white;
        RGBEffect*                          effect = nullptr;
        std::unique_ptr<OpenRGBEffectPage>  page;
        std::unique_ptr<SimController>      bars{SimController::Bars()};
        ControllerZone                      zone{bars.get(), 0, false, 100, true, false};
        double                              made = 0, peak = 0, total = 0;
        unsigned int                        frames = 0, bad = 0;
        FlashCounter                        flashes[4];
    };

    QTemporaryDir temp;
    QString       gif_path = temp.filePath("test.gif");
    { QFile gif(gif_path); if(gif.open(QIODevice::WriteOnly)) gif.write(TestGif()); }

    // Each effect twice: its own colors at 90% brightness, and white at 100%.
    const json white_list = { 0xFFFFFF, 0xFFFFFF, 0xFFFFFF };
    std::vector<std::unique_ptr<Case>> cases;
    int index = 0;
    for(auto& [category, effects] : EffectListManager::get()->GetCategorizedEffects())
        for(const effect_names& names : effects)
        {
            if(index++ % parts != part) continue;
            for(bool white : {false, true})
            {
                // Flushed so a crash names the effect that caused it.
                out << "start " << QString::fromStdString(names.classname) << "\n";
                out.flush();

                auto c = std::make_unique<Case>();
                c->name   = names.classname;
                c->white  = white;
                c->effect = CreateEffect(names.classname, names.ui_name);
                json settings = SettingsFor(c->name, gif_path);
                if(white && settings.contains("colors")) settings["colors"] = white_list;
                if(!settings.is_null()) c->effect->LoadCustomSettings(settings);
                if(white)
                {
                    if(c->effect->EffectDetails.HasCustomSettings && c->effect->SaveCustomSettings().contains("color_options"))
                        c->effect->LoadCustomSettings({{"color_options", {{"mode", (int)AudioColorOptions::MY_COLORS}, {"colors", white_list}}}});
                    if(c->effect->EffectDetails.UserColors) c->effect->SetUserColors(std::vector<RGBColor>(c->effect->EffectDetails.UserColors, 0xFFFFFF));
                    c->effect->SetRandomColorsEnabled(false);
                }
                c->effect->SetBrightness(white ? 100 : 90);
                c->page = std::make_unique<OpenRGBEffectPage>(nullptr, c->effect);
                c->effect->OnControllerZonesListChanged({&c->zone});
                // Sound and screen are made up below, so those effects must not open the real ones.
                if(category != "Audio" && c->name != "Ambient") c->effect->EffectState(true);
                cases.push_back(std::move(c));
            }
        }

    QImage bright(160, 90, QImage::Format_RGB32), dark(160, 90, QImage::Format_RGB32);
    bright.fill(Qt::white);
    dark.fill(Qt::black);
    AudioSignalProcessor::test_signal = true;

    // Real time, because some effects use the clock.
    const double  length = 30;
    QElapsedTimer clock;
    clock.start();
    for(double now = 0; now < length; now = clock.nsecsElapsed() / 1e9)
    {
        // Music at 120 beats a minute, then a very fast 480, with silence between beats. The screen strobes at 10 Hz.
        double beat = std::fmod(now * (now < length / 2 ? 2 : 8), 1.0);
        AudioSignalProcessor::test_level = beat < 0.25 ? 1.f : 0.f;
        bool lit = std::fmod(now * 10, 1.0) < 0.5;

        for(auto& c : cases)
        {
            if(c->frames == 0) { out << "step  " << QString::fromStdString(c->name) << "\n"; out.flush(); }
            if(c->name == "Ambient") static_cast<Ambient*>(c->effect)->AddImage(lit ? bright : dark);
            c->effect->StepEffect({&c->zone});
            c->bars->UpdateLEDs();

            std::vector<RGBColor> made = c->bars->Snapshot(), sent;
            c->bad   += !Decode(BarProtocol::Encode(BarProtocol::Limit(made, BarOutput::MAX_LOAD)), sent);
            double load = BarProtocol::Load(sent);
            c->bad   += load > BarOutput::MAX_LOAD;
            c->made   = std::max(c->made, BarProtocol::Load(made));
            c->peak   = std::max(c->peak, load);
            c->total += load;
            c->frames++;
            for(int bar = 0; bar < 2; bar++)
            {
                double light = 0, red = 0;
                for(unsigned int i = 0; i < BarProtocol::LEDS_PER_BAR; i++)
                {
                    RGBColor rgb = sent[bar * BarProtocol::LEDS_PER_BAR + i];
                    light += 0.2126 * RGBGetRValue(rgb) + 0.7152 * RGBGetGValue(rgb) + 0.0722 * RGBGetBValue(rgb);
                    red   += RGBGetRValue(rgb);
                }
                c->flashes[bar * 2].Step(light / 255 / BarProtocol::LEDS_PER_BAR, now, 0.10);
                c->flashes[bar * 2 + 1].Step(red / 255 / BarProtocol::LEDS_PER_BAR, now, 0.20);
            }
        }
        QCoreApplication::processEvents();
        double spare = std::ceil((now + 1e-6) * 60) / 60 - clock.nsecsElapsed() / 1e9;
        if(spare > 0) QThread::usleep((unsigned long)(spare * 1e6));
    }

    int failed = 0;
    for(auto& c : cases)
    {
        if(c->name != "Ambient") c->effect->EffectState(false);
        int flashes = 0;
        for(FlashCounter& f : c->flashes) flashes = std::max(flashes, f.worst);
        // An effect that stays dark was not really tested.
        // Clock only reaches the bars for a moment each minute.
        bool lit = c->name == "Clock" || (c->peak > 0) == (c->name != "LightsOff");
        bool ok  = lit && c->bad == 0 && c->frames > length * 30 && c->bars->BadWrites() == 0;
        failed += !ok;
        out << (ok ? "ok   " : "FAIL ") << QString::fromStdString(c->name).leftJustified(23) << (c->white ? "white " : "normal")
            << " frames=" << c->frames << " made=" << QString::number(c->made * 100, 'f', 1) << " peak=" << QString::number(c->peak * 100, 'f', 1)
            << " average=" << QString::number(c->total / c->frames * 100, 'f', 1) << " flashes=" << flashes << " bad=" << c->bad << "\n";
    }
    out << "cases=" << cases.size() << " failed=" << failed << "\n";
    return failed;
}
