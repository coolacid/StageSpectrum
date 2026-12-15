#pragma once

#include "RfItem.h"
#include <QString>
#include <QVector>

class ShowProject {
public:
    static bool saveAs(const QString &path, const QString &name, const QVector<Assignment> &assignments, bool restrictedOverride, QString *error);
    static bool load(const QString &path, QString *name, QVector<Assignment> *assignments, bool *restrictedOverride, QString *error);
};
