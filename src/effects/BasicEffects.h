// Clean versions of two small effects Apex Light adds to the public set.
#pragma once

#include "EffectRegisterer.h"
#include "RGBEffect.h"

class SingleColor : public RGBEffect
{
    Q_OBJECT

public:
    explicit SingleColor(QWidget* parent = nullptr);

    EFFECT_REGISTERER(ClassName(), UI_Name(), CAT_SIMPLE, [](){return new SingleColor;});
    static std::string const ClassName() { return "SingleColor"; }
    static std::string const UI_Name()   { return "Single Color"; }

    void StepEffect(std::vector<ControllerZone*> zones) override;
};

class LightsOff : public RGBEffect
{
    Q_OBJECT

public:
    explicit LightsOff(QWidget* parent = nullptr);

    EFFECT_REGISTERER(ClassName(), UI_Name(), CAT_SIMPLE, [](){return new LightsOff;});
    static std::string const ClassName() { return "LightsOff"; }
    static std::string const UI_Name()   { return "Lights Off"; }

    void StepEffect(std::vector<ControllerZone*> zones) override;
};
