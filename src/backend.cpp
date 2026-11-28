#include "backend.h"

#include <QTime>
#include <cmath>

Backend::Backend(Source *source, const QString &settingsFile, QObject *parent)
    : QObject(parent), m_source(source),
      m_settings(settingsFile.isEmpty() ? std::make_unique<QSettings>("alphameter", "alphameter")
                                        : std::make_unique<QSettings>(settingsFile, QSettings::IniFormat)) {
    m_meter.setRange(m_settings->value("range/low", 2.0).toDouble(), m_settings->value("range/high", 35.0).toDouble());
    m_settleClock.start();

    connect(m_source, &Source::status, this, &Backend::setStatus);
    connect(m_source, &Source::problem, this, [this](const QString &message) {
        if (m_resumeMeter && m_retries < kMaxRetries) {
            ++m_retries;
            setStatus(tr("Reconnecting to the headband (try %1 of %2)…").arg(m_retries).arg(kMaxRetries));
            m_retryTimer.start(m_retryMs);
            return;
        }
        m_resumeMeter = false;
        setStatus(message);
        setPhase("problem");
    });
    m_retryTimer.setSingleShot(true);
    connect(&m_retryTimer, &QTimer::timeout, this, [this] { m_source->connectDevice(); });
    connect(m_source, &Source::connected, this, [this](const QString &name, int battery) {
        m_deviceName = name;
        m_battery = battery;
        m_channels = m_source->channels();
        std::vector<int> occipital;
        for (int i = 0; i < m_channels.size(); i++)
            if (m_channels[i].compare("O1", Qt::CaseInsensitive) == 0 ||
                m_channels[i].compare("O2", Qt::CaseInsensitive) == 0)
                occipital.push_back(i);
        if (occipital.empty())
            for (int i = 0; i < m_channels.size(); i++) occipital.push_back(i);
        m_tracker = std::make_unique<AlphaTracker>(m_channels.size(), occipital, m_source->sampleRate());
        m_resist.assign(m_channels.size(), INFINITY);
        emit deviceChanged();
        m_retries = 0;
        if (m_resumeMeter) resumeMeter();
        else checkContact();
    });
    connect(m_source, &Source::batteryChanged, this, [this](int percent) {
        m_battery = percent;
        emit deviceChanged();
    });
    connect(m_source, &Source::disconnected, this, [this] {
        if (streaming()) linkLost();
    });

    m_poll.setInterval(50);
    connect(&m_poll, &QTimer::timeout, this, &Backend::poll);
    m_poll.start();
}

bool Backend::demo() const { return m_source->simulated(); }

void Backend::setDurations(double settleHold, double calibratePhase, double calibrateIgnore) {
    m_settleHold = settleHold;
    m_calibratePhase = calibratePhase;
    m_calibrateIgnore = calibrateIgnore;
}

void Backend::start() {
    setPhase("connecting");
    m_source->connectDevice();
}

void Backend::reconnect() {
    m_resumeMeter = false;
    m_retries = 0;
    m_retryTimer.stop();
    setNotice({});
    start();
}

bool Backend::streaming() const {
    return m_phase == "settle" || m_phase == "calibrate-open" || m_phase == "calibrate-closed" || m_phase == "meter";
}

void Backend::linkLost() {
    // Only the meter resumes; a drop during settling or calibration starts
    // those over, since their readings would be incomplete anyway.
    m_resumeMeter = m_phase == "meter";
    m_retries = 0;
    setStatus(tr("Lost the headband's signal. Reconnecting…"));
    setPhase("connecting");
    m_source->connectDevice();
}

void Backend::resumeMeter() {
    m_resumeMeter = false;
    m_streamBase = m_streamSeconds;
    m_source->startSignal();
    setNotice(tr("Reconnected after a dropout at %1.").arg(QTime::currentTime().toString("h:mm")));
    setPhase("meter");
}

void Backend::setPhase(const QString &p) {
    if (p == m_phase) return;
    m_phase = p;
    if (streaming()) m_dataClock.restart();
    m_source->setEyesHint(p == "calibrate-closed" ? Source::EyesHint::Closed
                          : p == "calibrate-open" ? Source::EyesHint::Open
                                                  : Source::EyesHint::None);
    emit phaseChanged();
    emit progressChanged();
}

void Backend::setStatus(const QString &s) {
    if (s == m_status) return;
    m_status = s;
    emit statusChanged();
}

void Backend::setNotice(const QString &s) {
    if (s == m_notice) return;
    m_notice = s;
    emit noticeChanged();
}

void Backend::checkContact() {
    if (!m_tracker) return;
    m_settleGood = false;
    m_resist.assign(m_channels.size(), INFINITY);
    m_source->startResist();
    setPhase("settle");
    emit resistancesChanged();
}

void Backend::advance() {
    if (m_phase == "settle") beginCalibration();
    else if (m_phase == "calibrate-open" || m_phase == "calibrate-closed") {
        // Skipping keeps the last saved range.
        setNotice(tr("Calibration skipped; using the last saved range."));
        beginMeter();
    } else if (m_phase == "problem") reconnect();
}

