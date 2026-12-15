#pragma once

#include "RfItem.h"
#include <QMainWindow>
#include <QThread>
#include <QVector>
#include <atomic>
#include <limits>

class QComboBox;
class QLineEdit;
class QLabel;
class QPushButton;
class QListWidget;
class QSpinBox;
class QSlider;
class SpectrumView;

class SdrCaptureWorker : public QThread {
    Q_OBJECT
public:
    SdrCaptureWorker(QString deviceArgs, double centerFrequencyHz, double sampleRateHz, int waterfallIntervalMs, QObject *parent = nullptr);
    void stop();
    void retune(double centerFrequencyHz);
    void setWaterfallInterval(int intervalMs);
    void setGainDb(double gainDb);

signals:
    void spectrumReady(QVector<float> levelsDb);
    void statusChanged(QString message);
    void gainRangeReady(double minimumDb, double maximumDb, double stepDb, double currentDb, bool supported);

protected:
    void run() override;

private:
    QString m_deviceArgs;
    double m_centerFrequencyHz;
    std::atomic<double> m_requestedCenterFrequencyHz;
    double m_sampleRateHz;
    std::atomic<int> m_waterfallIntervalMs;
    std::atomic<double> m_requestedGainDb{std::numeric_limits<double>::quiet_NaN()};
    std::atomic_bool m_stopping{false};
};

class SdrMonitorWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit SdrMonitorWindow(QWidget *parent = nullptr);
    ~SdrMonitorWindow() override;
    void setAssignments(const QVector<Assignment> &assignments);
    void setRestrictedFrequencyRanges(const QVector<QPair<double, double>> &rangesMHz);
    void tuneToAssignment(int index);
    int currentMicIndex() const;
    QString selectedDeviceArgs() const;
    void prepareForSweep(const QString &deviceArgs = QString());
    void showSweepSection(double centerFrequencyHz, const QVector<float> &levelsDb);
    void addSweepNoiseRegion(double lowMHz, double highMHz);
    void finishSweep();
    void selectAssignment(int index);
    bool currentGainDb(double *gainDb) const;

private:
    void refreshDevices();
    void startCapture();
    void stopCapture();
    void selectedMicChanged(int row);
    void updateMicVisibility();

    QComboBox *m_devices = nullptr;
    QLineEdit *m_frequency = nullptr;
    QLineEdit *m_sampleRate = nullptr;
    QSpinBox *m_waterfallInterval = nullptr;
    QSlider *m_gainSlider = nullptr;
    QLabel *m_gainLabel = nullptr;
    QLabel *m_gainValue = nullptr;
    QListWidget *m_mics = nullptr;
    QPushButton *m_startStop = nullptr;
    QLabel *m_status = nullptr;
    SpectrumView *m_view = nullptr;
    SdrCaptureWorker *m_worker = nullptr;
    QVector<Assignment> m_assignments;
    QVector<QPair<double, double>> m_currentSweepRegionsHz;
    QVector<QPair<double, double>> m_restrictedRegionsHz;
    QString m_sweepDeviceArgs;
    bool m_startWhenDeviceReady = false;
    bool m_sweepActive = false;
    bool m_resumeCaptureAfterSweep = false;
    double m_preSweepCenterHz = 100e6;
    bool m_gainSupported = false;
    double m_currentGainDb = 0.0;
    double m_gainMinimumDb = 0.0;
    double m_gainStepDb = 0.5;
    bool m_gainManuallySet = false;
};
