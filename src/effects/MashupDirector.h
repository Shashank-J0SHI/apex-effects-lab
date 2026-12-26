// Decides which one effect Audio Mashup shows, and when it changes.
//
// When: at the start of a new part of the song, or on a whole bar after the scene has
// lasted long enough. Drops and breaks change it at once.
//   New parts are found like in Foote's novelty method: the sound of the last 4 beats is
//   compared with the 16 beats before. The numbers were chosen on 13 songs and checked
//   on 13 others.
// What: the effect that fits the sound of this moment, but the longer an effect has not
// been shown, the better its chances. So none is forgotten and none stays.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <deque>
#include <vector>
#include "MusicEars.h"

struct MashupDirector
{
    enum Scene { VU, PARTY, FLAME, WHITE, COLOR, SCENES };      // WHITE and COLOR are lightning
    enum Reason { START, LENGTH, SECTION, DROP, BREAK, NO_BEAT };

    struct Sound
    {
        float bass, treble, loud;                               // sizes
        bool  bass_hit = false, clap_hit = false, treble_hit = false;
        const std::vector<MusicEars::Spectrum>* spectra = nullptr;
    };

    Scene   scene    = PARTY;
    Reason  reason   = START;                   // of the last change
    bool    changed  = false;                   // in this step
    float   presence = 0;                       // 0 in silence, 1 while music plays
    float   energy   = 0.5f;                    // 0 calm, 1 loud, for this song

    // beat: the clock's beat, or a real one when the clock is unsure.
    // scene_beats: about how long a scene lasts in normal parts.
    void Step(const Sound& sound, bool beat, float seconds, float scene_beats)
    {
        changed   = false;
        quiet     = sound.loud > 0.0003f ? 0 : quiet + seconds;
        bool play = quiet < 1.5f;
        presence  = std::clamp(presence + (play ? seconds / 0.15f : -seconds / 0.5f), 0.f, 1.f);

        if(!play)
        {
            // The next song starts fresh, but does not start with the same scenes.
            MashupDirector fresh;
            std::copy(waiting, waiting + SCENES, fresh.waiting);
            fresh.scene    = scene;
            fresh.presence = presence;
            *this = fresh;
        }
        else if(quiet == 0)
        {
            Listen(sound, seconds);
            Count(sound, beat, seconds);
            Choose(sound, beat, seconds, scene_beats);
        }
    }

private:
    // One kind of sound and its range in this song.
    struct Band
    {
        float fast = 0, slow = 0, before = 0, low = 0, high = 0;

        void Step(float value, float seconds, bool learning)
        {
            fast   += (value - fast)   * std::min(1.f, seconds / 0.15f);
            slow   += (value - slow)   * std::min(1.f, seconds / 0.5f);
            before += (value - before) * std::min(1.f, seconds / 2.0f);
            if(learning) { low = high = slow; return; }

            // Widen at once, narrow slowly, so that a long chorus stays loud.
            low  = std::min(slow, low  + (slow - low)  * seconds / 30);
            high = std::max(slow, high + (slow - high) * seconds / 30);
        }

        // Near 0.5 while the song has hardly changed, because the range says little then.
        float Place(float value) const
        {
            float range = high - low;
            float trust = high > 0 ? std::clamp((range / high - 0.12f) / 0.15f, 0.f, 1.f) : 0;
            return trust > 0 ? 0.5f + (std::clamp((value - low) / range, 0.f, 1.f) - 0.5f) * trust : 0.5f;
        }
    };

    void Listen(const Sound& sound, float seconds)
    {
        const float values[3]  = { sound.bass, sound.loud, sound.treble };
        const float weights[3] = { 0.5f, 0.3f, 0.2f };

        if(played == 0) for(int i = 0; i < 3; i++) bands[i].fast = bands[i].slow = bands[i].before = values[i];
        played += seconds;

        energy = jump = earlier = 0;
        for(int i = 0; i < 3; i++)
        {
            Band& b = bands[i];
            b.Step(values[i], seconds, played < 2);
            energy  += weights[i] * b.Place(b.slow);
            earlier += weights[i] * b.Place(b.before);
            // How far the sound has jumped above the last seconds, compared with its size.
            jump    += weights[i] * std::clamp((b.fast - b.before) / std::max(0.0003f, b.high), -1.f, 1.f);
        }
        hits += ((sound.bass_hit || sound.clap_hit) - hits * seconds) / 3;                  // each second, over about 3 s
        claps += (sound.clap_hit - claps * seconds) / 3;
        hats  += (sound.treble_hit - hats * seconds) / 3;
    }

    // What one beat sounded like, in decibels: the average of each range, and how much its peak stands out.
    static constexpr int COLORS = MusicEars::COLORS, PAST = 16, RECENT = 4;
    using Beat = std::array<float, 2 * COLORS>;

