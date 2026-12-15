#include "MainWindow.h"
#include "ConflictChecker.h"
#include "ShowProject.h"
#include "SdrMonitorWindow.h"
#include "RfSweepWorker.h"

#include <SoapySDR/Device.hpp>

#include <QCoreApplication>
#include <QCloseEvent>
#include <QAction>
#include <QComboBox>
#include <QCompleter>
#include <QCheckBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QEventLoop>
#include <QElapsedTimer>
#include <QDir>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QInputDialog>
#include <QProgressDialog>
#include <QSpinBox>
#include <QAbstractItemView>
#include <QColor>
#include <QDoubleValidator>
#include <QFormLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMessageBox>
#include <QMenu>
#include <QMenuBar>
#include <QSettings>
#include <QSignalBlocker>
#include <QSplitter>
#include <QPushButton>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTimer>
#include <QTextBrowser>
#include <QVariant>
#include <algorithm>
#include <cmath>
#include <limits>
#include <QVBoxLayout>
#include <QWidget>
#include <QThread>

namespace {
QString channelSetLabel(const QString &type, const QString &code) {
    if (code.isEmpty()) return {};
    if (type == "compatibility_group") return QObject::tr("Group %1").arg(code);
    if (type == "frequency_bank") return QObject::tr("Bank %1").arg(code);
    if (type == "channel_plan") return QObject::tr("Plan %1").arg(code);
    QString readableType = type;
    readableType.replace('_', ' ');
    return QStringLiteral("%1 %2").arg(readableType, code);
}

QString assignmentChannelLabel(const Assignment &assignment) {
    if (assignment.channelSetType == "manual_frequency")
        return QObject::tr("Manual tune · %1 MHz").arg(assignment.frequencyMHz, 0, 'f', 3);
    QStringList parts;
    if (!assignment.frequencyBandCode.isEmpty()) parts.push_back(QObject::tr("Band %1").arg(assignment.frequencyBandCode));
    const QString setLabel = channelSetLabel(assignment.channelSetType, assignment.channelSetCode);
    if (!setLabel.isEmpty()) parts.push_back(setLabel);
    if (!assignment.channel.isEmpty()) parts.push_back(QObject::tr("Channel %1").arg(assignment.channel));
    if (!assignment.pairedPath.isEmpty()) parts.push_back(QObject::tr("Path %1").arg(assignment.pairedPath));
    return parts.join(QStringLiteral(" · "));
}

bool purposeMatches(const QStringList &catalogPurposes, const QString &requestedType) {
    QStringList values;
    for (const QString &purpose : catalogPurposes) values << purpose.toLower();
    auto contains = [&values](const QString &candidate) { return values.contains(candidate); };
    if (requestedType == "mic") return contains("mic") || contains("microphone");
    if (requestedType == "instrument") return contains("instrument");
    if (requestedType == "monitor") return contains("monitor") || contains("iem") || contains("personal_monitor") || contains("in_ear_monitor");
    return !contains("mic") && !contains("microphone") && !contains("monitor") && !contains("iem")
        && !contains("personal_monitor") && !contains("in_ear_monitor");
}

QString bandDisplayLabel(const RfBand &band) {
    QStringList ranges;
    for (const auto &range : band.ranges)
        ranges << QStringLiteral("%1–%2").arg(range.minMHz, 0, 'f', 1).arg(range.maxMHz, 0, 'f', 1);
    if (ranges.isEmpty()) {
        double low = std::numeric_limits<double>::max();
        double high = std::numeric_limits<double>::lowest();
        auto include = [&low, &high](const RfChannel &channel) {
            low = std::min(low, channel.frequencyMHz);
            high = std::max(high, channel.frequencyMHz);
        };
        for (const auto &channel : band.channels) include(channel);
        for (const auto &set : band.channelSets) for (const auto &channel : set.channels) include(channel);
        if (high > low) ranges << QStringLiteral("%1–%2").arg(low, 0, 'f', 1).arg(high, 0, 'f', 1);
    }
    QString label = band.code;
    if (!ranges.isEmpty()) label += QObject::tr(" — %1 MHz").arg(ranges.join(QStringLiteral(", ")));
    return label;
}
}

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
    m_projectName = tr("Untitled show");
    QSettings settings(QSettings::NativeFormat, QSettings::UserScope,
                       QCoreApplication::organizationName(), QCoreApplication::applicationName());
    m_allowRestrictedFrequencies = settings.value(QStringLiteral("allowRestrictedFrequencies"), false).toBool();
    m_sweepDwellMs = settings.value(QStringLiteral("rfSweepMinimumDwellMs"), 2000).toInt();
    m_sweepOffsetConfirmation = settings.value(QStringLiteral("rfSweepOffsetConfirmation"), false).toBool();
    m_countryCode = settings.value(QStringLiteral("countryCode"), QStringLiteral("CA")).toString().toUpper();
    if (m_sweepDwellMs == 500) m_sweepDwellMs = 2000;
    resize(1000, 600);
    const QDir appDir(QCoreApplication::applicationDirPath());
    QString catalogPath = appDir.filePath("data/catalog");
    if (!QDir(catalogPath).exists()) catalogPath = appDir.filePath("../data/catalog");
    if (!QDir(catalogPath).exists()) catalogPath = appDir.filePath("../share/rf-coordination/catalog");
    m_catalog = RfCatalog::loadDirectory(QDir::cleanPath(catalogPath));
    QString regionsPath = appDir.filePath("data/regions");
    if (!QDir(regionsPath).exists()) regionsPath = appDir.filePath("../data/regions");
    if (!QDir(regionsPath).exists()) regionsPath = appDir.filePath("../share/rf-coordination/regions");
    m_regions = RfCatalog::loadRegionalDirectory(QDir::cleanPath(regionsPath));
    if (!selectedRegion()) m_countryCode = m_regions.countries.isEmpty() ? QStringLiteral("CA") : m_regions.countries.first().countryCode;

    createMenus();
    auto *root = new QWidget(this);
    auto *layout = new QVBoxLayout(root);
    auto *quickGroup = new QGroupBox(tr("Quick add RF assignment"), root);
    auto *quickLayout = new QVBoxLayout(quickGroup);
    auto *quickRowOne = new QHBoxLayout;
    m_quickType = new QComboBox(quickGroup);
    m_quickType->addItem(tr("Mic"), QStringLiteral("mic"));
    m_quickType->addItem(tr("Instrument"), QStringLiteral("instrument"));
    m_quickType->addItem(tr("Monitor"), QStringLiteral("monitor"));
    m_quickType->addItem(tr("Other"), QStringLiteral("other"));
    m_quickManufacturer = new QComboBox(quickGroup);
    m_quickModel = new QComboBox(quickGroup);
    m_quickBand = new QComboBox(quickGroup);
    quickRowOne->addWidget(new QLabel(tr("Type"), quickGroup)); quickRowOne->addWidget(m_quickType);
    quickRowOne->addWidget(new QLabel(tr("Manufacturer"), quickGroup)); quickRowOne->addWidget(m_quickManufacturer);
    quickRowOne->addWidget(new QLabel(tr("Model"), quickGroup)); quickRowOne->addWidget(m_quickModel, 1);
    quickRowOne->addWidget(new QLabel(tr("Band"), quickGroup)); quickRowOne->addWidget(m_quickBand);
    quickLayout->addLayout(quickRowOne);
    auto *quickRowTwo = new QHBoxLayout;
    m_quickSet = new QComboBox(quickGroup);
    m_quickChannel = new QComboBox(quickGroup);
    m_quickFrequencyLabel = new QLabel(tr("Frequency (MHz)"), quickGroup);
    m_quickFrequency = new QLineEdit(quickGroup);
    m_quickFrequency->setValidator(new QDoubleValidator(1.0, 6000.0, 6, m_quickFrequency));
    m_quickFrequencyLabel->hide(); m_quickFrequency->hide();
    m_quickAssignmentLabel = new QLineEdit(tr("RF %1").arg(m_assignments.size() + 1), quickGroup);
    auto *quickAdd = new QPushButton(tr("Add"), quickGroup);
    quickRowTwo->addWidget(new QLabel(tr("Group / bank"), quickGroup)); quickRowTwo->addWidget(m_quickSet);
    quickRowTwo->addWidget(new QLabel(tr("Channel"), quickGroup)); quickRowTwo->addWidget(m_quickChannel, 1);
    quickRowTwo->addWidget(m_quickFrequencyLabel); quickRowTwo->addWidget(m_quickFrequency);
    quickRowTwo->addWidget(new QLabel(tr("User / label"), quickGroup)); quickRowTwo->addWidget(m_quickAssignmentLabel, 1);
    quickRowTwo->addWidget(quickAdd);
    quickLayout->addLayout(quickRowTwo);
    layout->addWidget(quickGroup);

    auto *bandRow = new QHBoxLayout;
    bandRow->addWidget(new QLabel(tr("Band plan"), root));
    m_bandSelector = new QComboBox(root);
    bandRow->addWidget(m_bandSelector, 1);
    auto *bandPlanLegend = new QLabel(
        tr("<span style='color:#4687cd'>■</span> Device &nbsp; <span style='color:#e1a000'>■</span> Interference &nbsp; <span style='color:#dc232d'>■</span> Restricted"),
        root);
    bandPlanLegend->setTextFormat(Qt::RichText);
    bandPlanLegend->setToolTip(tr("Blue marks devices, yellow marks detected interference, and red marks frequencies restricted in the selected country."));
    bandRow->addWidget(bandPlanLegend);
    layout->addLayout(bandRow);

    auto *splitter = new QSplitter(Qt::Vertical, root);
    m_bandPlan = new BandPlanWidget(splitter);
    auto *assignmentPane = new QWidget(splitter);
    auto *assignmentLayout = new QVBoxLayout(assignmentPane);
    auto *assignmentToolbar = new QHBoxLayout;
    assignmentToolbar->addWidget(new QLabel(tr("RF assignments"), assignmentPane));
    auto *assignmentLegend = new QLabel(
        tr("<span style='color:#e1a000'>■</span> Interference &nbsp; <span style='color:#dc232d'>■</span> Restricted"),
        assignmentPane);
    assignmentLegend->setTextFormat(Qt::RichText);
    assignmentLegend->setToolTip(tr("Yellow marks detected interference, and red marks frequencies restricted in the selected country."));
    assignmentToolbar->addWidget(assignmentLegend);
    assignmentToolbar->addStretch();
    auto *clearFilter = new QPushButton(tr("Clear filter"), assignmentPane);
    m_clearIssueFilter = clearFilter;
    clearFilter->setEnabled(false);
    auto *removeSelected = new QPushButton(tr("Remove selected"), assignmentPane);
    removeSelected->setEnabled(false);
    assignmentToolbar->addWidget(clearFilter);
    assignmentToolbar->addWidget(removeSelected);
    assignmentLayout->addLayout(assignmentToolbar);
    auto *assignmentSplit = new QSplitter(Qt::Horizontal, assignmentPane);
    m_table = new QTableWidget(assignmentSplit);
    m_table->setColumnCount(4);
    m_table->setHorizontalHeaderLabels({tr("Label"), tr("Device"), tr("Assigned channel"), tr("Setup confirmed")});
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setContextMenuPolicy(Qt::CustomContextMenu);
    auto *issuePane = new QWidget(assignmentSplit);
    auto *issueLayout = new QVBoxLayout(issuePane);
    issueLayout->setContentsMargins(4, 0, 0, 0);
    issueLayout->addWidget(new QLabel(tr("Issues"), issuePane));
    m_issues = new QListWidget(issuePane);
    m_issues->setSelectionMode(QAbstractItemView::SingleSelection);
    m_issues->setWordWrap(true);
    issueLayout->addWidget(m_issues, 1);
    assignmentSplit->addWidget(m_table);
    assignmentSplit->addWidget(issuePane);
    assignmentSplit->setStretchFactor(0, 3);
    assignmentSplit->setStretchFactor(1, 1);
    assignmentSplit->setSizes({720, 250});
    splitter->addWidget(m_bandPlan);
    assignmentLayout->addWidget(assignmentSplit, 1);
    splitter->addWidget(assignmentPane);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 3);
    splitter->setSizes({130, 420});
    layout->addWidget(splitter, 1);
    m_status = new QLabel(root);
    layout->addWidget(m_status);
    setCentralWidget(root);

    connect(m_table, &QTableWidget::itemChanged, this, [this](QTableWidgetItem *cell) {
        if (cell->column() == 3 && cell->row() < m_assignments.size()) {
            m_assignments[cell->row()].setupConfirmed = cell->checkState() == Qt::Checked;
            setDirty();
            updateBandPlan();
            updateConflicts();
        }
    });
    connect(m_table, &QTableWidget::cellDoubleClicked, this, [this](int row, int) { editAssignment(row); });
    connect(m_table, &QTableWidget::cellClicked, this, [this](int row, int) {
        if (m_sdrWindow && row >= 0 && row < m_assignments.size() && m_sdrWindow->currentMicIndex() != row) {
            m_sdrWindow->setAssignments(m_assignments);
            m_sdrWindow->selectAssignment(row);
        }
    });
    connect(m_table, &QTableWidget::customContextMenuRequested, this, [this](const QPoint &position) { showAssignmentContextMenu(position); });
    connect(m_table->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this, removeSelected] {
        removeSelected->setEnabled(!m_table->selectionModel()->selectedRows().isEmpty());
    });
    connect(clearFilter, &QPushButton::clicked, this, [this, clearFilter] {
        clearIssueFilter();
        m_issues->clearSelection();
        clearFilter->setEnabled(false);
    });
    connect(m_issues, &QListWidget::itemClicked, this, [this, clearFilter](QListWidgetItem *item) {
        m_issueFilterRows.clear();
        const QVariantList rows = item->data(Qt::UserRole).toList();
        for (const auto &row : rows) {
            const int index = row.toInt();
            if (index >= 0 && index < m_assignments.size() && !m_issueFilterRows.contains(index))
                m_issueFilterRows.push_back(index);
        }
        applyIssueFilter();
        clearFilter->setEnabled(!m_issueFilterRows.isEmpty());
        if (!m_issueFilterRows.isEmpty()) selectAssignmentRow(m_issueFilterRows.first());
    });
    connect(removeSelected, &QPushButton::clicked, this, [this] { removeSelectedAssignments(); });
    connect(m_table, &QTableWidget::currentCellChanged, this, [this](int currentRow, int, int, int) {
        selectAssignmentOnPlan(currentRow);
        if (m_sdrWindow && currentRow >= 0 && currentRow < m_assignments.size()) {
            m_sdrWindow->setAssignments(m_assignments);
            m_sdrWindow->selectAssignment(currentRow);
        }
    });
    connect(m_bandSelector, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] { updateBandPlan(); });
    connect(m_quickType, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] { refreshQuickManufacturers(); });
    connect(m_quickManufacturer, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] { refreshQuickModels(); });
    connect(m_quickModel, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] { refreshQuickBands(); });
    connect(m_quickBand, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] { refreshQuickChannelSets(); });
    connect(m_quickSet, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] { refreshQuickChannels(); });
    connect(quickAdd, &QPushButton::clicked, this, [this] { addQuickAssignment(); });
    connect(m_bandPlan, &BandPlanWidget::assignmentClicked, this, [this](int row) {
        if (row >= 0 && row < m_table->rowCount()) {
            const bool rowAlreadyCurrent = m_table->currentRow() == row;
            m_table->setCurrentCell(row, 0);
            if (m_table->item(row, 0)) m_table->scrollToItem(m_table->item(row, 0));
            if (rowAlreadyCurrent && m_sdrWindow) {
                m_sdrWindow->setAssignments(m_assignments);
                m_sdrWindow->selectAssignment(row);
            }
        }
    });
    refreshBandSelector();
    refreshQuickManufacturers();
    refreshAssignments();
    updateWindowTitle();
    QStringList dataWarnings = m_catalog.errors;
    dataWarnings.append(m_regions.errors);
    if (!dataWarnings.isEmpty())
        QMessageBox::warning(this, tr("RF data warnings"), dataWarnings.join('\n'));
    if (m_catalog.items.isEmpty()) m_status->setText(tr("No RF item definitions loaded. Add YAML files to the catalog folder."));
}

