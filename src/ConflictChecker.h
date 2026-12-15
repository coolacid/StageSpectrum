#pragma once

#include "RfItem.h"
#include <QVector>

struct ConflictIssue {
    QString message;
    int firstAssignmentIndex = -1;
    int secondAssignmentIndex = -1;
};

class ConflictChecker {
public:
    static QVector<ConflictIssue> conflicts(const QVector<Assignment> &assignments);
};
