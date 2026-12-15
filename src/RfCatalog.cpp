#include "RfCatalog.h"

#include <QDir>
#include <QFileInfo>
#include <yaml-cpp/yaml.h>
#include <algorithm>

namespace {
QString text(const YAML::Node &node, const char *key, const QString &fallback = {}) {
    const auto value = node[key];
    return value ? QString::fromStdString(value.as<std::string>()) : fallback;
}

QVector<RfChannel> parseChannels(const YAML::Node &nodes) {
    QVector<RfChannel> channels;
    if (!nodes) return channels;
    if (!nodes.IsSequence()) throw std::runtime_error("channels must be a sequence");
    for (const auto &channelNode : nodes) {
        const QString code = text(channelNode, "code");
        if (code.isEmpty()) throw std::runtime_error("channel code is required");
        if (channelNode["frequency_mhz"]) {
            channels.push_back({code, channelNode["frequency_mhz"].as<double>(), {}});
        } else if (channelNode["paired_paths"] && channelNode["paired_paths"].IsMap()) {
            for (const auto &path : channelNode["paired_paths"])
                channels.push_back({code, path.second.as<double>(), QString::fromStdString(path.first.as<std::string>())});
        } else {
            throw std::runtime_error("each channel requires frequency_mhz or a paired_paths mapping");
        }
    }
    return channels;
}

QStringList parseSteps(const YAML::Node &node, const char *key) {
    QStringList steps;
    const auto values = node[key];
    if (!values) return steps;
    if (!values.IsSequence()) throw std::runtime_error(std::string("channel_programming.") + key + " must be a sequence");
    for (const auto &value : values) {
        const QString step = QString::fromStdString(value.as<std::string>());
        if (step.trimmed().isEmpty()) throw std::runtime_error(std::string("channel_programming.") + key + " cannot contain an empty step");
        steps.push_back(step);
    }
    return steps;
}
}

CatalogLoadResult RfCatalog::loadDirectory(const QString &path) {
    CatalogLoadResult result;
    const QDir dir(path);
    const auto files = dir.entryInfoList({"*.yaml", "*.yml"}, QDir::Files, QDir::Name);
    for (const QFileInfo &file : files) {
        try {
            const YAML::Node root = YAML::LoadFile(file.absoluteFilePath().toStdString());
            if (root["schema_version"].as<int>() != 1)
                throw std::runtime_error("unsupported schema_version (expected 1)");
            RfItem item;
            item.id = text(root, "id");
            item.manufacturer = text(root, "manufacturer");
            item.model = text(root, "model");
            const auto purposes = root["purposes"];
            if (!purposes || !purposes.IsSequence()) throw std::runtime_error("purposes must be a sequence");
            for (const auto &purpose : purposes) item.purposes.push_back(QString::fromStdString(purpose.as<std::string>()));
            item.bandClass = text(root, "band_class");
            item.occupiedBandwidthKHz = root["occupied_bandwidth_khz"] ? root["occupied_bandwidth_khz"].as<double>() : 200.0;
            if (item.occupiedBandwidthKHz == 0.0) item.occupiedBandwidthKHz = 200.0;
            if (item.occupiedBandwidthKHz < 0.0) throw std::runtime_error("occupied_bandwidth_khz cannot be negative");
            if (item.id.isEmpty() || item.manufacturer.isEmpty() || item.model.isEmpty())
                throw std::runtime_error("id, manufacturer, and model are required");
            if (item.bandClass.isEmpty()) throw std::runtime_error("band_class is required");
            if (item.purposes.isEmpty()) throw std::runtime_error("purposes must contain at least one value");
            for (const QString &purpose : item.purposes)
                if (purpose != "mic" && purpose != "instrument" && purpose != "iem")
                    throw std::runtime_error("purposes may contain mic, instrument, or iem");

            const auto programming = root["channel_programming"];
            if (programming) {
                if (!programming.IsMap()) throw std::runtime_error("channel_programming must be a mapping");
                item.channelProgramming.receiverSteps = parseSteps(programming, "receiver_steps");
                item.channelProgramming.transmitterSteps = parseSteps(programming, "transmitter_steps");
                item.channelProgramming.synchronizationSteps = parseSteps(programming, "synchronization_steps");
                item.channelProgramming.synchronizationDirection = text(programming, "synchronization_direction");
                item.channelProgramming.sourceUrl = text(programming, "source_url");
                const QStringList validDirections{"receiver_to_transmitter", "transmitter_to_receiver", "either", "automatic"};
                if (!item.channelProgramming.synchronizationDirection.isEmpty()
                    && !validDirections.contains(item.channelProgramming.synchronizationDirection))
                    throw std::runtime_error("channel_programming.synchronization_direction must be receiver_to_transmitter, transmitter_to_receiver, either, or automatic");
                if (!item.channelProgramming.synchronizationSteps.isEmpty() && item.channelProgramming.synchronizationDirection.isEmpty())
                    throw std::runtime_error("channel_programming.synchronization_direction is required when synchronization_steps are supplied");
            }

            const auto bands = root["frequency_bands"];
            if (!bands || !bands.IsSequence()) throw std::runtime_error("frequency_bands must be a sequence");
            for (const auto &bandNode : bands) {
                RfBand band;
                band.code = text(bandNode, "code");
                const auto ranges = bandNode["ranges_mhz"];
                if (band.code.isEmpty() || !ranges || !ranges.IsSequence())
                    throw std::runtime_error("each frequency band requires a code and ranges_mhz sequence");
                for (const auto &range : ranges) {
                    if (!range.IsSequence() || range.size() != 2) throw std::runtime_error("each ranges_mhz entry must contain [min, max]");
                    const double low = range[0].as<double>(), high = range[1].as<double>();
                    if (low <= 0.0 || high <= low) throw std::runtime_error("frequency ranges must be positive and ascending");
                    band.ranges.push_back({low, high});
                }
                if (band.ranges.isEmpty()) throw std::runtime_error("frequency band must define at least one range");
                if (bandNode["tuning"]) {
                    const auto tuning = bandNode["tuning"];
                    band.continuouslyTunable = text(tuning, "mode") == "continuous";
                    band.frequencyStepKHz = tuning["step_khz"] ? tuning["step_khz"].as<double>() : 0.0;
                    if (band.continuouslyTunable && band.frequencyStepKHz < 0.0)
                        throw std::runtime_error("tuning.step_khz cannot be negative");
                }
                band.channels = parseChannels(bandNode["channels"]);
                const auto sets = bandNode["channel_sets"];
                if (sets && !sets.IsSequence()) throw std::runtime_error("channel_sets must be a sequence");
                if (sets) {
                    for (const auto &setNode : sets) {
                        RfChannelSet set;
                        set.type = text(setNode, "set_type");
                        set.code = text(setNode, "code");
                        set.label = text(setNode, "label", set.code);
                        set.profile = text(setNode, "profile");
                        set.compatibilityId = text(setNode, "compatibility_id");
                        if (set.type.isEmpty() || set.code.isEmpty()) throw std::runtime_error("each channel set requires set_type and code");
                        set.channels = parseChannels(setNode["channels"]);
                        if (set.channels.isEmpty()) throw std::runtime_error("channel sets must contain channels");
                        band.channelSets.push_back(set);
                    }
                }
                auto validateChannelRanges = [&band](const QVector<RfChannel> &channels) {
                    for (const auto &channel : channels) {
                        const bool inBand = std::any_of(band.ranges.cbegin(), band.ranges.cend(), [&channel](const RfFrequencyRange &range) {
                            return channel.frequencyMHz >= range.minMHz && channel.frequencyMHz <= range.maxMHz;
                        });
                        if (!inBand) throw std::runtime_error("channel frequency lies outside its frequency-band ranges");
                    }
                };
                validateChannelRanges(band.channels);
                for (const auto &set : band.channelSets) validateChannelRanges(set.channels);
                if (band.channels.isEmpty() && band.channelSets.isEmpty() && !band.continuouslyTunable)
                    throw std::runtime_error("frequency band requires channels, channel_sets, or continuous tuning");
                item.frequencyBands.push_back(band);
            }
            result.items.push_back(item);
        } catch (const std::exception &error) {
            result.errors.push_back(QStringLiteral("%1: %2").arg(file.fileName(), error.what()));
        }
    }
    return result;
}