void MainWindow::createMenus() {
    auto *file = menuBar()->addMenu(tr("&File"));
    file->addAction(tr("&New"), QKeySequence::New, this, &MainWindow::newProject);
    file->addAction(tr("&Open…"), QKeySequence::Open, this, &MainWindow::openProject);
    file->addAction(tr("&Save"), QKeySequence::Save, this, &MainWindow::saveProject);
    file->addAction(tr("Save &As…"), QKeySequence::SaveAs, this, [this] { saveProjectAs(); });
    file->addSeparator();
    file->addAction(tr("&Settings…"), this, &MainWindow::showSettings);
    file->addSeparator();
    file->addAction(tr("E&xit"), QKeySequence::Quit, this, [this] { close(); });

    auto *add = menuBar()->addMenu(tr("Add RF &Item"));
    add->addAction(tr("Add &Mic…"), this, [this] { addRfItem(QStringLiteral("mic")); });
    add->addAction(tr("Add &Monitor…"), this, [this] { addRfItem(QStringLiteral("monitor")); });
    add->addAction(tr("Add &Other…"), this, [this] { addRfItem(QStringLiteral("other")); });

    auto *sdr = menuBar()->addMenu(tr("&SDR"));
    sdr->addAction(tr("Open SDR monitor"), this, [this] { openSdrMonitor(); });
    sdr->addAction(tr("Sweep active RF bands…"), this, &MainWindow::startRfSweep);
    sdr->addAction(tr("Clear sweep results"), this, &MainWindow::clearRfSweepResults);

    auto *help = menuBar()->addMenu(tr("&Help"));
    help->addAction(tr("Channel setup help…"), this, &MainWindow::showChannelSetupHelp);
}

void MainWindow::showChannelSetupHelp() {
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Channel setup help"));
    dialog.resize(620, 470);
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    auto *manufacturer = new QComboBox(&dialog);
    auto *model = new QComboBox(&dialog);
    QStringList manufacturers;
    for (const auto &item : m_catalog.items)
        if (!manufacturers.contains(item.manufacturer)) manufacturers.push_back(item.manufacturer);
    manufacturers.sort(Qt::CaseInsensitive);
    manufacturer->addItems(manufacturers);
    form->addRow(tr("Manufacturer"), manufacturer);
    form->addRow(tr("Model"), model);
    layout->addLayout(form);
    auto *instructions = new QTextBrowser(&dialog);
    instructions->setOpenLinks(false);
    layout->addWidget(instructions, 1);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    auto showInstructions = [this, manufacturer, model, instructions] {
        const auto item = std::find_if(m_catalog.items.cbegin(), m_catalog.items.cend(), [manufacturer, model](const RfItem &entry) {
            return entry.id == model->currentData().toString() && entry.manufacturer == manufacturer->currentText();
        });
        if (item == m_catalog.items.cend()) {
            instructions->setPlainText(tr("No catalog models are available."));
            return;
        }
        QStringList lines;
        lines << tr("%1 — %2").arg(item->manufacturer, item->model) << QString();
        const auto &programming = item->channelProgramming;
        auto appendSteps = [&lines](const QString &heading, const QStringList &steps) {
            if (steps.isEmpty()) return;
            lines << heading;
            for (int i = 0; i < steps.size(); ++i) lines << QStringLiteral("%1. %2").arg(i + 1).arg(steps[i]);
            lines << QString();
        };
        appendSteps(tr("Receiver channel setup"), programming.receiverSteps);
        appendSteps(tr("Transmitter channel setup"), programming.transmitterSteps);
        if (!programming.synchronizationSteps.isEmpty()) {
            QString direction;
            if (programming.synchronizationDirection == "receiver_to_transmitter") direction = tr("Receiver → transmitter");
            else if (programming.synchronizationDirection == "transmitter_to_receiver") direction = tr("Transmitter → receiver");
            else if (programming.synchronizationDirection == "either") direction = tr("Either direction");
            else if (programming.synchronizationDirection == "automatic") direction = tr("Automatic");
            lines << tr("Synchronization (%1)").arg(direction);
            for (int i = 0; i < programming.synchronizationSteps.size(); ++i)
                lines << QStringLiteral("%1. %2").arg(i + 1).arg(programming.synchronizationSteps[i]);
            lines << QString();
        }
        if (programming.receiverSteps.isEmpty() && programming.transmitterSteps.isEmpty() && programming.synchronizationSteps.isEmpty()) {
            lines << tr("We don't yet have verified channel setup instructions for this model.") << QString()
                  << tr("Please help us fill in this catalog entry with the receiver and transmitter channel steps, how they synchronize, and a manufacturer manual or other reliable source.");
        } else if (programming.receiverSteps.isEmpty() || programming.transmitterSteps.isEmpty() || programming.synchronizationSteps.isEmpty()) {
            lines << tr("Some setup details are still missing.") << QString()
                  << tr("Please help complete this entry with any missing receiver, transmitter, or synchronization steps and a reliable source.");
        }
        if (!programming.sourceUrl.isEmpty()) lines << QString() << tr("Source: %1").arg(programming.sourceUrl);
        instructions->setPlainText(lines.join('\n'));
    };
    auto refreshModels = [this, manufacturer, model, showInstructions] {
        const QString previous = model->currentData().toString();
        model->clear();
        for (const auto &item : m_catalog.items)
            if (item.manufacturer == manufacturer->currentText()) model->addItem(item.model, item.id);
        int index = model->findData(previous);
        if (index < 0 && model->count() > 0) index = 0;
        model->setCurrentIndex(index);
        showInstructions();
    };
    connect(manufacturer, qOverload<int>(&QComboBox::currentIndexChanged), &dialog, [refreshModels] { refreshModels(); });
    connect(model, qOverload<int>(&QComboBox::currentIndexChanged), &dialog, [showInstructions] { showInstructions(); });
    refreshModels();
    dialog.exec();
}

void MainWindow::refreshQuickManufacturers() {
    QSignalBlocker blocker(m_quickManufacturer);
    m_quickManufacturer->clear();
    QStringList names;
    for (const auto &item : m_catalog.items)
        if (purposeMatches(item.purposes, m_quickType->currentData().toString()) && !names.contains(item.manufacturer)) names << item.manufacturer;
    names.sort(Qt::CaseInsensitive);
    for (const auto &name : names) m_quickManufacturer->addItem(name);
    m_quickManufacturer->setCurrentIndex(m_quickManufacturer->count() ? 0 : -1);
    refreshQuickModels();
}

