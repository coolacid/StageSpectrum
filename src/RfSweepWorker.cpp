#include "RfSweepWorker.h"

#include <SoapySDR/Device.hpp>
#include <SoapySDR/Formats.hpp>
#include <SoapySDR/Constants.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdint>
#include <numeric>
#include <stdexcept>
#include <thread>
#include <vector>

namespace {
constexpr int FftSize = 2048;
constexpr double SampleRateHz = 2.0e6;
constexpr double UsableFraction = 0.90;
constexpr int CenterOffsetBins = 16;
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

RfSweepWorker::RfSweepWorker(QString deviceArgs, QVector<QPair<double, double>> rangesMHz, int minimumDwellMs, double gainDb, bool confirmOffsetPass, QObject *parent)
    : QThread(parent), m_deviceArgs(std::move(deviceArgs)), m_rangesMHz(std::move(rangesMHz)), m_minimumDwellMs(minimumDwellMs),
      m_gainDb(gainDb), m_confirmOffsetPass(confirmOffsetPass) {}

void RfSweepWorker::cancel() { m_cancelled.store(true); }

void RfSweepWorker::run() {
    SoapySDR::Device *device = nullptr;
    SoapySDR::Stream *stream = nullptr;
    const double usableHz = SampleRateHz * UsableFraction;
    const double binHz = SampleRateHz / FftSize;
    const double centerOffsetHz = CenterOffsetBins * binHz;
    const double sectionStepHz = usableHz - centerOffsetHz - 0.025e6;
    int sectionsToMeasure = 0;
    for (const auto &range : m_rangesMHz)
        sectionsToMeasure += std::max(1, int(std::ceil((range.second - range.first) * 1e6 / sectionStepHz)));
    const int passesPerSection = m_confirmOffsetPass ? 2 : 1;
    const int totalPasses = sectionsToMeasure * passesPerSection;
    int completedPasses = 0;
    int completedSections = 0;
    QString status;
    try {
        const auto args = SoapySDR::KwargsFromString(m_deviceArgs.toStdString());
        device = SoapySDR::Device::make(args);
        if (!device) throw std::runtime_error("SoapySDR could not open the selected device.");
        device->setSampleRate(SOAPY_SDR_RX, 0, SampleRateHz);
        try {
            if (device->hasDCOffsetMode(SOAPY_SDR_RX, 0)) device->setDCOffsetMode(SOAPY_SDR_RX, 0, true);
        } catch (...) {}
        if (std::isfinite(m_gainDb)) {
            auto range = device->getGainRange(SOAPY_SDR_RX, 0);
            if (range.maximum() <= range.minimum()) {
                double minimum = 0.0, maximum = 0.0;
                for (const auto &name : device->listGains(SOAPY_SDR_RX, 0)) {
                    const auto elementRange = device->getGainRange(SOAPY_SDR_RX, 0, name);
                    minimum += elementRange.minimum();
                    maximum += elementRange.maximum();
                }
                range = SoapySDR::Range(minimum, maximum);
            }
            if (device->hasGainMode(SOAPY_SDR_RX, 0)) device->setGainMode(SOAPY_SDR_RX, 0, false);
            device->setGain(SOAPY_SDR_RX, 0, std::clamp(m_gainDb, range.minimum(), range.maximum()));
        }
        stream = device->setupStream(SOAPY_SDR_RX, SOAPY_SDR_CF32);
        if (!stream) throw std::runtime_error("Could not create an SDR receive stream.");
        const int activation = device->activateStream(stream);
        if (activation != 0) throw std::runtime_error("Could not activate stream: " + std::to_string(activation));

        std::vector<std::complex<float>> samples(FftSize);
        std::vector<std::complex<float>> windowed(FftSize);
        std::vector<float> hann(FftSize);
        double windowGain = 0.0;
        for (int i = 0; i < FftSize; ++i) {
            hann[i] = 0.5f - 0.5f * std::cos(2.0f * Pi * i / (FftSize - 1));
            windowGain += hann[i];
        }
        const int edgeBins = int(FftSize * (1.0 - UsableFraction) / 2.0);

        auto capturePass = [&](double centerHz, const QString &passLabel) {
            device->setFrequency(SOAPY_SDR_RX, 0, centerHz);
            emit progressChanged(completedPasses, totalPasses, passLabel);
            std::this_thread::sleep_for(std::chrono::milliseconds(35));
            std::vector<double> powerSum(FftSize, 0.0);
            int frames = 0;
            size_t filled = 0;
            const auto dwellStart = std::chrono::steady_clock::now();
            while (!m_cancelled.load() && std::chrono::steady_clock::now() - dwellStart < std::chrono::milliseconds(m_minimumDwellMs)) {
                int flags = 0;
                long long timeNs = 0;
                void *buffers[] = {samples.data() + filled};
                const int count = device->readStream(stream, buffers, samples.size() - filled, flags, timeNs, 20000);
                if (count == SOAPY_SDR_TIMEOUT) continue;
                if (count < 0) throw std::runtime_error("SDR stream read failed: " + std::to_string(count));
                if (count == 0) continue;
                filled += size_t(count);
                if (filled < samples.size()) continue;
                filled = 0;
                for (int i = 0; i < FftSize; ++i) windowed[i] = samples[i] * hann[i];
                fft(windowed);
                for (int i = 0; i < FftSize; ++i) {
                    const int shifted = (i + FftSize / 2) % FftSize;
                    powerSum[i] += std::norm(windowed[shifted]);
                }
                ++frames;
            }
            if (m_cancelled.load()) return std::vector<double>();
            if (frames == 0) throw std::runtime_error("The SDR returned no samples during the sweep section.");
            std::vector<double> db(FftSize, -200.0);
            for (int i = 0; i < FftSize; ++i) {
                const double normalizedPower = powerSum[i] / (frames * windowGain * windowGain);
                db[i] = 10.0 * std::log10(std::max(normalizedPower, 1e-20));
            }
            QVector<float> displayLevels(FftSize / 2);
            for (int i = 0; i < displayLevels.size(); ++i)
                displayLevels[i] = float(std::max(db[i * 2], db[i * 2 + 1]));
            emit spectrumReady(centerHz, displayLevels);
            ++completedPasses;
            return db;
        };

        auto aboveLocalFloor = [&](const std::vector<double> &db) {
            std::vector<double> floorSamples;
            floorSamples.reserve(FftSize - 2 * edgeBins);
            for (int i = edgeBins; i < FftSize - edgeBins; ++i) floorSamples.push_back(db[i]);
            const size_t floorIndex = floorSamples.size() / 4;
            std::nth_element(floorSamples.begin(), floorSamples.begin() + floorIndex, floorSamples.end());
            const double thresholdDb = floorSamples[floorIndex] + 8.0;
            std::vector<uint8_t> above(FftSize, 0);
            for (int i = edgeBins; i < FftSize - edgeBins; ++i) above[i] = db[i] >= thresholdDb;
            return above;
        };

        for (const auto &rangeMHz : m_rangesMHz) {
            const double lowHz = rangeMHz.first * 1e6;
            const double highHz = rangeMHz.second * 1e6;
            const int sections = std::max(1, int(std::ceil((highHz - lowHz) / sectionStepHz)));
            for (int section = 0; section < sections && !m_cancelled.load(); ++section) {
                const double sectionLowHz = lowHz + section * sectionStepHz;
                const double sectionHighHz = std::min(highHz, sectionLowHz + sectionStepHz);
                const double centerHz = (sectionLowHz + sectionHighHz) / 2.0;
                const double passCenterA = centerHz - centerOffsetHz / 2.0;
                const double passCenterB = centerHz + centerOffsetHz / 2.0;
                const QString rangeLabel = QStringLiteral("%1–%2 MHz")
                    .arg(sectionLowHz / 1e6, 0, 'f', 3).arg(sectionHighHz / 1e6, 0, 'f', 3);
                const auto dbA = capturePass(passCenterA, rangeLabel + (m_confirmOffsetPass ? QStringLiteral(" · pass 1/2") : QStringLiteral(" · quick pass")));
                if (m_cancelled.load()) break;
                const auto aboveA = aboveLocalFloor(dbA);
                std::vector<double> dbB;
                std::vector<uint8_t> aboveB;
                if (m_confirmOffsetPass) {
                    dbB = capturePass(passCenterB, rangeLabel + QStringLiteral(" · pass 2/2"));
                    if (m_cancelled.load()) break;
                    aboveB = aboveLocalFloor(dbB);
                }
                int runStart = -1;
                for (int i = edgeBins; i <= FftSize - edgeBins; ++i) {
                    const int binB = i - CenterOffsetBins;
                    const double frequencyHz = passCenterA - SampleRateHz / 2.0 + i * binHz;
                    const bool inTarget = frequencyHz >= sectionLowHz && frequencyHz < sectionHighHz;
                    const bool secondPassSupportsBin = !m_confirmOffsetPass
                        || (binB >= edgeBins && binB < FftSize - edgeBins && aboveB[binB]);
                    const bool above = i < FftSize - edgeBins && inTarget && aboveA[i] && secondPassSupportsBin;
                    if (above && runStart < 0) runStart = i;
                    if (!above && runStart >= 0) {
                        if (i - runStart >= 2) {
                            const double regionLow = std::max(sectionLowHz, passCenterA - SampleRateHz / 2.0 + runStart * binHz);
                            const double regionHigh = std::min(sectionHighHz, passCenterA - SampleRateHz / 2.0 + i * binHz);
                            const float peakA = float(*std::max_element(dbA.begin() + runStart, dbA.begin() + i));
                            float peakDb = peakA;
                            if (m_confirmOffsetPass) {
                                float peakB = -200.0f;
                                for (int binA = runStart; binA < i; ++binA) peakB = std::max(peakB, float(dbB[binA - CenterOffsetBins]));
                                peakDb = std::max(peakA, peakB);
                            }
                            if (regionHigh > regionLow) emit noiseRegionFound(regionLow / 1e6, regionHigh / 1e6, peakDb);
                        }
                        runStart = -1;
                    }
                }
                ++completedSections;
            }
            if (m_cancelled.load()) break;
        }
        const QString passDescription = m_confirmOffsetPass ? QStringLiteral("two offset passes") : QStringLiteral("one quick pass");
        status = m_cancelled.load() ? QStringLiteral("Sweep canceled after %1 of %2 passes (%3 sections completed).").arg(completedPasses).arg(totalPasses).arg(completedSections)
                                    : QStringLiteral("Sweep complete: %1 sections checked using %2.").arg(completedSections).arg(passDescription);
    } catch (const std::exception &error) {
        status = QString::fromUtf8(error.what());
    }
    if (device && stream) { device->deactivateStream(stream); device->closeStream(stream); }
    if (device) SoapySDR::Device::unmake(device);
    emit sweepFinished(status, m_cancelled.load());
}
