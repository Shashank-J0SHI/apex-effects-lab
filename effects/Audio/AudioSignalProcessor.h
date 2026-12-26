/*---------------------------------------------------------*\
| AudioSignalProcessor.h                                    |
|                                                           |
|   OpenRGB Effects Plugin Audio Signal Processor           |
|                                                           |
|   This file is part of the OpenRGB Effects Plugin project |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#pragma once

#include <atomic>
#include <vector>
#include "AudioSettingsStruct.h"
#include "AudioDataStruct.h"

class AudioSignalProcessor
{
public:
    AudioSignalProcessor();

    void SetNormalization(Audio::AudioSettingsStruct*);
    void Process(int, Audio::AudioSettingsStruct*);
    const Audio::AudioDataStruct& Data();

    // While this is set, effects stepped on this thread get these 256 values instead of
    // the sound device. Audio Mashup uses it to feed its parts.
    static inline thread_local const float* prepared = nullptr;

    // For the self-test: use a made-up moving signal instead of the sound device.
    static inline std::atomic<bool> test_signal{false};
    static inline std::atomic<float> test_level{1.f};

    // For --playfile: Audio Mashup plays this 48000 Hz mono sound instead of the sound device.
    static inline const std::vector<float>* test_sound = nullptr;

private:
    Audio::AudioDataStruct  data;
    unsigned int            test_frame = 0;
};
