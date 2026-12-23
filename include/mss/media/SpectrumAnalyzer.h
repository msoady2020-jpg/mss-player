#pragma once

#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace mss::media {

// Real audio spectrum for the player UI.
//
// mpv does not hand out its decoded samples, so the audio is decoded a second
// time by the bundled ffmpeg, in short windows, on a worker thread. The result
// is a table of FFT frames stamped with the playback time they belong to, and
// the UI asks for the frame that matches the position mpv is playing.
class SpectrumAnalyzer {
public:
    static constexpr int kBands = 32;
    static constexpr int kFftSize = 1024;

    struct Frame {
        double timeSec = 0.0;
        float bands[kBands] = {};
        float level = 0.0f;
    };

    SpectrumAnalyzer();
    ~SpectrumAnalyzer();

    SpectrumAnalyzer(const SpectrumAnalyzer&) = delete;
    SpectrumAnalyzer& operator=(const SpectrumAnalyzer&) = delete;

    void setFfmpegPath(const std::string& path);

    // A new media file invalidates everything that was analysed for the old one.
    void setSource(const std::string& mediaPath);
    void clear();

    // Asks the worker to analyse the window that starts at (or just before)
    // timeSec. Cheap to call every frame: repeated calls for the same window do
    // nothing.
    void requestWindow(double timeSec);

    // Copies the bands for timeSec. Returns false when nothing covers it yet.
    bool frameAt(double timeSec, float* bands, int count, float& level) const;

    // Pure analysis, exposed for the tests: turns mono PCM into frames.
    static void analysePcm(const std::vector<int16_t>& samples, int sampleRate, double startSec,
                           std::vector<Frame>& out);

private:
    void workerLoop();
    void analyseWindow(double timeSec);

    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::string ffmpegPath_;
    std::string mediaPath_;
    double requested_ = -1.0;
    double coveredFrom_ = -1.0;
    double coveredTo_ = -1.0;
    bool quit_ = false;
    bool busy_ = false;
    std::vector<Frame> frames_;
    std::thread worker_;
};

}  // namespace mss::media