void MainWindow::refreshQuickModels() {
    QSignalBlocker blocker(m_quickModel);
    m_quickModel->clear();
    for (const auto &item : m_catalog.items)
        if (purposeMatches(item.purposes, m_quickType->currentData().toString()) && item.manufacturer == m_quickManufacturer->currentText())
            m_quickModel->addItem(item.model, item.id);
    m_quickModel->setCurrentIndex(m_quickModel->count() ? 0 : -1);
    refreshQuickBands();
}

void MainWindow::refreshQuickBands() {
    QSignalBlocker blocker(m_quickBand);
    m_quickBand->clear();
    const QString id = m_quickModel->currentData().toString();
    for (const auto &item : m_catalog.items) if (item.id == id) for (const auto &band : item.frequencyBands) {
        const bool restricted = bandHasRestriction(band);
        m_quickBand->addItem(bandDisplayLabel(band) + (restricted ? tr(" — restricted in %1").arg(selectedRegion() ? selectedRegion()->countryName : QString()) : QString()), band.code);
        m_quickBand->setItemData(m_quickBand->count() - 1, restricted, Qt::UserRole + 1);
    }
    m_quickBand->setCurrentIndex(m_quickBand->count() ? 0 : -1);
    refreshQuickChannelSets();
}

void MainWindow::refreshQuickChannelSets() {
    QSignalBlocker blocker(m_quickSet);
    m_quickSet->clear();
    const QString id = m_quickModel->currentData().toString();
    for (const auto &item : m_catalog.items) if (item.id == id) for (const auto &band : item.frequencyBands) if (band.code == m_quickBand->currentData().toString()) {
        if (!band.channels.isEmpty()) m_quickSet->addItem(tr("Direct channels"), QString());
        for (const auto &set : band.channelSets) {
            QString text = set.label;
            if (!set.profile.isEmpty()) text += " — " + set.profile;
            m_quickSet->addItem(text, set.code);
            m_quickSet->setItemData(m_quickSet->count() - 1, set.type, Qt::UserRole + 1);
        }
        if (band.continuouslyTunable) {
            m_quickSet->addItem(tr("Manual frequency"), QStringLiteral("__manual_frequency__"));
            m_quickSet->setItemData(m_quickSet->count() - 1, QStringLiteral("manual_frequency"), Qt::UserRole + 1);
        }
        break;
    }
    m_quickSet->setCurrentIndex(m_quickSet->count() ? 0 : -1);
    refreshQuickChannels();
}

bool MainWindow::frequencyAlreadyAssigned(double frequencyMHz, int exceptRow) const {
    for (int i = 0; i < m_assignments.size(); ++i)
        if (i != exceptRow && std::abs(m_assignments[i].frequencyMHz - frequencyMHz) < 0.001) return true;
    return false;
}

void MainWindow::refreshQuickChannels() {
    QSignalBlocker blocker(m_quickChannel);
    m_quickChannel->clear();
    const bool manual = m_quickSet->currentData().toString() == QStringLiteral("__manual_frequency__");
    m_quickChannel->setVisible(!manual);
    m_quickFrequencyLabel->setVisible(manual);
    m_quickFrequency->setVisible(manual);
    if (manual) { m_quickFrequency->clear(); return; }
    const QString id = m_quickModel->currentData().toString();
    for (const auto &item : m_catalog.items) if (item.id == id) for (const auto &band : item.frequencyBands) if (band.code == m_quickBand->currentData().toString()) {
        const QVector<RfChannel> *channels = &band.channels;
        const QString setCode = m_quickSet->currentData().toString();
        if (!setCode.isEmpty()) {
            const auto set = std::find_if(band.channelSets.cbegin(), band.channelSets.cend(), [&setCode](const RfChannelSet &s) { return s.code == setCode; });
            channels = set == band.channelSets.cend() ? nullptr : &set->channels;
        }
        if (channels) for (const auto &channel : *channels) {
            if (frequencyAlreadyAssigned(channel.frequencyMHz)) continue;
            QString text = tr("Channel %1").arg(channel.code);
            if (!channel.pairedPath.isEmpty()) text += tr(" / %1").arg(channel.pairedPath);
            m_quickChannel->addItem(text, channel.frequencyMHz);
            const int index = m_quickChannel->count() - 1;
            m_quickChannel->setItemData(index, channel.code, Qt::UserRole + 1);
            m_quickChannel->setItemData(index, channel.pairedPath, Qt::UserRole + 2);
        }
        break;
    }
}

void MainWindow::addQuickAssignment() {
    const QString itemId = m_quickModel->currentData().toString();
    const bool manual = m_quickSet->currentData().toString() == QStringLiteral("__manual_frequency__");
    if (itemId.isEmpty() || m_quickBand->currentIndex() < 0 || (!manual && m_quickChannel->currentIndex() < 0)) {
        QMessageBox::information(this, tr("No channels available"), tr("Choose a different band or device, or edit the assignment using the right-click menu."));
        return;
    }
    if (m_quickAssignmentLabel->text().trimmed().isEmpty()) {
        QMessageBox::warning(this, tr("Label required"), tr("Enter a user or assignment label."));
        return;
    }
    const RfItem *item = nullptr;
    const RfBand *band = nullptr;
    for (const auto &candidate : m_catalog.items) if (candidate.id == itemId) {
        item = &candidate;
        for (const auto &candidateBand : candidate.frequencyBands) if (candidateBand.code == m_quickBand->currentData().toString()) band = &candidateBand;
        break;
    }
    if (!item || !band) return;
    Assignment a;
    a.label = m_quickAssignmentLabel->text().trimmed();
    a.rfItemId = item->id; a.manufacturer = item->manufacturer; a.model = item->model;
    a.frequencyBandCode = band->code;
    a.channelSetType = m_quickSet->currentData(Qt::UserRole + 1).toString();
    a.channelSetCode = manual ? QString() : m_quickSet->currentData().toString();
    a.occupiedBandwidthKHz = item->occupiedBandwidthKHz;
    a.restrictedForSelectedCountry = false;
    if (manual) {
        bool ok = false; a.frequencyMHz = m_quickFrequency->text().toDouble(&ok);
        bool inRange = false;
        if (ok) for (const auto &range : band->ranges) if (a.frequencyMHz >= range.minMHz && a.frequencyMHz <= range.maxMHz) {
            if (band->frequencyStepKHz > 0.0) {
                const double steps = (a.frequencyMHz - range.minMHz) * 1000.0 / band->frequencyStepKHz;
                if (std::abs(steps - std::round(steps)) > 1e-4) continue;
            }
            inRange = true;
        }
        if (!inRange) { QMessageBox::warning(this, tr("Invalid frequency"), tr("Enter a frequency within the selected band's tuning range and step.")); return; }
    } else {
        a.frequencyMHz = m_quickChannel->currentData().toDouble();
        a.channel = m_quickChannel->currentData(Qt::UserRole + 1).toString();
        a.pairedPath = m_quickChannel->currentData(Qt::UserRole + 2).toString();
    }
    a.restrictedForSelectedCountry = assignmentIsRestricted(a);
    if (frequencyAlreadyAssigned(a.frequencyMHz)) {
        QMessageBox::information(this, tr("Frequency already assigned"), tr("That frequency is already assigned. Choose another channel."));
        refreshQuickChannels(); return;
    }
    if (a.restrictedForSelectedCountry && !m_allowRestrictedFrequencies) {
        QMessageBox::warning(this, tr("Restricted frequency"), tr("This frequency is marked restricted for %1. Change the country in File > Settings or enable the restricted-frequency override.").arg(selectedRegion() ? selectedRegion()->countryName : tr("the selected country"))); return;
    }
    m_assignments.push_back(a);
    setDirty();
    refreshAssignments();
    m_quickAssignmentLabel->setText(tr("RF %1").arg(m_assignments.size() + 1));
    m_quickFrequency->clear();
}

