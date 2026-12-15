#include "SdrMonitorWindow.h"

#include <SoapySDR/Device.hpp>
#include <SoapySDR/Formats.hpp>
#include <SoapySDR/Constants.h>

#include <QComboBox>
#include <QDoubleValidator>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QPointer>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QSplitter>
#include <QVBoxLayout>
#include <QWidget>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <complex>
#include <chrono>
#include <cstring>
#include <numeric>
#include <vector>

namespace {
constexpr int FftSize = 2048;
constexpr float Pi = 3.14159265358979323846f;

void fft(std::vector<std::complex<float>> &values) {
    const size_t n = values.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(values[i], values[j]);
    }
    for (size_t length = 2; length <= n; length <<= 1) {
        const float angle = -2.0f * Pi / float(length);
        const std::complex<float> step(std::cos(angle), std::sin(angle));
        for (size_t start = 0; start < n; start += length) {
            std::complex<float> phase(1.0f, 0.0f);
            for (size_t offset = 0; offset < length / 2; ++offset) {
                const auto even = values[start + offset];
                const auto odd = values[start + offset + length / 2] * phase;
                values[start + offset] = even + odd;
                values[start + offset + length / 2] = even - odd;
                phase *= step;
            }
        }
    }
}
}

class SpectrumView : public QWidget {
public:
    explicit SpectrumView(QWidget *parent = nullptr) : QWidget(parent), m_waterfall(FftSize / 2, 220, QImage::Format_RGB32) {
        setMinimumSize(640, 420);
        m_waterfall.fill(QColor(10, 15, 30));
        setMouseTracking(true);
    }

    void setLevels(const QVector<float> &levels) {
        m_levels = levels;
        for (int y = m_waterfall.height() - 1; y > 0; --y)
            std::memcpy(m_waterfall.scanLine(y), m_waterfall.constScanLine(y - 1), size_t(m_waterfall.bytesPerLine()));
        auto *row = reinterpret_cast<QRgb *>(m_waterfall.scanLine(0));
        for (int x = 0; x < m_waterfall.width() && x < levels.size(); ++x) row[x] = colorForDb(levels[x]).rgb();
        update();
    }

