#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QElapsedTimer>
#include <QFile>
#include <QPainter>
#include <QTextStream>
#include <QTimer>
#include <QThread>
#include <windows.h>
#include "Audio/AudioManager.h"
#include "Audio/AudioSignalProcessor.h"
#include "AudioMashup.h"
#include "BarProtocol.h"
#include "BarTools.h"
#include "DxScreenGrabber.h"
#include "EffectManager.h"
#include "MainWindow.h"
#include "MashupDirector.h"
#include "MusicEars.h"
#include "WindowsScreenCapturer.h"

int EncodeFrames(const QString& in_path, const QString& out_path)
{
    QFile in(in_path), out(out_path);
    if(!in.open(QIODevice::ReadOnly) || !out.open(QIODevice::WriteOnly)) return 1;

    while(!in.atEnd())
    {
        QByteArray rgb = QByteArray::fromHex(in.readLine());
        if(rgb.size() != (int)BarProtocol::LEDS * 3) return 2;

        std::vector<RGBColor> colors;
        for(int i = 0; i < rgb.size(); i += 3) colors.push_back(ToRGBColor((uint8_t)rgb[i], (uint8_t)rgb[i + 1], (uint8_t)rgb[i + 2]));

        for(const BarProtocol::Packet& p : BarProtocol::Encode(colors))
            out.write(QByteArray((const char*)p.data(), (int)p.size()).toHex() + ' ');
        out.write("\n");
    }
    return 0;
}

int DumpEffect(const QString& settings_path, const QString& out_path)
{
    QFile in(settings_path), out(out_path);
    if(!in.open(QIODevice::ReadOnly) || !out.open(QIODevice::WriteOnly)) return 1;
    json s = json::parse(in.readAll().toStdString());

    RGBEffect* effect = CreateEffect(s["effect"], s["effect"]);
    OpenRGBEffectPage page(nullptr, effect);
    if(s.contains("speed"))         effect->SetSpeed(s["speed"]);
    if(s.contains("slider2"))       effect->SetSlider2Val(s["slider2"]);
    if(s.contains("brightness"))    effect->SetBrightness(s["brightness"]);
    if(s.contains("colors"))        effect->SetUserColors(s["colors"].get<std::vector<RGBColor>>());
    if(s.contains("custom"))        effect->LoadCustomSettings(s["custom"]);

    std::unique_ptr<SimController> bars(SimController::Bars());
    ControllerZone zone(bars.get(), 0, false, 100, true, false);
    QByteArray text;
    bars->on_frame = [&](const std::vector<RGBColor>& colors)
    {
        for(RGBColor c : colors)
        {
            const char rgb[] = { (char)RGBGetRValue(c), (char)RGBGetGValue(c), (char)RGBGetBValue(c) };
            text += QByteArray(rgb, 3).toHex();
        }
        text += '\n';
    };

    EffectManager::Get()->Assign({&zone}, effect);
    EffectManager::Get()->SetEffectActive(effect);
    for(QDeadlineTimer end(int(s.value("seconds", 5.0) * 1000)); !end.hasExpired(); QThread::msleep(5)) QCoreApplication::processEvents();
    EffectManager::Get()->SetEffectUnActive(effect);
    EffectManager::Get()->RemoveMapping(effect);
    return out.write(text) == text.size() ? 0 : 1;
}

static double CpuSeconds()
{
    FILETIME created, ended, kernel, user;
    GetProcessTimes(GetCurrentProcess(), &created, &ended, &kernel, &user);
    auto seconds = [](FILETIME t){ return ((quint64(t.dwHighDateTime) << 32) | t.dwLowDateTime) / 1e7; };
    return seconds(kernel) + seconds(user);
}

// Something that moves, so that there are new frames to capture.
struct MovingSquare : QWidget
{
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.fillRect(rect(), Qt::black);
        p.fillRect(QRect(step++ * 4 % 300, 0, 60, 60), Qt::red);
    }
    int step = 0;
};

