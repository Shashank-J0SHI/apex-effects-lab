#include <QHash>
#include "EffectInfo.h"

QString EffectSummary(const QString& class_name)
{
    static const QHash<QString, QString> summaries =
    {
        // Music
        {"AudioBubbles",          "Bubbles that appear and grow with the music."},
        {"AudioLightning",        "Lightning bolts strike on the beat."},
        {"AudioMashup",           "Takes turns between VU Meter, Party, Flame and lightning, following the beat and the parts of the song."},
        {"AudioParty",            "Bass, mids and treble control motion, colors and flashes."},
        {"AudioSine",             "A moving wave whose height follows the music."},
        {"AudioStar",             "A star of colors driven by the sound's frequencies."},
        {"AudioSync",             "The strongest frequency in the music picks the color."},
        {"AudioVisualizer",       "A classic spectrum analyzer with many patterns."},
        {"AudioVUMeter",          "The bars fill from the top as the music gets louder."},
        {"Flame",                 "Fire that rises from the bottom as the music gets louder."},
        {"SwirlCirclesAudio",     "Two rotating circles that react to the music."},

        // Screen and special
        {"Ambient",               "The lights copy the colors on your screen."},
        {"GIFPlayer",             "Plays an animated GIF on the lights."},
        {"Layers",                "Stacks several effects on top of each other."},
        {"Mask",                  "Shows only part of another effect. For use inside Layers."},
        {"Shaders",               "Runs graphics card shaders, including your own."},

        // Simple
        {"Breathing",             "Fades one or more colors slowly in and out."},
        {"BreathingCircle",       "A circle that slowly grows and shrinks."},
        {"Clock",                 "Hours, minutes and seconds as points moving left to right. Rarely visible on two bars."},
        {"Comet",                 "A comet with a fading tail."},
        {"Fill",                  "Fills the lights with a color, bit by bit."},
        {"LightsOff",             "Turns all lights off."},
        {"Marquee",               "Evenly spaced lights that keep moving, like a cinema sign."},
        {"Mosaic",                "Colored tiles that appear at random and fade."},
        {"MotionPoint",           "One point of light moving back and forth."},
        {"MotionPoints",          "Several points of light moving in all directions."},
        {"Policing",              "Sweeps back and forth, with a flash at each turn."},
        {"SingleColor",           "One steady color."},
        {"SparkleFade",           "Fades in and out with sparkles."},
        {"Stack",                 "Lights slide in and pile up until everything is full."},
        {"Swap",                  "Two colors that keep trading places."},
        {"Visor",                 "A band of light sweeping back and forth, changing color."},

        // Rainbow
        {"ColorWheel",            "A rainbow wheel that turns around the center."},
        {"CustomGradientWave",    "A moving color gradient: pick a preset or make your own."},
        {"DoubleRotatingRainbow", "Two rainbows turning together."},
        {"Hypnotoad",             "Hypnotic rings that turn and pulse."},
        {"NoiseMap",              "Slow, flowing patches of color, like lava."},
        {"RadialRainbow",         "Rainbow rings that spread from the center."},
        {"RainbowWave",           "A rainbow that slides across the lights."},
        {"RotatingRainbow",       "A rainbow that turns around the center."},
        {"SpectrumCycling",       "All lights move through the rainbow together."},

        // Beams
        {"CrossingBeams",         "Two beams crossing, one horizontal and one vertical."},
        {"RotatingBeam",          "One beam that turns in different ways."},

        // Random
        {"Bloom",                 "Colors that open and change like flowers."},
        {"Lightning",             "Lightning strikes at random."},
        {"RandomMarquee",         "Moving lights with random colors."},
        {"RandomSpin",            "Random colors spinning at changing speeds."},

        // Advanced
        {"BouncingBall",          "A ball that bounces under gravity."},
        {"Bubbles",               "Rings that appear at random and grow."},
        {"CustomBlink",           "Design your own blinking pattern."},
        {"CustomMarquee",         "Design your own moving pattern."},
        {"FractalMotion",         "Smooth, flowing lines that keep changing."},
        {"GradientWave",          "Two colors flowing into each other."},
        {"MovingPanes",           "Blocks of two colors sliding past each other."},
        {"Rain",                  "Drops falling down the lights."},
        {"Script",                "Write your own effect in Lua."},
        {"Sequence",              "Steps through a list of colors with a fade."},
        {"SmoothBlink",           "Design your own soft pulses."},
        {"Spiral",                "A turning spiral."},
        {"StarryNight",           "Stars that twinkle on a dark background."},
        {"Sunrise",               "Slowly goes from night to day, or back."},
        {"SwirlCircles",          "Two glowing circles moving around the center."},
        {"Wavy",                  "Two colors moving in soft waves."},
        {"ZigZag",                "A snake that runs back and forth over all lights."},
    };
    return summaries.value(class_name);
}

CategoryInfo DescribeCategory(const QString& category)
{
    static const QHash<QString, CategoryInfo> known =
    {
        {"Audio",    {"Music", 0}},
        {"Special",  {"Screen and special", 1}},
        {"Simple",   {"Simple", 2}},
        {"Rainbow",  {"Rainbow", 3}},
        {"Beams",    {"Beams", 4}},
        {"Random",   {"Random", 5}},
        {"Advanced", {"Advanced", 6}},
    };
    return known.value(category, {category, 7});
}