void MainWindow::addRfItem(const QString &purpose) {
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Add RF item"));
    auto *form = new QFormLayout(&dialog);
    auto *type = new QComboBox(&dialog);
    type->addItem(tr("Mic"), QStringLiteral("mic"));
    type->addItem(tr("Instrument"), QStringLiteral("instrument"));
    type->addItem(tr("Monitor"), QStringLiteral("monitor"));
    type->addItem(tr("Other"), QStringLiteral("other"));
    type->setCurrentIndex(type->findData(purpose));
    auto *manufacturer = new QComboBox(&dialog);
    auto *model = new QComboBox(&dialog);
    auto *bandBox = new QComboBox(&dialog);
    auto *setBox = new QComboBox(&dialog);
    auto *channelBox = new QComboBox(&dialog);
    auto *frequency = new QLineEdit(&dialog);
    frequency->setValidator(new QDoubleValidator(1.0, 6000.0, 6, frequency));
    auto *label = new QLineEdit(tr("RF %1").arg(m_assignments.size() + 1), &dialog);
    form->addRow(tr("Type"), type);
    form->addRow(tr("Manufacturer"), manufacturer);
    form->addRow(tr("Model"), model);
    form->addRow(tr("Frequency band"), bandBox);
    form->addRow(tr("Group / bank"), setBox);
    form->addRow(tr("Channel"), channelBox);
    form->addRow(tr("Frequency (MHz)"), frequency);
    form->addRow(tr("Show label"), label);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Save)->setText(tr("Add"));
    form->addRow(buttons);

    auto selectedItem = [this, model]() -> const RfItem * {
        const QString id = model->currentData().toString();
        for (const auto &entry : m_catalog.items) if (entry.id == id) return &entry;
        return nullptr;
    };
    auto refreshManufacturers = [this, type, manufacturer, model, bandBox, setBox, channelBox, frequency] {
        manufacturer->clear(); model->clear(); bandBox->clear(); setBox->clear(); channelBox->clear(); frequency->clear();
        QStringList names;
        for (const auto &entry : m_catalog.items) if (purposeMatches(entry.purposes, type->currentData().toString()) && !names.contains(entry.manufacturer)) names.push_back(entry.manufacturer);
        names.sort(Qt::CaseInsensitive);
        for (const auto &name : names) manufacturer->addItem(name);
        manufacturer->setEnabled(!names.isEmpty());
    };
    auto refreshModels = [this, manufacturer, model, bandBox, setBox, channelBox, frequency, type] {
        model->clear(); bandBox->clear(); setBox->clear(); channelBox->clear(); frequency->clear();
        for (const auto &entry : m_catalog.items)
            if (purposeMatches(entry.purposes, type->currentData().toString()) && entry.manufacturer == manufacturer->currentText())
                model->addItem(entry.model, entry.id);
    };
    auto refreshBands = [this, selectedItem, bandBox, setBox, channelBox, frequency] {
        bandBox->clear(); setBox->clear(); channelBox->clear(); frequency->clear();
        if (const auto *entry = selectedItem()) for (const auto &band : entry->frequencyBands) {
            const bool restricted = bandHasRestriction(band);
            bandBox->addItem(bandDisplayLabel(band) + (restricted ? QObject::tr(" — restricted in %1").arg(selectedRegion() ? selectedRegion()->countryName : QString()) : QString()), band.code);
            bandBox->setItemData(bandBox->count()-1, restricted, Qt::UserRole+1);
        }
    };
    auto refreshSets = [selectedItem, bandBox, setBox, channelBox, frequency] {
        setBox->clear(); channelBox->clear(); frequency->clear();
        if (const auto *entry = selectedItem()) for (const auto &band : entry->frequencyBands) if (band.code == bandBox->currentData().toString()) {
            if (!band.channels.isEmpty()) setBox->addItem(QObject::tr("Direct channels"), QString());
            for (const auto &set : band.channelSets) {
                QString text = set.label;
                if (!set.profile.isEmpty()) text += " — " + set.profile;
                setBox->addItem(text, set.code);
                setBox->setItemData(setBox->count()-1, set.type, Qt::UserRole+1);
            }
            if (band.continuouslyTunable) {
                setBox->addItem(QObject::tr("Manual frequency"), QStringLiteral("__manual_frequency__"));
                setBox->setItemData(setBox->count()-1, QStringLiteral("manual_frequency"), Qt::UserRole+1);
            }
        }
    };
    auto refreshChannels = [this, selectedItem, bandBox, setBox, channelBox, frequency, form] {
        channelBox->clear(); frequency->clear();
        const bool manual = setBox->currentData().toString() == QStringLiteral("__manual_frequency__");
        channelBox->setVisible(!manual); frequency->setVisible(manual);
        if (auto *frequencyLabel = form->labelForField(frequency)) frequencyLabel->setVisible(manual);
        if (const auto *entry = selectedItem()) for (const auto &band : entry->frequencyBands) if (band.code == bandBox->currentData().toString()) {
            const QVector<RfChannel> *channels = &band.channels;
            const QString setCode = setBox->currentData().toString();
            if (!setCode.isEmpty() && !manual) {
                const auto it = std::find_if(band.channelSets.cbegin(), band.channelSets.cend(), [&setCode](const RfChannelSet &s) { return s.code == setCode; });
                channels = it == band.channelSets.cend() ? nullptr : &it->channels;
            }
            if (channels && !manual) for (const auto &channel : *channels) {
                if (frequencyAlreadyAssigned(channel.frequencyMHz)) continue;
                QString text = QObject::tr("Channel %1").arg(channel.code);
                if (!channel.pairedPath.isEmpty()) text += QObject::tr(" / %1").arg(channel.pairedPath);
                channelBox->addItem(text, channel.frequencyMHz);
                channelBox->setItemData(channelBox->count()-1, channel.code, Qt::UserRole+1);
                channelBox->setItemData(channelBox->count()-1, channel.pairedPath, Qt::UserRole+2);
            }
        }
    };
    connect(type, qOverload<int>(&QComboBox::currentIndexChanged), &dialog, [refreshManufacturers] { refreshManufacturers(); });
    connect(manufacturer, qOverload<int>(&QComboBox::currentIndexChanged), &dialog, [refreshModels] { refreshModels(); });
    connect(model, qOverload<int>(&QComboBox::currentIndexChanged), &dialog, [refreshBands] { refreshBands(); });
    connect(bandBox, qOverload<int>(&QComboBox::currentIndexChanged), &dialog, [refreshSets] { refreshSets(); });
    connect(setBox, qOverload<int>(&QComboBox::currentIndexChanged), &dialog, [refreshChannels] { refreshChannels(); });
    refreshManufacturers(); refreshModels(); refreshBands(); refreshSets(); refreshChannels();
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    if (dialog.exec() != QDialog::Accepted) return;

    const RfItem *entry = selectedItem();
    if (!entry || bandBox->currentIndex() < 0 || label->text().trimmed().isEmpty()) return;
    const bool manual = setBox->currentData().toString() == QStringLiteral("__manual_frequency__");
    if (!manual && channelBox->currentIndex() < 0) return;
    Assignment a;
    a.label = label->text().trimmed(); a.rfItemId = entry->id; a.manufacturer = entry->manufacturer; a.model = entry->model;
    a.frequencyBandCode = bandBox->currentData().toString();
    a.channelSetType = setBox->currentData(Qt::UserRole+1).toString();
    a.channelSetCode = manual ? QString() : setBox->currentData().toString();
    a.occupiedBandwidthKHz = entry->occupiedBandwidthKHz;
    a.restrictedForSelectedCountry = false;
    if (manual) {
        bool ok = false; a.frequencyMHz = frequency->text().toDouble(&ok);
        bool inRange = false;
        for (const auto &b : entry->frequencyBands) if (b.code == a.frequencyBandCode) for (const auto &range : b.ranges) {
            if (ok && a.frequencyMHz >= range.minMHz && a.frequencyMHz <= range.maxMHz) inRange = true;
        }
        if (!inRange) { QMessageBox::warning(this, tr("Invalid frequency"), tr("Enter a frequency within the selected band's tuning range.")); return; }
    } else {
        a.channel = channelBox->currentData(Qt::UserRole+1).toString(); a.pairedPath = channelBox->currentData(Qt::UserRole+2).toString();
        a.frequencyMHz = channelBox->currentData().toDouble();
    }
    a.restrictedForSelectedCountry = assignmentIsRestricted(a);
    if (frequencyAlreadyAssigned(a.frequencyMHz)) {
        QMessageBox::information(this, tr("Frequency already assigned"), tr("That frequency is already assigned. Choose another channel.")); return;
    }
    if (a.restrictedForSelectedCountry && !m_allowRestrictedFrequencies) {
        QMessageBox::warning(this, tr("Restricted frequency"), tr("This frequency is marked restricted for %1. Change the country in File > Settings or enable the restricted-frequency override.").arg(selectedRegion() ? selectedRegion()->countryName : tr("the selected country"))); return;
    }
    const auto duplicate = std::find_if(m_assignments.cbegin(), m_assignments.cend(), [&a](const Assignment &x) {
        return x.rfItemId == a.rfItemId && x.frequencyBandCode == a.frequencyBandCode && x.channelSetType == a.channelSetType
            && x.channelSetCode == a.channelSetCode && x.channel == a.channel && x.pairedPath == a.pairedPath
            && (a.channelSetType != "manual_frequency" || std::abs(x.frequencyMHz-a.frequencyMHz) < 1e-9);
    });
    if (duplicate != m_assignments.cend()) { QMessageBox::information(this, tr("Already assigned"), tr("That device channel is already in this show.")); return; }
    m_assignments.push_back(a); setDirty(); refreshAssignments();
}

