#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include "amigadecoder.h"
#include "rawdocumenttab.h"

#include <QMainWindow>
#include <QString>
#include <QStringList>

#include <memory>

class QCloseEvent;
class QDragEnterEvent;
class QDropEvent;
class QLabel;

namespace Ui {
class MainWindow;
}

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private slots:
    void on_btnOpenRAWImage_clicked();
    void on_btnSaveImage_clicked();
    void on_btnSaveAllImages_clicked();
    void on_btnOpenPalette_clicked();
    void on_btnExportPalette_clicked();
    void on_btnApplyPaletteAll_clicked();
    void on_btnAutoDetect_clicked();
    void on_comboBoxResolution_currentIndexChanged(int index);
    void on_spinBoxPlane_valueChanged(int planes);
    void on_comboBoxLayout_currentIndexChanged(int index);
    void on_checkBoxTransparent0_toggled(bool checked);
    void on_checkBoxWordAligned_toggled(bool checked);
    void on_comboBoxZoom_currentIndexChanged(int index);
    void on_checkBoxGrid_toggled(bool checked);
    void on_checkBoxCheckerboard_toggled(bool checked);

    void onCurrentDocumentTabChanged(RawDocumentTab *tab);
    void onTabCloseRequested(int row);
    void closeCurrentTab();

    void onImagePixelHovered(int x, int y);
    void onInspectorCleared();
    void onZoomStepRequested(int delta);
    void onPaletteColorClicked(int index);
    void onPaletteColorHovered(int index);
    void onGeneralFilesDropped(const QStringList &filePaths);
    void onPaletteFilesDropped(const QStringList &filePaths);

private:
    RawDocumentTab *currentTab() const;
    RawDocumentTab *tabAt(int row) const;
    int tabCount() const;
    int findOpenTabIndex(const QString &filePath) const;

    rawosaurus::AmigaPalette &activePalette();
    const rawosaurus::AmigaPalette &activePalette() const;
    RawDocumentTab::InitialSettings currentInitialSettings() const;

    bool openRawFileInTab(const QString &fileName);
    bool loadPaletteFile(const QString &fileName);
    static bool isLikelyPaletteFile(const QString &fileName);

    void loadSettings();
    void saveSettings() const;

    void syncUiFromCurrentTab();
    void repopulateResolutionCombo(const RawDocumentTab *tab);
    void updateSaveAllButtonState();
    void updatePaletteView();
    void updateDocumentStackVisibility();
    void updateStatusSummary();

    std::unique_ptr<Ui::MainWindow> ui;
    QLabel *m_inspectorLabel = nullptr;

    QString m_paletteFilePath;
    QString m_lastDir;

    rawosaurus::AmigaPalette m_defaultPalette;
};

#endif // MAINWINDOW_H
