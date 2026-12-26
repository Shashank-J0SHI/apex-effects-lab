// The Audio VU Meter upside down: it rises from the bottom.
#pragma once

#include "AudioVUMeter/AudioVUMeter.h"

class Flame : public AudioVUMeter
{
    Q_OBJECT

public:
    explicit Flame(QWidget* parent = nullptr);

    EFFECT_REGISTERER(ClassName(), UI_Name(), CAT_AUDIO, [](){return new Flame;});

    static std::string const ClassName() { return "Flame"; }
    static std::string const UI_Name()   { return "Flame"; }
};