void MainWindow::editAssignment(int row) {
    if (row < 0 || row >= m_assignments.size()) return;
    const Assignment original = m_assignments[row];
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Edit RF assignment"));
    auto *form = new QFormLayout;
    auto *label = new QLineEdit(original.label, &dialog);
    auto *type = new QComboBox(&dialog);
    type->addItem(tr("Mic"), QStringLiteral("mic"));
    type->addItem(tr("Instrument"), QStringLiteral("instrument"));
    type->addItem(tr("Monitor"), QStringLiteral("monitor"));
    type->addItem(tr("Other"), QStringLiteral("other"));
    QString originalPurpose = QStringLiteral("mic");
    for (const auto &item : m_catalog.items) if (item.id == original.rfItemId) {
        if (purposeMatches(item.purposes, QStringLiteral("monitor"))) originalPurpose = QStringLiteral("monitor");
        else if (purposeMatches(item.purposes, QStringLiteral("mic"))) originalPurpose = QStringLiteral("mic");
        else if (purposeMatches(item.purposes, QStringLiteral("instrument"))) originalPurpose = QStringLiteral("instrument");
        else originalPurpose = QStringLiteral("other");
    }
    type->setCurrentIndex(type->findData(originalPurpose));
    auto *manufacturer = new QComboBox(&dialog);
    auto *model = new QComboBox(&dialog);
    auto *bandBox = new QComboBox(&dialog);
    auto *setBox = new QComboBox(&dialog);
    auto *channelBox = new QComboBox(&dialog);
    auto *frequencyLabel = new QLabel(tr("Frequency (MHz)"), &dialog);
    auto *frequency = new QLineEdit(&dialog);
    frequency->setValidator(new QDoubleValidator(1.0, 6000.0, 6, frequency));
    form->addRow(tr("Type"), type);
    form->addRow(tr("Manufacturer"), manufacturer);
    form->addRow(tr("Model"), model);
    form->addRow(tr("Frequency band"), bandBox);
    form->addRow(tr("Group / bank"), setBox);
    form->addRow(tr("Channel"), channelBox);
    form->addRow(frequencyLabel, frequency);
    form->addRow(tr("Label"), label);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    auto *remove = buttons->addButton(tr("Remove assignment"), QDialogButtonBox::DestructiveRole);
    form->addRow(buttons);
    dialog.setLayout(form);
    bool removed = false;

    auto selectedItem = [&]() -> const RfItem * {
        const QString id = model->currentData().toString();
        for (const auto &entry : m_catalog.items) if (entry.id == id) return &entry;
        return nullptr;
    };
    auto refreshChannels = [&] {
        QSignalBlocker blocker(channelBox);
        channelBox->clear();
        const bool manual = setBox->currentData().toString() == QStringLiteral("__manual_frequency__");
        channelBox->setVisible(!manual); frequency->setVisible(manual); frequencyLabel->setVisible(manual);
        if (manual) { frequency->setText(QString::number(original.frequencyMHz, 'f', 3)); return; }
        const auto *entry = selectedItem();
        if (!entry) return;
        for (const auto &band : entry->frequencyBands) if (band.code == bandBox->currentData().toString()) {
            const QVector<RfChannel> *channels = &band.channels;
            const QString setCode = setBox->currentData().toString();
            if (!setCode.isEmpty()) {
                const auto set = std::find_if(band.channelSets.cbegin(), band.channelSets.cend(), [&setCode](const RfChannelSet &s) { return s.code == setCode; });
                channels = set == band.channelSets.cend() ? nullptr : &set->channels;
            }
            if (channels) for (const auto &channel : *channels) {
                if (frequencyAlreadyAssigned(channel.frequencyMHz, row)) continue;
                QString text = tr("Channel %1").arg(channel.code);
                if (!channel.pairedPath.isEmpty()) text += tr(" / %1").arg(channel.pairedPath);
                channelBox->addItem(text, channel.frequencyMHz);
                const int index = channelBox->count() - 1;
                channelBox->setItemData(index, channel.code, Qt::UserRole + 1);
                channelBox->setItemData(index, channel.pairedPath, Qt::UserRole + 2);
            }
            if (entry->id == original.rfItemId && band.code == original.frequencyBandCode
                && original.channelSetCode == setBox->currentData().toString()) {
                for (int i = 0; i < channelBox->count(); ++i)
                    if (channelBox->itemData(i, Qt::UserRole + 1).toString() == original.channel
                        && channelBox->itemData(i, Qt::UserRole + 2).toString() == original.pairedPath) { channelBox->setCurrentIndex(i); break; }
            }
            break;
        }
    };
    auto refreshSets = [&] {
        QSignalBlocker blocker(setBox);
        setBox->clear();
        const auto *entry = selectedItem();
        if (entry) for (const auto &band : entry->frequencyBands) if (band.code == bandBox->currentData().toString()) {
            if (!band.channels.isEmpty()) setBox->addItem(tr("Direct channels"), QString());
            for (const auto &set : band.channelSets) {
                QString text = set.label;
                if (!set.profile.isEmpty()) text += " — " + set.profile;
                setBox->addItem(text, set.code);
                setBox->setItemData(setBox->count() - 1, set.type, Qt::UserRole + 1);
            }
            if (band.continuouslyTunable) {
                setBox->addItem(tr("Manual frequency"), QStringLiteral("__manual_frequency__"));
                setBox->setItemData(setBox->count() - 1, QStringLiteral("manual_frequency"), Qt::UserRole + 1);
            }
            const bool sameBand = entry->id == original.rfItemId && band.code == original.frequencyBandCode;
            int choice = -1;
            if (sameBand && original.channelSetType == QStringLiteral("manual_frequency"))
                choice = setBox->findData(QStringLiteral("__manual_frequency__"));
            else if (sameBand) for (int i = 0; i < setBox->count(); ++i)
                    if (setBox->itemData(i).toString() == original.channelSetCode
                        && setBox->itemData(i, Qt::UserRole + 1).toString() == original.channelSetType) { choice = i; break; }
            setBox->setCurrentIndex(choice >= 0 ? choice : (setBox->count() ? 0 : -1));
            break;
        }
        refreshChannels();
    };
    auto refreshBands = [&] {
        QSignalBlocker blocker(bandBox);
        bandBox->clear();
        const auto *entry = selectedItem();
        if (entry) for (const auto &band : entry->frequencyBands) {
            const bool restricted = bandHasRestriction(band);
            bandBox->addItem(bandDisplayLabel(band) + (restricted ? tr(" — restricted in %1").arg(selectedRegion() ? selectedRegion()->countryName : QString()) : QString()), band.code);
            bandBox->setItemData(bandBox->count() - 1, restricted, Qt::UserRole + 1);
        }
        int choice = entry && entry->id == original.rfItemId ? bandBox->findData(original.frequencyBandCode) : -1;
        bandBox->setCurrentIndex(choice >= 0 ? choice : (bandBox->count() ? 0 : -1));
        refreshSets();
    };
    auto refreshModels = [&] {
        QSignalBlocker blocker(model);
        model->clear();
        for (const auto &entry : m_catalog.items)
            if (purposeMatches(entry.purposes, type->currentData().toString()) && entry.manufacturer == manufacturer->currentText())
                model->addItem(entry.model, entry.id);
        int choice = type->currentData().toString() == originalPurpose ? model->findData(original.rfItemId) : -1;
        model->setCurrentIndex(choice >= 0 ? choice : (model->count() ? 0 : -1));
        refreshBands();
    };
    auto refreshManufacturers = [&] {
        QSignalBlocker blocker(manufacturer);
        manufacturer->clear();
        QStringList names;
        for (const auto &entry : m_catalog.items)
            if (purposeMatches(entry.purposes, type->currentData().toString()) && !names.contains(entry.manufacturer)) names << entry.manufacturer;
        names.sort(Qt::CaseInsensitive);
        for (const auto &name : names) manufacturer->addItem(name);
        int choice = type->currentData().toString() == originalPurpose ? manufacturer->findText(original.manufacturer) : -1;
        manufacturer->setCurrentIndex(choice >= 0 ? choice : (manufacturer->count() ? 0 : -1));
        refreshModels();
    };
    connect(type, qOverload<int>(&QComboBox::currentIndexChanged), &dialog, [&] { refreshManufacturers(); });
    connect(manufacturer, qOverload<int>(&QComboBox::currentIndexChanged), &dialog, [&] { refreshModels(); });
    connect(model, qOverload<int>(&QComboBox::currentIndexChanged), &dialog, [&] { refreshBands(); });
    connect(bandBox, qOverload<int>(&QComboBox::currentIndexChanged), &dialog, [&] { refreshSets(); });
    connect(setBox, qOverload<int>(&QComboBox::currentIndexChanged), &dialog, [&] { refreshChannels(); });
    refreshManufacturers();

    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(remove, &QPushButton::clicked, &dialog, [&] {
        if (QMessageBox::question(&dialog, tr("Remove assignment"), tr("Remove %1 from this show?").arg(original.label)) == QMessageBox::Yes) {
            m_assignments.removeAt(row);
            removed = true;
            setDirty();
            refreshAssignments();
            selectAssignmentRow(std::min(row, int(m_assignments.size()) - 1));
            dialog.accept();
        }
    });
    if (dialog.exec() == QDialog::Accepted && !removed && row < m_assignments.size()) {
        const auto *entry = selectedItem();
        if (!entry || bandBox->currentIndex() < 0) return;
        if (label->text().trimmed().isEmpty()) {
            QMessageBox::warning(this, tr("Label required"), tr("Enter a label for this assignment."));
            return;
        }
        const bool manual = setBox->currentData().toString() == QStringLiteral("__manual_frequency__");
        if (!manual && channelBox->currentIndex() < 0) return;
        Assignment updated = original;
        updated.label = label->text().trimmed();
        updated.rfItemId = entry->id; updated.manufacturer = entry->manufacturer; updated.model = entry->model;
        updated.frequencyBandCode = bandBox->currentData().toString();
        updated.channelSetCode = manual ? QString() : setBox->currentData().toString();
        updated.channelSetType = setBox->currentData(Qt::UserRole + 1).toString();
        updated.occupiedBandwidthKHz = entry->occupiedBandwidthKHz;
        updated.restrictedForSelectedCountry = false;
        if (manual) {
            bool ok = false;
            updated.frequencyMHz = frequency->text().toDouble(&ok);
            bool inRange = false;
            for (const auto &band : entry->frequencyBands) if (band.code == updated.frequencyBandCode)
                for (const auto &range : band.ranges) {
                    if (!ok || updated.frequencyMHz < range.minMHz || updated.frequencyMHz > range.maxMHz) continue;
                    if (band.frequencyStepKHz > 0.0) {
                        const double steps = (updated.frequencyMHz - range.minMHz) * 1000.0 / band.frequencyStepKHz;
                        if (std::abs(steps - std::round(steps)) > 1e-4) continue;
                    }
                    inRange = true;
                }
            if (!inRange) { QMessageBox::warning(this, tr("Invalid frequency"), tr("Enter a frequency within the selected band's tuning range.")); return; }
            updated.channel.clear(); updated.pairedPath.clear();
        } else {
            updated.channel = channelBox->currentData(Qt::UserRole + 1).toString();
            updated.pairedPath = channelBox->currentData(Qt::UserRole + 2).toString();
            updated.frequencyMHz = channelBox->currentData().toDouble();
        }
        updated.restrictedForSelectedCountry = assignmentIsRestricted(updated);
        if (frequencyAlreadyAssigned(updated.frequencyMHz, row)) {
            QMessageBox::warning(this, tr("Frequency already assigned"), tr("That frequency is already assigned to another user."));
            return;
        }
        if (updated.restrictedForSelectedCountry && !m_allowRestrictedFrequencies) {
            QMessageBox::warning(this, tr("Restricted frequency"), tr("This frequency is marked restricted for %1. Change the country in File > Settings or enable the restricted-frequency override.").arg(selectedRegion() ? selectedRegion()->countryName : tr("the selected country")));
            return;
        }
        for (int i = 0; i < m_assignments.size(); ++i) if (i != row) {
            const auto &other = m_assignments[i];
            const bool sameChannel = updated.channelSetType != "manual_frequency" && other.channelSetType != "manual_frequency"
                && updated.channel == other.channel && updated.pairedPath == other.pairedPath;
            const bool sameFrequency = updated.channelSetType == "manual_frequency" && other.channelSetType == "manual_frequency"
                && std::abs(updated.frequencyMHz - other.frequencyMHz) < 1e-9;
            if (other.rfItemId == updated.rfItemId && other.frequencyBandCode == updated.frequencyBandCode
                && other.channelSetType == updated.channelSetType && other.channelSetCode == updated.channelSetCode
                && (sameChannel || sameFrequency)) {
                QMessageBox::warning(this, tr("Already assigned"), tr("That device channel is already assigned to another user."));
                return;
            }
        }
        m_assignments[row] = updated;
        setDirty();
        refreshAssignments();
    }
}

void MainWindow::removeSelectedAssignments() {
    QVector<int> rows;
    for (const auto &index : m_table->selectionModel()->selectedRows()) rows.push_back(index.row());
    std::sort(rows.begin(), rows.end());
    rows.erase(std::unique(rows.begin(), rows.end()), rows.end());
    if (rows.isEmpty()) return;
    const QString question = rows.size() == 1
        ? tr("Remove %1 from this show?").arg(m_assignments[rows.first()].label)
        : tr("Remove these %1 assignments from this show?").arg(rows.size());
    if (QMessageBox::question(this, tr("Remove assignments"), question) != QMessageBox::Yes) return;
    const int rowBelowLastRemoved = rows.last() + 1 - rows.size();
    for (auto it = rows.crbegin(); it != rows.crend(); ++it) m_assignments.removeAt(*it);
    setDirty();
    refreshAssignments();
    selectAssignmentRow(std::min(rowBelowLastRemoved, int(m_assignments.size()) - 1));
}

void MainWindow::selectAssignmentRow(int row) {
    if (row < 0 || row >= m_assignments.size()) return;
    m_table->clearSelection();
    m_table->selectRow(row);
    m_table->setCurrentCell(row, 0);
    if (m_table->item(row, 0)) m_table->scrollToItem(m_table->item(row, 0));
}

void MainWindow::refreshAssignments() {
    clearIssueFilter();
    resolveCurrentDefinitions();
    m_table->blockSignals(true);
    m_table->setRowCount(m_assignments.size());
    for (qsizetype row = 0; row < m_assignments.size(); ++row) {
        auto &a = m_assignments[row];
        a.restrictedForSelectedCountry = assignmentIsRestricted(a);
        const QStringList values{a.label, a.manufacturer + " " + a.model, assignmentChannelLabel(a)};
        for (int col = 0; col < values.size(); ++col) m_table->setItem(row, col, new QTableWidgetItem(values[col]));
        auto *confirmed = new QTableWidgetItem;
        confirmed->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
        confirmed->setCheckState(a.setupConfirmed ? Qt::Checked : Qt::Unchecked);
        m_table->setItem(row, 3, confirmed);
    }
    m_table->blockSignals(false);
    refreshQuickChannels();
    if (m_sdrWindow) {
        m_sdrWindow->setAssignments(m_assignments);
        m_sdrWindow->setRestrictedFrequencyRanges(restrictedFrequencyRanges());
    }
    refreshBandSelector();
    updateBandPlan();
    updateConflicts();
}

