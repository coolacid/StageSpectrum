#include "ShowProject.h"

#include <sqlite3.h>

namespace {
bool exec(sqlite3 *db, const char *sql, QString *error) {
    char *message = nullptr;
    if (sqlite3_exec(db, sql, nullptr, nullptr, &message) == SQLITE_OK) return true;
    if (error) *error = QString::fromUtf8(message ? message : sqlite3_errmsg(db));
    sqlite3_free(message);
    return false;
}
}

bool ShowProject::saveAs(const QString &path, const QString &name, const QVector<Assignment> &items, bool restrictedOverride, QString *error) {
    sqlite3 *db = nullptr;
    const QByteArray filename = path.toUtf8();
    if (sqlite3_open(filename.constData(), &db) != SQLITE_OK) {
        if (error) *error = db ? QString::fromUtf8(sqlite3_errmsg(db)) : "Could not open project file";
        sqlite3_close(db);
        return false;
    }
    bool ok = exec(db, "PRAGMA foreign_keys=ON; PRAGMA user_version=1; BEGIN IMMEDIATE;"
        "CREATE TABLE IF NOT EXISTS project_meta (key TEXT PRIMARY KEY, value TEXT NOT NULL);"
        "CREATE TABLE IF NOT EXISTS assignments (id INTEGER PRIMARY KEY, label TEXT NOT NULL, rf_item_id TEXT NOT NULL, manufacturer TEXT NOT NULL, model TEXT NOT NULL, frequency_band_code TEXT NOT NULL, channel_set_type TEXT NOT NULL, channel_set_code TEXT NOT NULL, channel_code TEXT NOT NULL, paired_path_code TEXT NOT NULL, frequency_mhz REAL NOT NULL, occupied_bandwidth_khz REAL NOT NULL, setup_confirmed INTEGER NOT NULL DEFAULT 0, restricted_for_country INTEGER NOT NULL DEFAULT 0);"
        "DELETE FROM assignments; DELETE FROM project_meta;", error);
    sqlite3_stmt *meta = nullptr;
    if (ok && sqlite3_prepare_v2(db, "INSERT INTO project_meta(key,value) VALUES('name',?1)", -1, &meta, nullptr) == SQLITE_OK) {
        const QByteArray n = name.toUtf8(); sqlite3_bind_text(meta, 1, n.constData(), -1, SQLITE_TRANSIENT);
        ok = sqlite3_step(meta) == SQLITE_DONE;
    } else if (ok) ok = false;
    sqlite3_finalize(meta);
    sqlite3_stmt *overrideStatement = nullptr;
    if (ok && sqlite3_prepare_v2(db, "INSERT INTO project_meta(key,value) VALUES('restricted_override',?1)", -1, &overrideStatement, nullptr) == SQLITE_OK) {
        const char *value = restrictedOverride ? "1" : "0";
        sqlite3_bind_text(overrideStatement, 1, value, -1, SQLITE_STATIC);
        ok = sqlite3_step(overrideStatement) == SQLITE_DONE;
    } else if (ok) ok = false;
    sqlite3_finalize(overrideStatement);
    sqlite3_stmt *statement = nullptr;
    if (ok && sqlite3_prepare_v2(db, "INSERT INTO assignments(label,rf_item_id,manufacturer,model,frequency_band_code,channel_set_type,channel_set_code,channel_code,paired_path_code,frequency_mhz,occupied_bandwidth_khz,setup_confirmed,restricted_for_country) VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?)", -1, &statement, nullptr) == SQLITE_OK) {
        for (const auto &a : items) {
            const QStringList values{a.label, a.rfItemId, a.manufacturer, a.model, a.frequencyBandCode, a.channelSetType, a.channelSetCode, a.channel, a.pairedPath};
            for (int i = 0; i < values.size(); ++i) { const QByteArray v = values[i].toUtf8(); sqlite3_bind_text(statement, i + 1, v.constData(), -1, SQLITE_TRANSIENT); }
            sqlite3_bind_double(statement, 10, a.frequencyMHz); sqlite3_bind_double(statement, 11, a.occupiedBandwidthKHz); sqlite3_bind_int(statement, 12, a.setupConfirmed); sqlite3_bind_int(statement, 13, a.restrictedForSelectedCountry);
            if (sqlite3_step(statement) != SQLITE_DONE) { ok = false; break; }
            sqlite3_reset(statement); sqlite3_clear_bindings(statement);
        }
    } else if (ok) ok = false;
    if (!ok && error && error->isEmpty()) *error = QString::fromUtf8(sqlite3_errmsg(db));
    sqlite3_finalize(statement);
    ok = ok && exec(db, "COMMIT", error);
    if (!ok) sqlite3_exec(db, "ROLLBACK", nullptr, nullptr, nullptr);
    sqlite3_close(db);
    return ok;
}

