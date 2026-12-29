#include "mainwindow.h"
#include "ui_mainwindow.h"

#include <QCloseEvent>
#include <QColorDialog>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QImageWriter>
#include <QKeySequence>
#include <QLabel>
#include <QMessageBox>
#include <QMimeData>
#include <QSet>
#include <QSettings>
#include <QShortcut>
#include <QSignalBlocker>
#include <QUrl>

#include <algorithm>

using rawosaurus::AmigaDecoder;
using rawosaurus::AmigaPalette;
using rawosaurus::PlanarLayout;

namespace {

QStringList extractLocalFiles(const QMimeData *mimeData)
{
    QStringList files;
    if (mimeData == nullptr || !mimeData->hasUrls()) {
        return files;
    }
    for (const QUrl &url : mimeData->urls()) {
        if (url.isLocalFile()) {
            files.push_back(url.toLocalFile());
        }
    }
    return files;
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(std::make_unique<Ui::MainWindow>())
{
    ui->setupUi(this);

    m_inspectorLabel = new QLabel(this);
    m_inspectorLabel->setMinimumWidth(260);
    m_inspectorLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    statusBar()->addPermanentWidget(m_inspectorLabel);

    ui->emptyDropPreview->setPlaceholderText(
        tr("Open or drop one or more Amiga RAW images here\n(open files appear as vertical tabs on the left)"));

    {
        const QSignalBlocker blockPlanes(ui->spinBoxPlane);
        ui->spinBoxPlane->setRange(AmigaDecoder::kMinPlanes, AmigaDecoder::kMaxPlanes);
        ui->spinBoxPlane->setValue(4);
    }

    {
        const QSignalBlocker blockLayout(ui->comboBoxLayout);
        ui->comboBoxLayout->addItem(tr("Non-Interleaved"), static_cast<int>(PlanarLayout::NonInterleaved));
        ui->comboBoxLayout->addItem(tr("Interleaved"), static_cast<int>(PlanarLayout::Interleaved));
    }

    {
        const QSignalBlocker blockZoom(ui->comboBoxZoom);
        ui->comboBoxZoom->addItem(tr("Fit"), 0);
        ui->comboBoxZoom->addItem(tr("1×"), 1);
        ui->comboBoxZoom->addItem(tr("2×"), 2);
        ui->comboBoxZoom->addItem(tr("4×"), 4);
        ui->comboBoxZoom->addItem(tr("8×"), 8);
        ui->comboBoxZoom->addItem(tr("16×"), 16);
    }

    connect(ui->emptyDropPreview, &ImagePreviewWidget::filesDropped, this, &MainWindow::onGeneralFilesDropped);
    connect(ui->documentTabBar, &DocumentTabBar::currentDocumentTabChanged, this, &MainWindow::onCurrentDocumentTabChanged);
    connect(ui->documentTabBar, &DocumentTabBar::documentTabCloseRequested, this, &MainWindow::onTabCloseRequested);
    connect(ui->documentTabBar, &DocumentTabBar::filesDropped, this, &MainWindow::onGeneralFilesDropped);

    connect(ui->paletteWidget, &PaletteWidget::colorClicked, this, &MainWindow::onPaletteColorClicked);
    connect(ui->paletteWidget, &PaletteWidget::colorHovered, this, &MainWindow::onPaletteColorHovered);
    connect(ui->paletteWidget, &PaletteWidget::colorHoverLeft, this, &MainWindow::onInspectorCleared);
    connect(ui->paletteWidget, &PaletteWidget::filesDropped, this, &MainWindow::onPaletteFilesDropped);

    auto *openShortcut = new QShortcut(QKeySequence::Open, this);
    connect(openShortcut, &QShortcut::activated, this, &MainWindow::on_btnOpenRAWImage_clicked);

    auto *saveShortcut = new QShortcut(QKeySequence::Save, this);
    connect(saveShortcut, &QShortcut::activated, this, &MainWindow::on_btnSaveImage_clicked);

    auto *saveAllShortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S), this);
    connect(saveAllShortcut, &QShortcut::activated, this, &MainWindow::on_btnSaveAllImages_clicked);

    auto *closeTabShortcut = new QShortcut(QKeySequence::Close, this);
    connect(closeTabShortcut, &QShortcut::activated, this, &MainWindow::closeCurrentTab);

    loadSettings();

    m_defaultPalette = AmigaDecoder::defaultGrayscalePalette(ui->spinBoxPlane->value());
    updateDocumentStackVisibility();
    syncUiFromCurrentTab();