    void Count(const Sound& sound, bool beat, float seconds)
    {
        if(sound.spectra) for(const MusicEars::Spectrum& spectrum : *sound.spectra)
        {
            for(int c = 0; c < COLORS; c++)
            {
                sum[c] += spectrum[c];
                top[c]  = std::max(top[c], spectrum[c]);
                loudest = std::max(loudest, spectrum[c]);
            }
            looks++;
        }
        beat_time += seconds;
        if(!beat || beat_time < 0.1f || looks == 0) return;

        Beat now;
        for(int c = 0; c < COLORS; c++)
        {
            float average = sum[c] / looks + loudest * 1e-9f + 1e-20f;
            now[c]          = 10 * std::log10(average);
            now[c + COLORS] = 5 * std::log10((top[c] + loudest * 1e-9f + 1e-20f) / average);
            sum[c] = top[c] = 0;
        }
        looks     = 0;
        beat_time = 0;
        part_beats++;
        scene_length++;
        since_part++;
        beats.push_back(now);
        if(beats.size() > PAST + RECENT) beats.pop_front();
        if(beats.size() < PAST / 2 + RECENT) return;

        const int past = (int)beats.size() - RECENT;
        float     novelty = 0;
        for(int i = 0; i < 2 * COLORS; i++)
        {
            float a = 0, b = 0;
            for(int n = 0; n < (int)beats.size(); n++) (n < past ? a : b) += beats[n][i] / (n < past ? past : RECENT);
            novelty += std::abs(a - b) / (2 * COLORS) / 6;
        }

        // It must stand out from what this song does all the time.
        float usual = 0, spread = 0;
        for(float n : novelties) usual += n / novelties.size();
        for(float n : novelties) spread += (n - usual) * (n - usual) / novelties.size();
        bool stands_out = novelties.size() >= 6 && novelty > usual + 1.2f * (std::sqrt(spread) + 0.05f);
        novelties.push_back(novelty);
        if(novelties.size() > 48) novelties.pop_front();
        if(!stands_out || since_part < 16) return;

        new_part   = true;
        part_beats = RECENT;        // it began 4 beats ago
        since_part = 0;
        beats.erase(beats.begin(), beats.begin() + past);
    }

    // How well a scene suits the sound now, from 0 to 1.
    float Fit(Scene s) const
    {
        float calm = 1 - energy, middle = 1 - std::abs(energy - 0.5f) * 2;
        float busy = std::min(1.f, hats / 3), clappy = std::min(1.f, claps / 0.8f);
        switch(s)
        {
        case VU:     return 0.7f * calm + 0.3f * busy;          // shows treble and voices
        case PARTY:  return 0.7f * middle + 0.3f * std::min(1.f, hits / 1.5f);
        case FLAME:  return energy;                             // shows bass
        case WHITE:  return 0.7f * energy + 0.3f * clappy;
        case COLOR:  return 0.5f * middle + 0.5f * clappy;
        default:     return 0;
        }
    }

    static bool Lightning(Scene s) { return s == WHITE || s == COLOR; }

    // only: scenes to choose from, or all when it is empty.
    Scene Best(std::vector<Scene> only = {}) const
    {
        if(only.empty()) only = { VU, PARTY, FLAME, WHITE, COLOR };
        Scene best = scene;
        float most = -99;
        for(Scene s : only)
        {
            if(s == scene) continue;
            float score = Fit(s) + 0.35f * std::min(waiting[s], 8);
            if(Lightning(s) && Lightning(scene)) score -= 0.5f;     // they look alike
            if(Lightning(s) && hits < 1.1f)      score -= 9;        // it would stay dark
            if(score > most) { most = score; best = s; }
        }
        return best;
    }

    void Choose(const Sound& sound, bool beat, float seconds, float scene_beats)
    {
        held     += seconds;
        since_drop += seconds;
        since_calm += seconds;
        since_hit = sound.bass_hit || sound.clap_hit ? 0 : since_hit + seconds;
        const bool hit = beat || sound.bass_hit;

        // A drop: everything gets much louder at once after a calmer moment.
        if(hit && played > 2 && earlier < 0.65f && jump > 0.35f && held > 1 && since_drop > 8)
        {
            since_drop = 0;
            CatchUp();
            Show(Best({FLAME, WHITE}), DROP);
            part_beats = 0;
            return;
        }

        // A break: the bass is suddenly gone.
        no_bass = bands[0].fast < 0.3f * bands[0].before ? no_bass + seconds : 0;
        if(no_bass > 0.5f && held > 1 && since_calm > 8)
        {
            since_calm = 0;
            CatchUp();
            Show(Best({VU, PARTY}), BREAK);
            part_beats = 0;
            return;
        }

        // Lightning without anything to strike on is just dark.
        if(Lightning(scene) && since_hit > 0.9f) { since_calm = 0; Show(Best({VU, PARTY}), NO_BEAT); return; }

        if(!beat) return;
        if(new_part && held > 1.5f) { Show(Best(), SECTION); return; }

        // Loud parts change faster. Lightning is strong, so it is shorter.
        float length = scene_beats * (energy > 0.65f || Lightning(scene) ? 0.5f : 1);
        bool  bar    = part_beats % 4 == 0;
        // The time limit helps when the tempo was misheard.
        if((bar && scene_length >= length && held > 3.4f) || held > scene_beats * 0.7f) Show(Best(), LENGTH);
    }

    void CatchUp()
    {
        for(Band& b : bands) { b.slow = b.before = b.fast; b.high = std::max(b.high, b.slow); b.low = std::min(b.low, b.slow); }
    }

    void Show(Scene next, Reason why)
    {
        for(int& w : waiting) w++;
        waiting[next] = 0;
        changed       = next != scene;
        scene         = next;
        reason        = why;
        held          = no_bass = since_hit = 0;
        scene_length  = 0;
        new_part      = false;
    }

    Band    bands[3];
    float   earlier = 0.5f, jump = 0;                           // energy over the last 2 seconds, and its rise
    float   hits = 0, claps = 0, hats = 0;                      // each second
    float   played = 0, quiet = 10, held = 0, no_bass = 0, since_hit = 0, since_drop = 10, since_calm = 10;   // seconds
    int     waiting[SCENES] = { 2, 0, 2, 1, 1 };                // changes since each scene was shown
    int     scene_length = 0, part_beats = 0;                   // beats
    std::deque<Beat>  beats;
    std::deque<float> novelties;                                // the last 48
    float   sum[COLORS] = {}, top[COLORS] = {}, loudest = 0, beat_time = 0;
    int     looks = 0, since_part = 0;
    bool    new_part = false;
};