bool ShowProject::load(const QString &path, QString *name, QVector<Assignment> *items, bool *restrictedOverride, QString *error) {
    sqlite3 *db = nullptr;
    const QByteArray filename = path.toUtf8();
    if (sqlite3_open_v2(filename.constData(), &db, SQLITE_OPEN_READONLY, nullptr) != SQLITE_OK) {
        if (error) *error = db ? QString::fromUtf8(sqlite3_errmsg(db)) : "Could not open project file";
        sqlite3_close(db); return false;
    }
    sqlite3_stmt *versionStatement = nullptr;
    bool supported = sqlite3_prepare_v2(db, "PRAGMA user_version", -1, &versionStatement, nullptr) == SQLITE_OK
        && sqlite3_step(versionStatement) == SQLITE_ROW && sqlite3_column_int(versionStatement, 0) == 1;
    sqlite3_finalize(versionStatement);
    if (!supported) {
        if (error) *error = "Unsupported show-file schema version.";
        sqlite3_close(db);
        return false;
    }
    sqlite3_stmt *statement = nullptr;
    bool ok = sqlite3_prepare_v2(db, "SELECT value FROM project_meta WHERE key='name'", -1, &statement, nullptr) == SQLITE_OK;
    if (ok && sqlite3_step(statement) == SQLITE_ROW) *name = QString::fromUtf8(reinterpret_cast<const char *>(sqlite3_column_text(statement, 0)));
    else ok = false;
    sqlite3_finalize(statement); statement = nullptr;
    if (ok && restrictedOverride) {
        if (sqlite3_prepare_v2(db, "SELECT value FROM project_meta WHERE key='restricted_override'", -1, &statement, nullptr) == SQLITE_OK && sqlite3_step(statement) == SQLITE_ROW)
            *restrictedOverride = QString::fromUtf8(reinterpret_cast<const char *>(sqlite3_column_text(statement, 0))) == "1";
        else *restrictedOverride = false;
        sqlite3_finalize(statement); statement = nullptr;
    }
    if (ok) ok = sqlite3_prepare_v2(db, "SELECT label,rf_item_id,manufacturer,model,frequency_band_code,channel_set_type,channel_set_code,channel_code,paired_path_code,frequency_mhz,occupied_bandwidth_khz,setup_confirmed,restricted_for_country FROM assignments ORDER BY id", -1, &statement, nullptr) == SQLITE_OK;
    if (ok) {
        items->clear();
        while (sqlite3_step(statement) == SQLITE_ROW) {
            Assignment a;
            auto col = [statement](int i) { return QString::fromUtf8(reinterpret_cast<const char *>(sqlite3_column_text(statement, i))); };
            a.label=col(0); a.rfItemId=col(1); a.manufacturer=col(2); a.model=col(3); a.frequencyBandCode=col(4); a.channelSetType=col(5); a.channelSetCode=col(6); a.channel=col(7); a.pairedPath=col(8);
            a.frequencyMHz=sqlite3_column_double(statement,9); a.occupiedBandwidthKHz=sqlite3_column_double(statement,10); a.setupConfirmed=sqlite3_column_int(statement,11)!=0; a.restrictedForSelectedCountry=sqlite3_column_int(statement,12)!=0;
            items->push_back(a);
        }
    }
    if (!ok && error) *error = QString::fromUtf8(sqlite3_errmsg(db));
    sqlite3_finalize(statement); sqlite3_close(db); return ok;
}