    statusBar()->showMessage(tr("Ready — open or drop Amiga RAW images (multiple files open in vertical tabs)."));
}

MainWindow::~MainWindow() = default;

void MainWindow::closeEvent(QCloseEvent *event)
{
    saveSettings();
    QMainWindow::closeEvent(event);
}

void MainWindow::dragEnterEvent(QDragEnterEvent *event)
{
    if (!extractLocalFiles(event->mimeData()).isEmpty()) {
        event->acceptProposedAction();
    }
}

void MainWindow::dropEvent(QDropEvent *event)
{
    const QStringList files = extractLocalFiles(event->mimeData());
    if (!files.isEmpty()) {
        event->acceptProposedAction();
        onGeneralFilesDropped(files);
    }
}

RawDocumentTab *MainWindow::currentTab() const
{
    return ui->documentTabBar->currentDocumentTab();
}

RawDocumentTab *MainWindow::tabAt(int row) const
{
    return ui->documentTabBar->documentTabAt(row);
}

int MainWindow::tabCount() const
{
    return ui->documentTabBar->count();
}

int MainWindow::findOpenTabIndex(const QString &filePath) const
{
    const QString canonical = QFileInfo(filePath).canonicalFilePath();
    const QString normalized = canonical.isEmpty() ? QFileInfo(filePath).absoluteFilePath() : canonical;

    for (int i = 0; i < tabCount(); ++i) {
        if (const RawDocumentTab *tab = tabAt(i)) {
            const QString tabCanonical = QFileInfo(tab->filePath()).canonicalFilePath();
            const QString tabNormalized =
                tabCanonical.isEmpty() ? QFileInfo(tab->filePath()).absoluteFilePath() : tabCanonical;
            if (tabNormalized == normalized) {
                return i;
            }
        }
    }
    return -1;
}

AmigaPalette &MainWindow::activePalette()
{
    if (RawDocumentTab *tab = currentTab()) {
        return tab->amigaPalette();
    }
    return m_defaultPalette;
}

const AmigaPalette &MainWindow::activePalette() const
{
    if (const RawDocumentTab *tab = currentTab()) {
        return tab->amigaPalette();
    }
    return m_defaultPalette;
}

RawDocumentTab::InitialSettings MainWindow::currentInitialSettings() const
{
    RawDocumentTab::InitialSettings settings;
    settings.planes = ui->spinBoxPlane->value();
    settings.layout = static_cast<PlanarLayout>(ui->comboBoxLayout->currentData().toInt());
    settings.transparentColor0 = ui->checkBoxTransparent0->isChecked();
    settings.wordAlignedOnly = ui->checkBoxWordAligned->isChecked();
    settings.zoomFactor = ui->comboBoxZoom->currentData().toInt();
    settings.showGrid = ui->checkBoxGrid->isChecked();
    settings.showCheckerboard = ui->checkBoxCheckerboard->isChecked();
    return settings;
}

void MainWindow::loadSettings()
{
    QSettings settings;

    const QByteArray geometry = settings.value(QStringLiteral("window/geometry")).toByteArray();
    if (!geometry.isEmpty()) {
        restoreGeometry(geometry);
    }

    m_lastDir = settings.value(QStringLiteral("paths/lastDir")).toString();

    {
        const QSignalBlocker blockPlanes(ui->spinBoxPlane);
        const int planes = std::clamp(
            settings.value(QStringLiteral("decode/planes"), 4).toInt(),
            AmigaDecoder::kMinPlanes,
            AmigaDecoder::kMaxPlanes);
        ui->spinBoxPlane->setValue(planes);
    }

    {
        const QSignalBlocker blockLayout(ui->comboBoxLayout);
        const int layoutVal = settings.value(
            QStringLiteral("decode/layout"),
            static_cast<int>(PlanarLayout::NonInterleaved)).toInt();
        const int idx = ui->comboBoxLayout->findData(layoutVal);
        if (idx >= 0) {
            ui->comboBoxLayout->setCurrentIndex(idx);
        }
    }

    {
        const QSignalBlocker blockTrans(ui->checkBoxTransparent0);
        ui->checkBoxTransparent0->setChecked(
            settings.value(QStringLiteral("decode/transparentColor0"), true).toBool());
    }

    {
        const QSignalBlocker blockAligned(ui->checkBoxWordAligned);
        ui->checkBoxWordAligned->setChecked(
            settings.value(QStringLiteral("decode/wordAlignedOnly"), true).toBool());
    }

    {
        const QSignalBlocker blockZoom(ui->comboBoxZoom);
        const int zoomVal = settings.value(QStringLiteral("view/zoomFactor"), 0).toInt();
        const int idx = ui->comboBoxZoom->findData(zoomVal);
        if (idx >= 0) {
            ui->comboBoxZoom->setCurrentIndex(idx);
        }
    }

    {
        const QSignalBlocker blockGrid(ui->checkBoxGrid);
        ui->checkBoxGrid->setChecked(
            settings.value(QStringLiteral("view/showGrid"), false).toBool());
    }

    {
        const QSignalBlocker blockChecker(ui->checkBoxCheckerboard);
        ui->checkBoxCheckerboard->setChecked(
            settings.value(QStringLiteral("view/showCheckerboard"), true).toBool());
    }
}