void Backend::recalibrate() {
    if (m_phase == "settle" || m_phase == "meter" || m_phase == "calibrate-open" || m_phase == "calibrate-closed")
        beginCalibration();
}

void Backend::beginCalibration() {
    setNotice({});
    m_calibration.clear();
    m_source->startSignal();
    m_tracker->reset();
    m_meter.reset();
    m_streamSeconds = 0;
    m_streamBase = 0;
    m_phaseStart = 0;
    m_lastArtifact = -100;
    setPhase("calibrate-open");
}

void Backend::finishCalibration() {
    const auto r = m_calibration.result();
    m_meter.setRange(r.low, r.high);
    m_settings->setValue("range/low", r.low);
    m_settings->setValue("range/high", r.high);
    m_settings->sync();
    emit rangeChanged();
    setNotice(r.clearDifference
                  ? QString()
                  : tr("Closing your eyes didn't raise alpha much this time, so the meter uses a wider range. "
                       "Press C to calibrate again."));
    beginMeter();
}

void Backend::beginMeter() {
    m_source->startSignal();  // no-op if already streaming
    m_meterStart = m_streamSeconds;
    m_meterSeconds = 0;
    m_history.clear();
    m_lastHistory = m_streamSeconds;
    emit historyChanged();
    emit rangeChanged();
    setPhase("meter");
    emit cue();
}

QVariantList Backend::resistances() const {
    QVariantList out;
    for (double r : m_resist) out << (std::isfinite(r) ? r : 1e9);
    return out;
}

double Backend::settleProgress() const {
    if (!m_settleGood) return 0;
    if (m_settleHold <= 0) return 1;
    return std::min(1.0, (m_settleClock.elapsed() / 1000.0 - m_settleGoodSince) / m_settleHold);
}

double Backend::phaseProgress() const {
    if (m_phase != "calibrate-open" && m_phase != "calibrate-closed") return 0;
    return std::clamp((m_streamSeconds - m_phaseStart) / m_calibratePhase, 0.0, 1.0);
}

int Backend::phaseSecondsLeft() const {
    if (m_phase != "calibrate-open" && m_phase != "calibrate-closed") return 0;
    return int(std::ceil(std::max(0.0, m_calibratePhase - (m_streamSeconds - m_phaseStart))));
}

void Backend::poll() {
    Source::Batch batch = m_source->drain();
    if (!batch.frames.empty() || batch.resistUpdated) m_dataClock.restart();
    else if (streaming() && m_dataClock.isValid() && m_dataClock.elapsed() > m_stallMs) {
        linkLost();
        return;
    }

    if (batch.resistUpdated && m_phase == "settle") {
        for (size_t c = 0; c < batch.resist.size() && c < m_resist.size(); c++) m_resist[c] = batch.resist[c];
        bool allUsable = !m_resist.empty();
        for (double r : m_resist) allUsable &= r < kUsableOhms;
        const double now = m_settleClock.elapsed() / 1000.0;
        if (allUsable && !m_settleGood) m_settleGoodSince = now;
        m_settleGood = allUsable;
        emit resistancesChanged();
        if (settleProgress() >= 1.0) beginCalibration();
    }

    if (!batch.frames.empty() && m_tracker &&
        (m_phase == "calibrate-open" || m_phase == "calibrate-closed" || m_phase == "meter")) {
        for (const auto &e : m_tracker->push(batch.frames)) handle(e);
    }
}

void Backend::handle(const AlphaEstimate &e) {
    const double t = m_streamBase + e.seconds;
    const double dt = t - m_streamSeconds;
    m_streamSeconds = t;
    if (e.artifact) m_lastArtifact = t;
    // Hold the noise lamp a moment so a single blip is visible.
    m_noisy = t - m_lastArtifact < 1.0;
    m_meter.update(e, dt);
    emit meterChanged();

    const double inPhase = m_streamSeconds - m_phaseStart;
    if (m_phase == "calibrate-open" || m_phase == "calibrate-closed") {
        if (inPhase >= m_calibrateIgnore && !e.artifact) {
            if (m_phase == "calibrate-open") m_calibration.addOpen(e.alphaPercent);
            else m_calibration.addClosed(e.alphaPercent);
        }
        emit progressChanged();
        if (inPhase >= m_calibratePhase) {
            if (m_phase == "calibrate-open") {
                m_phaseStart = m_streamSeconds;
                setPhase("calibrate-closed");
                emit cue();
            } else {
                finishCalibration();
            }
        }
        return;
    }

    if (m_phase == "meter") {
        m_meterSeconds = m_streamSeconds - m_meterStart;
        if (m_streamSeconds - m_lastHistory >= 0.5) {
            m_lastHistory = m_streamSeconds;
            m_history << m_meter.level();
            while (m_history.size() > 360) m_history.removeFirst();  // three minutes
            emit historyChanged();
        }
    }
}