RegionalLoadResult RfCatalog::loadRegionalDirectory(const QString &path) {
    RegionalLoadResult result;
    const QDir dir(path);
    const auto files = dir.entryInfoList({"*.yaml", "*.yml"}, QDir::Files, QDir::Name);
    for (const QFileInfo &file : files) {
        try {
            const YAML::Node root = YAML::LoadFile(file.absoluteFilePath().toStdString());
            RegionalRestrictionData country;
            country.countryCode = text(root, "country_code").toUpper();
            country.countryName = text(root, "country_name");
            country.coverageNote = text(root, "coverage_note");
            const auto rules = root["rules"];
            if (country.countryCode.size() != 2 || country.countryName.isEmpty() || !rules || !rules.IsSequence())
                throw std::runtime_error("country_code, country_name, and rules sequence are required");
            for (const auto &node : rules) {
                RegionalRestrictionRule rule;
                rule.id = text(node, "id");
                rule.label = text(node, "label");
                rule.note = text(node, "note");
                rule.sourceUrl = text(node, "source_url");
                const auto ranges = node["ranges_mhz"];
                if (rule.id.isEmpty() || rule.label.isEmpty() || !ranges || !ranges.IsSequence())
                    throw std::runtime_error("each rule requires id, label, and ranges_mhz sequence");
                for (const auto &range : ranges) {
                    if (!range.IsSequence() || range.size() != 2) throw std::runtime_error("each ranges_mhz entry must contain [min, max]");
                    const double low = range[0].as<double>(), high = range[1].as<double>();
                    if (low <= 0.0 || high <= low) throw std::runtime_error("restriction ranges must be positive and ascending");
                    rule.ranges.push_back({low, high});
                }
                country.rules.push_back(rule);
            }
            result.countries.push_back(country);
        } catch (const std::exception &error) {
            result.errors.push_back(QStringLiteral("%1: %2").arg(file.fileName(), error.what()));
        }
    }
    return result;
}
