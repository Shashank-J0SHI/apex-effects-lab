#include <cmath>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include "AudioColorOptions.h"
#include "ColorUtils.h"

// Two strong colors that are easy to tell apart, and stay strong where they blend:
// green with blue would give cyan in between, and orange with blue gray.
static std::vector<RGBColor> RandomPair()
{
    while(true)
    {
        int      family;
        RGBColor first  = ColorUtils::FromHue(ColorUtils::RandomHue(15, &family));
        RGBColor second = ColorUtils::FromHue(ColorUtils::RandomHue(15 & ~family));
        bool     strong = true;
        for(int i = 1; i < 20 && strong; i++) strong = !ColorUtils::LooksPale(ColorUtils::Interpolate(first, second, i / 20.f));
        if(strong) return { first, second };
    }
}

AudioColorOptions::AudioColorOptions(QWidget* effect, bool with_picker) : QWidget(effect)
{
    mode_box = new QComboBox;
    mode_box->addItem(with_picker ? "Effect default" : "Colors chosen below", EFFECT_DEFAULT);
    if(with_picker) mode_box->addItem("My colors", MY_COLORS);
    mode_box->addItem("Random colors", RANDOM);

    seconds_box = new QSpinBox;
    seconds_box->setRange(1, 60);
    seconds_box->setValue(4);
    seconds_box->setPrefix("new colors every ");
    seconds_box->setSuffix(" s");

    QGridLayout* box = new QGridLayout(this);
    box->setContentsMargins(0, 0, 0, 0);
    box->addWidget(new QLabel("Color mode"), 0, 0);
    box->addWidget(mode_box, 0, 1);
    box->addWidget(seconds_box, 0, 2);
    box->setColumnStretch(3, 1);
    if(with_picker)
    {
        picker = new ColorsPicker;
        picker->SetColors({ ToRGBColor(0, 200, 255), ToRGBColor(255, 0, 140) });
        box->addWidget(picker, 1, 0, 1, 4);
        connect(picker, &ColorsPicker::ColorsChanged, this, &AudioColorOptions::Changed);
    }
    connect(mode_box, &QComboBox::currentIndexChanged, this, &AudioColorOptions::Changed);
    connect(seconds_box, &QSpinBox::valueChanged, this, &AudioColorOptions::Changed);
    Changed();

    // Move the effect's own settings down one row to make room at the top.
    struct Cell { QLayoutItem* item; int row, column, rows, columns; };
    QGridLayout*      grid = qobject_cast<QGridLayout*>(effect->layout());
    std::vector<Cell> cells;
    std::vector<int>  stretch;
    for(int row = 0; row < grid->rowCount(); row++) stretch.push_back(grid->rowStretch(row));
    int columns = grid->columnCount();
    while(grid->count())
    {
        Cell c;
        grid->getItemPosition(0, &c.row, &c.column, &c.rows, &c.columns);
        c.item = grid->takeAt(0);
        cells.push_back(c);
    }
    for(const Cell& c : cells) grid->addItem(c.item, c.row + 1, c.column, c.rows, c.columns, c.item->alignment());
    for(size_t row = 0; row < stretch.size(); row++) grid->setRowStretch((int)row + 1, stretch[row]);
    grid->setRowStretch(0, 0);
    grid->addWidget(this, 0, 0, 1, columns);
}

void AudioColorOptions::Changed()
{
    Mode mode = (Mode)mode_box->currentData().toInt();
    if(picker) picker->setEnabled(mode == MY_COLORS);
    seconds_box->setEnabled(mode == RANDOM);

    std::lock_guard<std::mutex> guard(mutex);
    wanted_mode    = mode;
    wanted_seconds = seconds_box->value();
    if(picker) wanted_colors = picker->Colors();
}

nlohmann::json AudioColorOptions::Save()
{
    std::lock_guard<std::mutex> guard(mutex);
    return { {"mode", (int)wanted_mode}, {"colors", wanted_colors}, {"seconds", wanted_seconds} };
}

void AudioColorOptions::Load(const nlohmann::json& settings)
{
    if(settings.contains("colors") && picker)
    {
        std::vector<RGBColor> colors = settings["colors"];
        if(!colors.empty()) picker->SetColors(colors);
    }
    if(settings.contains("seconds")) seconds_box->setValue(settings["seconds"]);
    if(settings.contains("mode"))
    {
        int index = mode_box->findData((int)settings["mode"]);
        if(index >= 0) mode_box->setCurrentIndex(index);
    }
}

void AudioColorOptions::Step()
{
    std::lock_guard<std::mutex> guard(mutex);
    active = wanted_mode != EFFECT_DEFAULT;

    if(wanted_mode != RANDOM)
    {
        random  = false;
        palette = wanted_colors;
        return;
    }

    clock::time_point now = clock::now();
    if(!random)
    {
        random     = true;
        from       = to = RandomPair();
        changed_at = now;
    }
    float elapsed = std::chrono::duration<float>(now - changed_at).count();
    if(elapsed >= wanted_seconds)
    {
        from       = to;
        to         = RandomPair();
        changed_at = now;
        elapsed    = 0;
    }

    // Fade for half the time, at most one second.
    float fade = std::min(1.f, elapsed / std::min(1.f, wanted_seconds * 0.5f));
    palette.resize(to.size());
    for(size_t i = 0; i < to.size(); i++) 
    {
        // Where the fade would pass a pale color, change at once.
        bool pale  = ColorUtils::LooksPale(ColorUtils::Interpolate(from[i], to[i], 0.5f));
        palette[i] = pale ? to[i] : ColorUtils::Interpolate(from[i], to[i], fade);
    }
}

RGBColor AudioColorOptions::Gradient(float position) const
{
    if(palette.empty()) return 0;
    float  p = std::clamp(position, 0.f, 1.f) * (palette.size() - 1);
    size_t i = std::min((size_t)p, palette.size() - 1);
    return ColorUtils::Interpolate(palette[i], palette[std::min(i + 1, palette.size() - 1)], p - i);
}

RGBColor AudioColorOptions::Wheel(float position) const
{
    if(palette.empty()) return 0;
    float  p = (position - std::floor(position)) * palette.size();
    size_t i = std::min((size_t)p, palette.size() - 1);
    return ColorUtils::Interpolate(palette[i], palette[(i + 1) % palette.size()], p - i);
}

float AudioColorOptions::HueFor(float position) const
{
    return palette.empty() ? 0 : std::clamp(position, 0.f, 1.f) * 360 * (palette.size() - 1) / palette.size();
}

RGBColor AudioColorOptions::Map(RGBColor color, bool keep_white) const
{
    if(!active) return color;

    float r = RGBGetRValue(color), g = RGBGetGValue(color), b = RGBGetBValue(color);
    float high = std::max({r, g, b}), range = high - std::min({r, g, b});
    if(high == 0) return 0;

    float hue = 0;
    if(range > 0)
    {
        if(high == r)       hue = (g - b) / range;
        else if(high == g)  hue = 2 + (b - r) / range;
        else                hue = 4 + (r - g) / range;
    }
    RGBColor c     = Wheel(hue / 6);
    float    white = keep_white ? 1 - range / high : 0;
    auto     mix   = [&](float channel) { return (unsigned char)std::lround((channel + (255 - channel) * white) * high / 255); };
    return ToRGBColor(mix(RGBGetRValue(c)), mix(RGBGetGValue(c)), mix(RGBGetBValue(c)));
}
