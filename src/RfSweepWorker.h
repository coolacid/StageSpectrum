#pragma once

#include "BandPlanWidget.h"
#include <QThread>
#include <QVector>
#include <atomic>
#include <limits>

class RfSweepWorker : public QThread {
    Q_OBJECT
public:
    RfSweepWorker(QString deviceArgs, QVector<QPair<double, double>> rangesMHz, int minimumDwellMs,
                  double gainDb = std::numeric_limits<double>::quiet_NaN(), bool confirmOffsetPass = true, QObject *parent = nullptr);
    void cancel();

signals:
    void progressChanged(int completedSections, int totalSections, QString sectionLabel);
    void spectrumReady(double centerFrequencyHz, QVector<float> levelsDb);
    void noiseRegionFound(double lowMHz, double highMHz, float peakDb);
    void sweepFinished(QString status, bool canceled);

protected:
    void run() override;

private:
    QString m_deviceArgs;
    QVector<QPair<double, double>> m_rangesMHz;
    int m_minimumDwellMs = 500;
    double m_gainDb = std::numeric_limits<double>::quiet_NaN();
    bool m_confirmOffsetPass = true;
    std::atomic_bool m_cancelled{false};
};