int BenchCapture(const QString& out_path)
{
    QFile file(out_path);
    if(!file.open(QIODevice::WriteOnly | QIODevice::Text)) return 1;
    QTextStream out(&file);

    MovingSquare square;
    square.resize(360, 60);
    square.setWindowFlag(Qt::WindowStaysOnTopHint);
    square.show();
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, &square, qOverload<>(&QWidget::update));
    timer.setTimerType(Qt::PreciseTimer);
    timer.start(6);          // faster than the screen, so every refresh is new

    auto run = [&](const char* name, bool capture, bool gdi, QRect crop, int fps = 45) -> QImage
    {
        std::mutex            mutex;
        QImage                last;
        int                   images = 0;
        std::vector<double>   gaps;
        QElapsedTimer         since;
        WindowsScreenCapturer capturer;
        WindowsScreenCapturer::force_gdi = gdi;
        capturer.SetFrameRate(fps);
        capturer.SetDownsampleSize(160, 90);
        capturer.SetScreen(0);
        capturer.SetCrop(crop);
        QObject::connect(&capturer, &ScreenCapturer::OnImage, [&](const QImage& image)
        {
            std::lock_guard<std::mutex> guard(mutex);
            last = image;
            images++;
            if(since.isValid()) gaps.push_back(since.nsecsElapsed() / 1e6);
            since.start();
        });
        auto wait = [](int ms){ for(QDeadlineTimer end(ms); !end.hasExpired(); QThread::msleep(2)) QCoreApplication::processEvents(); };
        if(capture) capturer.Start();
        wait(1000);
        double cpu = CpuSeconds();
        int    first;
        { std::lock_guard<std::mutex> guard(mutex); first = images; gaps.clear(); }
        WindowsScreenCapturer::unchanged = 0;
        wait(5000);
        cpu = CpuSeconds() - cpu;
        capturer.Stop();
        std::sort(gaps.begin(), gaps.end());
        out << QString(name).leftJustified(20) << " cpu " << QString::number(cpu / 5 * 100, 'f', 1) << "% of one core, "
            << (images - first) / 5.0 << " images/s, " << last.width() << "x" << last.height()
            << ", nothing new " << WindowsScreenCapturer::unchanged / 5.0 << "/s";
        if(!gaps.empty()) out << ", gap median " << QString::number(gaps[gaps.size() / 2], 'f', 1) << " ms, 95% under " << QString::number(gaps[gaps.size() * 95 / 100], 'f', 1) << " ms";
        out << "\n";
        out.flush();
        return last;
    };
    auto difference = [](QImage a, QImage b)
    {
        if(a.isNull() || b.isNull()) return 255.0;
        a = a.convertToFormat(QImage::Format_RGB32).scaled(16, 9, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        b = b.convertToFormat(QImage::Format_RGB32).scaled(16, 9, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        double sum = 0;
        for(int i = 0; i < 16 * 9; i++)
        {
            QColor c = a.pixelColor(i % 16, i / 16), e = b.pixelColor(i % 16, i / 16);
            sum += abs(c.red() - e.red()) + abs(c.green() - e.green()) + abs(c.blue() - e.blue());
        }
        return sum / (16 * 9 * 3);
    };

    const QRect crop(200, 100, 800, 600);
    run("no capture", false, true, QRect());
    QImage gdi      = run("GDI", true, true, QRect());
    run("DirectX at 30", true, false, QRect(), 30);
    QImage dx       = run("DirectX at 45", true, false, QRect());
    run("DirectX at 60", true, false, QRect(), 60);
    QImage gdi_crop = run("GDI cropped", true, true, crop);
    QImage dx_crop  = run("DirectX cropped", true, false, crop);
    double full = difference(gdi, dx), part = difference(gdi_crop, dx_crop);
    out << "average color difference: full " << QString::number(full, 'f', 1) << ", cropped " << QString::number(part, 'f', 1) << " of 255\n";
    return full < 8 && part < 8 && dx.width() < gdi.width() ? 0 : 1;
}

int ListenLevels(int seconds, int device, const QString& out_path)
{
    QFile file(out_path);
    if(!file.open(QIODevice::WriteOnly | QIODevice::Text)) return 1;
    QTextStream out(&file);

    AudioManager* audio = AudioManager::get();
    std::vector<char*> devices = audio->GetAudioDevices();
    for(size_t i = 0; i < devices.size(); i++) out << (int(i) == device ? "> " : "  ") << i << " " << devices[i] << "\n";
    if(device < 0 || device >= (int)devices.size()) return 2;

    Audio::AudioSettingsStruct settings;
    settings.audio_device = device;
    AudioSignalProcessor old_way;
    old_way.SetNormalization(&settings);
    MusicEars          ears;
    MashupDirector     director;
    BeatClock          clock;
    std::vector<float> samples;
    uint64_t           position = 0;
    int                rate = 48000;
    const char*        names[] = { "VU Meter", "Party", "Flame", "White lightning", "Colored lightning" };

    audio->RegisterClient(device, &ears);
    out << "second  samples  loudness  old silence  bass  clap  treble  scene\n";
    for(int s = 0; s < seconds; s++)
    {
        size_t got = 0;
        int    old_silent = 0, bass = 0, clap = 0, treble = 0;
        float  loud = 0;
        for(int i = 0; i < 60; i++)
        {
            QThread::msleep(15);
            old_way.Process(60, &settings);
            float sum = 0;
            for(int k = 0; k < 256; k++) sum += old_way.Data().fft_fltr[k] / 256;
            old_silent += sum <= 0.01f;
            audio->NewSamples(device, position, samples, rate);
            got += samples.size();
            ears.Step(samples, rate, 1 / 60.f);
            clock.Step(ears.starts);
            director.Step({ears.bass.level, ears.treble.level, ears.loud, ears.bass.hit, ears.clap.hit, ears.treble.hit, &ears.spectra},
                          clock.trust > 0.25f ? clock.beat : ears.bass.hit, 1 / 60.f, 16);
            loud = std::max(loud, ears.loud);
            bass += ears.bass.hit; clap += ears.clap.hit; treble += ears.treble.hit;
        }
        out << s << "  " << got << "  " << QString::number(20 * std::log10(std::max(loud, 1e-6f)), 'f', 0) << " dB  " << old_silent * 100 / 60 << "%  "
            << bass << "  " << clap << "  " << treble << "  " << (director.presence > 0 ? names[director.scene] : "-") << "  " << QString::number(60 / clock.period, 'f', 0) << " beats a minute, sure " << QString::number(clock.trust * 100, 'f', 0) << "%\n";
    }
    audio->UnRegisterClient(device, &ears);
    return 0;
}

int PlayFile(const QString& in_path, const QString& out_path)
{
    QFile in(in_path), out(out_path);
    if(!in.open(QIODevice::ReadOnly) || !out.open(QIODevice::WriteOnly)) return 1;
    std::vector<float> sound(in.size() / sizeof(float));
    in.read((char*)sound.data(), sound.size() * sizeof(float));

    AudioMashup effect;
    effect.SetFPS(60);
    std::unique_ptr<SimController> bars(SimController::Bars());
    ControllerZone zone(bars.get(), 0, false, 100, true, false);
    AudioSignalProcessor::test_sound = &sound;
    for(size_t i = 0; i < sound.size() / 800; i++)
    {
        effect.StepEffect({&zone});
        const MusicEars& ears = effect.Ears();
        QByteArray line = QByteArray::number(effect.Showing()) + ' ' + QByteArray::number(ears.bass.hit) + ' ' + QByteArray::number(ears.clap.hit) + ' '
                        + QByteArray::number(ears.treble.hit) + ' ' + QByteArray::number(effect.Struck()) + ' ' + QByteArray::number(effect.Clock().beat) + ' '
                        + QByteArray::number(60 / effect.Clock().period, 'f', 1) + ' ' + QByteArray::number(effect.Clock().trust, 'f', 2) + ' '
                        + QByteArray::number(effect.Director().reason) + ' ' + QByteArray::number(effect.Director().energy, 'f', 2) + ' ';
        for(unsigned int l = 0; l < BarProtocol::LEDS; l++)
        {
            RGBColor   c     = bars->GetColor(l);
            const char rgb[] = { (char)RGBGetRValue(c), (char)RGBGetGValue(c), (char)RGBGetBValue(c) };
            line += QByteArray(rgb, 3).toHex();
        }
        out.write(line + '\n');
    }
    AudioSignalProcessor::test_sound = nullptr;
    return 0;
}