    void setFrequencySpan(double centerHz, double sampleRateHz) {
        const double previousSpan = m_viewSpanHz;
        const bool zoomed = m_viewSpanHz < m_sampleRateHz * 0.999;
        m_centerHz = centerHz;
        m_sampleRateHz = sampleRateHz;
        m_viewCenterHz = centerHz;
        m_viewSpanHz = zoomed ? std::min(previousSpan, sampleRateHz) : sampleRateHz;
        update();
    }
    bool containsFrequency(double frequencyHz) const {
        return frequencyHz >= m_viewCenterHz - m_viewSpanHz / 2.0 && frequencyHz <= m_viewCenterHz + m_viewSpanHz / 2.0;
    }
    void setAssignments(const QVector<Assignment> &assignments) { m_assignments = assignments; update(); }
    void setSweepNoiseRegions(const QVector<QPair<double, double>> &regionsHz) { m_sweepNoiseRegionsHz = regionsHz; update(); }
    void setRestrictedFrequencyRanges(const QVector<QPair<double, double>> &rangesHz) { m_restrictedRegionsHz = rangesHz; update(); }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.fillRect(rect(), QColor(18, 22, 30));
        const int graphHeight = height() * 45 / 100;
        QRect graph(54, 20, width() - 70, graphHeight - 30);
        painter.setPen(QColor(90, 100, 115)); painter.drawRect(graph);
        const double captureLowHz = m_centerHz - m_sampleRateHz / 2.0;
        const double lowHz = m_viewCenterHz - m_viewSpanHz / 2.0;
        const double highHz = m_viewCenterHz + m_viewSpanHz / 2.0;
        constexpr double minDb = -120.0;
        constexpr double maxDb = 6.0;
        painter.setPen(QColor(225, 230, 235));
        painter.save();
        painter.translate(13, graph.center().y());
        painter.rotate(-90);
        painter.drawText(QRectF(-graph.height() / 2.0, -10, graph.height(), 20), Qt::AlignCenter, QStringLiteral("dBFS"));
        painter.restore();
        for (int i = 0; i <= 4; ++i) {
            const double db = minDb + (0.0 - minDb) * i / 4.0;
            const int y = graph.bottom() - int((db - minDb) / (maxDb - minDb) * graph.height());
            painter.setPen(QColor(45, 54, 68)); painter.drawLine(graph.left(), y, graph.right(), y);
            painter.setPen(QColor(225, 230, 235));
            painter.drawText(QRectF(3, y - 9, 46, 18), Qt::AlignRight | Qt::AlignVCenter, QString::number(int(db)));
        }
        for (const auto &region : m_sweepNoiseRegionsHz) {
            const double low = std::max(region.first, lowHz);
            const double high = std::min(region.second, highHz);
            if (high <= low) continue;
            const double x1 = graph.left() + (low - lowHz) / m_viewSpanHz * graph.width();
            const double x2 = graph.left() + (high - lowHz) / m_viewSpanHz * graph.width();
            const QRectF hit(x1, graph.top() + 1, std::max(2.0, x2 - x1), graph.height() - 1);
            painter.fillRect(hit, QColor(255, 210, 20, 70));
            painter.setPen(QPen(QColor(225, 160, 0, 210), 1)); painter.drawRect(hit);
        }
        for (const auto &region : m_restrictedRegionsHz) {
            const double low = std::max(region.first, lowHz);
            const double high = std::min(region.second, highHz);
            if (high <= low) continue;
            const double x1 = graph.left() + (low - lowHz) / m_viewSpanHz * graph.width();
            const double x2 = graph.left() + (high - lowHz) / m_viewSpanHz * graph.width();
            const QRect hit(qRound(x1), graph.top() + 1, std::max(2, qRound(x2 - x1)), graph.height() - 1);
            painter.fillRect(hit, QBrush(QColor(235, 45, 55, 42), Qt::BDiagPattern));
            painter.setPen(QPen(QColor(255, 90, 95, 200), 1, Qt::DashLine));
            painter.drawLine(hit.left(), graph.top(), hit.left(), graph.bottom());
            painter.drawLine(hit.right(), graph.top(), hit.right(), graph.bottom());
            if (hit.width() > 75) {
                painter.setPen(QColor(255, 135, 140));
                painter.drawText(hit.adjusted(3, 2, -2, -2), Qt::AlignTop | Qt::AlignLeft, tr("Restricted"));
            }
        }
        if (!m_levels.isEmpty()) {
            QPainterPath path;
            for (int x = 0; x < graph.width(); ++x) {
                const double frequency = lowHz + (x + 0.5) / graph.width() * m_viewSpanHz;
                const int index = static_cast<int>(std::clamp((frequency - captureLowHz) / m_sampleRateHz * m_levels.size(), 0.0, double(m_levels.size() - 1)));
                const float normalized = std::clamp((m_levels[index] - float(minDb)) / float(maxDb - minDb), 0.0f, 1.0f);
                const QPointF point(graph.left() + x, graph.bottom() - normalized * graph.height());
                if (x == 0) path.moveTo(point); else path.lineTo(point);
            }
            painter.setPen(QPen(QColor(80, 230, 155), 1.4)); painter.drawPath(path);
        }
        int markerLabelRow = 0;
        const QColor markerColors[] = {QColor(255, 210, 70), QColor(255, 110, 110), QColor(100, 200, 255), QColor(220, 140, 255)};
        for (qsizetype i = 0; i < m_assignments.size(); ++i) {
            const auto &assignment = m_assignments[i];
            const QColor color = markerColors[i % 4];
            if (assignment.frequencyMHz * 1e6 < lowHz || assignment.frequencyMHz * 1e6 > highHz) continue;
            const int x = graph.left() + int((assignment.frequencyMHz * 1e6 - lowHz) / m_viewSpanHz * graph.width());
            painter.setPen(QPen(color, 1.5, Qt::DashLine));
            painter.drawLine(x, graph.top(), x, graph.bottom());
            painter.fillRect(QRect(x - 3, graph.top() + 3, 7, 7), color);
            painter.setPen(color);
            const int labelY = graph.top() + 18 + (markerLabelRow++ % 4) * 14;
            painter.drawText(std::clamp(x + 5, graph.left() + 3, graph.right() - 110), labelY, assignment.label);
        }
        const int waterfallY = graphHeight + 16;
        QRect waterfallRect(54, waterfallY, width() - 70, height() - waterfallY - 38);
        painter.setPen(QColor(90, 100, 115)); painter.drawRect(waterfallRect);
        const double sourceLeft = std::clamp((lowHz - captureLowHz) / m_sampleRateHz, 0.0, 1.0);
        const double sourceRight = std::clamp((highHz - captureLowHz) / m_sampleRateHz, 0.0, 1.0);
        const QRectF waterfallSource(sourceLeft * m_waterfall.width(), 0,
            std::max(1.0, (sourceRight - sourceLeft) * m_waterfall.width()), m_waterfall.height());
        painter.drawImage(QRectF(waterfallRect), m_waterfall, waterfallSource);
        for (const auto &region : m_sweepNoiseRegionsHz) {
            const double low = std::max(region.first, lowHz);
            const double high = std::min(region.second, highHz);
            if (high <= low) continue;
            const double x1 = waterfallRect.left() + (low - lowHz) / m_viewSpanHz * waterfallRect.width();
            const double x2 = waterfallRect.left() + (high - lowHz) / m_viewSpanHz * waterfallRect.width();
            painter.fillRect(QRectF(x1, waterfallRect.top() + 1, std::max(2.0, x2 - x1), waterfallRect.height() - 1), QColor(255, 210, 20, 74));
        }
        for (const auto &region : m_restrictedRegionsHz) {
            const double low = std::max(region.first, lowHz);
            const double high = std::min(region.second, highHz);
            if (high <= low) continue;
            const double x1 = waterfallRect.left() + (low - lowHz) / m_viewSpanHz * waterfallRect.width();
            const double x2 = waterfallRect.left() + (high - lowHz) / m_viewSpanHz * waterfallRect.width();
            painter.fillRect(QRectF(x1, waterfallRect.top() + 1, std::max(2.0, x2 - x1), waterfallRect.height() - 1),
                             QBrush(QColor(235, 45, 55, 48), Qt::BDiagPattern));
        }
        for (qsizetype i = 0; i < m_assignments.size(); ++i) {
            const double frequencyHz = m_assignments[i].frequencyMHz * 1e6;
            if (frequencyHz < lowHz || frequencyHz > highHz) continue;
            const int x = waterfallRect.left() + int((frequencyHz - lowHz) / m_viewSpanHz * waterfallRect.width());
            painter.setPen(QPen(markerColors[i % 4], 1, Qt::DashLine));
            painter.drawLine(x, waterfallRect.top(), x, waterfallRect.bottom());
        }
        painter.setPen(QColor(225, 230, 235));
        const int precision = m_viewSpanHz < 0.1e6 ? 5 : 3;
        painter.drawText(54, height() - 8, QStringLiteral("%1 MHz").arg(lowHz / 1e6, 0, 'f', precision));
        painter.drawText(width() / 2 - 45, height() - 8, QStringLiteral("%1 MHz").arg(m_viewCenterHz / 1e6, 0, 'f', precision));
        painter.drawText(width() - 95, height() - 8, QStringLiteral("%1 MHz").arg(highHz / 1e6, 0, 'f', precision));
    }

    void mousePressEvent(QMouseEvent *event) override {
        if (event->button() == Qt::LeftButton && isFrequencyPlotPoint(event->position()) && m_viewSpanHz < m_sampleRateHz * 0.999) {
            m_panning = true;
            m_panStartX = event->position().x();
            m_panStartCenterHz = m_viewCenterHz;
            setCursor(Qt::ClosedHandCursor);
            event->accept();
            return;
        }
        QWidget::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent *event) override {
        if (m_panning && (event->buttons() & Qt::LeftButton)) {
            const double plotWidth = std::max(1, width() - 70);
            const double center = m_panStartCenterHz - (event->position().x() - m_panStartX) / plotWidth * m_viewSpanHz;
            setViewCenter(center);
            event->accept();
            return;
        }
        QWidget::mouseMoveEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent *event) override {
        if (event->button() == Qt::LeftButton && m_panning) {
            m_panning = false;
            setCursor(m_viewSpanHz < m_sampleRateHz * 0.999 ? Qt::OpenHandCursor : Qt::ArrowCursor);
            event->accept();
            return;
        }
        QWidget::mouseReleaseEvent(event);
    }

    void wheelEvent(QWheelEvent *event) override {
        if (!isFrequencyPlotPoint(event->position()) || m_sampleRateHz <= 0.0) {
            QWidget::wheelEvent(event);
            return;
        }
        const int delta = event->angleDelta().y();
        if (delta == 0) { event->accept(); return; }
        const double plotWidth = std::max(1, width() - 70);
        const double fraction = std::clamp((event->position().x() - 54.0) / plotWidth, 0.0, 1.0);
        const double oldLow = m_viewCenterHz - m_viewSpanHz / 2.0;
        const double anchorHz = oldLow + fraction * m_viewSpanHz;
        const double minimumSpanHz = std::max(m_sampleRateHz / 100.0, 5.0 * m_sampleRateHz / (FftSize / 2.0));
        const double newSpanHz = std::clamp(m_viewSpanHz * std::pow(1.2, -delta / 120.0), minimumSpanHz, m_sampleRateHz);
        const double newLowHz = anchorHz - fraction * newSpanHz;
        m_viewSpanHz = newSpanHz;
        setViewCenter(newLowHz + newSpanHz / 2.0);
        event->accept();
    }