void MainWindow::saveSettings() const
{
    QSettings settings;
    settings.setValue(QStringLiteral("window/geometry"), saveGeometry());
    settings.setValue(QStringLiteral("paths/lastDir"), m_lastDir);
    settings.setValue(QStringLiteral("decode/planes"), ui->spinBoxPlane->value());
    settings.setValue(QStringLiteral("decode/layout"), ui->comboBoxLayout->currentData().toInt());
    settings.setValue(QStringLiteral("decode/transparentColor0"), ui->checkBoxTransparent0->isChecked());
    settings.setValue(QStringLiteral("decode/wordAlignedOnly"), ui->checkBoxWordAligned->isChecked());
    settings.setValue(QStringLiteral("view/zoomFactor"), ui->comboBoxZoom->currentData().toInt());
    settings.setValue(QStringLiteral("view/showGrid"), ui->checkBoxGrid->isChecked());
    settings.setValue(QStringLiteral("view/showCheckerboard"), ui->checkBoxCheckerboard->isChecked());
}

bool MainWindow::isLikelyPaletteFile(const QString &fileName)
{
    const QString suffix = QFileInfo(fileName).suffix().toLower();
    return suffix == QStringLiteral("pal")
        || suffix == QStringLiteral("cmap")
        || suffix == QStringLiteral("col");
}

bool MainWindow::openRawFileInTab(const QString &fileName)
{
    const int existingIndex = findOpenTabIndex(fileName);
    if (existingIndex >= 0) {
        ui->documentTabBar->setCurrentRow(existingIndex);
        return true;
    }

    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(
            this,
            tr("Failed to Open RAW File"),
            tr("Could not read \"%1\": %2").arg(fileName, file.errorString()));
        return false;
    }

    const QByteArray data = file.readAll();
    if (data.isEmpty()) {
        QMessageBox::warning(
            this,
            tr("Empty File"),
            tr("The selected RAW file \"%1\" is empty.").arg(QFileInfo(fileName).fileName()));
        return false;
    }

    m_lastDir = QFileInfo(fileName).absolutePath();

    const AmigaPalette initialPalette = m_defaultPalette.isDefault
        ? AmigaDecoder::defaultGrayscalePalette(ui->spinBoxPlane->value())
        : m_defaultPalette;

    auto *tab = new RawDocumentTab(
        fileName,
        data,
        initialPalette,
        currentInitialSettings(),
        ui->stackedDocuments);

    connect(tab, &RawDocumentTab::imageUpdated, this, [this, tab]() {
        ui->documentTabBar->updateDocumentTab(tab);
        updateSaveAllButtonState();
    });
    connect(tab, &RawDocumentTab::pixelHovered, this, &MainWindow::onImagePixelHovered);
    connect(tab, &RawDocumentTab::pixelHoverLeft, this, &MainWindow::onInspectorCleared);
    connect(tab, &RawDocumentTab::zoomStepRequested, this, &MainWindow::onZoomStepRequested);
    connect(tab, &RawDocumentTab::filesDropped, this, &MainWindow::onGeneralFilesDropped);

    ui->stackedDocuments->addWidget(tab);
    const int row = ui->documentTabBar->addDocumentTab(tab);
    ui->documentTabBar->setCurrentRow(row);

    updateDocumentStackVisibility();
    syncUiFromCurrentTab();
    return true;
}

