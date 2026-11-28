#include "headband.h"

#include <libneurosdk2/sdk_api.h>

#include <QMetaObject>
#include <chrono>

namespace {

Headband *self(void *userData) { return static_cast<Headband *>(userData); }

void onSignalBB(Sensor *, BrainBitSignalData *d, int32_t n, void *user) {
    std::vector<std::vector<double>> frames(n);
    for (int i = 0; i < n; i++) frames[i] = {d[i].O1, d[i].O2, d[i].T3, d[i].T4};
    self(user)->appendFrames(std::move(frames));
}

void onResistBB(Sensor *, BrainBitResistData r, void *user) {
    self(user)->setResist({r.O1, r.O2, r.T3, r.T4});
}

void onSignalBB2(Sensor *, SignalChannelsData *d, int32_t n, void *user) {
    std::vector<std::vector<double>> frames(n);
    for (int i = 0; i < n; i++) frames[i].assign(d[i].Samples, d[i].Samples + d[i].SzSamples);
    self(user)->appendFrames(std::move(frames));
}

void onResistBB2(Sensor *, ResistRefChannelsData *d, int32_t n, void *user) {
    if (n <= 0) return;
    const ResistRefChannelsData &r = d[n - 1];
    self(user)->setResist(std::vector<double>(r.Samples, r.Samples + r.SzSamples));
}

void onBattery(Sensor *, int32_t percent, void *user) { self(user)->notifyBattery(percent); }
void onState(Sensor *, SensorState s, void *user) { self(user)->notifyInRange(s == StateInRange); }

QString describe(const OpStatus &st) { return QString::fromUtf8(st.ErrorMsg).trimmed(); }

}  // namespace

Headband::Headband(QObject *parent) : Source(parent), m_worker([this] { run(); }) {}

Headband::~Headband() { shutdown(); }

void Headband::post(std::function<void()> task) {
    {
        std::lock_guard<std::mutex> lk(m_taskMutex);
        if (m_quit) return;
        m_tasks.push_back(std::move(task));
    }
    m_taskCv.notify_one();
}

void Headband::run() {
    for (;;) {
        std::function<void()> task;
        {
            std::unique_lock<std::mutex> lk(m_taskMutex);
            m_taskCv.wait(lk, [this] { return m_quit || !m_tasks.empty(); });
            if (m_tasks.empty()) return;  // quit requested and nothing left to do
            task = std::move(m_tasks.front());
            m_tasks.pop_front();
        }
        task();
    }
}

void Headband::connectDevice() { post([this] { connectNow(); }); }

void Headband::connectNow() {
    disconnectNow();
    OpStatus st{};
    auto emitStatus = [this](const QString &s) {
        QMetaObject::invokeMethod(this, [this, s] { emit status(s); }, Qt::QueuedConnection);
    };
    auto fail = [this](const QString &s) {
        QMetaObject::invokeMethod(this, [this, s] { emit problem(s); }, Qt::QueuedConnection);
    };

    if (!m_scanner) {
        SensorFamily fams[] = {SensorLEBrainBit, SensorLEBrainBitBlack, SensorLEBrainBit2, SensorLEBrainBitPro,
                               SensorLEBrainBitFlex};
        m_scanner = createScanner(fams, sizeof fams / sizeof *fams, &st);
        if (!m_scanner || !st.Success) {
            m_scanner = nullptr;
            fail(tr("Bluetooth isn't available: %1").arg(describe(st)));
            return;
        }
    }
    auto *scanner = static_cast<SensorScanner *>(m_scanner);

    emitStatus(tr("Looking for the headband…"));
    if (!startScanner(scanner, &st, 1)) {
        fail(tr("Couldn't start scanning: %1").arg(describe(st)));
        return;
    }
    SensorInfo found[16];
    int32_t count = 0;
    for (int i = 0; i < 40 && count == 0; i++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        {
            std::lock_guard<std::mutex> lk(m_taskMutex);
            if (m_quit) break;
        }
        count = 16;
        if (!sensorsScanner(scanner, found, &count, &st)) count = 0;
    }
    stopScanner(scanner, &st);
    if (count == 0) {
        fail(tr("No headband found. Check that it's switched on and that the phone app isn't connected to it."));
        return;
    }

    const SensorInfo info = found[0];
    emitStatus(tr("Connecting to %1…").arg(QString::fromUtf8(info.Name)));
    Sensor *s = createSensor(scanner, info, &st);
    if (!s || !st.Success) {
        fail(tr("Couldn't connect to the headband: %1").arg(describe(st)));
        return;
    }
    m_sensor = s;

    const SensorFamily fam = getFamilySensor(s);
    m_bb2 = fam == SensorLEBrainBit2 || fam == SensorLEBrainBitPro || fam == SensorLEBrainBitFlex;

    QStringList names;
    if (m_bb2) {
        EEGChannelInfo ch[BRAINBIT2_MAX_CH_COUNT];
        int32_t n = BRAINBIT2_MAX_CH_COUNT;
        if (!readSupportedChannelsBrainBit2(s, ch, &n, &st) || n <= 0) {
            fail(tr("The headband didn't report its channels: %1").arg(describe(st)));
            disconnectNow();
            return;
        }
        // Samples arrive in the order of each channel's Num, not the list order.
        names = QStringList(QList<QString>(n));
        for (int i = 0; i < n; i++) {
            const int slot = ch[i].Num < n ? ch[i].Num : i;
            names[slot] = QString::fromUtf8(ch[i].Name);
        }
    } else {
        names = {"O1", "O2", "T3", "T4"};
    }
    {
        std::lock_guard<std::mutex> lk(m_dataMutex);
        m_channels = names;
        m_pending = {};
    }

    addConnectionStateCallback(s, onState, &m_hState, this, &st);
    addBatteryCallback(s, onBattery, &m_hBatt, this, &st);
    bool ok = m_bb2 ? addResistCallbackBrainBit2(s, onResistBB2, &m_hResist, this, &st)
                    : addResistCallbackBrainBit(s, onResistBB, &m_hResist, this, &st);
    ok = ok && (m_bb2 ? addSignalCallbackBrainBit2(s, onSignalBB2, &m_hSignal, this, &st)
                      : addSignalDataCallbackBrainBit(s, onSignalBB, &m_hSignal, this, &st));
    if (!ok) {
        fail(tr("Couldn't subscribe to the headband's data: %1").arg(describe(st)));
        disconnectNow();
        return;
    }

    int32_t battery = -1;
    readBattPowerSensor(s, &battery, &st);
    const QString name = QString::fromUtf8(info.Name);
    QMetaObject::invokeMethod(this, [this, name, battery] { emit connected(name, battery); }, Qt::QueuedConnection);
}