private:
    bool isFrequencyPlotPoint(const QPointF &point) const {
        const int graphHeight = height() * 45 / 100;
        return point.x() >= 54 && point.x() <= width() - 16 && point.y() >= 20 && point.y() <= height() - 18
            && (point.y() <= graphHeight - 10 || point.y() >= graphHeight + 16);
    }

    void setViewCenter(double centerHz) {
        const double captureLowHz = m_centerHz - m_sampleRateHz / 2.0;
        const double captureHighHz = m_centerHz + m_sampleRateHz / 2.0;
        m_viewCenterHz = std::clamp(centerHz, captureLowHz + m_viewSpanHz / 2.0, captureHighHz - m_viewSpanHz / 2.0);
        update();
    }

    static QColor colorForDb(float db) {
        const float v = std::clamp((db + 105.0f) / 85.0f, 0.0f, 1.0f);
        if (v < 0.35f) return QColor(10, int(20 + v * 180), int(40 + v * 400));
        if (v < 0.72f) return QColor(int((v - 0.35f) * 500), 120 + int((v - 0.35f) * 300), 160 - int((v - 0.35f) * 430));
        return QColor(185 + int((v - 0.72f) * 250), 230 - int((v - 0.72f) * 650), 0);
    }
    QVector<float> m_levels;
    QVector<Assignment> m_assignments;
    QVector<QPair<double, double>> m_sweepNoiseRegionsHz;
    QImage m_waterfall;
    double m_centerHz = 100e6;
    double m_sampleRateHz = 2e6;
    double m_viewCenterHz = 100e6;
    double m_viewSpanHz = 2e6;
    double m_panStartX = 0.0;
    double m_panStartCenterHz = 100e6;
    bool m_panning = false;
    QVector<QPair<double, double>> m_restrictedRegionsHz;
};
SdrCaptureWorker::SdrCaptureWorker(QString deviceArgs, double centerFrequencyHz, double sampleRateHz, int waterfallIntervalMs, QObject *parent)
    : QThread(parent), m_deviceArgs(std::move(deviceArgs)), m_centerFrequencyHz(centerFrequencyHz),
      m_requestedCenterFrequencyHz(centerFrequencyHz), m_sampleRateHz(sampleRateHz), m_waterfallIntervalMs(waterfallIntervalMs) {}

