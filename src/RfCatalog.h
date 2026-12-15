#pragma once

#include "RfItem.h"
#include <QStringList>
#include <QVector>

struct CatalogLoadResult {
    QVector<RfItem> items;
    QStringList errors;
};

struct RegionalLoadResult {
    QVector<RegionalRestrictionData> countries;
    QStringList errors;
};

class RfCatalog {
public:
    static CatalogLoadResult loadDirectory(const QString &path);
    static RegionalLoadResult loadRegionalDirectory(const QString &path);
};
