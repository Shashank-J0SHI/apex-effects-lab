#include "Flame.h"

REGISTER_EFFECT(Flame);

Flame::Flame(QWidget* parent) : AudioVUMeter(parent, true)
{
    EffectDetails.EffectClassName = ClassName();

    // Red at the bottom, then orange, with yellow tips.
    const std::vector<RGBColor> fire = { ToRGBColor(255, 0, 0), ToRGBColor(255, 90, 0), ToRGBColor(255, 200, 0) };
    LoadCustomSettings({{"color_options", {{"mode", (int)AudioColorOptions::MY_COLORS}, {"colors", fire}}}});
}
