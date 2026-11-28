#pragma once

#include "source.h"

#include <QElapsedTimer>
#include <QTimer>
#include <random>

// A simulated headband for trying the app and for tests: pads that settle,
// mains hum, background EEG, and 10 Hz alpha that grows with closed eyes and
// drifts slowly during the meter phase, plus an occasional jaw-clench burst.
class DemoSource : public Source {
    Q_OBJECT

public:
    explicit DemoSource(QObject *parent = nullptr);

    void connectDevice() override;
    void startResist() override;
    void startSignal() override;
    void shutdown() override { m_timer.stop(); }
    bool simulated() const override { return true; }
    QStringList channels() const override { return {"O2", "T3", "T4", "O1"}; }
    Batch drain() override;
    void setEyesHint(EyesHint hint) override { m_hint = hint; }

private:
    void tick();

    QTimer m_timer;
    QElapsedTimer m_clock;
    enum class Mode { Idle, Resist, Signal } m_mode = Mode::Idle;
    double m_resistStart = 0;
    long long m_sample = 0;
    EyesHint m_hint = EyesHint::None;
    double m_pink[4] = {0, 0, 0, 0};
    double m_alphaEnv = 0.2;
    std::mt19937 m_rng{12345};
    Batch m_pending;
};
