#pragma once

#include "source.h"

#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>


// The BrainBit headband through BrainBit's libneurosdk2. Every SDK call runs on
// one worker thread, in order, because they block on Bluetooth round trips and
// the window must stay responsive. SDK data callbacks arrive on the SDK's own
// threads and only append to buffers under a mutex.
class Headband : public Source {
    Q_OBJECT

public:
    explicit Headband(QObject *parent = nullptr);
    ~Headband() override;

    void connectDevice() override;
    void startResist() override;
    void startSignal() override;
    void shutdown() override;
    QStringList channels() const override;
    Batch drain() override;

    // Called from the SDK's static callbacks.
    void appendFrames(std::vector<std::vector<double>> &&frames);
    void setResist(std::vector<double> &&ohms);
    void notifyBattery(int percent);
    void notifyInRange(bool inRange);

private:
    void post(std::function<void()> task);
    void run();
    void connectNow();
    void disconnectNow();

    std::thread m_worker;
    std::mutex m_taskMutex;
    std::condition_variable m_taskCv;
    std::deque<std::function<void()>> m_tasks;
    bool m_quit = false;

    // Worker-thread only.
    void *m_scanner = nullptr;
    void *m_sensor = nullptr;
    bool m_bb2 = false;
    void *m_hState = nullptr, *m_hBatt = nullptr, *m_hResist = nullptr, *m_hSignal = nullptr;
    enum class Stream { None, Resist, Signal } m_stream = Stream::None;

    mutable std::mutex m_dataMutex;
    QStringList m_channels;
    Batch m_pending;
};
