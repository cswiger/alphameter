#include "demosource.h"

#include <algorithm>
#include <cmath>

DemoSource::DemoSource(QObject *parent) : Source(parent) {
    m_timer.setInterval(40);
    connect(&m_timer, &QTimer::timeout, this, &DemoSource::tick);
}

void DemoSource::connectDevice() {
    emit status(tr("Looking for the headband…"));
    QTimer::singleShot(600, this, [this] {
        m_clock.start();
        m_timer.start();
        emit connected(tr("Demo headband"), 87);
    });
}

void DemoSource::startResist() {
    m_mode = Mode::Resist;
    m_resistStart = m_clock.elapsed() / 1000.0;
}

void DemoSource::startSignal() { m_mode = Mode::Signal; }

Source::Batch DemoSource::drain() {
    Batch out = std::move(m_pending);
    m_pending = {};
    return out;
}

void DemoSource::tick() {
    std::normal_distribution<double> gauss(0.0, 1.0);
    const double now = m_clock.elapsed() / 1000.0;

    if (m_mode == Mode::Resist) {
        // Each pad starts poor and settles, some faster than others, the way
        // pads do while the band is adjusted.
        const double t = now - m_resistStart;
        const double rates[4] = {0.9, 0.6, 0.4, 1.2}, floors[4] = {420e3, 380e3, 610e3, 290e3};
        m_pending.resist.resize(4);
        for (int c = 0; c < 4; c++)
            m_pending.resist[c] = floors[c] + 4e6 * std::exp(-rates[c] * t) * (1 + 0.05 * gauss(m_rng));
        m_pending.resistUpdated = true;
        return;
    }
    if (m_mode != Mode::Signal) return;

    // Without calibration hints, alpha drifts slowly between relaxed and busy.
    const double target = m_hint == EyesHint::Closed ? 1.0
                        : m_hint == EyesHint::Open ? 0.12
                                                   : 0.45 + 0.4 * std::sin(m_sample / 250.0 * 2 * M_PI / 70.0);
    const long long due = std::llround(m_clock.elapsed() * 0.25);  // 250 Hz
    while (m_sample < due) {
        const double t = m_sample / 250.0;
        m_alphaEnv += (target - m_alphaEnv) * 0.004 + 0.002 * gauss(m_rng);
        m_alphaEnv = std::clamp(m_alphaEnv, 0.05, 1.2);
        // Alpha comes in waxing and waning spindles.
        const double spindle = 0.6 + 0.4 * std::sin(2 * M_PI * 0.7 * t);
        const double alpha = 30e-6 * m_alphaEnv * spindle * std::sin(2 * M_PI * 10.2 * t);
        const double hum = 120e-6 * std::sin(2 * M_PI * 60 * t);
        // A jaw clench every 25 s or so, mostly on the temporal pads.
        const bool clench = std::fmod(t, 25.0) > 20.0 && std::fmod(t, 25.0) < 20.8;

        std::vector<double> frame(4);
        const double occipital[4] = {1.0, 0.25, 0.25, 1.0};  // O2, T3, T4, O1
        for (int c = 0; c < 4; c++) {
            m_pink[c] = 0.97 * m_pink[c] + gauss(m_rng) * 4e-6;
            double v = m_pink[c] + gauss(m_rng) * 3e-6 + alpha * occipital[c] + hum;
            if (clench) v += (c == 1 || c == 2 ? 80e-6 : 25e-6) * gauss(m_rng);
            frame[c] = v;
        }
        m_pending.frames.push_back(std::move(frame));
        ++m_sample;
    }
}