bool MainWindow::loadPaletteFile(const QString &fileName)
{
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(
            this,
            tr("Failed to Open Palette"),
            tr("Could not read \"%1\": %2").arg(fileName, file.errorString()));
        return false;
    }

    QString errorMessage;
    const auto parsed = AmigaDecoder::parseOcsEcsPalette(file.readAll(), &errorMessage);
    if (!parsed.has_value()) {
        QMessageBox::warning(this, tr("Invalid Palette File"), errorMessage);
        return false;
    }

    m_defaultPalette = *parsed;
    m_paletteFilePath = fileName;
    m_lastDir = QFileInfo(fileName).absolutePath();

    if (RawDocumentTab *tab = currentTab()) {
        tab->setAmigaPalette(*parsed);
    }

    updatePaletteView();
    updateStatusSummary();
    return true;
}

void MainWindow::on_btnOpenRAWImage_clicked()
{
    const QStringList fileNames = QFileDialog::getOpenFileNames(
        this,
        tr("Open Amiga RAW Images"),
        m_lastDir,
        tr("All Files (*);;RAW Files (*.raw *.bin *.bpl)"));

    if (fileNames.isEmpty()) {
        return;
    }

    for (const QString &fileName : fileNames) {
        openRawFileInTab(fileName);
    }
}

void MainWindow::on_btnSaveImage_clicked()
{
    const RawDocumentTab *tab = currentTab();
    if (tab == nullptr || tab->decodedImage().isNull()) {
        return;
    }

    const QFileInfo info(tab->filePath());
    const QString suggestedPath =
        info.absolutePath() + QLatin1Char('/') + info.completeBaseName() + QStringLiteral(".png");

    QString fileName = QFileDialog::getSaveFileName(
        this,
        tr("Save PNG Image"),
        suggestedPath,
        tr("Portable Network Graphics (*.png)"));

    if (fileName.isEmpty()) {
        return;
    }

    if (!fileName.endsWith(QStringLiteral(".png"), Qt::CaseInsensitive)) {
        fileName += QStringLiteral(".png");
    }

    QImageWriter writer(fileName, "png");
    if (!writer.write(tab->decodedImage())) {
        QMessageBox::warning(
            this,
            tr("Failed to Save PNG"),
            tr("Could not write \"%1\": %2").arg(fileName, writer.errorString()));
        return;
    }

    m_lastDir = QFileInfo(fileName).absolutePath();
    statusBar()->showMessage(
        tr("Saved %1 (%2 × %3)")
            .arg(QFileInfo(fileName).fileName())
            .arg(tab->decodedImage().width())
            .arg(tab->decodedImage().height()),
        5000);
}

