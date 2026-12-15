#include "ConflictChecker.h"

#include <QObject>
#include <algorithm>
#include <cmath>

namespace {
QString channelDescription(const Assignment &assignment) {
    QStringList parts;
    if (!assignment.frequencyBandCode.isEmpty()) parts.push_back(QObject::tr("Band %1").arg(assignment.frequencyBandCode));
    if (!assignment.channelSetCode.isEmpty()) {
        const QString setKind = assignment.channelSetType == "compatibility_group" ? QObject::tr("Group")
            : assignment.channelSetType == "frequency_bank" ? QObject::tr("Bank")
            : assignment.channelSetType == "channel_plan" ? QObject::tr("Plan") : assignment.channelSetType;
        parts.push_back(QStringLiteral("%1 %2").arg(setKind, assignment.channelSetCode));
    }
    if (!assignment.channel.isEmpty()) parts.push_back(QObject::tr("Channel %1").arg(assignment.channel));
    if (!assignment.pairedPath.isEmpty()) parts.push_back(QObject::tr("Path %1").arg(assignment.pairedPath));
    if (parts.isEmpty()) return QObject::tr("manual tune");
    return parts.join(QStringLiteral(" / "));
}
}

QVector<ConflictIssue> ConflictChecker::conflicts(const QVector<Assignment> &assignments) {
    QVector<ConflictIssue> warnings;
    for (qsizetype i = 0; i < assignments.size(); ++i) {
        for (qsizetype j = i + 1; j < assignments.size(); ++j) {
            const auto &a = assignments[i];
            const auto &b = assignments[j];
            const double deltaKHz = std::abs(a.frequencyMHz - b.frequencyMHz) * 1000.0;
            const double halfWidths = (a.occupiedBandwidthKHz + b.occupiedBandwidthKHz) / 2.0;
            if (deltaKHz < halfWidths) {
                warnings.push_back({QObject::tr("%1 (%2, %3) overlaps %4 (%5, %6)")
                    .arg(a.label, a.manufacturer + " " + a.model, channelDescription(a),
                         b.label, b.manufacturer + " " + b.model, channelDescription(b)), int(i), int(j)});
            }
        }
    }
    return warnings;
}
