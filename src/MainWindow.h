#pragma once

#include "RfCatalog.h"
#include "RfItem.h"
#include "BandPlanWidget.h"
#include <QMainWindow>
#include <QPointer>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QTableWidget;
class SdrMonitorWindow;
class RfSweepWorker;
class QPoint;
class QAction;
class QCloseEvent;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    struct ActiveBandPlan {
        double minMHz = 0.0;
        double maxMHz = 0.0;
        QString key;
    };
    void createMenus();
    void addRfItem(const QString &purpose = QStringLiteral("mic"));
    void refreshQuickManufacturers();
    void refreshQuickModels();
    void refreshQuickBands();
    void refreshQuickChannelSets();
    void refreshQuickChannels();
    void addQuickAssignment();
    bool frequencyAlreadyAssigned(double frequencyMHz, int exceptRow = -1) const;
    void editAssignment(int row);
    void removeSelectedAssignments();
    void selectAssignmentRow(int row);
    void refreshAssignments();
    void refreshBandSelector();
    void updateBandPlan();
    void selectAssignmentOnPlan(int row);
    void saveProject();
    bool saveProjectAs();
    void openProject();
    void newProject();
    void showSettings();
    void showChannelSetupHelp();
    bool assignmentIsRestricted(const Assignment &assignment) const;
    bool bandHasRestriction(const RfBand &band) const;
    QVector<QPair<double, double>> restrictedFrequencyRanges() const;
    const RegionalRestrictionData *selectedRegion() const;
    void startRfSweep();
    void clearRfSweepResults();
    bool confirmDiscardChanges();
    void setDirty(bool dirty = true);
    void updateWindowTitle();
    void updateConflicts();
    void clearIssueFilter();
    void applyIssueFilter();
    void resolveCurrentDefinitions();
    void openSdrMonitor(int assignmentIndex = -1);
    void showAssignmentContextMenu(const QPoint &position);

    CatalogLoadResult m_catalog;
    RegionalLoadResult m_regions;
    QVector<Assignment> m_assignments;
    QString m_countryCode = QStringLiteral("CA");
    QComboBox *m_bandSelector = nullptr;
    QComboBox *m_quickType = nullptr;
    QComboBox *m_quickManufacturer = nullptr;
    QComboBox *m_quickModel = nullptr;
    QComboBox *m_quickBand = nullptr;
    QComboBox *m_quickSet = nullptr;
    QComboBox *m_quickChannel = nullptr;
    QLabel *m_quickFrequencyLabel = nullptr;
    QLineEdit *m_quickFrequency = nullptr;
    QLineEdit *m_quickAssignmentLabel = nullptr;
    BandPlanWidget *m_bandPlan = nullptr;
    QTableWidget *m_table = nullptr;
    QListWidget *m_issues = nullptr;
    QPushButton *m_clearIssueFilter = nullptr;
    QLabel *m_status = nullptr;
    QStringList m_definitionWarnings;
    QVector<int> m_definitionWarningRows;
    QVector<int> m_issueFilterRows;
    QPointer<SdrMonitorWindow> m_sdrWindow;
    QString m_sweepDeviceArgs;
    QString m_projectPath;
    QString m_projectName;
    bool m_dirty = false;
    bool m_sweepInProgress = false;
    bool m_allowRestrictedFrequencies = false;
    bool m_sweepOffsetConfirmation = false;
    QVector<ActiveBandPlan> m_activeBandPlans;
    QVector<BandPlanWidget::NoiseRegion> m_noiseRegions;
    int m_sweepDwellMs = 2000;
};