void MainWindow::refreshBandSelector() {
    const QString previous = m_bandSelector->currentData().toString();
    m_bandSelector->blockSignals(true);
    m_bandSelector->clear();
    QVector<QPair<double, double>> intervals;
    for (const auto &assignment : m_assignments) {
        for (const auto &item : m_catalog.items) if (item.id == assignment.rfItemId) {
            for (const auto &band : item.frequencyBands) if (band.code == assignment.frequencyBandCode) {
                bool matchedRange = false;
                for (const auto &range : band.ranges) if (assignment.frequencyMHz >= range.minMHz && assignment.frequencyMHz <= range.maxMHz) {
                    intervals.push_back({range.minMHz, range.maxMHz});
                    matchedRange = true;
                }
                if (!matchedRange && band.ranges.isEmpty()) {
                    double low = std::numeric_limits<double>::max(), high = std::numeric_limits<double>::lowest();
                    for (const auto &channel : band.channels) { low = std::min(low, channel.frequencyMHz); high = std::max(high, channel.frequencyMHz); }
                    for (const auto &set : band.channelSets) for (const auto &channel : set.channels) {
                        low = std::min(low, channel.frequencyMHz); high = std::max(high, channel.frequencyMHz);
                    }
                    if (high > low && assignment.frequencyMHz >= low && assignment.frequencyMHz <= high) intervals.push_back({low, high});
                }
            }
        }
    }
    std::sort(intervals.begin(), intervals.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    m_activeBandPlans.clear();
    for (const auto &interval : intervals) {
        if (m_activeBandPlans.isEmpty() || interval.first > m_activeBandPlans.last().maxMHz) {
            ActiveBandPlan plan;
            plan.minMHz = interval.first; plan.maxMHz = interval.second;
            plan.key = QStringLiteral("%1:%2").arg(plan.minMHz, 0, 'f', 6).arg(plan.maxMHz, 0, 'f', 6);
            m_activeBandPlans.push_back(plan);
        } else {
            auto &plan = m_activeBandPlans.last();
            plan.maxMHz = std::max(plan.maxMHz, interval.second);
            plan.key = QStringLiteral("%1:%2").arg(plan.minMHz, 0, 'f', 6).arg(plan.maxMHz, 0, 'f', 6);
        }
    }
    for (const auto &plan : m_activeBandPlans) {
        const QString label = tr("%1–%2 MHz").arg(plan.minMHz, 0, 'f', 1).arg(plan.maxMHz, 0, 'f', 1);
        m_bandSelector->addItem(label, plan.key);
    }
    int index = m_bandSelector->findData(previous);
    const int selectedRow = m_table->currentRow();
    if (index < 0 && selectedRow >= 0 && selectedRow < m_assignments.size()) {
        const double frequency = m_assignments[selectedRow].frequencyMHz;
        for (int i = 0; i < m_activeBandPlans.size(); ++i)
            if (frequency >= m_activeBandPlans[i].minMHz && frequency <= m_activeBandPlans[i].maxMHz) { index = i; break; }
    }
    if (index < 0 && m_bandSelector->count() > 0) index = 0;
    m_bandSelector->setCurrentIndex(index);
    m_bandSelector->blockSignals(false);
}

void MainWindow::updateBandPlan() {
    const int index = m_bandSelector ? m_bandSelector->currentIndex() : -1;
    if (index < 0 || index >= m_activeBandPlans.size()) {
        m_bandPlan->setUnavailable(tr("Add mic assignments to display active band plans."));
        return;
    }
    const auto &plan = m_activeBandPlans[index];
    m_bandPlan->setPlan(plan.minMHz, plan.maxMHz,
        tr("Active band plan · %1–%2 MHz").arg(plan.minMHz, 0, 'f', 1).arg(plan.maxMHz, 0, 'f', 1), m_assignments);
    m_bandPlan->setNoiseRegions(m_noiseRegions);
    m_bandPlan->setRestrictedRegions(restrictedFrequencyRanges());
    m_bandPlan->setSelectedAssignmentIndex(m_table->currentRow());
}

void MainWindow::selectAssignmentOnPlan(int row) {
    if (row < 0 || row >= m_assignments.size()) { m_bandPlan->setSelectedAssignmentIndex(-1); return; }
    const double frequency = m_assignments[row].frequencyMHz;
    for (int i = 0; i < m_activeBandPlans.size(); ++i) {
        const auto &plan = m_activeBandPlans[i];
        if (frequency >= plan.minMHz && frequency <= plan.maxMHz) {
            if (m_bandSelector->currentIndex() != i) m_bandSelector->setCurrentIndex(i);
            m_bandPlan->setSelectedAssignmentIndex(row);
            return;
        }
    }
    m_bandPlan->setSelectedAssignmentIndex(row);
}

void MainWindow::updateConflicts() {
    const auto conflicts = ConflictChecker::conflicts(m_assignments);
    {
        const QSignalBlocker blocker(m_table);
        for (int row = 0; row < m_assignments.size(); ++row) {
            const auto &a = m_assignments[row];
            if (!m_table->item(row, 0)) continue;
        QStringList statusDetails;
        QStringList matchingRestrictions;
        if (const auto *region = selectedRegion()) {
            const double halfWidthMHz = std::max(1.0, a.occupiedBandwidthKHz) / 2000.0;
            const double lowMHz = a.frequencyMHz - halfWidthMHz;
            const double highMHz = a.frequencyMHz + halfWidthMHz;
            for (const auto &rule : region->rules) for (const auto &range : rule.ranges)
                if (lowMHz <= range.maxMHz && highMHz >= range.minMHz)
                    matchingRestrictions << tr("%1 (%2–%3 MHz)").arg(rule.label).arg(range.minMHz, 0, 'f', 3).arg(range.maxMHz, 0, 'f', 3);
        }
        if (a.restrictedForSelectedCountry)
            statusDetails << tr("Restricted in %1: %2").arg(selectedRegion() ? selectedRegion()->countryName : tr("selected country"), matchingRestrictions.join(tr("; ")));
        QStringList matchingInterference;
        const double halfWidthMHz = std::max(1.0, a.occupiedBandwidthKHz) / 2000.0;
        for (const auto &region : m_noiseRegions)
            if (region.highMHz >= a.frequencyMHz - halfWidthMHz && region.lowMHz <= a.frequencyMHz + halfWidthMHz)
                matchingInterference << tr("%1–%2 MHz, peak %3 dBFS").arg(region.lowMHz, 0, 'f', 3).arg(region.highMHz, 0, 'f', 3).arg(region.peakDb, 0, 'f', 1);
        for (const auto &conflict : conflicts) {
            const int other = conflict.firstAssignmentIndex == row ? conflict.secondAssignmentIndex
                : conflict.secondAssignmentIndex == row ? conflict.firstAssignmentIndex : -1;
            if (other >= 0 && other < m_assignments.size())
                matchingInterference << tr("Overlaps %1").arg(m_assignments[other].label);
        }
        if (!matchingInterference.isEmpty()) statusDetails << tr("Interference: %1").arg(matchingInterference.join(tr("; ")));

        auto *labelCell = m_table->item(row, 0);
        labelCell->setBackground(QBrush());
        labelCell->setForeground(QBrush());
        if (a.restrictedForSelectedCountry) {
            labelCell->setBackground(QColor(220, 35, 45));
            labelCell->setForeground(Qt::white);
        } else if (!matchingInterference.isEmpty()) {
            labelCell->setBackground(QColor(255, 210, 20));
            labelCell->setForeground(Qt::black);
        }
        labelCell->setToolTip(statusDetails.join('\n'));
        }
    }
    int issueCount = 0;
    m_issues->clear();
    for (const auto &conflict : conflicts) {
        QString label = conflict.message;
        if (conflict.firstAssignmentIndex >= 0 && conflict.firstAssignmentIndex < m_assignments.size()
            && conflict.secondAssignmentIndex >= 0 && conflict.secondAssignmentIndex < m_assignments.size()) {
            label = tr("%1 ↔ %2").arg(m_assignments[conflict.firstAssignmentIndex].label,
                                      m_assignments[conflict.secondAssignmentIndex].label);
        }
        auto *item = new QListWidgetItem(label, m_issues);
        item->setData(Qt::UserRole, QVariantList{conflict.firstAssignmentIndex, conflict.secondAssignmentIndex});
        item->setToolTip(tr("%1\n\nClick to show the related assignments.").arg(conflict.message));
        ++issueCount;
    }
    for (int i = 0; i < m_definitionWarnings.size(); ++i) {
        const int row = i < m_definitionWarningRows.size() ? m_definitionWarningRows[i] : -1;
        const QString label = row >= 0 && row < m_assignments.size() ? m_assignments[row].label : m_definitionWarnings[i];
        auto *item = new QListWidgetItem(label, m_issues);
        item->setData(Qt::UserRole, QVariantList{row});
        item->setToolTip(tr("%1\n\nClick to show the related assignment.").arg(m_definitionWarnings[i]));
        ++issueCount;
    }
    for (int assignmentIndex = 0; assignmentIndex < m_assignments.size(); ++assignmentIndex) {
        const auto &assignment = m_assignments[assignmentIndex];
        const double halfWidthMHz = std::max(1.0, assignment.occupiedBandwidthKHz) / 2000.0;
        const double assignmentLowMHz = assignment.frequencyMHz - halfWidthMHz;
        const double assignmentHighMHz = assignment.frequencyMHz + halfWidthMHz;
        QStringList interferenceDetails;
        for (const auto &region : m_noiseRegions) {
            if (region.highMHz < assignmentLowMHz || region.lowMHz > assignmentHighMHz) continue;
            interferenceDetails << tr("%1–%2 MHz (peak %3 dBFS)")
                .arg(region.lowMHz, 0, 'f', 3).arg(region.highMHz, 0, 'f', 3).arg(region.peakDb, 0, 'f', 1);
        }
        if (!interferenceDetails.isEmpty()) {
            auto *item = new QListWidgetItem(tr("%1 ↔ Interference").arg(assignment.label), m_issues);
            item->setData(Qt::UserRole, QVariantList{assignmentIndex});
            item->setToolTip(tr("Elevated RF overlaps:\n%1\n\nClick to show the related assignment.")
                .arg(interferenceDetails.join('\n')));
            ++issueCount;
        }
    }
    if (m_issues->count() == 0) {
        auto *item = new QListWidgetItem(tr("No issues found."), m_issues);
        item->setFlags(Qt::NoItemFlags);
    }
    applyIssueFilter();
    if (issueCount == 0)
        m_status->setText(tr("No channel overlaps detected. Near-channel and intermodulation checks are not implemented yet."));
    else
        m_status->setText(tr("%1 issue(s) listed.").arg(issueCount));
}

void MainWindow::clearIssueFilter() {
    m_issueFilterRows.clear();
    if (m_issues) m_issues->clearSelection();
    if (m_clearIssueFilter) m_clearIssueFilter->setEnabled(false);
    if (!m_table) return;
    for (int row = 0; row < m_table->rowCount(); ++row) m_table->showRow(row);
}

void MainWindow::applyIssueFilter() {
    if (!m_table) return;
    const bool filterActive = !m_issueFilterRows.isEmpty();
    for (int row = 0; row < m_table->rowCount(); ++row)
        m_table->setRowHidden(row, filterActive && !m_issueFilterRows.contains(row));
}

void MainWindow::saveProject() {
    if (m_projectPath.isEmpty()) { saveProjectAs(); return; }
    QString error;
    if (!ShowProject::saveAs(m_projectPath, m_projectName, m_assignments, m_allowRestrictedFrequencies, &error)) QMessageBox::critical(this, tr("Save failed"), error);
    else { setDirty(false); m_status->setText(tr("Saved %1").arg(m_projectPath)); }
}

bool MainWindow::saveProjectAs() {
    const QString path = QFileDialog::getSaveFileName(this, tr("Save show project"), m_projectPath, tr("RF show project (*.rfshow.sqlite)"));
    if (path.isEmpty()) return false;
    const QString name = QFileInfo(path).completeBaseName().section('.', 0, 0);
    QString error;
    if (!ShowProject::saveAs(path, name, m_assignments, m_allowRestrictedFrequencies, &error)) {
        QMessageBox::critical(this, tr("Save failed"), error); return false;
    }
    m_projectPath = path; m_projectName = name; setDirty(false); m_status->setText(tr("Saved %1").arg(path));
    return true;
}

void MainWindow::openProject() {
    if (!confirmDiscardChanges()) return;
    const QString path = QFileDialog::getOpenFileName(this, tr("Open show project"), {}, tr("RF show project (*.sqlite *.db)"));
    if (path.isEmpty()) return;
    QString name, error;
    bool overrideRestricted = false;
    QVector<Assignment> assignments;
    if (!ShowProject::load(path, &name, &assignments, &overrideRestricted, &error)) QMessageBox::critical(this, tr("Open failed"), error);
    else { m_assignments = assignments; m_projectPath = path; m_projectName = name; setDirty(false); resolveCurrentDefinitions(); refreshAssignments(); }
}

void MainWindow::newProject() {
    if (!confirmDiscardChanges()) return;
    m_assignments.clear(); m_projectPath.clear(); m_projectName = tr("Untitled show"); m_definitionWarnings.clear(); m_definitionWarningRows.clear();
    setDirty(false); refreshAssignments();
}

bool MainWindow::confirmDiscardChanges() {
    if (!m_dirty) return true;
    QMessageBox prompt(QMessageBox::Warning, tr("Unsaved changes"), tr("Save changes to %1 before continuing?").arg(m_projectName), QMessageBox::NoButton, this);
    auto *save = prompt.addButton(tr("Save"), QMessageBox::AcceptRole);
    auto *discard = prompt.addButton(tr("Discard"), QMessageBox::DestructiveRole);
    prompt.addButton(QMessageBox::Cancel);
    prompt.exec();
    if (prompt.clickedButton() == save) { saveProject(); return !m_dirty; }
    return prompt.clickedButton() == discard;
}

void MainWindow::showSettings() {
    QDialog dialog(this); dialog.setWindowTitle(tr("Settings"));
    auto *layout = new QVBoxLayout(&dialog);

    auto *generalGroup = new QGroupBox(tr("General"), &dialog);
    auto *generalLayout = new QVBoxLayout(generalGroup);
    auto *country = new QComboBox(&dialog);
    country->setEditable(true);
    country->setInsertPolicy(QComboBox::NoInsert);
    country->completer()->setCaseSensitivity(Qt::CaseInsensitive);
    country->completer()->setFilterMode(Qt::MatchContains);
    for (const auto &region : m_regions.countries)
        country->addItem(region.countryName, region.countryCode);
    const int selectedCountry = country->findData(m_countryCode);
    country->setCurrentIndex(selectedCountry >= 0 ? selectedCountry : 0);
    generalLayout->addWidget(new QLabel(tr("Country"), &dialog));
    generalLayout->addWidget(country);
    auto *regionCoverage = new QLabel(&dialog);
    regionCoverage->setWordWrap(true);
    generalLayout->addWidget(regionCoverage);
    auto updateCoverage = [this, country, regionCoverage] {
        const auto it = std::find_if(m_regions.countries.cbegin(), m_regions.countries.cend(), [country](const RegionalRestrictionData &r) {
            return r.countryCode == country->currentData().toString();
        });
        regionCoverage->setText(it == m_regions.countries.cend()
            ? tr("No regional restriction file is available for this country yet.")
            : it->coverageNote);
    };
    connect(country, qOverload<int>(&QComboBox::currentIndexChanged), &dialog, [updateCoverage] { updateCoverage(); });
    updateCoverage();
    auto *allowRestricted = new QCheckBox(tr("Allow restricted frequencies"), &dialog);
    allowRestricted->setChecked(m_allowRestrictedFrequencies);
    generalLayout->addWidget(allowRestricted);
    layout->addWidget(generalGroup);

    auto *sweepGroup = new QGroupBox(tr("RF sweep"), &dialog);
    auto *sweepLayout = new QVBoxLayout(sweepGroup);
    auto *form = new QFormLayout;
    auto *dwell = new QSpinBox(&dialog); dwell->setRange(100, 30000); dwell->setSingleStep(500); dwell->setSuffix(tr(" ms")); dwell->setValue(m_sweepDwellMs);
    dwell->setToolTip(tr("How long the SDR gathers samples at each tuning position.\n\nLonger dwell improves averaging, but increases total sweep time."));
    form->addRow(tr("Dwell time per sweep pass"), dwell);
    if (auto *dwellLabel = form->labelForField(dwell))
        dwellLabel->setToolTip(dwell->toolTip());
    auto *offsetConfirmation = new QCheckBox(tr("Double sweep"), &dialog);
    offsetConfirmation->setToolTip(tr("Scan each section twice with slightly offset center frequencies.\n\nA signal must appear in both passes to be reported. This helps reject false center-frequency artifacts, but roughly doubles scan time."));
    offsetConfirmation->setChecked(m_sweepOffsetConfirmation);
    form->addRow(QString(), offsetConfirmation);
    sweepLayout->addLayout(form);
    layout->addWidget(sweepGroup);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog); layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() == QDialog::Accepted) {
        if (country->currentIndex() < 0) {
            QMessageBox::warning(this, tr("Country not available"), tr("Choose a country with regional data. More countries can be added as regional files are researched."));
            return;
        }
        m_countryCode = country->currentData().toString();
        m_allowRestrictedFrequencies = allowRestricted->isChecked();
        m_sweepDwellMs = dwell->value();
        m_sweepOffsetConfirmation = offsetConfirmation->isChecked();
        QSettings settings(QSettings::NativeFormat, QSettings::UserScope,
                           QCoreApplication::organizationName(), QCoreApplication::applicationName());
        settings.setValue(QStringLiteral("allowRestrictedFrequencies"), m_allowRestrictedFrequencies);
        settings.setValue(QStringLiteral("rfSweepMinimumDwellMs"), m_sweepDwellMs);
        settings.setValue(QStringLiteral("rfSweepOffsetConfirmation"), m_sweepOffsetConfirmation);
        settings.setValue(QStringLiteral("countryCode"), m_countryCode);
        settings.sync();
        if (settings.status() != QSettings::NoError)
            QMessageBox::warning(this, tr("Settings not saved"), tr("The settings could not be written to your OS user configuration."));
        refreshAssignments();
    }
}