void MainWindow::on_btnSaveAllImages_clicked()
{
    struct ExportEntry {
        const RawDocumentTab *tab = nullptr;
        QString fileName;
        QString fullPath;
    };

    QVector<const RawDocumentTab *> validTabs;
    for (int i = 0; i < tabCount(); ++i) {
        if (const RawDocumentTab *tab = tabAt(i); tab != nullptr && !tab->decodedImage().isNull()) {
            validTabs.push_back(tab);
        }
    }

    if (validTabs.isEmpty()) {
        return;
    }

    const QString targetDir = QFileDialog::getExistingDirectory(
        this,
        tr("Export All Open Images to Directory"),
        m_lastDir,
        QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);

    if (targetDir.isEmpty()) {
        return;
    }

    const QDir dir(targetDir);
    QSet<QString> usedNamesLower;
    QVector<ExportEntry> entries;
    entries.reserve(validTabs.size());

    int existingCount = 0;
    for (const RawDocumentTab *tab : validTabs) {
        QString baseName = QFileInfo(tab->filePath()).completeBaseName();
        if (baseName.isEmpty()) {
            baseName = QStringLiteral("image");
        }

        QString candidateName = baseName + QStringLiteral(".png");
        int suffix = 2;
        while (usedNamesLower.contains(candidateName.toLower())) {
            candidateName = QStringLiteral("%1_%2.png").arg(baseName).arg(suffix++);
        }
        usedNamesLower.insert(candidateName.toLower());

        const QString fullPath = dir.filePath(candidateName);
        if (QFileInfo::exists(fullPath)) {
            ++existingCount;
        }
        entries.push_back({tab, candidateName, fullPath});
    }

    if (existingCount > 0) {
        const auto answer = QMessageBox::question(
            this,
            tr("Overwrite Existing Files?"),
            tr("%1 file(s) already exist in \"%2\".\nDo you want to overwrite them?")
                .arg(existingCount)
                .arg(targetDir),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        if (answer != QMessageBox::Yes) {
            return;
        }
    }

    int savedCount = 0;
    QStringList errors;
    for (const ExportEntry &entry : entries) {
        QImageWriter writer(entry.fullPath, "png");
        if (writer.write(entry.tab->decodedImage())) {
            ++savedCount;
        } else {
            errors.push_back(QStringLiteral("%1: %2").arg(entry.fileName, writer.errorString()));
        }
    }

    m_lastDir = targetDir;

    if (!errors.isEmpty()) {
        QMessageBox::warning(
            this,
            tr("Some Images Failed to Save"),
            tr("Saved %1 of %2 image(s).\n\nErrors:\n%3")
                .arg(savedCount)
                .arg(entries.size())
                .arg(errors.join(QLatin1Char('\n'))));
    }

    const QString dirLabel = QFileInfo(targetDir).fileName().isEmpty()
        ? targetDir
        : QFileInfo(targetDir).fileName();
    statusBar()->showMessage(
        tr("Exported %1 PNG image(s) to %2").arg(savedCount).arg(dirLabel),
        5000);
}

void MainWindow::on_btnOpenPalette_clicked()
{
    const QString fileName = QFileDialog::getOpenFileName(
        this,
        tr("Open Amiga Palette File"),
        m_lastDir,
        tr("All Files (*);;Palette Files (*.pal *.cmap *.col *.bin)"));

    if (fileName.isEmpty()) {
        return;
    }

    loadPaletteFile(fileName);
}

void MainWindow::on_btnExportPalette_clicked()
{
    const AmigaPalette &pal = activePalette();
    if (pal.isEmpty()) {
        return;
    }

    QString baseName = QStringLiteral("palette");
    if (!m_paletteFilePath.isEmpty()) {
        baseName = QFileInfo(m_paletteFilePath).completeBaseName();
    } else if (const RawDocumentTab *tab = currentTab()) {
        baseName = QFileInfo(tab->filePath()).completeBaseName();
    }

    const QString suggestedPath = m_lastDir.isEmpty()
        ? (baseName + QStringLiteral(".gpl"))
        : (m_lastDir + QLatin1Char('/') + baseName + QStringLiteral(".gpl"));

    const QString gplFilter = tr("GIMP Palette (*.gpl)");
    const QString actFilter = tr("Adobe Color Table (*.act)");
    const QString palFilter = tr("Amiga 12-bit OCS/ECS Palette (*.pal)");
    QString selectedFilter = gplFilter;

    QString fileName = QFileDialog::getSaveFileName(
        this,
        tr("Export Palette"),
        suggestedPath,
        gplFilter + QStringLiteral(";;") + actFilter + QStringLiteral(";;") + palFilter,
        &selectedFilter);

    if (fileName.isEmpty()) {
        return;
    }

    QByteArray output;
    const QString suffix = QFileInfo(fileName).suffix().toLower();
    if (suffix == QStringLiteral("act") || (suffix.isEmpty() && selectedFilter == actFilter)) {
        if (suffix.isEmpty()) {
            fileName += QStringLiteral(".act");
        }
        output = AmigaDecoder::exportActPalette(pal);
    } else if (suffix == QStringLiteral("pal") || (suffix.isEmpty() && selectedFilter == palFilter)) {
        if (suffix.isEmpty()) {
            fileName += QStringLiteral(".pal");
        }
        output = AmigaDecoder::exportOcsEcsPalette(pal);
    } else {
        if (suffix.isEmpty()) {
            fileName += QStringLiteral(".gpl");
        }
        output = AmigaDecoder::exportGimpPalette(pal, QFileInfo(fileName).completeBaseName());
    }

    QFile file(fileName);
    if (!file.open(QIODevice::WriteOnly)) {
        QMessageBox::warning(
            this,
            tr("Failed to Export Palette"),
            tr("Could not write \"%1\": %2").arg(fileName, file.errorString()));
        return;
    }

    if (file.write(output) != output.size()) {
        QMessageBox::warning(
            this,
            tr("Failed to Export Palette"),
            tr("Could not finish writing \"%1\": %2").arg(fileName, file.errorString()));
        return;
    }

    m_lastDir = QFileInfo(fileName).absolutePath();
    statusBar()->showMessage(
        tr("Exported palette to %1 (%2 bytes)")
            .arg(QFileInfo(fileName).fileName())
            .arg(output.size()),
        5000);
}

void MainWindow::on_btnApplyPaletteAll_clicked()
{
    const AmigaPalette pal = activePalette();
    if (pal.isEmpty()) {
        return;
    }

    m_defaultPalette = pal;
    const int count = tabCount();
    for (int i = 0; i < count; ++i) {
        if (RawDocumentTab *tab = tabAt(i)) {
            tab->setAmigaPalette(pal);
        }
    }

    statusBar()->showMessage(tr("Applied active palette to all %1 open tab(s).").arg(count), 4000);
}

void MainWindow::on_btnAutoDetect_clicked()
{
    RawDocumentTab *tab = currentTab();
    if (tab == nullptr) {
        return;
    }

    tab->applyAutoDetect();
    syncUiFromCurrentTab();
}

void MainWindow::on_comboBoxResolution_currentIndexChanged(int index)
{
    RawDocumentTab *tab = currentTab();
    if (tab == nullptr || index < 0) {
        return;
    }

    tab->setSelectedCandidateIndex(index);
    ui->btnSaveImage->setEnabled(!tab->decodedImage().isNull());
    updateStatusSummary();
}

void MainWindow::on_spinBoxPlane_valueChanged(int planes)
{
    if (m_defaultPalette.isDefault) {
        m_defaultPalette = AmigaDecoder::defaultGrayscalePalette(planes);
    }

    if (RawDocumentTab *tab = currentTab()) {
        tab->setPlanes(planes);
        syncUiFromCurrentTab();
    } else {
        updatePaletteView();
    }
}

void MainWindow::on_comboBoxLayout_currentIndexChanged(int)
{
    if (RawDocumentTab *tab = currentTab()) {
        const auto layout = static_cast<PlanarLayout>(ui->comboBoxLayout->currentData().toInt());
        tab->setLayout(layout);
        updateStatusSummary();
    }
}

void MainWindow::on_checkBoxTransparent0_toggled(bool checked)
{
    if (RawDocumentTab *tab = currentTab()) {
        tab->setTransparentColor0(checked);
    }
}

void MainWindow::on_checkBoxWordAligned_toggled(bool checked)
{
    if (RawDocumentTab *tab = currentTab()) {
        tab->setWordAlignedOnly(checked);
        syncUiFromCurrentTab();
    }
}

void MainWindow::on_comboBoxZoom_currentIndexChanged(int)
{
    if (RawDocumentTab *tab = currentTab()) {
        tab->setZoomFactor(ui->comboBoxZoom->currentData().toInt());
    }
}

void MainWindow::on_checkBoxGrid_toggled(bool checked)
{
    if (RawDocumentTab *tab = currentTab()) {
        tab->setShowGrid(checked);
    }
}

void MainWindow::on_checkBoxCheckerboard_toggled(bool checked)
{
    if (RawDocumentTab *tab = currentTab()) {
        tab->setShowCheckerboard(checked);
    }
}

void MainWindow::onCurrentDocumentTabChanged(RawDocumentTab *tab)
{
    m_inspectorLabel->clear();
    if (tab != nullptr) {
        ui->stackedDocuments->setCurrentWidget(tab);
    } else {
        ui->stackedDocuments->setCurrentWidget(ui->pageEmpty);
    }
    syncUiFromCurrentTab();
}

void MainWindow::onTabCloseRequested(int row)
{
    RawDocumentTab *tab = tabAt(row);
    if (tab == nullptr) {
        return;
    }

    ui->documentTabBar->removeDocumentTab(row);
    ui->stackedDocuments->removeWidget(tab);
    tab->deleteLater();

    m_inspectorLabel->clear();
    updateDocumentStackVisibility();
    syncUiFromCurrentTab();
}

void MainWindow::closeCurrentTab()
{
    const int row = ui->documentTabBar->currentRow();
    if (row >= 0) {
        onTabCloseRequested(row);
    }
}

void MainWindow::onImagePixelHovered(int x, int y)
{
    const RawDocumentTab *tab = currentTab();
    if (tab == nullptr || tab->decodedImage().isNull() ||
        x < 0 || y < 0 || x >= tab->imageWidth() || y >= tab->imageHeight()) {
        m_inspectorLabel->clear();
        return;
    }

    const int flatIndex = y * tab->imageWidth() + x;
    const auto &indices = tab->decodedIndices();
    if (flatIndex < 0 || flatIndex >= indices.size()) {
        m_inspectorLabel->clear();
        return;
    }

    const int colorIndex = indices.at(flatIndex);
    const QRgb pixel = tab->decodedImage().pixel(x, y);
    const QString rgbHex = QColor(qRed(pixel), qGreen(pixel), qBlue(pixel)).name(QColor::HexRgb).toUpper();
    const QString amigaHex = AmigaDecoder::formatAmiga12BitHex(pixel);
    const QString alphaNote = (qAlpha(pixel) == 0) ? tr(" | Transparent") : QString();

    m_inspectorLabel->setText(
        tr("(%1, %2) | Index #%3 | %4 | Amiga %5%6")
            .arg(x)
            .arg(y)
            .arg(colorIndex)
            .arg(rgbHex)
            .arg(amigaHex)
            .arg(alphaNote));
}

void MainWindow::onInspectorCleared()
{
    m_inspectorLabel->clear();
}

void MainWindow::onZoomStepRequested(int delta)
{
    const int count = ui->comboBoxZoom->count();
    if (count <= 0) {
        return;
    }
    const int nextIndex = std::clamp(ui->comboBoxZoom->currentIndex() + delta, 0, count - 1);
    ui->comboBoxZoom->setCurrentIndex(nextIndex);
}

void MainWindow::onPaletteColorClicked(int index)
{
    AmigaPalette &pal = activePalette();
    if (index < 0 || index >= pal.colors.size()) {
        return;
    }

    const QRgb current = pal.colors.at(index);
    const QColor chosen = QColorDialog::getColor(
        QColor(qRed(current), qGreen(current), qBlue(current)),
        this,
        tr("Edit Palette Color #%1").arg(index));

    if (!chosen.isValid()) {
        return;
    }

    pal.colors[index] = qRgb(chosen.red(), chosen.green(), chosen.blue());
    pal.isDefault = false;
    pal.description = tr("%1 colors (edited)").arg(pal.size());

    if (RawDocumentTab *tab = currentTab()) {
        tab->renderImage();
    }
    updatePaletteView();
}

void MainWindow::onPaletteColorHovered(int index)
{
    const AmigaPalette &pal = activePalette();
    if (index < 0 || index >= pal.colors.size()) {
        m_inspectorLabel->clear();
        return;
    }

    const QRgb c = pal.colors.at(index);
    const QString rgbHex = QColor(qRed(c), qGreen(c), qBlue(c)).name(QColor::HexRgb).toUpper();
    const QString amigaHex = AmigaDecoder::formatAmiga12BitHex(c);

    m_inspectorLabel->setText(
        tr("Palette #%1 | %2 | Amiga %3 (click to edit)")
            .arg(index)
            .arg(rgbHex)
            .arg(amigaHex));
}

void MainWindow::onGeneralFilesDropped(const QStringList &filePaths)
{
    QStringList rawFiles;
    QString paletteFile;

    for (const QString &path : filePaths) {
        if (isLikelyPaletteFile(path)) {
            paletteFile = path;
        } else {
            rawFiles.push_back(path);
        }
    }

    if (!paletteFile.isEmpty()) {
        loadPaletteFile(paletteFile);
    }
    for (const QString &rawPath : rawFiles) {
        openRawFileInTab(rawPath);
    }
}

void MainWindow::onPaletteFilesDropped(const QStringList &filePaths)
{
    if (!filePaths.isEmpty()) {
        loadPaletteFile(filePaths.first());
    }
}

void MainWindow::syncUiFromCurrentTab()
{
    const RawDocumentTab *tab = currentTab();
    const bool hasTab = (tab != nullptr);

    if (hasTab) {
        {
            const QSignalBlocker b(ui->spinBoxPlane);
            ui->spinBoxPlane->setValue(tab->planes());
        }
        {
            const QSignalBlocker b(ui->comboBoxLayout);
            const int idx = ui->comboBoxLayout->findData(static_cast<int>(tab->layout()));
            if (idx >= 0) {
                ui->comboBoxLayout->setCurrentIndex(idx);
            }
        }
        {
            const QSignalBlocker b(ui->checkBoxTransparent0);
            ui->checkBoxTransparent0->setChecked(tab->transparentColor0());
        }
        {
            const QSignalBlocker b(ui->checkBoxWordAligned);
            ui->checkBoxWordAligned->setChecked(tab->wordAlignedOnly());
        }
        {
            const QSignalBlocker b(ui->comboBoxZoom);
            const int idx = ui->comboBoxZoom->findData(tab->zoomFactor());
            if (idx >= 0) {
                ui->comboBoxZoom->setCurrentIndex(idx);
            }
        }
        {
            const QSignalBlocker b(ui->checkBoxGrid);
            ui->checkBoxGrid->setChecked(tab->showGrid());
        }
        {
            const QSignalBlocker b(ui->checkBoxCheckerboard);
            ui->checkBoxCheckerboard->setChecked(tab->showCheckerboard());
        }

        repopulateResolutionCombo(tab);
        ui->btnSaveImage->setEnabled(!tab->decodedImage().isNull());
    } else {
        {
            const QSignalBlocker b(ui->comboBoxResolution);
            ui->comboBoxResolution->clear();
        }
        ui->comboBoxResolution->setEnabled(false);
        ui->btnAutoDetect->setEnabled(false);
        ui->btnSaveImage->setEnabled(false);
    }

    ui->btnApplyPaletteAll->setEnabled(tabCount() > 1);
    updateSaveAllButtonState();
    updatePaletteView();
    updateStatusSummary();
}

void MainWindow::updateSaveAllButtonState()
{
    bool hasAnySaveable = false;
    for (int i = 0; i < tabCount(); ++i) {
        if (const RawDocumentTab *tab = tabAt(i); tab != nullptr && !tab->decodedImage().isNull()) {
            hasAnySaveable = true;
            break;
        }
    }
    ui->btnSaveAllImages->setEnabled(hasAnySaveable);
}

void MainWindow::repopulateResolutionCombo(const RawDocumentTab *tab)
{
    const QSignalBlocker blocker(ui->comboBoxResolution);
    ui->comboBoxResolution->clear();

    if (tab == nullptr) {
        ui->comboBoxResolution->setEnabled(false);
        ui->btnAutoDetect->setEnabled(false);
        return;
    }

    for (const auto &c : tab->candidates()) {
        const qint64 pixels = static_cast<qint64>(c.width) * c.height;
        ui->comboBoxResolution->addItem(
            tr("%1 × %2 (%3 px)").arg(c.width).arg(c.height).arg(pixels));
    }

    const bool hasCandidates = !tab->candidates().isEmpty();
    ui->comboBoxResolution->setEnabled(hasCandidates);
    ui->btnAutoDetect->setEnabled(hasCandidates);

    if (hasCandidates && tab->selectedCandidateIndex() >= 0 &&
        tab->selectedCandidateIndex() < ui->comboBoxResolution->count()) {
        ui->comboBoxResolution->setCurrentIndex(tab->selectedCandidateIndex());
    }
}

void MainWindow::updatePaletteView()
{
    const AmigaPalette &pal = activePalette();
    ui->paletteWidget->setAmigaPalette(pal);
    ui->labelPaletteInfo->setText(pal.description);
    ui->btnExportPalette->setEnabled(!pal.isEmpty());
}

void MainWindow::updateDocumentStackVisibility()
{
    const int count = tabCount();
    ui->labelTabsHeader->setText(tr("Open Files (%1)").arg(count));
    ui->btnApplyPaletteAll->setEnabled(count > 1);

    if (RawDocumentTab *tab = currentTab()) {
        ui->stackedDocuments->setCurrentWidget(tab);
    } else {
        ui->stackedDocuments->setCurrentWidget(ui->pageEmpty);
    }
}

void MainWindow::updateStatusSummary()
{
    const RawDocumentTab *tab = currentTab();
    if (tab == nullptr) {
        statusBar()->showMessage(tr("Ready — open or drop Amiga RAW images (multiple files open in vertical tabs)."));
        return;
    }

    if (tab->candidates().isEmpty()) {
        statusBar()->showMessage(
            tr("%1 | No valid resolutions for %2 bytes with %3 bitplane(s).")
                .arg(tab->fileName())
                .arg(tab->rawData().size())
                .arg(tab->planes()));
        return;
    }

    const QString layoutName =
        (tab->layout() == PlanarLayout::Interleaved) ? tr("Interleaved") : tr("Non-Interleaved");
    const qint64 totalBits = tab->rawData().size() * 8;
    const QString remainderNote =
        (totalBits % tab->planes() != 0)
            ? tr(" [warning: bit size not divisible by %1]").arg(tab->planes())
            : QString();
    const QString fallbackNote =
        tab->fellBackToUnfiltered()
            ? tr(" (no 16px-aligned divisors; showing all widths)")
            : QString();

    statusBar()->showMessage(
        tr("[%1/%2] %3 | %4 bytes | %5×%6 | %7 plane(s) (%8 colors) | %9%10%11")
            .arg(ui->documentTabBar->currentRow() + 1)
            .arg(tabCount())
            .arg(tab->fileName())
            .arg(tab->rawData().size())
            .arg(tab->imageWidth())
            .arg(tab->imageHeight())
            .arg(tab->planes())
            .arg(1 << tab->planes())
            .arg(layoutName)
            .arg(remainderNote)
            .arg(fallbackNote));
}
