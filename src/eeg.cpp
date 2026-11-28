#include "eeg.h"

#include <algorithm>
#include <cmath>

Spectrum::Spectrum(double sampleRate, int window) : m_fs(sampleRate), m_n(window) {
    const double binHz = m_fs / m_n;
    m_kLo = std::max(1, int(std::ceil(1.0 / binHz)));
    m_kHi = int(std::floor(40.0 / binHz));
    m_hann.resize(m_n);
    for (int i = 0; i < m_n; i++) m_hann[i] = 0.5 * (1 - std::cos(2 * M_PI * i / (m_n - 1)));
    // Precomputed twiddles: the same ~80 bins are evaluated several times a
    // second on four channels.
    for (int k = m_kLo; k <= m_kHi; k++) {
        std::vector<double> c(m_n), s(m_n);
        for (int i = 0; i < m_n; i++) {
            const double a = 2 * M_PI * k * i / m_n;
            c[i] = std::cos(a);
            s[i] = std::sin(a);
        }
        m_cos.push_back(std::move(c));
        m_sin.push_back(std::move(s));
    }
}

BandPowers Spectrum::analyze(const double *x) const {
    double mean = 0;
    for (int i = 0; i < m_n; i++) mean += x[i];
    mean /= m_n;
    std::vector<double> w(m_n);
    for (int i = 0; i < m_n; i++) w[i] = (x[i] - mean) * m_hann[i];

    BandPowers b;
    const double binHz = m_fs / m_n;
    for (int k = m_kLo; k <= m_kHi; k++) {
        const auto &c = m_cos[k - m_kLo], &s = m_sin[k - m_kLo];
        double re = 0, im = 0;
        for (int i = 0; i < m_n; i++) { re += w[i] * c[i]; im -= w[i] * s[i]; }
        const double p = re * re + im * im, f = k * binHz;
        b.total += p;
        if (f >= 4 && f < 8) b.theta += p;
        else if (f >= 8 && f <= 13) b.alpha += p;
        else if (f > 13 && f <= 30) b.beta += p;
    }
    // Parseval for the one-sided band, undoing the Hann window's mean square (3/8).
    b.rmsUv = std::sqrt(2.0 * b.total / (double(m_n) * m_n * 0.375)) * 1e6;
    return b;
}

AlphaTracker::AlphaTracker(int channels, std::vector<int> alphaChannels, double sampleRate, int window, int hop)
    : m_channels(channels), m_alphaChannels(std::move(alphaChannels)), m_fs(sampleRate), m_hop(hop),
      m_spectrum(sampleRate, window), m_nextAt(window) {
    reset();
}

void AlphaTracker::reset() {
    m_buf.assign(m_channels, {});
    m_rmsHistory.assign(m_channels, {});
    m_total = 0;
    m_nextAt = m_spectrum.window();
    // The first windows after the stream starts carry the amplifier settling.
    m_warmup = 2;
}

std::vector<AlphaEstimate> AlphaTracker::push(const std::vector<std::vector<double>> &frames) {
    std::vector<AlphaEstimate> out;
    const size_t keep = size_t(m_spectrum.window());
    for (const auto &f : frames) {
        for (int c = 0; c < m_channels; c++) m_buf[c].push_back(c < int(f.size()) ? f[c] : 0.0);
        ++m_total;
        if (m_total >= m_nextAt) {
            m_nextAt = m_total + m_hop;
            out.push_back(estimate());
        }
        if (m_buf[0].size() > keep * 4)
            for (auto &b : m_buf) b.erase(b.begin(), b.end() - keep);
    }
    return out;
}

AlphaEstimate AlphaTracker::estimate() {
    const int n = m_spectrum.window();
    AlphaEstimate e;
    e.seconds = m_total / m_fs;
    e.channelAlpha.resize(m_channels);
    e.channelRmsUv.resize(m_channels);
    bool artifact = m_warmup > 0;
    if (m_warmup > 0) --m_warmup;

    for (int c = 0; c < m_channels; c++) {
        const BandPowers b = m_spectrum.analyze(m_buf[c].data() + m_buf[c].size() - n);
        e.channelAlpha[c] = b.alphaPercent();
        e.channelRmsUv[c] = b.rmsUv;

        // Compare with this channel's recent clean windows (about 30 s).
        auto &h = m_rmsHistory[c];
        bool bad = false;
        if (h.size() >= 8) {
            std::vector<double> sorted(h.begin(), h.end());
            std::nth_element(sorted.begin(), sorted.begin() + sorted.size() / 2, sorted.end());
            bad = b.rmsUv > kArtifactRatio * sorted[sorted.size() / 2];
        }
        if (!bad && !artifact) {
            h.push_back(b.rmsUv);
            if (h.size() > 120) h.pop_front();
        }
        artifact |= bad;
    }

    double sum = 0;
    for (int c : m_alphaChannels) sum += e.channelAlpha[c];
    e.alphaPercent = m_alphaChannels.empty() ? 0 : sum / m_alphaChannels.size();
    e.artifact = artifact;
    return e;
}

void AlphaMeter::setRange(double low, double high) {
    m_low = low;
    m_high = std::max(high, low + 1.0);
}

void AlphaMeter::reset() { m_smoothed = -1; }

double AlphaMeter::update(const AlphaEstimate &e, double dt) {
    if (!e.artifact) {
        if (m_smoothed < 0) m_smoothed = e.alphaPercent;
        else m_smoothed += (1 - std::exp(-dt / timeConstant)) * (e.alphaPercent - m_smoothed);
    }
    return level();
}

double AlphaMeter::level() const {
    if (m_smoothed < 0) return 0;
    return std::clamp((m_smoothed - m_low) / (m_high - m_low), 0.0, 1.08);
}

double Calibration::percentile(std::vector<double> v, double p) {
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    const double pos = p * (v.size() - 1);
    const size_t i = size_t(pos);
    const double frac = pos - i;
    return i + 1 < v.size() ? v[i] * (1 - frac) + v[i + 1] * frac : v[i];
}

Calibration::Result Calibration::result() const {
    const double low = m_open.empty() ? 2.0 : percentile(m_open, 0.5);
    double high = m_closed.empty() ? 35.0 : percentile(m_closed, 0.75);
    // At least a few points of difference, and twice the resting level,
    // count as a clear eyes-closed response.
    const bool clear = high >= low + 5.0 && high >= low * 2.0;
    if (!clear) high = std::max(high, low + 15.0);
    return {low, high, clear};
}
