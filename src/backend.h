#pragma once

#include "eeg.h"
#include "source.h"

#include <QElapsedTimer>
#include <QObject>
#include <QSettings>
#include <QTimer>
#include <QVariantList>
#include <memory>

// The session: connect, settle the pads, calibrate, then drive the meter.
// Phases, as QML sees them: "connecting", "problem", "settle",
// "calibrate-open", "calibrate-closed", "meter".
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString phase READ phase NOTIFY phaseChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString notice READ notice NOTIFY noticeChanged)
    Q_PROPERTY(QString deviceName READ deviceName NOTIFY deviceChanged)
    Q_PROPERTY(int battery READ battery NOTIFY deviceChanged)
    Q_PROPERTY(bool demo READ demo CONSTANT)
    Q_PROPERTY(QStringList channels READ channels NOTIFY deviceChanged)
    Q_PROPERTY(QVariantList resistances READ resistances NOTIFY resistancesChanged)
    Q_PROPERTY(double settleProgress READ settleProgress NOTIFY resistancesChanged)
    Q_PROPERTY(double phaseProgress READ phaseProgress NOTIFY progressChanged)
    Q_PROPERTY(int phaseSecondsLeft READ phaseSecondsLeft NOTIFY progressChanged)
    Q_PROPERTY(double alpha READ alpha NOTIFY meterChanged)
    Q_PROPERTY(double level READ level NOTIFY meterChanged)
    Q_PROPERTY(bool noisy READ noisy NOTIFY meterChanged)
    Q_PROPERTY(double rangeLow READ rangeLow NOTIFY rangeChanged)
    Q_PROPERTY(double rangeHigh READ rangeHigh NOTIFY rangeChanged)
    Q_PROPERTY(QVariantList history READ history NOTIFY historyChanged)
    Q_PROPERTY(double sessionSeconds READ sessionSeconds NOTIFY historyChanged)

public:
    // Resistance grades, in ohms.
    static constexpr double kGoodOhms = 500e3, kUsableOhms = 2e6;
    Q_INVOKABLE double goodOhms() const { return kGoodOhms; }
    Q_INVOKABLE double usableOhms() const { return kUsableOhms; }

    explicit Backend(Source *source, const QString &settingsFile = {}, QObject *parent = nullptr);

    QString phase() const { return m_phase; }
    QString status() const { return m_status; }
    QString notice() const { return m_notice; }
    QString deviceName() const { return m_deviceName; }
    int battery() const { return m_battery; }
    bool demo() const;
    QStringList channels() const { return m_channels; }
    QVariantList resistances() const;
    double settleProgress() const;
    double phaseProgress() const;
    int phaseSecondsLeft() const;
    double alpha() const { return m_meter.smoothedAlpha() < 0 ? 0 : m_meter.smoothedAlpha(); }
    double level() const { return m_meter.level(); }
    bool noisy() const { return m_noisy; }
    double rangeLow() const { return m_meter.low(); }
    double rangeHigh() const { return m_meter.high(); }
    QVariantList history() const { return m_history; }
    double sessionSeconds() const { return m_meterSeconds; }

    Q_INVOKABLE void start();          // connect to the headband
    Q_INVOKABLE void advance();        // Space: move on from the current step
    Q_INVOKABLE void recalibrate();    // C
    Q_INVOKABLE void checkContact();   // K
    Q_INVOKABLE void reconnect();      // R

    // Test hooks: process whatever the source has buffered right now.
    void poll();
    void setDurations(double settleHold, double calibratePhase, double calibrateIgnore);
    void setLinkTimeouts(int stallMs, int retryMs) { m_stallMs = stallMs; m_retryMs = retryMs; }

signals:
    void phaseChanged();
    void statusChanged();
    void noticeChanged();
    void deviceChanged();
    void resistancesChanged();
    void progressChanged();
    void meterChanged();
    void rangeChanged();
    void historyChanged();
    void cue();  // a chime: open or close your eyes

private:
    void setPhase(const QString &p);
    void setStatus(const QString &s);
    void setNotice(const QString &s);
    void beginCalibration();
    void finishCalibration();
    void beginMeter();
    void handle(const AlphaEstimate &e);
    bool streaming() const;
    void linkLost();
    void resumeMeter();

    Source *m_source;
    std::unique_ptr<QSettings> m_settings;
    QTimer m_poll;
    QString m_phase = "connecting", m_status, m_notice, m_deviceName;
    int m_battery = -1;
    QStringList m_channels;
    std::vector<double> m_resist;
    QElapsedTimer m_settleClock;
    bool m_settleGood = false;
    double m_settleGoodSince = 0;

    std::unique_ptr<AlphaTracker> m_tracker;
    AlphaMeter m_meter;
    Calibration m_calibration;
    double m_streamSeconds = 0, m_phaseStart = 0, m_lastArtifact = -100, m_lastHistory = 0;
    double m_meterSeconds = 0, m_meterStart = 0;
    bool m_noisy = false;
    QVariantList m_history;

    double m_settleHold = 3.0, m_calibratePhase = 20.0, m_calibrateIgnore = 3.0;

    // Bluetooth links drop without the SDK always saying so; a stream that goes
    // quiet counts as a lost link. A drop during the meter reconnects and
    // resumes the meter with the same range, retrying a few times.
    QElapsedTimer m_dataClock;
    QTimer m_retryTimer;
    int m_stallMs = 4000, m_retryMs = 5000, m_retries = 0;
    static constexpr int kMaxRetries = 3;
    bool m_resumeMeter = false;
    double m_streamBase = 0;  // stream time carried across a tracker restart
};
