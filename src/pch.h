// Precompiled: the headers nearly every file pulls in. Without this a clean
// build re-parses Qt and nlohmann/json about 250 times.
#pragma once
#include "lab_defines.h"
#if defined __cplusplus
#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <QtWidgets>
#include <nlohmann/json.hpp>
#endif
