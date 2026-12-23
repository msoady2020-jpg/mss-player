#if defined(_MSC_VER)
#define _USE_MATH_DEFINES
#endif

#include "mss/media/SpectrumAnalyzer.h"

#include <cstdio>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstring>

#include "mss/core/Fs.h"
#include "mss/core/Log.h"
#include "mss/core/Process.h"

namespace mss::media {
namespace {

constexpr int kSampleRate = 22050;      // enough for a spectrum display
constexpr double kWindowSeconds = 4.0;  // analysed per ffmpeg call
constexpr int kHop = SpectrumAnalyzer::kFftSize / 2;

// In-place iterative radix-2 FFT.
void fft(std::vector<double>& re, std::vector<double>& im) {
    const size_t n = re.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) {
            std::swap(re[i], re[j]);
            std::swap(im[i], im[j]);
        }
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const double angle = -2.0 * M_PI / static_cast<double>(len);
        const double wr = std::cos(angle);
        const double wi = std::sin(angle);
        for (size_t i = 0; i < n; i += len) {
            double cr = 1.0;
            double ci = 0.0;
            for (size_t k = 0; k < len / 2; ++k) {
                const double ur = re[i + k];
                const double ui = im[i + k];
                const double vr = re[i + k + len / 2] * cr - im[i + k + len / 2] * ci;
                const double vi = re[i + k + len / 2] * ci + im[i + k + len / 2] * cr;
                re[i + k] = ur + vr;
                im[i + k] = ui + vi;
                re[i + k + len / 2] = ur - vr;
                im[i + k + len / 2] = ui - vi;
                const double nextR = cr * wr - ci * wi;
                ci = cr * wi + ci * wr;
                cr = nextR;
            }
        }
    }
}

}  // namespace

SpectrumAnalyzer::SpectrumAnalyzer() : worker_(&SpectrumAnalyzer::workerLoop, this) {}

SpectrumAnalyzer::~SpectrumAnalyzer() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        quit_ = true;
    }
    cv_.notify_all();
    if (worker_.joinable()) worker_.join();
}

void SpectrumAnalyzer::setFfmpegPath(const std::string& path) {
    std::lock_guard<std::mutex> lock(mutex_);
    ffmpegPath_ = path;
}

void SpectrumAnalyzer::setSource(const std::string& mediaPath) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (mediaPath_ == mediaPath) return;
        mediaPath_ = mediaPath;
        frames_.clear();
        coveredFrom_ = -1.0;
        coveredTo_ = -1.0;
        requested_ = -1.0;
    }
}

void SpectrumAnalyzer::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    mediaPath_.clear();
    frames_.clear();
    coveredFrom_ = -1.0;
    coveredTo_ = -1.0;
    requested_ = -1.0;
}

void SpectrumAnalyzer::requestWindow(double timeSec) {
    if (timeSec < 0.0) return;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (mediaPath_.empty() || ffmpegPath_.empty()) return;
        if (timeSec >= coveredFrom_ && timeSec + 0.5 < coveredTo_) return;  // already have it
        if (busy_) return;
        busy_ = true;
        requested_ = timeSec;
    }
    cv_.notify_one();
}

bool SpectrumAnalyzer::frameAt(double timeSec, float* bands, int count, float& level) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (frames_.empty()) return false;
    if (timeSec < frames_.front().timeSec || timeSec > frames_.back().timeSec + 0.1) return false;
    // Frames are evenly spaced; pick the nearest one.
    const double step = frames_.size() > 1 ? (frames_.back().timeSec - frames_.front().timeSec) /
                                                 static_cast<double>(frames_.size() - 1)
                                           : 0.0;
    size_t index = 0;
    if (step > 0.0) {
        const double offset = (timeSec - frames_.front().timeSec) / step;
        index = static_cast<size_t>(std::clamp(offset, 0.0, static_cast<double>(frames_.size() - 1)));
    }
    const Frame& frame = frames_[index];
    const int n = std::min(count, kBands);
    for (int i = 0; i < n; ++i) bands[i] = frame.bands[i];
    level = frame.level;
    return true;
}

void SpectrumAnalyzer::workerLoop() {
    for (;;) {
        double target = -1.0;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            cv_.wait(lock, [this] { return quit_ || busy_; });
            if (quit_) return;
            target = requested_;
        }
        if (target >= 0.0) analyseWindow(target);
        {
            std::lock_guard<std::mutex> lock(mutex_);
            busy_ = false;
        }
    }
}

