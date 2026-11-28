#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <vector>

// Where EEG comes from: the real headband, or the demo simulator. The backend
// polls drain() from the GUI thread; implementations may fill their buffers
// from any thread.
class Source : public QObject {
    Q_OBJECT

public:
    using QObject::QObject;

    virtual void connectDevice() = 0;    // scan and connect; emits connected() or problem()
    virtual void startResist() = 0;      // electrode resistance stream
    virtual void startSignal() = 0;      // EEG stream
    virtual void shutdown() = 0;         // stop streams and disconnect, blocking
    virtual QStringList channels() const = 0;
    virtual double sampleRate() const { return 250.0; }
    virtual bool simulated() const { return false; }

    struct Batch {
        std::vector<std::vector<double>> frames;  // one sample per channel, volts
        std::vector<double> resist;               // latest ohms per channel, if resistUpdated
        bool resistUpdated = false;
    };
    virtual Batch drain() = 0;

    // Only the simulator uses this, to make calibration look realistic.
    enum class EyesHint { None, Open, Closed };
    virtual void setEyesHint(EyesHint) {}

signals:
    void connected(const QString &name, int battery);
    void disconnected();
    void problem(const QString &message);
    void status(const QString &message);
    void batteryChanged(int percent);
};