const RegionalRestrictionData *MainWindow::selectedRegion() const {
    for (const auto &region : m_regions.countries)
        if (region.countryCode == m_countryCode) return &region;
    return nullptr;
}

bool MainWindow::bandHasRestriction(const RfBand &band) const {
    const auto *region = selectedRegion();
    if (!region) return false;
    for (const auto &rule : region->rules) {
        for (const auto &restriction : rule.ranges)
            for (const auto &supported : band.ranges)
                if (restriction.minMHz < supported.maxMHz && restriction.maxMHz > supported.minMHz) return true;
    }
    return false;
}

bool MainWindow::assignmentIsRestricted(const Assignment &assignment) const {
    const auto *region = selectedRegion();
    if (!region) return false;
    const double halfBandwidthMHz = std::max(1.0, assignment.occupiedBandwidthKHz) / 2000.0;
    const double occupiedLowMHz = assignment.frequencyMHz - halfBandwidthMHz;
    const double occupiedHighMHz = assignment.frequencyMHz + halfBandwidthMHz;
    for (const auto &rule : region->rules) {
        for (const auto &range : rule.ranges)
            if (occupiedLowMHz <= range.maxMHz && occupiedHighMHz >= range.minMHz) return true;
    }
    return false;
}

QVector<QPair<double, double>> MainWindow::restrictedFrequencyRanges() const {
    QVector<QPair<double, double>> ranges;
    const auto *region = selectedRegion();
    if (!region) return ranges;
    for (const auto &rule : region->rules) {
        for (const auto &range : rule.ranges) ranges.push_back({range.minMHz, range.maxMHz});
    }
    return ranges;
}

void MainWindow::clearRfSweepResults() {
    m_noiseRegions.clear();
    updateBandPlan();
    updateConflicts();
    m_status->setText(tr("RF sweep results cleared."));
}

