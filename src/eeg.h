#pragma once

// Signal processing for the alpha meter. Nothing here knows about Qt or the
// headband, so it can be tested with synthetic signals.

#include <deque>
#include <vector>

struct BandPowers {
    double theta = 0, alpha = 0, beta = 0, total = 0;  // summed spectral power, 1–40 Hz bins
    double rmsUv = 0;                                  // RMS of the 1–40 Hz part, in microvolts
    double alphaPercent() const { return total > 0 ? 100.0 * alpha / total : 0.0; }
};

// Band powers over one window, from a Hann-windowed DFT of only the 1–40 Hz
// bins. Mains hum (50/60 Hz) and slow electrode drift sit outside that range,
// so they don't dilute the alpha share.
class Spectrum {
public:
    explicit Spectrum(double sampleRate = 250.0, int window = 500);
    BandPowers analyze(const double *samples) const;  // reads window() samples
    int window() const { return m_n; }

private:
    double m_fs;
    int m_n;
    int m_kLo, m_kHi;
    std::vector<double> m_hann;
    std::vector<std::vector<double>> m_cos, m_sin;
};

struct AlphaEstimate {
    double seconds = 0;             // stream time at the end of the window
    double alphaPercent = 0;        // mean alpha share over the alpha channels
    bool artifact = false;          // movement, jaw or a loose pad: don't trust this one
    std::vector<double> channelAlpha, channelRmsUv;
};

// Turns a multichannel sample stream into an alpha estimate every `hop`
// samples. Alpha comes from the occipital channels (O1/O2), where closing the
// eyes shows up most strongly; every channel takes part in artifact detection,
// because a jaw clench on T3 also wrecks the occipital spectrum.
class AlphaTracker {
public:
    AlphaTracker(int channels, std::vector<int> alphaChannels, double sampleRate = 250.0, int window = 500,
                 int hop = 62);

    // frames[i] holds one sample per channel, in volts.
    std::vector<AlphaEstimate> push(const std::vector<std::vector<double>> &frames);
    void reset();

    // A window is an artifact when any channel's 1–40 Hz RMS exceeds this many
    // times its recent median.
    static constexpr double kArtifactRatio = 2.2;

private:
    AlphaEstimate estimate();

    int m_channels;
    std::vector<int> m_alphaChannels;
    double m_fs;
    int m_hop;
    Spectrum m_spectrum;
    std::vector<std::vector<double>> m_buf;
    long long m_total = 0, m_nextAt;
    int m_warmup = 0;
    std::vector<std::deque<double>> m_rmsHistory;
};

// The needle's value: exponential smoothing of the alpha share, frozen during
// artifacts, mapped onto the range found in calibration.
class AlphaMeter {
public:
    void setRange(double low, double high);
    double low() const { return m_low; }
    double high() const { return m_high; }
    void reset();
    // Returns the meter level, 0..1 (slightly above 1 is allowed for peaks).
    double update(const AlphaEstimate &e, double dtSeconds);
    double smoothedAlpha() const { return m_smoothed; }
    double level() const;

    double timeConstant = 2.5;  // seconds

private:
    double m_low = 2, m_high = 35;
    double m_smoothed = -1;
};

// Collects alpha shares during the eyes-open and eyes-closed calibration
// phases and turns them into a meter range.
class Calibration {
public:
    void addOpen(double alphaPercent) { m_open.push_back(alphaPercent); }
    void addClosed(double alphaPercent) { m_closed.push_back(alphaPercent); }
    void clear() { m_open.clear(); m_closed.clear(); }
    size_t openCount() const { return m_open.size(); }
    size_t closedCount() const { return m_closed.size(); }

    struct Result { double low, high; bool clearDifference; };
    // low = typical eyes-open alpha; high = strong eyes-closed alpha. If closing
    // the eyes made little difference, the range is widened and
    // clearDifference is false so the window can say so.
    Result result() const;

    static double percentile(std::vector<double> v, double p);

private:
    std::vector<double> m_open, m_closed;
};