void Headband::startResist() {
    post([this] {
        auto *s = static_cast<Sensor *>(m_sensor);
        if (!s || m_stream == Stream::Resist) return;
        OpStatus st{};
        if (m_stream == Stream::Signal) execCommandSensor(s, CommandStopSignal, &st);
        if (execCommandSensor(s, CommandStartResist, &st)) m_stream = Stream::Resist;
        else {
            const QString msg = tr("Couldn't start the contact check: %1").arg(describe(st));
            QMetaObject::invokeMethod(this, [this, msg] { emit problem(msg); }, Qt::QueuedConnection);
        }
    });
}

void Headband::startSignal() {
    post([this] {
        auto *s = static_cast<Sensor *>(m_sensor);
        if (!s || m_stream == Stream::Signal) return;
        OpStatus st{};
        if (m_stream == Stream::Resist) execCommandSensor(s, CommandStopResist, &st);
        if (execCommandSensor(s, CommandStartSignal, &st)) m_stream = Stream::Signal;
        else {
            const QString msg = tr("Couldn't start the EEG stream: %1").arg(describe(st));
            QMetaObject::invokeMethod(this, [this, msg] { emit problem(msg); }, Qt::QueuedConnection);
        }
    });
}

void Headband::disconnectNow() {
    auto *s = static_cast<Sensor *>(m_sensor);
    if (!s) return;
    OpStatus st{};
    if (m_stream == Stream::Signal) execCommandSensor(s, CommandStopSignal, &st);
    if (m_stream == Stream::Resist) execCommandSensor(s, CommandStopResist, &st);
    m_stream = Stream::None;
    if (m_hSignal) m_bb2 ? removeSignalCallbackBrainBit2(m_hSignal) : removeSignalDataCallbackBrainBit(m_hSignal);
    if (m_hResist) m_bb2 ? removeResistCallbackBrainBit2(m_hResist) : removeResistCallbackBrainBit(m_hResist);
    if (m_hBatt) removeBatteryCallback(m_hBatt);
    if (m_hState) removeConnectionStateCallback(m_hState);
    m_hSignal = m_hResist = m_hBatt = m_hState = nullptr;
    disconnectSensor(s, &st);
    freeSensor(s);
    m_sensor = nullptr;
}

void Headband::shutdown() {
    if (!m_worker.joinable()) return;
    post([this] {
        disconnectNow();
        if (m_scanner) freeScanner(static_cast<SensorScanner *>(m_scanner));
        m_scanner = nullptr;
    });
    {
        std::lock_guard<std::mutex> lk(m_taskMutex);
        m_quit = true;
    }
    m_taskCv.notify_one();
    m_worker.join();
}

QStringList Headband::channels() const {
    std::lock_guard<std::mutex> lk(m_dataMutex);
    return m_channels;
}

Source::Batch Headband::drain() {
    std::lock_guard<std::mutex> lk(m_dataMutex);
    Batch out = std::move(m_pending);
    m_pending = {};
    return out;
}

void Headband::appendFrames(std::vector<std::vector<double>> &&frames) {
    std::lock_guard<std::mutex> lk(m_dataMutex);
    for (auto &f : frames) m_pending.frames.push_back(std::move(f));
}

void Headband::setResist(std::vector<double> &&ohms) {
    std::lock_guard<std::mutex> lk(m_dataMutex);
    m_pending.resist = std::move(ohms);
    m_pending.resistUpdated = true;
}

void Headband::notifyBattery(int percent) {
    QMetaObject::invokeMethod(this, [this, percent] { emit batteryChanged(percent); }, Qt::QueuedConnection);
}

void Headband::notifyInRange(bool inRange) {
    if (!inRange) QMetaObject::invokeMethod(this, [this] { emit disconnected(); }, Qt::QueuedConnection);
}
