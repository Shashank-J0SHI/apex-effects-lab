#include <QApplication>
#include <QDeadlineTimer>
#include <QFile>
#include <QStyleHints>
#include <QTextStream>
#include <QTimer>
#include "Audio/AudioManager.h"
#include "BarTools.h"
#include "EffectListManager.h"
#include "MainWindow.h"
#include "OpenRGBEffectSettings.h"
#include "SelfTest.h"

// EffectsLab                                   open the app
// EffectsLab --selftest report.txt [sound]     run every effect, write a report (sound: only the Audio Mashup checks)
// EffectsLab --switchtest [report.txt]         select every effect twice, list settings that do not fit
// EffectsLab --safetytest report.txt [0 4]     power and flashing of every effect, simulated (part 0 of 4)
// EffectsLab --encode in.txt out.txt           see BarTools.h
// EffectsLab --dump settings.json out.txt      see BarTools.h
// EffectsLab --bars SECONDS [Effect]           play on the REAL bars, at most 60 s, then exit
// EffectsLab --capturebench out.txt            compare the two screen capture methods
// EffectsLab --listen SECONDS out.txt [device]  what Audio Mashup hears, as numbers only
// EffectsLab --playfile in.f32 out.txt         Audio Mashup on a recording, see BarTools.h
// EffectsLab --screenshot out.png [Effect]     save a picture of the window, and out.png.settings.png
int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    QApplication::setApplicationName("ApexEffectsLab");

    // The preview is dark, so the rest of the window is too.
    QGuiApplication::styleHints()->setColorScheme(Qt::ColorScheme::Dark);

    // The effect thread hands these to the UI thread.
    qRegisterMetaType<QImage>();

    QStringList args = QApplication::arguments();
    if(args.value(1) == "--selftest" && args.size() > 2) return RunSelfTest(args[2], args.value(3) == "sound");
    if(args.value(1) == "--safetytest" && args.size() > 2) return RunSafetyTest(args[2], args.value(3, "0").toInt(), std::max(1, args.value(4, "1").toInt()));

    if(args.value(1) == "--encode" && args.size() > 3)   return EncodeFrames(args[2], args[3]);
    if(args.value(1) == "--dump" && args.size() > 3)     return DumpEffect(args[2], args[3]);

    if(args.value(1) == "--capturebench" && args.size() > 2) return BenchCapture(args[2]);

    if(args.value(1) == "--playfile" && args.size() > 3) return PlayFile(args[2], args[3]);
    if(args.value(1) == "--listen" && args.size() > 3)   return ListenLevels(args[2].toInt(), args.value(4, "0").toInt(), args[3]);

    OpenRGBEffectSettings::LoadGlobalSettings();

    // Without this the music effects stay silent until a sound device is chosen.
    int& sound_device = OpenRGBEffectSettings::globalSettings.audio_settings.audio_device;
    if(sound_device < 0) sound_device = AudioManager::get()->DefaultDevice();

    // Only the normal app keeps favorites and settings.
    MainWindow window(args.size() == 1);
    window.show();

    if(args.value(1) == "--switchtest")
    {
        QStringList names;
        for(auto& [category, effects] : EffectListManager::get()->GetCategorizedEffects())
            for(const effect_names& effect : effects) names << QString::fromStdString(effect.classname);

        QFile report(args.value(2));
        if(args.size() > 2 && !report.open(QIODevice::WriteOnly | QIODevice::Text)) return 1;
        for(const QString& name : names + names)
        {
            if(!window.SelectEffect(name)) return 2;
            for(QDeadlineTimer end(120); !end.hasExpired();) QApplication::processEvents(QEventLoop::AllEvents, 10);
            if(report.isOpen() && window.MissingWidth()) QTextStream(&report) << name << " needs " << window.MissingWidth() << " more pixels\n";
        }
        return 0;
    }

    if(args.value(1) == "--bars")
    {
        int seconds = args.value(2).toInt();
        if(seconds < 1 || seconds > 60 || !window.SelectEffect(args.value(3, "RainbowWave"))) return 2;
        if(!window.SendToBars(true)) return 3;
        // Exit code 4: sending stopped before it was asked to.
        QTimer::singleShot(seconds * 1000, &window, [&]
        {
            bool still_sending = window.SendingToBars();
            window.SendToBars(false);
            QApplication::exit(still_sending ? 0 : 4);
        });
    }
    else if(args.value(1) == "--screenshot" && args.size() > 2)
    {
        if(!window.SelectEffect(args.value(3, "RainbowWave"))) return 2;
        QTimer::singleShot(2500, &window, [&]{ QApplication::exit(window.grab().save(args[2]) && window.GrabSettings().save(args[2] + ".settings.png") ? 0 : 1); });
    }
    else
    {
        window.SelectStartEffect();
    }
    return QApplication::exec();
}