void SdrCaptureWorker::stop() { m_stopping.store(true); }
void SdrCaptureWorker::retune(double centerFrequencyHz) { m_requestedCenterFrequencyHz.store(centerFrequencyHz); }
void SdrCaptureWorker::setWaterfallInterval(int intervalMs) { m_waterfallIntervalMs.store(intervalMs); }
void SdrCaptureWorker::setGainDb(double gainDb) { m_requestedGainDb.store(gainDb); }

void SdrCaptureWorker::run() {
    SoapySDR::Device *device = nullptr;
    SoapySDR::Stream *stream = nullptr;
    bool failed = false;
    try {
        const auto args = SoapySDR::KwargsFromString(m_deviceArgs.toStdString());
        device = SoapySDR::Device::make(args);
        if (!device) throw std::runtime_error("SoapySDR could not open the selected device.");
        m_centerFrequencyHz = m_requestedCenterFrequencyHz.load();
        device->setSampleRate(SOAPY_SDR_RX, 0, m_sampleRateHz);
        device->setFrequency(SOAPY_SDR_RX, 0, m_centerFrequencyHz);
        bool dcCorrectionEnabled = false;
        try {
            if (device->hasDCOffsetMode(SOAPY_SDR_RX, 0)) {
                device->setDCOffsetMode(SOAPY_SDR_RX, 0, true);
                dcCorrectionEnabled = true;
            }
        } catch (...) {}
        double gainMinimumDb = 0.0, gainMaximumDb = 0.0, gainStepDb = 0.0, currentGainDb = 0.0;
        bool gainSupported = false;
        try {
            const auto gainRange = device->getGainRange(SOAPY_SDR_RX, 0);
            gainMinimumDb = gainRange.minimum();
            gainMaximumDb = gainRange.maximum();
            gainStepDb = gainRange.step();
            gainSupported = gainMaximumDb > gainMinimumDb;
            if (!gainSupported) {
                for (const auto &name : device->listGains(SOAPY_SDR_RX, 0)) {
                    const auto elementRange = device->getGainRange(SOAPY_SDR_RX, 0, name);
                    gainMinimumDb += elementRange.minimum();
                    gainMaximumDb += elementRange.maximum();
                }
                gainSupported = gainMaximumDb > gainMinimumDb;
            }
            try { currentGainDb = device->getGain(SOAPY_SDR_RX, 0); }
            catch (...) { currentGainDb = gainMinimumDb; }
        } catch (...) {
            gainSupported = false;
        }
        stream = device->setupStream(SOAPY_SDR_RX, SOAPY_SDR_CF32);
        if (!stream) throw std::runtime_error("SoapySDR could not create a receive stream.");
        const int activation = device->activateStream(stream);
        if (activation != 0) throw std::runtime_error("Could not activate stream: " + std::to_string(activation));
        emit gainRangeReady(gainMinimumDb, gainMaximumDb, gainStepDb, currentGainDb, gainSupported && gainMaximumDb > gainMinimumDb);
        emit statusChanged(QStringLiteral("Receiving at %1 MHz, %2 MS/s%3").arg(m_centerFrequencyHz / 1e6, 0, 'f', 3).arg(m_sampleRateHz / 1e6, 0, 'f', 2)
            .arg(dcCorrectionEnabled ? QStringLiteral(" · RX DC correction") : QString()));
        std::vector<std::complex<float>> samples(FftSize);
        static const std::vector<float> hannWindow = [] {
            std::vector<float> window(FftSize);
            for (int i = 0; i < FftSize; ++i) window[i] = 0.5f - 0.5f * std::cos(2.0f * Pi * i / (FftSize - 1));
            return window;
        }();
        static const double windowGain = std::accumulate(hannWindow.cbegin(), hannWindow.cend(), 0.0);
        std::vector<double> powerSum(FftSize, 0.0);
        int averagedFrames = 0;
        size_t filled = 0;
        auto lastSpectrumUpdate = std::chrono::steady_clock::now();
        while (!m_stopping.load()) {
            const double requestedGainDb = m_requestedGainDb.exchange(std::numeric_limits<double>::quiet_NaN());
            if (std::isfinite(requestedGainDb) && gainSupported && gainMaximumDb > gainMinimumDb) {
                const double gainDb = std::clamp(requestedGainDb, gainMinimumDb, gainMaximumDb);
                try {
                    if (device->hasGainMode(SOAPY_SDR_RX, 0)) device->setGainMode(SOAPY_SDR_RX, 0, false);
                    device->setGain(SOAPY_SDR_RX, 0, gainDb);
                    currentGainDb = gainDb;
                    emit gainRangeReady(gainMinimumDb, gainMaximumDb, gainStepDb, currentGainDb, true);
                } catch (const std::exception &error) {
                    emit statusChanged(QStringLiteral("Could not set RX gain: %1").arg(QString::fromUtf8(error.what())));
                    emit gainRangeReady(gainMinimumDb, gainMaximumDb, gainStepDb, currentGainDb, true);
                }
            }
            const double requestedCenter = m_requestedCenterFrequencyHz.load();
            if (std::abs(requestedCenter - m_centerFrequencyHz) > 0.5) {
                device->setFrequency(SOAPY_SDR_RX, 0, requestedCenter);
                m_centerFrequencyHz = requestedCenter;
                filled = 0;
                std::fill(powerSum.begin(), powerSum.end(), 0.0);
                averagedFrames = 0;
                lastSpectrumUpdate = std::chrono::steady_clock::now();
                emit statusChanged(QStringLiteral("Retuned to %1 MHz").arg(requestedCenter / 1e6, 0, 'f', 3));
            }
            int flags = 0;
            long long timeNs = 0;
            void *buffers[] = {samples.data() + filled};
            const int count = device->readStream(stream, buffers, samples.size() - filled, flags, timeNs, 20000);
            if (count == SOAPY_SDR_TIMEOUT) continue;
            if (count < 0) throw std::runtime_error("Stream read failed: " + std::to_string(count));
            if (count == 0) continue;
            filled += size_t(count);
            if (filled < samples.size()) continue;
            filled = 0;
            std::vector<std::complex<float>> windowed(FftSize);
            for (int i = 0; i < FftSize; ++i) windowed[i] = samples[i] * hannWindow[i];
            fft(windowed);
            for (int i = 0; i < FftSize; ++i) {
                const int shiftedBin = (i + FftSize / 2) % FftSize;
                powerSum[i] += std::norm(windowed[shiftedBin]);
            }
            ++averagedFrames;

            const auto now = std::chrono::steady_clock::now();
            const int interval = m_waterfallIntervalMs.load();
            if (now - lastSpectrumUpdate < std::chrono::milliseconds(interval)) continue;
            lastSpectrumUpdate = now;
            if (averagedFrames == 0) continue;
            QVector<float> levels(FftSize / 2);
            for (int i = 0; i < FftSize / 2; ++i) {
                const double p0 = powerSum[i * 2] / (averagedFrames * windowGain * windowGain);
                const double p1 = powerSum[i * 2 + 1] / (averagedFrames * windowGain * windowGain);
                levels[i] = float(10.0 * std::log10(std::max({p0, p1, 1e-20})));
            }
            emit spectrumReady(levels);
            std::fill(powerSum.begin(), powerSum.end(), 0.0);
            averagedFrames = 0;
        }
    } catch (const std::exception &error) {
        failed = true;
        emit statusChanged(QString::fromUtf8(error.what()));
    }
    if (device && stream) { device->deactivateStream(stream); device->closeStream(stream); }
    if (device) SoapySDR::Device::unmake(device);
    if (!failed) emit statusChanged(QStringLiteral("Stopped"));
}

