// bbtest: scan for a BrainBit (original or BrainBit2 family), check electrode contact,
// stream EEG and print alpha power.   Build: make   Run: ./bbtest [signal_seconds]
#include <libneurosdk2/sdk_api.h>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>

static const double FS = 250.0;  // BrainBit sampling rate
static const int WIN = 500;      // 2 s analysis window
static const int HOP = 125;      // report every 0.5 s
static const double GOOD_OHM = 500e3, OK_OHM = 2e6;

static bool ok(uint8_t r, const OpStatus& st, const char* what) {
    if (!r || !st.Success) { fprintf(stderr, "%s failed: [%u] %s\n", what, st.Error, st.ErrorMsg); return false; }
    return true;
}

// ---- shared state, filled by SDK callbacks ----
struct State {
    std::mutex m;
    std::vector<std::string> names;          // channel names, in sample order
    std::vector<std::vector<double>> sig;    // per-channel signal (volts)
    std::vector<double> resist;              // latest per-channel resistance (ohms)
    size_t total = 0, resistUpdates = 0;
} g;

static void setChannels(std::vector<std::string> n) {
    g.names = n; g.sig.assign(n.size(), {}); g.resist.assign(n.size(), INFINITY);
}

// original BrainBit
static void onSignalBB(Sensor*, BrainBitSignalData* d, int32_t n, void*) {
    std::lock_guard<std::mutex> lk(g.m);
    for (int i = 0; i < n; i++) {
        g.sig[0].push_back(d[i].O1); g.sig[1].push_back(d[i].O2);
        g.sig[2].push_back(d[i].T3); g.sig[3].push_back(d[i].T4);
    }
    g.total += n;
}
static void onResistBB(Sensor*, BrainBitResistData r, void*) {
    std::lock_guard<std::mutex> lk(g.m);
    g.resist = {r.O1, r.O2, r.T3, r.T4}; g.resistUpdates++;
}

// BrainBit2 / Pro / Flex
static void onSignalBB2(Sensor*, SignalChannelsData* d, int32_t n, void*) {
    std::lock_guard<std::mutex> lk(g.m);
    for (int i = 0; i < n; i++)
        for (size_t c = 0; c < g.sig.size() && c < d[i].SzSamples; c++) g.sig[c].push_back(d[i].Samples[c]);
    g.total += n;
}
static void onResistBB2(Sensor*, ResistRefChannelsData* d, int32_t n, void*) {
    if (n <= 0) return;
    std::lock_guard<std::mutex> lk(g.m);
    const ResistRefChannelsData& r = d[n - 1];
    for (size_t c = 0; c < g.resist.size() && c < r.SzSamples; c++) g.resist[c] = r.Samples[c];
    g.resistUpdates++;
}

static void onState(Sensor*, SensorState s, void*) {
    printf("  [connection: %s]\n", s == StateInRange ? "in range" : "OUT OF RANGE");
}

// Band powers from a Hann-windowed DFT over the last WIN samples (mean removed).
struct Bands { double theta, alpha, beta, total, rms_uV; };
static Bands bands(const std::vector<double>& x) {
    size_t off = x.size() - WIN;
    double mean = 0; for (int i = 0; i < WIN; i++) mean += x[off + i]; mean /= WIN;
    std::vector<double> w(WIN); double ss = 0;
    for (int i = 0; i < WIN; i++) {
        double v = x[off + i] - mean; ss += v * v;
        w[i] = v * 0.5 * (1 - cos(2 * M_PI * i / (WIN - 1)));
    }
    Bands b{0, 0, 0, 0, sqrt(ss / WIN) * 1e6};
    for (int k = 2; k <= 80; k++) {  // 0.5 Hz bins, 1..40 Hz
        double re = 0, im = 0, f = k * FS / WIN;
        for (int i = 0; i < WIN; i++) { double a = 2 * M_PI * k * i / WIN; re += w[i] * cos(a); im -= w[i] * sin(a); }
        double p = re * re + im * im;
        b.total += p;
        if (f >= 4 && f < 8) b.theta += p;
        else if (f >= 8 && f <= 13) b.alpha += p;
        else if (f > 13 && f <= 30) b.beta += p;
    }
    return b;
}