void SpectrumAnalyzer::analyseWindow(double timeSec) {
    std::string media;
    std::string ffmpeg;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        media = mediaPath_;
        ffmpeg = ffmpegPath_;
    }
    if (media.empty() || ffmpeg.empty()) return;

    const std::string pcmPath = fs::join(fs::tempDir(), "mss-spectrum.pcm");
    fs::removeFile(pcmPath);

    const double start = std::max(0.0, timeSec - 0.25);
    char window[64];
    std::snprintf(window, sizeof window, "%.2f", kWindowSeconds);
    char position[64];
    std::snprintf(position, sizeof position, "%.3f", start);

    const ProcessResult result = runProcess({ffmpeg, "-nostdin", "-v", "error", "-ss", position, "-t", window, "-i",
                                             media, "-vn", "-ac", "1", "-ar", std::to_string(kSampleRate), "-f",
                                             "s16le", "-y", pcmPath});
    if (!result.started || !fs::isRegularFile(pcmPath)) {
        logWarn("spectrum", "ffmpeg could not decode audio: " + result.error);
        return;
    }

    std::string bytes;
    if (!fs::readFile(pcmPath, bytes) || bytes.size() < sizeof(int16_t) * kFftSize) {
        fs::removeFile(pcmPath);
        return;
    }
    fs::removeFile(pcmPath);

    std::vector<int16_t> samples(bytes.size() / sizeof(int16_t));
    std::memcpy(samples.data(), bytes.data(), samples.size() * sizeof(int16_t));

    std::vector<Frame> produced;
    analysePcm(samples, kSampleRate, start, produced);
    if (produced.empty()) return;

    std::lock_guard<std::mutex> lock(mutex_);
    frames_ = std::move(produced);
    coveredFrom_ = frames_.front().timeSec;
    coveredTo_ = frames_.back().timeSec;
}

void SpectrumAnalyzer::analysePcm(const std::vector<int16_t>& samples, int sampleRate, double startSec,
                                  std::vector<Frame>& out) {
    if (sampleRate <= 0 || samples.size() < static_cast<size_t>(kFftSize)) return;

    const double binHz = static_cast<double>(sampleRate) / static_cast<double>(kFftSize);
    // 32 log-spaced bands from 40 Hz to 16 kHz.
    double edges[SpectrumAnalyzer::kBands + 1];
    for (int i = 0; i <= SpectrumAnalyzer::kBands; ++i) {
        const double t = static_cast<double>(i) / static_cast<double>(SpectrumAnalyzer::kBands);
        edges[i] = 40.0 * std::pow(16000.0 / 40.0, t);
    }

    std::vector<double> window(kFftSize);
    for (int i = 0; i < kFftSize; ++i) {
        window[i] = 0.5 * (1.0 - std::cos(2.0 * M_PI * i / (kFftSize - 1)));
    }

    std::vector<double> re(kFftSize);
    std::vector<double> im(kFftSize);
    double smoothed[SpectrumAnalyzer::kBands] = {};

    for (size_t offset = 0; offset + kFftSize <= samples.size(); offset += kHop) {
        double sumSquares = 0.0;
        for (int i = 0; i < kFftSize; ++i) {
            const double v = static_cast<double>(samples[offset + static_cast<size_t>(i)]) / 32768.0;
            sumSquares += v * v;
            re[static_cast<size_t>(i)] = v * window[static_cast<size_t>(i)];
            im[static_cast<size_t>(i)] = 0.0;
        }
        fft(re, im);

        Frame frame;
        frame.timeSec = startSec + static_cast<double>(offset) / static_cast<double>(sampleRate);
        frame.level = static_cast<float>(std::sqrt(sumSquares / kFftSize));

        for (int band = 0; band < SpectrumAnalyzer::kBands; ++band) {
            const int firstBin = std::max(1, static_cast<int>(edges[band] / binHz));
            const int lastBin = std::max(firstBin, static_cast<int>(edges[band + 1] / binHz));
            double peak = 0.0;
            for (int bin = firstBin; bin <= lastBin && bin < kFftSize / 2; ++bin) {
                const double magnitude = std::hypot(re[static_cast<size_t>(bin)], im[static_cast<size_t>(bin)]);
                peak = std::max(peak, magnitude);
            }
            // -70 dB .. 0 dB mapped to 0..1, then smoothed so bars do not flicker.
            const double db = 20.0 * std::log10(std::max(peak, 1e-9) + 1e-9);
            const double normalised = std::clamp((db + 70.0) / 70.0, 0.0, 1.0);
            smoothed[band] = std::max(normalised, smoothed[band] * 0.72);
            frame.bands[band] = static_cast<float>(smoothed[band]);
        }
        out.push_back(frame);
    }
}

}  // namespace mss::media
