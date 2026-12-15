#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

struct RfChannel {
    QString code;
    double frequencyMHz = 0.0;
    QString pairedPath;
};

struct RfFrequencyRange {
    double minMHz = 0.0;
    double maxMHz = 0.0;
};

struct RfChannelSet {
    QString type;
    QString code;
    QString label;
    QString profile;
    QString compatibilityId;
    QVector<RfChannel> channels;
};

struct RfBand {
    QString code;
    QVector<RfFrequencyRange> ranges;
    bool continuouslyTunable = false;
    double frequencyStepKHz = 0.0;
    QVector<RfChannel> channels;
    QVector<RfChannelSet> channelSets;
};

struct RegionalRestrictionRule {
    QString id;
    QString label;
    QString note;
    QString sourceUrl;
    QVector<RfFrequencyRange> ranges;
};

struct RegionalRestrictionData {
    QString countryCode;
    QString countryName;
    QString coverageNote;
    QVector<RegionalRestrictionRule> rules;
};

struct RfChannelProgramming {
    QStringList receiverSteps;
    QStringList transmitterSteps;
    QString synchronizationDirection;
    QStringList synchronizationSteps;
    QString sourceUrl;
};

struct RfItem {
    QString id;
    QString manufacturer;
    QString model;
    QStringList purposes;
    QString bandClass;
    double occupiedBandwidthKHz = 200.0;
    QVector<RfBand> frequencyBands;
    RfChannelProgramming channelProgramming;
};

struct Assignment {
    QString label;
    QString rfItemId;
    QString manufacturer;
    QString model;
    QString frequencyBandCode;
    QString channelSetType;
    QString channelSetCode;
    QString channel;
    QString pairedPath;
    double frequencyMHz = 0.0;
    double occupiedBandwidthKHz = 200.0;
    bool setupConfirmed = false;
    bool restrictedForSelectedCountry = false;
};
