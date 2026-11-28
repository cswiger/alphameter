#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>
#include <cmath>
#include <random>

#include "backend.h"
#include "eeg.h"
#include "theme.h"
#include "translator.h"

namespace {

const double FS = 250.0;

// Four channels in the BrainBit 2 order (O2, T3, T4, O1): background noise,
// mains hum, and alpha of the given amplitude on the occipital pads.
std::vector<std::vector<double>> eeg(double seconds, double alphaUv, std::mt19937 &rng, double noiseUv = 6,
                                     double t0 = 0) {
    // Real EEG is dominated by slow activity (roughly 1/f), so the background
    // is low-passed noise with a little white noise on top.
    std::normal_distribution<double> g(0, 1);
    std::vector<std::vector<double>> frames;
    static double slow[4] = {0, 0, 0, 0};
    const double gain[4] = {1, 0.2, 0.2, 1};
    const int n = int(seconds * FS);
    for (int i = 0; i < n; i++) {
        const double t = t0 + i / FS;
        const double alpha = alphaUv * 1e-6 * std::sin(2 * M_PI * 10 * t);
        const double hum = 150e-6 * std::sin(2 * M_PI * 60 * t);
        std::vector<double> f(4);
        for (int c = 0; c < 4; c++) {
            slow[c] = 0.97 * slow[c] + noiseUv * 1e-6 * g(rng);
            f[c] = slow[c] + 0.5 * noiseUv * 1e-6 * g(rng) + gain[c] * alpha + hum;
        }
        frames.push_back(std::move(f));
    }
    return frames;
}

class FakeSource : public Source {
public:
    void connectDevice() override {
        ++connects;
        if (failConnects) emit problem("No headband found.");
        else emit connected("Fake", 50);
    }
    int connects = 0;
    bool failConnects = false;
    void startResist() override { resistStarted++; }
    void startSignal() override { signalStarted++; }
    void shutdown() override {}
    QStringList channels() const override { return {"O2", "T3", "T4", "O1"}; }
    Batch drain() override { Batch b = std::move(pending); pending = {}; return b; }
    Batch pending;
    int resistStarted = 0, signalStarted = 0;
};

}  // namespace

class AlphameterTests : public QObject {
    Q_OBJECT

private slots:
    void spectrumMeasuresAPureAlphaWave() {
        Spectrum s(FS, 500);
        std::vector<double> x(500);
        for (int i = 0; i < 500; i++) x[i] = 20e-6 * std::sin(2 * M_PI * 10 * i / FS);
        const BandPowers b = s.analyze(x.data());
        QVERIFY(b.alphaPercent() > 95);
        QVERIFY(std::abs(b.rmsUv - 20 / std::sqrt(2.0)) < 1.0);
    }

    void spectrumIgnoresMainsHum() {
        Spectrum s(FS, 500);
        std::vector<double> x(500);
        for (int i = 0; i < 500; i++)
            x[i] = 10e-6 * std::sin(2 * M_PI * 10 * i / FS) + 300e-6 * std::sin(2 * M_PI * 60 * i / FS);
        const BandPowers b = s.analyze(x.data());
        QVERIFY2(b.alphaPercent() > 90, qPrintable(QString::number(b.alphaPercent())));
        QVERIFY(b.rmsUv < 10);
    }

    void trackerSeesEyesClosedAlpha() {
        std::mt19937 rng(1);
        AlphaTracker t(4, {0, 3});
        double open = 0, closed = 0;
        int no = 0, nc = 0;
        for (auto &e : t.push(eeg(10, 2, rng))) if (e.seconds > 4) { open += e.alphaPercent; no++; }
        for (auto &e : t.push(eeg(10, 25, rng, 6, 10))) if (e.seconds > 14) { closed += e.alphaPercent; nc++; }
        open /= no;
        closed /= nc;
        QVERIFY2(open < 15, qPrintable(QString::number(open)));
        QVERIFY2(closed > 50, qPrintable(QString::number(closed)));
    }

    void trackerFlagsAMovementBurst() {
        std::mt19937 rng(2);
        AlphaTracker t(4, {0, 3});
        auto calm = t.push(eeg(12, 5, rng));
        int calmArtifacts = 0;
        for (size_t i = 2; i < calm.size(); i++) calmArtifacts += calm[i].artifact;
        QCOMPARE(calmArtifacts, 0);
        QVERIFY(calm[0].artifact);  // warm-up windows are never trusted

        // A jaw clench: big broadband noise for half a second.
        auto burst = eeg(0.5, 5, rng, 120, 12);
        auto during = t.push(burst);
        bool flagged = false;
        for (auto &e : during) flagged |= e.artifact;
        QVERIFY(flagged);
    }

    void meterSmoothsMapsAndFreezes() {
        AlphaMeter m;
        m.setRange(5, 25);
        AlphaEstimate e;
        e.alphaPercent = 15;
        m.update(e, 0.25);
        QCOMPARE(m.level(), 0.5);
        e.alphaPercent = 25;
        for (int i = 0; i < 4; i++) m.update(e, 0.25);  // one second: partway, not all the way
        QVERIFY(m.level() > 0.6 && m.level() < 0.9);
        const double before = m.level();
        e.alphaPercent = 0;
        e.artifact = true;
        m.update(e, 0.25);
        QCOMPARE(m.level(), before);
    }