SdrMonitorWindow::SdrMonitorWindow(QWidget *parent) : QMainWindow(parent) {
    setWindowFlag(Qt::Window, true);
    setWindowTitle(tr("SDR Monitor")); resize(1100, 700);
    auto *central = new QWidget(this); auto *layout = new QVBoxLayout(central); auto *controls = new QHBoxLayout;
    m_devices = new QComboBox(central); m_frequency = new QLineEdit(QStringLiteral("100.000"), central); m_sampleRate = new QLineEdit(QStringLiteral("2.00"), central);
    m_waterfallInterval = new QSpinBox(central); m_waterfallInterval->setRange(50, 2000); m_waterfallInterval->setSingleStep(50); m_waterfallInterval->setValue(250); m_waterfallInterval->setSuffix(tr(" ms"));
    m_frequency->setValidator(new QDoubleValidator(1.0, 6000.0, 6, m_frequency));
    m_sampleRate->setValidator(new QDoubleValidator(0.1, 60.0, 3, m_sampleRate));
    m_startStop = new QPushButton(tr("Start"), central); m_status = new QLabel(tr("Select an SDR device and start receive-only monitoring."), central);
    controls->addWidget(new QLabel(tr("Device"), central)); controls->addWidget(m_devices, 2);
    controls->addWidget(new QLabel(tr("Center MHz"), central)); controls->addWidget(m_frequency);
    controls->addWidget(new QLabel(tr("Sample rate MS/s"), central)); controls->addWidget(m_sampleRate);
    controls->addWidget(new QLabel(tr("Waterfall interval"), central)); controls->addWidget(m_waterfallInterval); controls->addWidget(m_startStop);
    layout->addLayout(controls);
    auto *gainControls = new QHBoxLayout;
    m_gainLabel = new QLabel(tr("RX gain"), central);
    m_gainSlider = new QSlider(Qt::Horizontal, central); m_gainSlider->setRange(0, 100); m_gainSlider->setEnabled(false);
    m_gainValue = new QLabel(tr("Start monitoring to read gain"), central);
    gainControls->addWidget(m_gainLabel); gainControls->addWidget(m_gainSlider, 1); gainControls->addWidget(m_gainValue);
    layout->addLayout(gainControls);
    auto *splitter = new QSplitter(Qt::Horizontal, central);
    m_view = new SpectrumView(splitter); m_mics = new QListWidget(splitter); m_mics->setMinimumWidth(210);
    splitter->addWidget(m_view); splitter->addWidget(m_mics); splitter->setStretchFactor(0, 1);
    layout->addWidget(splitter, 1); layout->addWidget(m_status);
    setCentralWidget(central);
    connect(m_startStop, &QPushButton::clicked, this, [this] { if (m_worker) stopCapture(); else startCapture(); });
    connect(m_mics, &QListWidget::currentRowChanged, this, [this](int row) { selectedMicChanged(row); });
    connect(m_frequency, &QLineEdit::editingFinished, this, [this] {
        bool ok = false;
        const double centerHz = m_frequency->text().toDouble(&ok) * 1e6;
        if (!ok || centerHz <= 0.0) return;
        const double rate = m_sampleRate->text().toDouble() * 1e6;
        m_view->setFrequencySpan(centerHz, rate);
        if (m_worker) m_worker->retune(centerHz);
        updateMicVisibility();
    });
    connect(m_waterfallInterval, qOverload<int>(&QSpinBox::valueChanged), this, [this] {
        if (m_worker) m_worker->setWaterfallInterval(m_waterfallInterval->value());
    });
    connect(m_gainSlider, &QSlider::valueChanged, this, [this](int value) {
        m_currentGainDb = m_gainMinimumDb + value * m_gainStepDb;
        m_gainManuallySet = true;
        m_gainValue->setText(tr("%1 dB").arg(m_currentGainDb, 0, 'f', 1));
        if (m_worker) m_worker->setGainDb(m_currentGainDb);
    });
    connect(m_devices, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] {
        m_gainSupported = false;
        m_gainManuallySet = false;
        m_gainSlider->setEnabled(false);
        m_gainLabel->setText(tr("RX gain"));
        m_gainValue->setText(tr("Start monitoring to read gain"));
    });
    refreshDevices();
}

