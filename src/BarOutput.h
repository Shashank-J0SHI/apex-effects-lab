// The only code in this app that can reach real hardware: the Apex SAL-061 bars.
#pragma once

#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include "BarProtocol.h"

class BarOutput
{
public:
    // No frame above this share of full white is ever sent, whatever the caller asks for.
    static constexpr double MAX_LOAD = 0.90;

    typedef std::function<std::vector<RGBColor>()>          Source;     // called on the output thread
    typedef std::function<bool(const BarProtocol::Frame&)>  Writer;     // false means failed

    ~BarOutput() { Stop(); }

    // Finds the bars and starts sending. Returns an error message, or "" if it started.
    std::string Start(Source source);

    // The same loop with another writer; the self-test uses this with a fake device.
    void        StartWith(Source source, Writer writer);

    // Sends a short run of black frames, then nothing more.
    void        Stop();

    bool        Running() const { return running; }
    std::string Error();                    // why sending stopped by itself, or ""

private:
    void        Run(Source source, Writer writer);

    std::thread         worker;
    std::atomic<bool>   running{false};
    std::atomic<bool>   stopping{false};
    std::mutex          error_mutex;
    std::string         error;
};