    void calibrationFindsTheRange() {
        Calibration c;
        for (double v : {1.0, 2.0, 3.0, 2.0, 1.5}) c.addOpen(v);
        for (double v : {20.0, 30.0, 40.0, 50.0, 25.0}) c.addClosed(v);
        auto r = c.result();
        QCOMPARE(r.low, 2.0);
        QCOMPARE(r.high, 40.0);
        QVERIFY(r.clearDifference);

        Calibration weak;
        for (double v : {10.0, 11.0, 12.0}) weak.addOpen(v);
        for (double v : {12.0, 13.0, 14.0}) weak.addClosed(v);
        auto w = weak.result();
        QVERIFY(!w.clearDifference);
        QVERIFY(w.high >= w.low + 15);
    }

    void backendRunsAWholeSession() {
        QTemporaryDir dir;
        FakeSource src;
        Backend b(&src, dir.filePath("settings.ini"));
        b.setDurations(0, 4, 0.5);
        QSignalSpy cues(&b, &Backend::cue);

        b.start();
        QTRY_COMPARE(b.phase(), QString("settle"));
        QCOMPARE(src.resistStarted, 1);

        // A bad pad keeps it in settle; all good moves on.
        src.pending.resist = {300e3, 400e3, 5e6, 350e3};
        src.pending.resistUpdated = true;
        b.poll();
        QCOMPARE(b.phase(), QString("settle"));
        src.pending.resist = {300e3, 400e3, 600e3, 350e3};
        src.pending.resistUpdated = true;
        b.poll();
        QCOMPARE(b.phase(), QString("calibrate-open"));
        QCOMPARE(src.signalStarted, 1);

        std::mt19937 rng(3);
        src.pending.frames = eeg(4.5, 2, rng);
        b.poll();
        QCOMPARE(b.phase(), QString("calibrate-closed"));
        QCOMPARE(cues.count(), 1);

        src.pending.frames = eeg(4.5, 25, rng, 6, 4.5);
        b.poll();
        QCOMPARE(b.phase(), QString("meter"));
        QCOMPARE(cues.count(), 2);
        QVERIFY2(b.rangeLow() < 15 && b.rangeHigh() > 40,
                 qPrintable(QString("%1..%2").arg(b.rangeLow()).arg(b.rangeHigh())));
        QVERIFY(b.notice().isEmpty());

        // Strong alpha drives the needle high; the range was saved for next time.
        src.pending.frames = eeg(8, 25, rng, 6, 9);
        b.poll();
        QVERIFY2(b.level() > 0.7, qPrintable(QString::number(b.level())));
        QVERIFY(!b.history().isEmpty());
        QSettings saved(dir.filePath("settings.ini"), QSettings::IniFormat);
        QCOMPARE(saved.value("range/high").toDouble(), b.rangeHigh());
    }

    void backendResumesTheMeterAfterADropout() {
        QTemporaryDir dir;
        FakeSource src;
        Backend b(&src, dir.filePath("settings.ini"));
        b.setDurations(0, 4, 0.5);
        b.setLinkTimeouts(150, 10);
        b.start();
        QTRY_COMPARE(b.phase(), QString("settle"));
        b.advance();
        std::mt19937 rng(4);
        src.pending.frames = eeg(4.5, 2, rng);
        b.poll();
        src.pending.frames = eeg(4.5, 25, rng, 6, 4.5);
        b.poll();
        src.pending.frames = eeg(5, 25, rng, 6, 9);
        b.poll();
        QCOMPARE(b.phase(), QString("meter"));
        const double low = b.rangeLow(), high = b.rangeHigh(), session = b.sessionSeconds();
        const int points = b.history().size();
        const int connects = src.connects, signals_ = src.signalStarted;

        // The stream goes quiet without any disconnect callback.
        QTest::qWait(250);
        b.poll();
        QCOMPARE(src.connects, connects + 1);
        QCOMPARE(b.phase(), QString("meter"));  // the fake reconnects at once
        QCOMPARE(src.signalStarted, signals_ + 1);
        QCOMPARE(b.rangeLow(), low);
        QCOMPARE(b.rangeHigh(), high);
        QCOMPARE(b.history().size(), points);
        QVERIFY(b.notice().contains("Reconnected"));

        // Data keeps flowing into the same session.
        src.pending.frames = eeg(3, 25, rng, 6, 14);
        b.poll();
        QVERIFY(b.sessionSeconds() > session);
        QVERIFY(b.history().size() > points);
    }

    void backendGivesUpAfterRetries() {
        QTemporaryDir dir;
        FakeSource src;
        Backend b(&src, dir.filePath("settings.ini"));
        b.setDurations(0, 0.5, 0);
        b.setLinkTimeouts(100, 10);
        b.start();
        QTRY_COMPARE(b.phase(), QString("settle"));
        b.advance();
        std::mt19937 rng(5);
        src.pending.frames = eeg(3, 2, rng);
        b.poll();
        src.pending.frames = eeg(3, 25, rng, 6, 3);
        b.poll();
        QCOMPARE(b.phase(), QString("meter"));

        src.failConnects = true;
        emit src.disconnected();
        QCOMPARE(b.phase(), QString("connecting"));
        QTRY_COMPARE(b.phase(), QString("problem"));
        QCOMPARE(src.connects, 1 + 1 + 3);  // first connect, the drop, three retries
    }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QString("black"));
    }

    void themeReadsAccent() {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("theme");
        QFile colors(dir.path() + "/theme/colors.toml");
        QVERIFY(colors.open(QIODevice::WriteOnly));
        colors.write("accent = \"#112233\"\n");
        colors.close();
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#112233"));
        QCOMPARE(theme.accentForeground(), QString("white"));
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Calibrate again").isNull());
    }
};

QTEST_MAIN(AlphameterTests)
#include "alphameter_tests.moc"
