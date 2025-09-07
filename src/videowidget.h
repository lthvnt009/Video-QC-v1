// src/videowidget.h (v2.3 - Sửa lỗi build sau khi xóa Preview)
#ifndef VIDEOWIDGET_H
#define VIDEOWIDGET_H

#include <QWidget>
#include <QThread>
#include <QStandardItemModel>
#include "types.h"

// Forward declarations
class QTreeView;
class QCheckBox;
class QLineEdit;
class QPushButton;
class QProgressBar;
class QLabel;
class VideoProcessor;
class QDragEnterEvent;
class QDropEvent;
class QStackedWidget;

class VideoWidget : public QWidget
{
    Q_OBJECT

public:
    explicit VideoWidget(QWidget *parent = nullptr);
    ~VideoWidget();

signals:
    void startAnalysis(const QString &filePath, const QVariantMap &settings);
    void stopAnalysisRequested();

public slots:
    void openFile(const QString &path);

protected:
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private slots:
    void handleAnalysisStarted();
    void updateStatus(const QString &status);
    void updateProgress(int value, int max);
    void handleResults(const QList<AnalysisResult> &results);
    void handleAnalysisFinished();
    void handleAnalysisStopped();
    void handleError(const QString &error);
    void onSelectFileClicked();
    void onAnalyzeClicked();
    void onStopClicked();
    void onExportTxt();
    void onCopyToClipboard();
    void onSettingsClicked();

private:
    void setupUI();
    void setupConnections();
    void loadSettings();
    void saveSettings();
    void openSettingsDialog();

    // UI Elements
    QLineEdit *videoPathEdit;
    QCheckBox *detectBlackFramesCheck, *detectBlackBordersCheck, *detectOrphanFramesCheck;
    QLineEdit *borderTopEdit, *borderBottomEdit, *borderLeftEdit, *borderRightEdit;
    QLineEdit *orphanFrameThreshEdit;
    QPushButton *analyzeButton, *stopButton, *exportTxtButton, *copyButton, *settingsButton;
    QStackedWidget *analysisButtonStack;
    QTreeView *resultsTreeView;
    QStandardItemModel *resultsModel;
    QProgressBar *progressBar;
    QLabel *statusLabel;

    // Backend
    QThread *analysisThread;
    VideoProcessor *videoProcessor;

    // Settings
    double m_sceneThreshold;
    bool m_useHwAccel;
    QString m_hwAccelType;
    double m_blackFrameThreshold;
    double m_blackBorderPixelThreshold;

    // State
    QString currentVideoPath;
    QList<AnalysisResult> currentResults;
    bool m_analysisError = false;
    bool m_isAnalysisInProgress = false;
};

#endif // VIDEOWIDGET_H
