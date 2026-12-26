// Finds the tempo of the music and counts along, also through beats that are missing.
//
// Input is how much new sound started in each 10 ms. If that repeats every half second,
// the music has 120 beats a minute. The repeating distance is found with autocorrelation,
// and the position of the beat by laying a row of evenly spaced beats over the last seconds.
#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

class BeatClock
{
public:
    static constexpr float HOP = 0.01f;

    float period = 0.5f;    // seconds between beats
    float trust  = 0;       // 0 to 1: how clearly the music repeats
    bool  beat   = false;   // a beat fell in this step

    void Step(const std::vector<float>& starts)
    {
        beat = false;
        for(float start : starts)
        {
            history[at] = start;
            at = (at + 1) % SIZE;
            filled = std::min(filled + 1, SIZE);

            phase += HOP / period;
            if(phase >= 1) { phase -= 1; beat = true; }
            if(++since >= 50 && filled >= 300) { since = 0; Listen(); }
        }
    }

private:
    static constexpr int SIZE = 800;                    // 8 seconds
    static constexpr int SHORTEST = 32, LONGEST = 86;   // 187 to 70 beats a minute

    // The value from ago hops back.
    float Back(int ago) const { return history[(at - 1 - ago + 2 * SIZE) % SIZE]; }

    float Repeats(int lag, float average) const
    {
        if(lag >= filled) return 0;
        float sum = 0;
        for(int i = 0; i + lag < filled; i++) sum += (Back(i) - average) * (Back(i + lag) - average);
        return sum / (filled - lag);
    }

    void Listen()
    {
        float average = 0;
        for(int i = 0; i < filled; i++) average += Back(i) / filled;
        float power = Repeats(0, average);
        if(power < 1e-6f) { trust = 0; return; }

        // Two and four beats must fit too. Tempos near 120 are the most likely.
        float scores[LONGEST + 1] = {};
        int   best = SHORTEST;
        for(int lag = SHORTEST; lag <= LONGEST; lag++)
        {
            float near_two = std::max({Repeats(2 * lag - 1, average), Repeats(2 * lag, average), Repeats(2 * lag + 1, average)});
            float octave   = std::log2(lag / 50.f);
            float score    = (Repeats(lag, average) + 0.5f * near_two + 0.25f * Repeats(4 * lag, average)) / 1.75f / power * std::exp(-0.5f * octave * octave / 0.36f);
            smooth[lag]   += (score - smooth[lag]) * 0.35f;
            scores[lag]    = smooth[lag];
            if(scores[lag] > scores[best]) best = lag;
        }
        trust = std::clamp(scores[best] * 3, 0.f, 1.f);

        // Fast music also repeats every second beat. If one beat repeats nearly as well, it is the beat.
        // A distance between two hops shows up half in each, so both are added.
        if(int half = best / 2; half >= SHORTEST)
        {
            float below = Repeats(half - 1, average), here = Repeats(half, average), above = Repeats(half + 1, average);
            if(here + std::max(below, above) >= 0.6f * Repeats(best, average)) best = above > here ? half + 1 : here >= below ? half : half - 1;
        }

        // Between two whole distances the top of a parabola is closer to the truth.
        float exact = (float)best;
        if(best > SHORTEST && best < LONGEST)
        {
            float a = scores[best - 1], b = scores[best], c = scores[best + 1], bend = a - 2 * b + c;
            if(bend < -1e-6f) exact += std::clamp(0.5f * (a - c) / bend, -0.5f, 0.5f);
        }
        float next = exact * HOP;
        period = std::abs(next - period) < 0.04f * period ? period + (next - period) * 0.3f : next;

        // Where in the beat are we now? Try all places on the last 6 beats.
        float lag = period / HOP, most = -1;
        int   place = 0;
        for(int offset = 0; offset < (int)lag; offset++)
        {
            float sum = 0;
            for(int n = 0; n < 6; n++)
            {
                int i = offset + (int)std::lround(n * lag);
                if(i + 1 < filled) sum += Back(i) + 0.5f * (Back(i + 1) + (i ? Back(i - 1) : 0));
            }
            if(sum > most) { most = sum; place = offset; }
        }
        float error = place / lag - phase;
        error -= std::round(error);
        phase += error * (std::abs(error) > 0.2f ? 1.f : 0.4f);
        phase -= std::floor(phase);
    }

    std::vector<float> history = std::vector<float>(SIZE, 0.f);
    float smooth[LONGEST + 1] = {};
    int   at = 0, filled = 0, since = 0;
    float phase = 0;
};