SdrMonitorWindow::~SdrMonitorWindow() { stopCapture(); }

void SdrMonitorWindow::refreshDevices() {
    m_devices->clear();
    m_devices->setEnabled(false);
    m_status->setText(tr("Searching for SDR devices…"));
    QPointer<SdrMonitorWindow> guard(this);
    auto *discovery = QThread::create([guard] {
        QVector<QPair<QString, QString>> found;
        QStringList errors;
        for (const QString &driver : {QStringLiteral("lime"), QStringLiteral("rtlsdr"), QStringLiteral("hackrf")}) {
            try {
                const auto devices = SoapySDR::Device::enumerate("driver=" + driver.toStdString());
                for (const auto &args : devices) {
                    const QString serial = QString::fromStdString(args.count("serial") ? args.at("serial") : std::string());
                    const std::string labelText = args.count("label") ? args.at("label") : (args.count("driver") ? args.at("driver") : "SDR device");
                    const QString label = QString::fromStdString(labelText);
                    found.push_back({label + (serial.isEmpty() ? QString() : " [" + serial + "]"), QString::fromStdString(SoapySDR::KwargsToString(args))});
                }
            } catch (const std::exception &error) {
                errors.push_back(QString::fromUtf8(error.what()));
            }
        }
        if (!guard) return;
        QMetaObject::invokeMethod(guard.data(), [guard, found, errors] {
            if (!guard) return;
            for (const auto &device : found) guard->m_devices->addItem(device.first, device.second);
            if (guard->m_sweepActive) {
                const int sweepDeviceIndex = guard->m_devices->findData(guard->m_sweepDeviceArgs);
                if (sweepDeviceIndex >= 0) guard->m_devices->setCurrentIndex(sweepDeviceIndex);
                guard->m_devices->setEnabled(false);
                return;
            }
            if (!guard->m_sweepDeviceArgs.isEmpty()) {
                const int resumeDeviceIndex = guard->m_devices->findData(guard->m_sweepDeviceArgs);
                if (resumeDeviceIndex >= 0) guard->m_devices->setCurrentIndex(resumeDeviceIndex);
            }
            guard->m_devices->setEnabled(true);
            if (found.isEmpty()) {
                guard->m_startWhenDeviceReady = false;
                guard->m_sweepDeviceArgs.clear();
                const QString details = errors.isEmpty() ? QString() : QObject::tr(" (%1)").arg(errors.join(QStringLiteral("; ")));
                guard->m_status->setText(QObject::tr("No RTL-SDR, LimeSDR, or HackRF device was found. Check driver installation and USB permissions.%1").arg(details));
            } else {
                guard->m_status->setText(QObject::tr("Found %1 SDR device(s).").arg(found.size()));
                if (guard->m_startWhenDeviceReady && guard->m_devices->currentIndex() >= 0) {
                    guard->m_startWhenDeviceReady = false;
                    if (guard->m_sweepDeviceArgs.isEmpty() || guard->m_devices->currentData().toString() == guard->m_sweepDeviceArgs) {
                        guard->m_sweepDeviceArgs.clear();
                        guard->startCapture();
                    } else {
                        guard->m_sweepDeviceArgs.clear();
                        guard->m_status->setText(QObject::tr("The SDR used for the sweep is no longer available; monitoring was not restarted."));
                    }
                }
            }
        }, Qt::QueuedConnection);
    });
    connect(discovery, &QThread::finished, discovery, &QObject::deleteLater);
    discovery->start();
}

