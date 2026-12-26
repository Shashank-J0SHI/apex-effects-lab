// Color choice shared by the audio effects: the effect's own colors, picked colors, or random ones.
#pragma once

#include <chrono>
#include <mutex>
#include <QComboBox>
#include <QSpinBox>
#include <QWidget>
#include <nlohmann/json.hpp>
#include "ColorsPicker.h"

class AudioColorOptions : public QWidget
{
    Q_OBJECT

public:
    enum Mode { EFFECT_DEFAULT, MY_COLORS, RANDOM };

    // Adds itself above the effect's own settings, whose top layout must be a grid.
    // with_picker is false for effects that already have a color picker.
    explicit AudioColorOptions(QWidget* effect, bool with_picker = true);

    nlohmann::json          Save();
    void                    Load(const nlohmann::json& settings);

    // The rest is for the effect thread. Call Step once per frame before the others.
    void                    Step();
    bool                    Active() const { return active; }
    int                     Count() const  { return (int)palette.size(); }

    // Color at 0..1, from the first color to the last.
    RGBColor                Gradient(float position) const;

    // The same, but fades from the last color back to the first.
    RGBColor                Wheel(float position) const;

    // Replaces the hue of an effect's color and keeps its brightness.
    // White stays white, or becomes the first color if keep_white is false.
    RGBColor                Map(RGBColor color, bool keep_white = true) const;

    // The hue that Map turns into Gradient(position).
    float                   HueFor(float position) const;

private:
    void                    Changed();

    QComboBox*              mode_box;
    ColorsPicker*           picker = nullptr;
    QSpinBox*               seconds_box;

    std::mutex              mutex;      // guards the wanted_ values
    Mode                    wanted_mode = EFFECT_DEFAULT;
    std::vector<RGBColor>   wanted_colors;
    int                     wanted_seconds;

    typedef std::chrono::steady_clock clock;
    bool                    active = false;
    bool                    random = false;
    std::vector<RGBColor>   palette, from, to;
    clock::time_point       changed_at;
};