void MainWindow::startRfSweep() {
    if (m_sweepInProgress) return;
    if (m_activeBandPlans.isEmpty()) {
        QMessageBox::information(this, tr("RF sweep"), tr("Add RF assignments first so the sweep knows which frequency bands to scan."));
        return;
    }

    QString deviceArgs;
    bool monitorInUse = m_sdrWindow && !m_sdrWindow->selectedDeviceArgs().isEmpty();
    if (monitorInUse) {
        deviceArgs = m_sdrWindow->selectedDeviceArgs();
    } else {
        QVector<QPair<QString, QString>> devices;
        QStringList errors;
        for (const QString &driver : {QStringLiteral("lime"), QStringLiteral("rtlsdr"), QStringLiteral("hackrf")}) {
            try {
                const auto found = SoapySDR::Device::enumerate("driver=" + driver.toStdString());
                for (const auto &args : found) {
                    const QString serial = QString::fromStdString(args.count("serial") ? args.at("serial") : std::string());
                    const QString label = QString::fromStdString(args.count("label") ? args.at("label") : driver.toStdString());
                    devices.push_back({label + (serial.isEmpty() ? QString() : QStringLiteral(" [%1]").arg(serial)),
                                       QString::fromStdString(SoapySDR::KwargsToString(args))});
                }
            } catch (const std::exception &error) { errors << QString::fromUtf8(error.what()); }
        }
        if (devices.isEmpty()) {
            const QString details = errors.isEmpty() ? QString() : tr("\n%1").arg(errors.join(QStringLiteral("\n")));
            QMessageBox::warning(this, tr("No SDR found"), tr("Connect an RTL-SDR, LimeSDR, or HackRF before sweeping.%1").arg(details));
            return;
        }
        QStringList deviceLabels;
        for (const auto &device : devices) deviceLabels << device.first;
        bool accepted = false;
        const QString selected = QInputDialog::getItem(this, tr("Select SDR"), tr("Receive-only SDR device"), deviceLabels, 0, false, &accepted);
        if (!accepted) return;
        const int deviceIndex = deviceLabels.indexOf(selected);
        if (deviceIndex < 0) return;
        deviceArgs = devices[deviceIndex].second;
    }

    QMessageBox reminder(QMessageBox::Information, tr("Prepare for RF sweep"),
        tr("Power off all known transmitter (TX) units before starting. If a transmitter must stay on, keep it well away from the SDR receiver and antenna: a nearby signal can overload the receiver and mask other RF."),
        QMessageBox::Ok | QMessageBox::Cancel, this);
    reminder.setDefaultButton(QMessageBox::Ok);
    if (reminder.exec() != QMessageBox::Ok) return;

    m_sweepDeviceArgs = deviceArgs;
    if (m_sdrWindow) m_sdrWindow->prepareForSweep(deviceArgs);

    QVector<QPair<double, double>> ranges;
    for (const auto &plan : m_activeBandPlans) ranges.push_back({plan.minMHz, plan.maxMHz});
    constexpr double fftBinHz = 2.0e6 / 2048.0;
    constexpr double offsetHz = 16.0 * fftBinHz;
    constexpr double sectionStepHz = 2.0e6 * 0.90 - offsetHz - 0.025e6;
    const int passesPerSection = m_sweepOffsetConfirmation ? 2 : 1;
    int totalPasses = 0;
    for (const auto &range : ranges) totalPasses += passesPerSection * std::max(1, int(std::ceil((range.second - range.first) * 1e6 / sectionStepHz)));
    m_noiseRegions.clear();
    updateBandPlan();
    updateConflicts();
    QProgressDialog progress(tr("Preparing RF sweep…"), tr("Cancel"), 0, totalPasses, this);
    progress.setWindowTitle(tr("RF sweep"));
    progress.setWindowModality(Qt::NonModal);
    progress.setMinimumDuration(0);
    progress.setAutoClose(false);
    progress.setAutoReset(false);
    double sweepGainDb = std::numeric_limits<double>::quiet_NaN();
    if (monitorInUse) m_sdrWindow->currentGainDb(&sweepGainDb);
    auto *worker = new RfSweepWorker(deviceArgs, ranges, m_sweepDwellMs, sweepGainDb, m_sweepOffsetConfirmation, this);
    bool canceled = false;
    bool sweepEnded = false;
    QString finalStatus;
    QString currentPassLabel = tr("Preparing sweep");
    qint64 estimatedFinishMs = 0;
    QElapsedTimer scanClock;
    QTimer countdownTimer;
    countdownTimer.setInterval(1000);
    auto updateCountdownLabel = [&] {
        const qint64 remainingMs = std::max<qint64>(0, estimatedFinishMs - scanClock.elapsed());
        const int remainingSeconds = int(std::ceil(remainingMs / 1000.0));
        progress.setLabelText(tr("%1 · about %2 sec remaining").arg(currentPassLabel).arg(remainingSeconds));
    };
    connect(&progress, &QProgressDialog::canceled, worker, [worker, &canceled, &sweepEnded] { if (!sweepEnded) { canceled = true; worker->cancel(); } });
    connect(worker, &RfSweepWorker::progressChanged, &progress, [&progress, &currentPassLabel, &estimatedFinishMs, &scanClock, &updateCountdownLabel, this](int completed, int total, const QString &section) {
        currentPassLabel = tr("Pass %1 of %2: %3").arg(std::min(completed + 1, total)).arg(total).arg(section);
        const double averagePassMs = completed > 0 ? double(scanClock.elapsed()) / completed : double(m_sweepDwellMs + 100);
        estimatedFinishMs = scanClock.elapsed() + averagePassMs * std::max(0, total - completed);
        progress.setValue(completed);
        updateCountdownLabel();
    });
    connect(worker, &RfSweepWorker::spectrumReady, this, [this](double centerFrequencyHz, const QVector<float> &levelsDb) {
        if (m_sdrWindow) m_sdrWindow->showSweepSection(centerFrequencyHz, levelsDb);
    });
    connect(worker, &RfSweepWorker::noiseRegionFound, this, [this](double lowMHz, double highMHz, float peakDb) {
        auto regions = m_noiseRegions;
        regions.push_back({lowMHz, highMHz, peakDb});
        std::sort(regions.begin(), regions.end(), [](const auto &a, const auto &b) { return a.lowMHz < b.lowMHz; });
        m_noiseRegions.clear();
        for (const auto &region : regions) {
            if (m_noiseRegions.isEmpty() || region.lowMHz > m_noiseRegions.last().highMHz + 0.001) {
                m_noiseRegions.push_back(region);
            } else {
                auto &last = m_noiseRegions.last();
                last.highMHz = std::max(last.highMHz, region.highMHz);
                last.peakDb = std::max(last.peakDb, region.peakDb);
            }
        }
        updateBandPlan();
        updateConflicts();
        if (m_sdrWindow) m_sdrWindow->addSweepNoiseRegion(lowMHz, highMHz);
    });
    connect(&countdownTimer, &QTimer::timeout, &progress, updateCountdownLabel);
    connect(worker, &RfSweepWorker::sweepFinished, &progress, [&progress, &finalStatus, &sweepEnded, worker, &countdownTimer](const QString &status, bool) {
        finalStatus = status;
        sweepEnded = true;
        countdownTimer.stop();
        QObject::disconnect(&progress, &QProgressDialog::canceled, worker, nullptr);
        progress.accept();
    });
    QEventLoop sweepLoop;
    connect(worker, &RfSweepWorker::sweepFinished, &sweepLoop, &QEventLoop::quit);
    scanClock.start();
    estimatedFinishMs = qint64(totalPasses) * (m_sweepDwellMs + 100);
    updateCountdownLabel();
    countdownTimer.start();
    progress.show();
    if (monitorInUse) {
        m_sdrWindow->show();
        m_sdrWindow->raise();
        m_sdrWindow->activateWindow();
    }
    m_sweepInProgress = true;
    worker->start();
    sweepLoop.exec();
    if (worker->isRunning()) worker->cancel();
    worker->wait();
    if (m_sdrWindow) m_sdrWindow->finishSweep();
    m_sweepDeviceArgs.clear();
    m_sweepInProgress = false;
    QCoreApplication::processEvents();
    if (finalStatus.isEmpty()) finalStatus = tr("RF sweep canceled.");
    worker->deleteLater();
    if (canceled || finalStatus.contains(QStringLiteral("canceled"), Qt::CaseInsensitive))
        QMessageBox::information(this, tr("RF sweep"), finalStatus);
    else if (finalStatus.startsWith(QStringLiteral("Sweep complete")))
        QMessageBox::information(this, tr("RF sweep complete"), tr("%1\nDetected %2 elevated RF region(s). The band plan marks them in yellow.").arg(finalStatus).arg(m_noiseRegions.size()));
    else
        QMessageBox::warning(this, tr("RF sweep failed"), finalStatus);
}

void MainWindow::setDirty(bool dirty) { m_dirty = dirty; updateWindowTitle(); }
void MainWindow::updateWindowTitle() { setWindowTitle(tr("RF Coordination — %1%2").arg(m_projectName, m_dirty ? QStringLiteral(" *") : QString())); }
void MainWindow::closeEvent(QCloseEvent *event) {
    if (m_sweepInProgress) { event->ignore(); m_status->setText(tr("Finish or cancel the RF sweep before closing the main window.")); return; }
    if (!confirmDiscardChanges()) { event->ignore(); return; }
    if (m_sdrWindow) m_sdrWindow->close();
    event->accept();
}

void MainWindow::resolveCurrentDefinitions() {
    m_definitionWarnings.clear();
    m_definitionWarningRows.clear();
    for (int assignmentIndex = 0; assignmentIndex < m_assignments.size(); ++assignmentIndex) {
        auto &assignment = m_assignments[assignmentIndex];
        bool foundItem = false, foundChannel = false;
        for (const auto &item : m_catalog.items) if (item.id == assignment.rfItemId) {
            foundItem = true;
            assignment.manufacturer = item.manufacturer;
            assignment.model = item.model;
            assignment.occupiedBandwidthKHz = item.occupiedBandwidthKHz;
            for (const auto &band : item.frequencyBands) if (band.code == assignment.frequencyBandCode) {
                if (assignment.channelSetType == "manual_frequency") {
                    for (const auto &range : band.ranges) {
                        if (assignment.frequencyMHz < range.minMHz || assignment.frequencyMHz > range.maxMHz) continue;
                        if (band.frequencyStepKHz > 0.0) {
                            const double steps = (assignment.frequencyMHz - range.minMHz) * 1000.0 / band.frequencyStepKHz;
                            if (std::abs(steps - std::round(steps)) > 1e-4) continue;
                        }
                        foundChannel = true;
                    }
                    continue;
                }
                const QVector<RfChannel> *channels = &band.channels;
                if (!assignment.channelSetCode.isEmpty()) {
                    const auto set = std::find_if(band.channelSets.cbegin(), band.channelSets.cend(), [&assignment](const RfChannelSet &entry) {
                        return entry.code == assignment.channelSetCode && entry.type == assignment.channelSetType;
                    });
                    if (set == band.channelSets.cend()) channels = nullptr;
                    else {
                        assignment.channelSetType = set->type;
                        channels = &set->channels;
                    }
                }
                if (channels) for (const auto &channel : *channels)
                    if (channel.code == assignment.channel && channel.pairedPath == assignment.pairedPath) {
                        assignment.frequencyMHz = channel.frequencyMHz;
                        foundChannel = true;
                    }
            }
        }
        assignment.restrictedForSelectedCountry = assignmentIsRestricted(assignment);
        if (!foundItem) {
            m_definitionWarnings.push_back(tr("Missing current RF definition: %1").arg(assignment.rfItemId));
            m_definitionWarningRows.push_back(assignmentIndex);
        } else if (!foundChannel) {
            m_definitionWarnings.push_back(tr("Assigned band/set/channel no longer exists in current definition: %1 %2/%3/%4")
                .arg(assignment.model, assignment.frequencyBandCode, assignment.channelSetCode, assignment.channel));
            m_definitionWarningRows.push_back(assignmentIndex);
        }
    }
}

void MainWindow::openSdrMonitor(int assignmentIndex) {
    if (!m_sdrWindow) {
        m_sdrWindow = new SdrMonitorWindow(nullptr);
        m_sdrWindow->setAttribute(Qt::WA_DeleteOnClose);
    }
    if (m_sweepInProgress) m_sdrWindow->prepareForSweep(m_sweepDeviceArgs);
    m_sdrWindow->setAssignments(m_assignments);
    m_sdrWindow->setRestrictedFrequencyRanges(restrictedFrequencyRanges());
    m_sdrWindow->show();
    m_sdrWindow->raise();
    m_sdrWindow->activateWindow();
    if (!m_assignments.isEmpty()) {
        const int target = assignmentIndex >= 0 ? assignmentIndex : std::max(0, m_sdrWindow->currentMicIndex());
        m_sdrWindow->tuneToAssignment(std::min(target, int(m_assignments.size()) - 1));
    }
}

void MainWindow::showAssignmentContextMenu(const QPoint &position) {
    const auto *clickedItem = m_table->itemAt(position);
    if (!clickedItem) return;
    const int row = clickedItem->row();
    if (row < 0 || row >= m_assignments.size()) return;
    if (!m_table->selectionModel()->isRowSelected(row, QModelIndex())) {
        m_table->clearSelection();
        m_table->selectRow(row);
        m_table->setCurrentCell(row, 0);
    }
    const auto selectedRows = m_table->selectionModel()->selectedRows();
    QMenu menu(this);
    QAction *edit = menu.addAction(tr("Edit…"));
    QAction *remove = menu.addAction(tr("Remove"));
    menu.addSeparator();
    QAction *tune = menu.addAction(tr("Tune SDR to this mic"));
    QAction *removeSelected = nullptr;
    if (selectedRows.size() > 1) {
        menu.addSeparator();
        removeSelected = menu.addAction(tr("Remove selected (%1)…").arg(selectedRows.size()));
    }
    QAction *chosen = menu.exec(m_table->viewport()->mapToGlobal(position));
    if (chosen == edit) editAssignment(row);
    else if (chosen == remove) {
        if (QMessageBox::question(this, tr("Remove assignment"), tr("Remove %1 from this show?").arg(m_assignments[row].label)) == QMessageBox::Yes) {
            m_assignments.removeAt(row);
            setDirty();
            refreshAssignments();
            selectAssignmentRow(std::min(row, int(m_assignments.size()) - 1));
        }
    } else if (chosen == tune) openSdrMonitor(row);
    else if (removeSelected && chosen == removeSelected) removeSelectedAssignments();
}
