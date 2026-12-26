// Command line helpers. None of them reach the real bars.
#pragma once

#include <QString>

// Each input line is 50 RRGGBB colors; each output line is the 4 packets in hex.
int EncodeFrames(const QString& in_path, const QString& out_path);

// Runs one effect on the simulated bars and writes every frame as 50 RRGGBB colors.
// settings: {"effect", "seconds", "speed", "slider2", "brightness", "colors", "custom"}
int DumpEffect(const QString& settings_path, const QString& out_path);

// Compares the two screen capture methods. Writes only timings and a color difference.
int BenchCapture(const QString& out_path);

// Runs Audio Mashup on a recording: plain 48000 Hz mono 32-bit float samples, faster than real time.
// Each output line is one frame: scene, bass hit, clap hit, treble hit, lightning,
// clock beat, tempo, how sure, reason of the last change, energy, and 50 RRGGBB colors.
int PlayFile(const QString& in_path, const QString& out_path);

// Listens to a sound device and writes one line of levels per second. Keeps no sound.
int ListenLevels(int seconds, int device, const QString& out_path);
