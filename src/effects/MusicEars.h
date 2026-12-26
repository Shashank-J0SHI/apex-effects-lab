// Listens to the plain sound and finds bass, claps and treble separately.
//
// Everything is compared with the last seconds of the same song, so the volume of
// the player does not matter. The sound is split with filters:
//   bass    below 140 Hz      kick drums, bass lines
//   clap    1.2 to 4.5 kHz    claps, snares, voices
//   treble  above 6.5 kHz     hi-hats, cymbals
//   mid     300 to 1200 Hz    melody, voices
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include "chuck_fft.h"

class MusicEars
{
public:
    struct Band
    {
        float level = 0;        // plain size, for comparing parts of a song
        float swing = 0;        // 0 to 1: where the sound is between its recent low and high
        bool  hit   = false;    // a new sound started in this step
        float force = 0;        // 0 to 1: size of that hit compared with recent ones
    };

    Band  bass, clap, treble, mid;
    std::vector<float> starts;  // how much new sound began, for each 10 ms of this step
    // The power in ten ranges from 50 Hz to 14 kHz, for each 10 ms of this step.
    static constexpr int COLORS = 10;
    using Spectrum = std::array<float, COLORS>;
    std::vector<Spectrum> spectra;

    float loud = 0;             // plain size of the whole sound

    // samples: the new mono sound since the last step. May be empty.
    void Step(const std::vector<float>& samples, int sample_rate, float seconds)
    {
        if(sample_rate != rate) SetRate(sample_rate);
        for(Tracker& t : trackers) { t.out->hit = false; t.out->force = 0; }
        starts.clear();
        spectra.clear();

        // Windows delivers nothing at all when no program plays sound.
        waiting = samples.empty() ? waiting + seconds : 0;
        if(waiting > 0.15f)
        {
            silence.assign(size_t(seconds * rate), 0.f);
            Hear(silence);
        }
        else Hear(samples);
    }

private:
    static constexpr float HOP = 0.01f;     // seconds of sound looked at together

    // Second order low-pass or high-pass filter.
    struct Filter
    {
        float b0 = 0, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

        void Set(bool high, float frequency, float rate)
        {
            float w = 6.2831853f * std::min(frequency, rate * 0.45f) / rate, c = std::cos(w), alpha = std::sin(w) / 1.4142136f, a0 = 1 + alpha;
            b1 = (high ? -(1 + c) : 1 - c) / a0;
            b0 = b2 = std::abs(b1) / 2;
            a1 = -2 * c / a0;
            a2 = (1 - alpha) / a0;
            z1 = z2 = 0;
        }

        float Step(float x)
        {
            float y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    struct Tracker
    {
        Band*  out;
        float  rise;            // a hit is this many times louder than just before it
        float  part;            // smallest part of the whole sound that counts; less is an echo of another band
        float  gap;             // shortest time between two hits, in seconds
        Filter filters[2];
        float  peak = 0, last_peak = 0, average = 0, high = 0, low = 0, wait = 0, last_size = 0;
        float  before[6] = {};  // the last 60 ms

        // Returns how much louder it got, on a scale like hearing.
        float Hop(float loudest)
        {
            // Two hops together cover half a wave of the deepest bass.
            float now = std::max(peak, last_peak);
            last_peak = peak;
            peak      = 0;

            out->level = std::max(now, out->level * 0.967f);        // falls in about 0.3 s
            high = std::max(now, high + (now - high) * HOP / 4);
            low  = std::min(now, low  + (now - low)  * HOP / 3);

            float bottom = std::min(low, high * 0.8f);
            out->swing = high > SILENT ? std::clamp((now - bottom) / (high - bottom), 0.f, 1.f) : 0;

            float quietest = *std::min_element(before, before + 6);
            wait -= HOP;
            if(wait <= 0 && now > SILENT && now > quietest * rise && now > average * 1.15f && now > high * 0.3f && now > loudest * part)
            {
                out->hit   = true;
                out->force = std::max(out->force, now / high);
                wait       = gap;
            }
            average += (now - average) * HOP / 0.4f;
            std::move(before + 1, before + 6, before);
            before[5] = now;

            float size = std::log10(1 + 100 * now / std::max(high, SILENT)), rise_now = std::max(0.f, size - last_size);
            last_size  = size;
            return high > SILENT ? rise_now : 0;
        }
    };

    static constexpr float SILENT = 0.0003f;        // about -70 dB

    void SetRate(int sample_rate)
    {
        rate = sample_rate;
        for(Filter& f : trackers[0].filters) f.Set(false, 140, rate);
        trackers[1].filters[0].Set(true, 1200, rate);
        trackers[1].filters[1].Set(false, 4500, rate);
        for(Filter& f : trackers[2].filters) f.Set(true, 6500, rate);
        trackers[3].filters[0].Set(true, 300, rate);
        trackers[3].filters[1].Set(false, 1200, rate);
    }

    void Hear(const std::vector<float>& samples)
    {
        for(float sample : samples)
        {
            for(Tracker& t : trackers) t.peak = std::max(t.peak, std::abs(t.filters[1].Step(t.filters[0].Step(sample))));
            power += sample * sample;
            recent[recent_at] = sample;
            recent_at = (recent_at + 1) % WINDOW;
            if(++count < rate * HOP) continue;

            float size = std::sqrt(power / count);
            loud  = std::max(size, loud * 0.967f);
            loudest = std::max(size, loudest * 0.997f);         // falls in about 3 s
            power = 0;
            count = 0;
            const float weights[4] = { 1, 0.6f, 0.2f, 0.3f };
            float       start = 0;
            for(int i = 0; i < 4; i++) start += weights[i] * trackers[i].Hop(loudest);
            starts.push_back(start);
            spectra.push_back(Look());
        }
    }

    Tracker trackers[4] = { {&bass, 1.35f, 0.25f, 0.20f}, {&clap, 1.9f, 0.08f, 0.20f}, {&treble, 1.6f, 0.015f, 0.09f}, {&mid, 1.9f, 0.08f, 0.20f} };
    static constexpr int WINDOW = 1024;
    std::array<float, WINDOW> recent = {};
    int recent_at = 0;

    // The spectrum of the last 21 ms.
    Spectrum Look() const
    {
        float wave[WINDOW];
        for(int i = 0; i < WINDOW; i++) wave[i] = recent[(recent_at + i) % WINDOW] * (0.5f - 0.5f * std::cos(6.2831853f * i / WINDOW));
        rfft(wave, WINDOW / 2, FFT_FORWARD);

        Spectrum colors;
        const float width = (float)rate / WINDOW;       // Hz for each value
        for(int c = 0; c < COLORS; c++)
        {
            float from = 50 * std::pow(280.f, (float)c / COLORS), to = std::max(from + width, 50 * std::pow(280.f, (c + 1.f) / COLORS));
            int   first = (int)std::ceil(from / width), last = std::min(WINDOW / 2 - 1, (int)std::ceil(to / width) - 1);
            float sum = 0;
            for(int i = first; i <= last; i++) sum += wave[2 * i] * wave[2 * i] + wave[2 * i + 1] * wave[2 * i + 1];
            colors[c] = sum / std::max(1, last - first + 1);
        }
        return colors;
    }

    std::vector<float> silence;
    int     rate = 0, count = 0;
    float   power = 0, waiting = 0, loudest = 0;

public:
    MusicEars() { SetRate(48000); }
    // The trackers point into this object.
    MusicEars(const MusicEars&) = delete;
    MusicEars& operator=(const MusicEars&) = delete;
};
