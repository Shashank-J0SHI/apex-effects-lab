// Holds back light that would flash more than three times a second.
//
// A flash is a rise and fall of the average light, or of red, over one bar. More than
// three a second can trigger seizures in some people. The counting is a little stricter
// than the usual limits (10% for light, 20% for red). This lowers the risk; it is not a
// certified protection.
#pragma once

#include <algorithm>
#include <deque>

class FlashGuard
{
public:
    // light and red are averages from 0 to 1. Returns how much of the frame may be shown, 0 to 1.
    float Step(float light, float red, float seconds)
    {
        now += seconds;
        float part = std::min(this->light.Allowed(light, now), this->red.Allowed(red, now));
        this->light.Shown(light * part, now);
        this->red.Shown(red * part, now);
        return part;
    }

private:
    struct Meter
    {
        float              swing;
        float              low = 0, high = 0;
        bool               rising = false;
        std::deque<double> rises;

        float Allowed(float level, double now)
        {
            while(!rises.empty() && rises.front() < now - 1.05) rises.pop_front();
            float most = low + swing * 0.95f;
            return rising || rises.size() < 3 || level <= most ? 1 : most / level;
        }

        void Shown(float level, double now)
        {
            if(rising)
            {
                high = std::max(high, level);
                if(level < high - swing) { rising = false; low = level; }
            }
            else
            {
                low = std::min(low, level);
                if(level > low + swing) { rising = true; high = level; rises.push_back(now); }
            }
        }
    };

    Meter  light{0.08f}, red{0.16f};
    double now = 0;
};