void SdrMonitorWindow::startCapture() {
    if (m_devices->currentIndex() < 0) return;
    bool frequencyOk = false, rateOk = false;
    const double frequencyHz = m_frequency->text().toDouble(&frequencyOk) * 1e6;
    const double sampleRateHz = m_sampleRate->text().toDouble(&rateOk) * 1e6;
    if (!frequencyOk || !rateOk || frequencyHz <= 0 || sampleRateHz <= 0) return;
    m_sweepDeviceArgs.clear();
    m_view->setFrequencySpan(frequencyHz, sampleRateHz);
    m_status->setText(tr("Opening SDR device…"));
    m_worker = new SdrCaptureWorker(m_devices->currentData().toString(), frequencyHz, sampleRateHz, m_waterfallInterval->value(), this);
    auto *worker = m_worker;
    connect(worker, &SdrCaptureWorker::gainRangeReady, this, [this](double minimumDb, double maximumDb, double stepDb, double currentDb, bool supported) {
        m_gainSupported = supported && maximumDb > minimumDb;
        if (!m_gainSupported) {
            m_gainSlider->setEnabled(false);
            m_gainLabel->setText(tr("RX gain"));
            m_gainValue->setText(tr("Not adjustable on this SDR"));
            return;
        }
        m_gainMinimumDb = minimumDb;
        m_gainStepDb = stepDb > 0.0 ? stepDb : 0.5;
        const int maximumStep = int(std::floor((maximumDb - minimumDb) / m_gainStepDb + 1e-6));
        if (maximumStep <= 0) {
            m_gainSlider->setEnabled(false);
            m_gainValue->setText(tr("No gain range reported"));
            return;
        }
        m_currentGainDb = std::clamp(currentDb, minimumDb, maximumDb);
        m_gainLabel->setText(tr("RX gain (%1 to %2 dB)").arg(minimumDb, 0, 'f', 1).arg(maximumDb, 0, 'f', 1));
        {
            const QSignalBlocker blocker(m_gainSlider);
            m_gainSlider->setRange(0, maximumStep);
            m_gainSlider->setValue(int(std::lround((m_currentGainDb - minimumDb) / m_gainStepDb)));
        }
        m_gainValue->setText(tr("%1 dB").arg(m_currentGainDb, 0, 'f', 1));
        m_gainSlider->setEnabled(true);
    });
    connect(worker, &SdrCaptureWorker::spectrumReady, m_view, [this](const QVector<float> &levels) { m_view->setLevels(levels); });
    connect(worker, &SdrCaptureWorker::statusChanged, m_status, &QLabel::setText);
    connect(worker, &QThread::finished, this, [this, worker] {
        if (m_worker != worker) return;
        m_worker = nullptr;
        m_devices->setEnabled(true); m_frequency->setEnabled(true); m_sampleRate->setEnabled(true); m_waterfallInterval->setEnabled(true); m_gainSlider->setEnabled(false); m_startStop->setText(tr("Start"));
        worker->deleteLater();
    });
    if (m_gainManuallySet && m_gainSupported) m_worker->setGainDb(m_currentGainDb);
    m_devices->setEnabled(false); m_frequency->setEnabled(true); m_sampleRate->setEnabled(false); m_waterfallInterval->setEnabled(true); m_gainSlider->setEnabled(false); m_startStop->setText(tr("Stop"));
    m_worker->start();
}

void SdrMonitorWindow::stopCapture() {
    if (!m_worker) return;
    auto *worker = m_worker;
    disconnect(worker, nullptr, nullptr, nullptr);
    worker->stop(); worker->wait(); m_worker = nullptr; delete worker;
    m_devices->setEnabled(true); m_frequency->setEnabled(true); m_sampleRate->setEnabled(true); m_waterfallInterval->setEnabled(true); m_gainSlider->setEnabled(false); m_startStop->setText(tr("Start"));
}

void SdrMonitorWindow::setAssignments(const QVector<Assignment> &assignments) {
    const int oldRow = m_mics->currentRow();
    const bool firstAssignmentAdded = m_assignments.isEmpty() && !assignments.isEmpty();
    m_assignments = assignments;
    m_view->setAssignments(m_assignments);
    m_mics->blockSignals(true);
    m_mics->clear();
    for (const auto &assignment : m_assignments) {
        const bool visible = m_view->containsFrequency(assignment.frequencyMHz * 1e6);
        const QString location = visible ? tr("in view") : tr("outside view");
        m_mics->addItem(QStringLiteral("%1 — %2 MHz (%3)").arg(assignment.label).arg(assignment.frequencyMHz, 0, 'f', 3).arg(location));
    }
    if (!m_assignments.isEmpty()) m_mics->setCurrentRow(oldRow >= 0 && oldRow < m_assignments.size() ? oldRow : 0);
    m_mics->blockSignals(false);
    updateMicVisibility();
    if (firstAssignmentAdded) selectedMicChanged(0);
}

void SdrMonitorWindow::setRestrictedFrequencyRanges(const QVector<QPair<double, double>> &rangesMHz) {
    m_restrictedRegionsHz.clear();
    m_restrictedRegionsHz.reserve(rangesMHz.size());
    for (const auto &range : rangesMHz)
        m_restrictedRegionsHz.push_back({range.first * 1e6, range.second * 1e6});
    m_view->setRestrictedFrequencyRanges(m_restrictedRegionsHz);
}

void SdrMonitorWindow::tuneToAssignment(int index) {
    if (index < 0 || index >= m_assignments.size()) return;
    if (m_mics->currentRow() == index) selectedMicChanged(index);
    else m_mics->setCurrentRow(index);
}

void SdrMonitorWindow::selectAssignment(int index) { tuneToAssignment(index); }

int SdrMonitorWindow::currentMicIndex() const { return m_mics->currentRow(); }

QString SdrMonitorWindow::selectedDeviceArgs() const { return m_devices->currentData().toString(); }

bool SdrMonitorWindow::currentGainDb(double *gainDb) const {
    if (!gainDb || !m_gainSupported || !m_gainManuallySet) return false;
    *gainDb = m_currentGainDb;
    return true;
}

