// Finds beats: moments when the bass jumps above its recent average.
#pragma once

#include <algorithm>

struct BeatDetector
{
    // sensitivity is 1 to 100. Beats closer together than max_per_second allows are ignored.
    bool Step(float bass, float seconds, float sensitivity, float max_per_second)
    {
        float ratio = Ratio(sensitivity);
        bool  beat  = wait <= 0 && bass > 0.03f && bass > last && bass > average * ratio;

        jump     = average > 0.001f ? bass / (average * ratio) : 2;
        wait     = beat ? 1 / max_per_second : wait - seconds;
        average += (bass - average) * std::min(1.f, seconds * 2);
        last     = bass;
        return beat;
    }

    static float Ratio(float sensitivity) { return std::max(1.05f, 2.2f - 0.012f * sensitivity); }

    float jump = 0;     // how far above the needed level the last bass value was; 1 is just enough

private:
    float average = 0;
    float last    = 0;
    float wait    = 0;
};