static const char* grade(double ohm) { return ohm < GOOD_OHM ? "good" : ohm < OK_OHM ? "ok  " : "BAD "; }

// Skips the SDK's global destructors, which corrupt the heap at exit.
// BBTEST_NORMAL_EXIT=1 exits normally instead, to reproduce that crash.
static int finish(int code) {
    fflush(stdout); fflush(stderr);
    if (getenv("BBTEST_NORMAL_EXIT")) exit(code);
    _exit(code);
}

int main(int argc, char** argv) {
    int signalSecs = argc > 1 ? atoi(argv[1]) : 60;
    if (signalSecs <= 0) { fprintf(stderr, "usage: %s [signal_seconds]\n", argv[0]); return 1; }
    setvbuf(stdout, nullptr, _IOLBF, 0);
    OpStatus st{};

    SensorFamily fams[] = {SensorLEBrainBit, SensorLEBrainBitBlack, SensorLEBrainBit2,
                           SensorLEBrainBitPro, SensorLEBrainBitFlex};
    SensorScanner* sc = createScanner(fams, sizeof fams / sizeof *fams, &st);
    if (!sc || !st.Success) { fprintf(stderr, "createScanner: %s\n", st.ErrorMsg); return finish(1); }

    printf("Scanning (up to 15 s) — make sure the headband is switched on...\n");
    if (!ok(startScanner(sc, &st), st, "startScanner")) return finish(1);
    SensorInfo found[32]; int32_t nf = 0;
    for (int i = 0; i < 30 && nf == 0; i++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        nf = 32; sensorsScanner(sc, found, &nf, &st);
    }
    stopScanner(sc, &st);
    printf("Found %d device(s)\n", nf);
    for (int i = 0; i < nf; i++)
        printf("  [%d] %s  family=%d model=%d  addr=%s  sn=%s  rssi=%d\n", i, found[i].Name, (int)found[i].SensFamily,
               found[i].SensModel, found[i].Address, found[i].SerialNumber, found[i].RSSI);
    if (nf == 0) { freeScanner(sc); return finish(2); }

    printf("Connecting to %s...\n", found[0].Name);
    Sensor* s = createSensor(sc, found[0], &st);
    if (!s || !st.Success) { fprintf(stderr, "createSensor: %s\n", st.ErrorMsg); return finish(1); }

    SensorStateListenerHandle hState = nullptr; addConnectionStateCallback(s, onState, &hState, nullptr, &st);
    SensorFamily fam = getFamilySensor(s);
    bool bb2 = fam == SensorLEBrainBit2 || fam == SensorLEBrainBitPro || fam == SensorLEBrainBitFlex;
    int32_t batt = 0; readBattPowerSensor(s, &batt, &st);
    SensorVersion v{}; readVersionSensor(s, &v, &st);
    printf("  family=%d (%s) battery=%d%% fw=%u.%u.%u hw=%u.%u.%u\n", (int)fam, bb2 ? "BrainBit2 API" : "BrainBit API",
           batt, v.FwMajor, v.FwMinor, v.FwPatch, v.HwMajor, v.HwMinor, v.HwPatch);

    void* hRes = nullptr; void* hSig = nullptr;
    if (bb2) {
        EEGChannelInfo ch[BRAINBIT2_MAX_CH_COUNT]; int32_t nch = BRAINBIT2_MAX_CH_COUNT;
        if (!ok(readSupportedChannelsBrainBit2(s, ch, &nch, &st), st, "readSupportedChannels")) return finish(1);
        std::vector<std::string> names(nch);
        printf("  channels:");
        for (int i = 0; i < nch; i++) {
            int slot = ch[i].Num < nch ? ch[i].Num : i;
            names[slot] = ch[i].Name;
            printf(" %s(num=%d,type=%d)", ch[i].Name, ch[i].Num, (int)ch[i].ChType);
        }
        printf("\n");
        setChannels(names);
        BrainBit2AmplifierParam ap{};
        if (readAmplifierParamBrainBit2(s, &ap, &st)) {
            printf("  amp:");
            for (int i = 0; i < nch; i++)
                printf(" [%s mode=%d resist=%d gain=%d]", names[i].c_str(), (int)ap.ChSignalMode[i], ap.ChResistUse[i],
                       (int)ap.ChGain[i]);
            printf(" current=%d\n", (int)ap.Current);
        }
    } else {
        setChannels({"O1", "O2", "T3", "T4"});
    }

    // ---- contact check: live readout, ends once all channels stay < OK_OHM for 3 s (max 60 s) ----
    printf("\nContact check — adjust the band until every pad reads good/ok (max 60 s):\n");
    bool resOk = bb2 ? ok(addResistCallbackBrainBit2(s, onResistBB2, &hRes, nullptr, &st), st, "addResistCallback")
                     : ok(addResistCallbackBrainBit(s, onResistBB, &hRes, nullptr, &st), st, "addResistCallback");
    if (resOk && ok(execCommandSensor(s, CommandStartResist, &st), st, "StartResist")) {
        auto t0 = std::chrono::steady_clock::now(), goodSince = t0;
        bool wasGood = false;
        while (std::chrono::steady_clock::now() - t0 < std::chrono::seconds(60)) {
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
            std::lock_guard<std::mutex> lk(g.m);
            if (!g.resistUpdates) continue;
            bool allOk = true;
            printf("  %4.0fs ", std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
            for (size_t c = 0; c < g.names.size(); c++) {
                double r = g.resist[c];
                printf(" %s %7.0fk %s ", g.names[c].c_str(), std::isfinite(r) ? r / 1e3 : 99999., grade(r));
                allOk &= r < OK_OHM;
            }
            printf("\n");
            auto now = std::chrono::steady_clock::now();
            if (allOk && !wasGood) goodSince = now;
            wasGood = allOk;
            if (allOk && now - goodSince >= std::chrono::seconds(3)) { printf("  contact stable — moving on.\n"); break; }
        }
        execCommandSensor(s, CommandStopResist, &st);
    }
    if (hRes) { bb2 ? removeResistCallbackBrainBit2(hRes) : removeResistCallbackBrainBit(hRes); }

    // ---- signal ----
    printf("\nStreaming EEG %d s. Eyes open for a while, then close them — alpha should rise.\n", signalSecs);
    printf("  t(s) ");
    for (auto& n : g.names) printf("  %3s a%%  rmsuV", n.c_str());
    printf("\n");
    bool sigOk = bb2 ? ok(addSignalCallbackBrainBit2(s, onSignalBB2, &hSig, nullptr, &st), st, "addSignalCallback")
                     : ok(addSignalDataCallbackBrainBit(s, onSignalBB, &hSig, nullptr, &st), st, "addSignalCallback");
    if (sigOk && ok(execCommandSensor(s, CommandStartSignal, &st), st, "StartSignal")) {
        size_t nextAt = WIN;
        auto t0 = std::chrono::steady_clock::now();
        while (std::chrono::steady_clock::now() - t0 < std::chrono::seconds(signalSecs)) {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            std::lock_guard<std::mutex> lk(g.m);
            if (g.total < nextAt) continue;
            nextAt = g.total + HOP;
            printf("  %5.1f", g.total / FS);
            for (auto& x : g.sig) {
                Bands b = bands(x);
                printf("  %6.1f %6.1f", b.total > 0 ? 100 * b.alpha / b.total : 0, b.rms_uV);
            }
            printf("\n");
        }
        execCommandSensor(s, CommandStopSignal, &st);
    }
    if (hSig) { bb2 ? removeSignalCallbackBrainBit2(hSig) : removeSignalDataCallbackBrainBit(hSig); }

    if (hState) removeConnectionStateCallback(hState);
    disconnectSensor(s, &st);
    freeSensor(s);
    freeScanner(sc);
    printf("Done. %zu samples received.\n", g.total);
    return finish(0);
}
