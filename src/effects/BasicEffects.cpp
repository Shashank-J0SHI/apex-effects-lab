#include "BasicEffects.h"

REGISTER_EFFECT(SingleColor);
REGISTER_EFFECT(LightsOff);

SingleColor::SingleColor(QWidget* parent) : RGBEffect(parent)
{
    EffectDetails.EffectName        = UI_Name();
    EffectDetails.EffectClassName   = ClassName();
    EffectDetails.EffectDescription = "Set all LEDs to a single chosen color";
    EffectDetails.UserColors        = 1;
    EffectDetails.SupportsRandom    = false;
}

void SingleColor::StepEffect(std::vector<ControllerZone*> zones)
{
    RGBColor color = UserColors.empty() ? 0 : UserColors[0];

    for(ControllerZone* zone : zones) zone->SetAllZoneLEDs(color, Brightness, Temperature, Tint);
}

LightsOff::LightsOff(QWidget* parent) : RGBEffect(parent)
{
    EffectDetails.EffectName        = UI_Name();
    EffectDetails.EffectClassName   = ClassName();
    EffectDetails.EffectDescription = "Turn all LEDs off";
    EffectDetails.SupportsRandom    = false;
}

void LightsOff::StepEffect(std::vector<ControllerZone*> zones)
{
    for(ControllerZone* zone : zones) zone->SetAllZoneLEDs(0, 100, 0, 0);
}
