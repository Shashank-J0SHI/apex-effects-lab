#pragma once
#include <QString>

// Runs every effect on simulated devices and writes a table to report_path.
// Returns the number of effects that failed.
int RunSelfTest(const QString& report_path, bool only_sound = false);

// Plays every effect for 30 s through the bars' power limit at its maximum and
// into packets, which are only checked, never sent. Reports power and flashing.
// part of parts: which share of the effects to test, so several can run at once.
int RunSafetyTest(const QString& report_path, int part, int parts);