void SdrMonitorWindow::prepareForSweep(const QString &deviceArgs) {
    if (m_sweepActive) {
        if (!deviceArgs.isEmpty()) m_sweepDeviceArgs = deviceArgs;
        const int deviceIndex = m_devices->findData(m_sweepDeviceArgs);
        if (deviceIndex >= 0) m_devices->setCurrentIndex(deviceIndex);
        return;
    }
    m_sweepActive = true;
    m_sweepDeviceArgs = deviceArgs;
    const int deviceIndex = m_devices->findData(m_sweepDeviceArgs);
    if (deviceIndex >= 0) m_devices->setCurrentIndex(deviceIndex);
    m_resumeCaptureAfterSweep = true;
    m_preSweepCenterHz = m_frequency->text().toDouble() * 1e6;
    if (m_resumeCaptureAfterSweep) stopCapture();
    m_devices->setEnabled(false);
    m_frequency->setEnabled(false);
    m_sampleRate->setEnabled(false);
    m_waterfallInterval->setEnabled(false);
    m_startStop->setEnabled(false);
    m_status->setText(tr("RF sweep is using this SDR; each swept section appears in the spectrum and waterfall."));
}

void SdrMonitorWindow::showSweepSection(double centerFrequencyHz, const QVector<float> &levelsDb) {
    if (!m_sweepActive) return;
    constexpr double sweepSampleRateHz = 2.0e6;
    m_frequency->setText(QString::number(centerFrequencyHz / 1e6, 'f', 6));
    m_view->setFrequencySpan(centerFrequencyHz, sweepSampleRateHz);
    m_currentSweepRegionsHz.clear();
    m_view->setSweepNoiseRegions({});
    m_view->setLevels(levelsDb);
    updateMicVisibility();
    m_status->setText(tr("RF sweep display · centered at %1 MHz").arg(centerFrequencyHz / 1e6, 0, 'f', 3));
}

void SdrMonitorWindow::addSweepNoiseRegion(double lowMHz, double highMHz) {
    if (!m_sweepActive) return;
    // The sweep's passband is 2 MHz wide; clip the marker to the section currently shown.
    const double centerHz = m_frequency->text().toDouble() * 1e6;
    const double lowHz = centerHz - 1.0e6;
    const double highHz = centerHz + 1.0e6;
    const double regionLowHz = std::max(lowMHz * 1e6, lowHz);
    const double regionHighHz = std::min(highMHz * 1e6, highHz);
    if (regionHighHz <= regionLowHz) return;
    // Keep all hits for this section so adjacent detected bins form one visible overlay.
    auto regions = m_currentSweepRegionsHz;
    regions.push_back({regionLowHz, regionHighHz});
    m_currentSweepRegionsHz = regions;
    m_view->setSweepNoiseRegions(m_currentSweepRegionsHz);
}

void SdrMonitorWindow::finishSweep() {
    if (!m_sweepActive) return;
    const bool resumeCapture = m_resumeCaptureAfterSweep;
    const QString resumeDeviceArgs = m_sweepDeviceArgs;
    m_sweepActive = false;
    m_resumeCaptureAfterSweep = false;
    m_frequency->setText(QString::number(m_preSweepCenterHz / 1e6, 'f', 6));
    m_view->setFrequencySpan(m_preSweepCenterHz, m_sampleRate->text().toDouble() * 1e6);
    m_devices->setEnabled(true);
    m_frequency->setEnabled(true);
    m_sampleRate->setEnabled(true);
    m_waterfallInterval->setEnabled(true);
    m_startStop->setEnabled(true);
    updateMicVisibility();
    if (resumeCapture) {
        m_currentSweepRegionsHz.clear();
        m_view->setSweepNoiseRegions({});
        const int resumeDeviceIndex = m_devices->findData(resumeDeviceArgs);
        if (resumeDeviceIndex >= 0) m_devices->setCurrentIndex(resumeDeviceIndex);
        if (m_devices->currentIndex() >= 0 && (resumeDeviceArgs.isEmpty() || m_devices->currentData().toString() == resumeDeviceArgs))
            startCapture();
        else if (m_devices->count() == 0) {
            m_sweepDeviceArgs = resumeDeviceArgs;
            m_startWhenDeviceReady = true;
        } else {
            m_sweepDeviceArgs.clear();
            m_status->setText(tr("The SDR used for the sweep is no longer available; monitoring was not restarted."));
        }
    } else {
        m_sweepDeviceArgs.clear();
        m_status->setText(tr("RF sweep finished. Select an SDR device and start receive-only monitoring."));
    }
}

void SdrMonitorWindow::selectedMicChanged(int row) {
    if (row < 0 || row >= m_assignments.size()) return;
    const auto &assignment = m_assignments[row];
    m_frequency->setText(QString::number(assignment.frequencyMHz, 'f', 6));
    const double centerHz = assignment.frequencyMHz * 1e6;
    const double sampleRateHz = m_sampleRate->text().toDouble() * 1e6;
    m_view->setFrequencySpan(centerHz, sampleRateHz);
    updateMicVisibility();
    if (m_sweepActive) {
        m_preSweepCenterHz = centerHz;
        return;
    }
    if (m_worker) m_worker->retune(centerHz);
    else if (m_devices->currentIndex() >= 0) startCapture();
    else if (!m_devices->isEnabled()) m_startWhenDeviceReady = true;
}

void SdrMonitorWindow::updateMicVisibility() {
    if (m_mics->count() != m_assignments.size()) return;
    m_mics->blockSignals(true);
    for (qsizetype i = 0; i < m_assignments.size(); ++i) {
        const auto &mic = m_assignments[i];
        const bool visible = m_view->containsFrequency(mic.frequencyMHz * 1e6);
        m_mics->item(i)->setText(QStringLiteral("%1 — %2 MHz (%3)").arg(mic.label).arg(mic.frequencyMHz, 0, 'f', 3).arg(visible ? tr("in view") : tr("outside view")));
    }
    m_mics->blockSignals(false);
}
