// src/videowidget.cpp (v3.6 - Sửa lỗi build sau khi xóa Preview)
#include "videowidget.h"
#include "videoprocessor.h"
#include "ffmpeg_updater.h"

#include <QApplication>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QGroupBox>
#include <QCheckBox>
#include <QLineEdit>
#include <QPushButton>
#include <QTreeView>
#include <QStandardItemModel>
#include <QProgressBar>
#include <QLabel>
#include <QFileDialog>
#include <QMessageBox>
#include <QHeaderView>
#include <QSettings>
#include <QClipboard>
#include <QTextStream>
#include <QStringConverter>
#include <QDialog>
#include <QDialogButtonBox>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QComboBox>
#include <QTabWidget>
#include <QGridLayout>
#include <QStyle>
#include <utility>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QUrl>
#include <QDebug>
#include <QStackedWidget>

const QString APP_VERSION = "1.0";

VideoWidget::VideoWidget(QWidget *parent)
    : QWidget(parent)
{
    qRegisterMetaType<AnalysisResult>("AnalysisResult");
    qRegisterMetaType<QList<AnalysisResult>>("QList<AnalysisResult>");

    setAcceptDrops(true);
    setupUI();
    analysisThread = new QThread(this);
    videoProcessor = new VideoProcessor();
    videoProcessor->moveToThread(analysisThread);
    setupConnections();
    analysisThread->start();
    loadSettings();
}

VideoWidget::~VideoWidget()
{
    saveSettings();

    if(analysisThread->isRunning()) {
        qInfo() << "Yêu cầu luồng phân tích kết thúc...";
        emit stopAnalysisRequested();
        analysisThread->quit();
        if (!analysisThread->wait(3000)) {
            qWarning() << "Luồng phân tích không thể kết thúc một cách bình thường. Buộc phải chấm dứt.";
            analysisThread->terminate();
            analysisThread->wait();
        }
    }
    delete videoProcessor;
}

void VideoWidget::setupUI()
{
    // --- Giao diện chính (không còn chia đôi) ---
    QVBoxLayout *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(10, 10, 10, 10);

    QGroupBox *fileBox = new QGroupBox("Đường dẫn (Kéo-thả file vào đây)");
    QHBoxLayout *fileLayout = new QHBoxLayout;
    videoPathEdit = new QLineEdit;
    videoPathEdit->setPlaceholderText("Chưa chọn file video nào");
    videoPathEdit->setReadOnly(true);
    QPushButton *selectFileButton = new QPushButton("Chọn...");
    selectFileButton->setObjectName("selectFileButton");
    fileLayout->addWidget(videoPathEdit);
    fileLayout->addWidget(selectFileButton);
    fileBox->setLayout(fileLayout);
    
    QGroupBox *configBox = new QGroupBox("Cấu hình");
    configBox->setToolTip("Các bộ lọc và ngưỡng để phát hiện lỗi trong video.");
    QVBoxLayout *configVLayout = new QVBoxLayout(configBox);
    QGroupBox *filterBox = new QGroupBox("Bộ lọc phát hiện lỗi");
    QHBoxLayout *filterLayout = new QHBoxLayout(filterBox);
    detectBlackFramesCheck = new QCheckBox("Frame Đen");
    detectBlackFramesCheck->setToolTip("Phát hiện các khoảng thời gian video tối hoàn toàn (đen).");
    detectBlackBordersCheck = new QCheckBox("Viền Đen");
    detectBlackBordersCheck->setToolTip("Phát hiện các viền đen (letterbox/pillarbox) xuất hiện trong video.");
    detectOrphanFramesCheck = new QCheckBox("Frame Dư");
    detectOrphanFramesCheck->setToolTip("Phát hiện các cảnh có thời lượng cực ngắn, có thể là do lỗi cắt video.");
    filterLayout->addWidget(detectBlackFramesCheck);
    filterLayout->addWidget(detectBlackBordersCheck);
    filterLayout->addWidget(detectOrphanFramesCheck);
    filterLayout->addStretch();
    QGroupBox *threshBox = new QGroupBox("Ngưỡng phát hiện");
    QFormLayout *threshLayout = new QFormLayout(threshBox);
    QWidget *borderWidget = new QWidget();
    QHBoxLayout *borderLayout = new QHBoxLayout(borderWidget);
    borderLayout->setContentsMargins(0,0,0,0);
    QDoubleValidator* doubleValidator = new QDoubleValidator(0, 100, 2, this);
    doubleValidator->setNotation(QDoubleValidator::StandardNotation);
    borderTopEdit = new QLineEdit();
    borderTopEdit->setValidator(doubleValidator);
    borderBottomEdit = new QLineEdit();
    borderBottomEdit->setValidator(doubleValidator);
    borderLeftEdit = new QLineEdit();
    borderLeftEdit->setValidator(doubleValidator);
    borderRightEdit = new QLineEdit();
    borderRightEdit->setValidator(doubleValidator);
    borderLayout->addWidget(new QLabel("Trên:"));
    borderLayout->addWidget(borderTopEdit);
    borderLayout->addWidget(new QLabel("Dưới:"));
    borderLayout->addWidget(borderBottomEdit);
    borderLayout->addWidget(new QLabel("Trái:"));
    borderLayout->addWidget(borderLeftEdit);
    borderLayout->addWidget(new QLabel("Phải:"));
    borderLayout->addWidget(borderRightEdit);
    orphanFrameThreshEdit = new QLineEdit();
    orphanFrameThreshEdit->setValidator(new QIntValidator(1, 999, this));
    orphanFrameThreshEdit->setFixedWidth(50);
    QLabel* borderLabel = new QLabel("Viền Đen > (%):");
    borderLabel->setToolTip("Phát hiện lỗi nếu viền đen chiếm tỉ lệ lớn hơn giá trị này so với chiều cao/rộng của video.\nNhập giá trị phần trăm (ví dụ: 0.2 cho 0.2%).");
    threshLayout->addRow(borderLabel, borderWidget);
    QLabel* orphanLabel = new QLabel("Cảnh ngắn <= (frames):");
    orphanLabel->setToolTip("Phát hiện lỗi nếu một cảnh có số frame nhỏ hơn hoặc bằng giá trị này.\nVí dụ: 5 frame.");
    threshLayout->addRow(orphanLabel, orphanFrameThreshEdit);
    configVLayout->addWidget(filterBox);
    configVLayout->addWidget(threshBox);

    analyzeButton = new QPushButton("BẮT ĐẦU PHÂN TÍCH");
    analyzeButton->setStyleSheet("font-weight: bold; padding: 2px 8px;");

    stopButton = new QPushButton("DỪNG PHÂN TÍCH");
    stopButton->setStyleSheet("background-color: #d9534f; color: white; font-weight: bold; padding: 2px 8px; border-radius: 3px;");
    stopButton->setToolTip("Hủy bỏ quá trình phân tích hiện tại.");

    analysisButtonStack = new QStackedWidget;
    analysisButtonStack->addWidget(analyzeButton);
    analysisButtonStack->addWidget(stopButton);
    analysisButtonStack->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    QHBoxLayout *progressLayout = new QHBoxLayout;
    statusLabel = new QLabel("Sẵn sàng");
    progressBar = new QProgressBar;
    progressLayout->addWidget(statusLabel);
    progressLayout->addWidget(progressBar);
    
    QGroupBox *resultsBox = new QGroupBox("Kết quả");
    QVBoxLayout *resultsLayout = new QVBoxLayout;
    resultsTreeView = new QTreeView;
    resultsModel = new QStandardItemModel(0, 4, this);
    resultsModel->setHorizontalHeaderLabels({"Timecode", "Thời lượng", "Loại lỗi", "Chi tiết"});
    resultsTreeView->setModel(resultsModel);
    resultsTreeView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    resultsTreeView->header()->setSectionResizeMode(0, QHeaderView::Interactive);
    resultsTreeView->header()->setSectionResizeMode(1, QHeaderView::Interactive);
    resultsTreeView->header()->setSectionResizeMode(2, QHeaderView::Interactive);
    resultsTreeView->header()->setSectionResizeMode(3, QHeaderView::Stretch);
    resultsTreeView->header()->setStretchLastSection(true);
    resultsLayout->addWidget(resultsTreeView);
    resultsBox->setLayout(resultsLayout);
    
    QHBoxLayout *bottomButtonsLayout = new QHBoxLayout;
    settingsButton = new QPushButton("⚙️");
    settingsButton->setToolTip("Mở cài đặt nâng cao");
    settingsButton->setFixedSize(32, 32);
    settingsButton->setStyleSheet("QPushButton { font-size: 16pt; border-radius: 4px; } QPushButton:hover { background-color: #f0f0f0; border: 1px solid #ccc; }");

    exportTxtButton = new QPushButton("Xuất TXT");
    copyButton = new QPushButton("Sao chép vào Clipboard");
    bottomButtonsLayout->addWidget(settingsButton);
    bottomButtonsLayout->addStretch();
    bottomButtonsLayout->addWidget(exportTxtButton);
    bottomButtonsLayout->addWidget(copyButton);
    
    mainLayout->addWidget(fileBox);
    mainLayout->addWidget(configBox);
    mainLayout->addWidget(analysisButtonStack);
    mainLayout->addLayout(progressLayout);
    mainLayout->addWidget(resultsBox, 1); // Cho phép bảng kết quả co giãn
    mainLayout->addLayout(bottomButtonsLayout);
}

void VideoWidget::setupConnections()
{
    auto selectFileButton = findChild<QPushButton*>("selectFileButton");
    if (selectFileButton) {
        connect(selectFileButton, &QPushButton::clicked, this, &VideoWidget::onSelectFileClicked);
    }

    connect(analyzeButton, &QPushButton::clicked, this, &VideoWidget::onAnalyzeClicked);
    connect(stopButton, &QPushButton::clicked, this, &VideoWidget::onStopClicked);
    connect(settingsButton, &QPushButton::clicked, this, &VideoWidget::onSettingsClicked);
    connect(exportTxtButton, &QPushButton::clicked, this, &VideoWidget::onExportTxt);
    connect(copyButton, &QPushButton::clicked, this, &VideoWidget::onCopyToClipboard);

    connect(this, &VideoWidget::startAnalysis, videoProcessor, &VideoProcessor::doWork);
    connect(this, &VideoWidget::stopAnalysisRequested, videoProcessor, &VideoProcessor::requestStop, Qt::DirectConnection);
    connect(videoProcessor, &VideoProcessor::analysisStarted, this, &VideoWidget::handleAnalysisStarted);
    connect(videoProcessor, &VideoProcessor::statusUpdated, this, &VideoWidget::updateStatus, Qt::QueuedConnection);
    connect(videoProcessor, &VideoProcessor::progressUpdated, this, &VideoWidget::updateProgress, Qt::QueuedConnection);
    connect(videoProcessor, &VideoProcessor::resultsReady, this, &VideoWidget::handleResults, Qt::QueuedConnection);
    connect(videoProcessor, &VideoProcessor::analysisFinished, this, &VideoWidget::handleAnalysisFinished, Qt::QueuedConnection);
    connect(videoProcessor, &VideoProcessor::analysisStopped, this, &VideoWidget::handleAnalysisStopped, Qt::QueuedConnection);
    connect(videoProcessor, &VideoProcessor::errorOccurred, this, &VideoWidget::handleError, Qt::QueuedConnection);
}

void VideoWidget::dragEnterEvent(QDragEnterEvent *event) { if (event->mimeData()->hasUrls()) { event->acceptProposedAction(); } }
void VideoWidget::dropEvent(QDropEvent *event) { if (event->mimeData()->hasUrls()) { const QList<QUrl> urls = event->mimeData()->urls(); if (!urls.isEmpty()) { openFile(urls.first().toLocalFile()); } } }

void VideoWidget::openSettingsDialog()
{
    QDialog settingsDialog(this);
    settingsDialog.setWindowTitle("Cài đặt nâng cao");
    settingsDialog.setMinimumWidth(550);

    QVBoxLayout *mainLayout = new QVBoxLayout(&settingsDialog);
    QTabWidget *tabWidget = new QTabWidget();

    QWidget *aboutTab = new QWidget();
    QVBoxLayout *aboutLayout = new QVBoxLayout(aboutTab);
    QLabel *aboutLabel = new QLabel(
        QString("<b>QC Video v%1</b><br><br>"
                "Đây là công cụ hỗ trợ kiểm tra chất lượng (Quality Control) cho video, được phát triển bằng C++/Qt/FFmpeg/OpenCV.<br><br>"
                "<b>Các tính năng chính:</b><br>"
                "<ul>"
                "<li>Phát hiện các đoạn video đen (Black Frames).</li>"
                "<li>Phát hiện viền đen ở các cạnh (Black Borders / Letterbox).</li>"
                "<li>Phát hiện các cảnh quá ngắn (Orphan Frames / Flash Frames).</li>"
                "<li>Hỗ trợ tăng tốc giải mã video bằng phần cứng (GPU).</li>"
                "<li>Phân tích đa luồng, không làm treo giao diện.</li>"
                "</ul>"
                "Kéo-thả file video vào cửa sổ để bắt đầu."
               ).arg(APP_VERSION)
    );
    aboutLabel->setWordWrap(true);
    aboutLayout->addWidget(aboutLabel);
    aboutLayout->addStretch();

    QWidget *analysisTab = new QWidget();
    analysisTab->setToolTip("Các tùy chọn ảnh hưởng đến độ chính xác của việc phân tích lỗi.");
    QFormLayout *analysisLayout = new QFormLayout(analysisTab);
    QDoubleSpinBox* sceneDetectThreshSpinBox = new QDoubleSpinBox(&settingsDialog);
    sceneDetectThreshSpinBox->setRange(0.0, 100.0);
    sceneDetectThreshSpinBox->setSuffix(" %");
    sceneDetectThreshSpinBox->setValue(m_sceneThreshold);
    QLabel *sceneLabel = new QLabel("Ngưỡng thay đổi cảnh:");
    sceneLabel->setToolTip(
        "Xác định mức độ thay đổi giữa 2 frame để được coi là một cảnh mới.\n"
        "Giá trị này dựa trên sự khác biệt về màu sắc (histogram correlation).\n\n"
        "- Giá trị càng THẤP, độ nhạy càng CAO (dễ phát hiện chuyển cảnh hơn).\n"
        "- Giá trị càng CAO, độ nhạy càng THẤP (chỉ phát hiện các thay đổi rất lớn).\n\n"
        "**Gợi ý:**\n"
        "- Video có nhiều cảnh cắt nhanh: 20-30%\n"
        "- Video thông thường: 30-50%\n"
        "- Video có ít thay đổi cảnh: 60-80%"
    );
    analysisLayout->addRow(sceneLabel, sceneDetectThreshSpinBox);
    QDoubleSpinBox* blackFrameThreshSpinBox = new QDoubleSpinBox(&settingsDialog);
    blackFrameThreshSpinBox->setRange(0.0, 255.0);
    blackFrameThreshSpinBox->setDecimals(1);
    blackFrameThreshSpinBox->setSingleStep(0.5);
    blackFrameThreshSpinBox->setValue(m_blackFrameThreshold);
    QLabel* blackFrameLabel = new QLabel("Ngưỡng độ sáng Frame Đen:");
    blackFrameLabel->setToolTip(
        "Giá trị độ sáng trung bình của pixel (0-255) để một frame được coi là đen.\n"
        "- Giá trị càng cao, càng dễ phát hiện các frame tối (nhưng có thể nhầm lẫn).\n"
        "- Giá trị mặc định: 5.0"
    );
    analysisLayout->addRow(blackFrameLabel, blackFrameThreshSpinBox);
    QDoubleSpinBox* blackBorderPixelThreshSpinBox = new QDoubleSpinBox(&settingsDialog);
    blackBorderPixelThreshSpinBox->setRange(0.0, 255.0);
    blackBorderPixelThreshSpinBox->setDecimals(1);
    blackBorderPixelThreshSpinBox->setSingleStep(0.5);
    blackBorderPixelThreshSpinBox->setValue(m_blackBorderPixelThreshold);
    QLabel* blackBorderPixelLabel = new QLabel("Ngưỡng độ sáng Viền Đen:");
    blackBorderPixelLabel->setToolTip(
        "Giá trị độ sáng của pixel (0-255) để được coi là một phần của viền đen.\n"
        "Hữu ích cho các video có viền không hoàn toàn đen (ví dụ: xám đậm).\n"
        "- Giá trị mặc định: 5.0"
    );
    analysisLayout->addRow(blackBorderPixelLabel, blackBorderPixelThreshSpinBox);
    
    QWidget *hwTab = new QWidget();
    QFormLayout *hwLayout = new QFormLayout(hwTab);
    QCheckBox* hwAccelCheck = new QCheckBox("Sử dụng tăng tốc phần cứng", &settingsDialog);
    hwAccelCheck->setChecked(m_useHwAccel);
    hwAccelCheck->setToolTip("Sử dụng GPU để tăng tốc quá trình giải mã video. Điều này giúp giảm tải cho CPU và tăng tốc độ phân tích tổng thể.\nYêu cầu driver card đồ họa được cài đặt đúng cách.");
    QComboBox* hwAccelTypeCombo = new QComboBox(&settingsDialog);
    hwAccelTypeCombo->addItems({"auto", "cuda", "qsv", "dxva2", "d3d11va", "amf", "opencl"});
    hwAccelTypeCombo->setCurrentText(m_hwAccelType);
    hwAccelTypeCombo->setToolTip(
        "Chọn phương pháp giải mã phù hợp với GPU của bạn.\n\n"
        "**Cách xác định:**\n"
        "1. Mở Task Manager (Ctrl+Shift+Esc).\n"
        "2. Chuyển sang tab 'Performance'.\n"
        "3. Nhìn vào tên GPU của bạn (ví dụ: NVIDIA GeForce RTX..., AMD Radeon RX..., Intel UHD Graphics...).\n\n"
        "**Lựa chọn tương ứng:**\n"
        "- **NVIDIA:** Chọn 'cuda' (ưu tiên) hoặc 'dxva2'/'d3d11va'.\n"
        "- **Intel:** Chọn 'qsv' (ưu tiên) hoặc 'dxva2'/'d3d11va'.\n"
        "- **AMD:** Chọn 'amf' (ưu tiên) hoặc 'dxva2'/'d3d11va'.\n"
        "- **auto:** Để chương trình tự động chọn. An toàn nhưng có thể không tối ưu.\n\n"
        "Nếu gặp lỗi, hãy thử lại với 'auto' hoặc tắt tính năng này."
    );
    hwLayout->addRow(hwAccelCheck);
    hwLayout->addRow("Phương pháp giải mã:", hwAccelTypeCombo);

    QWidget *utilsTab = new QWidget();
    QVBoxLayout *utilsLayout = new QVBoxLayout(utilsTab);
    QPushButton *updateFfmpegButton = new QPushButton("Cập nhật FFmpeg...");
    updateFfmpegButton->setToolTip("Tự động tải về và cài đặt phiên bản FFmpeg mới nhất.\nYÊU CẦU: file 7za.exe phải nằm cùng thư mục với ứng dụng.");
    connect(updateFfmpegButton, &QPushButton::clicked, this, [this, &settingsDialog](){
        FfmpegUpdater* updater = new FfmpegUpdater(&settingsDialog);
        updater->setAttribute(Qt::WA_DeleteOnClose);
        updater->checkVersionsAndStart();
    });
    utilsLayout->addWidget(updateFfmpegButton);
    utilsLayout->addStretch();

    tabWidget->addTab(aboutTab, "Giới thiệu");
    tabWidget->addTab(analysisTab, "Phân tích");
    tabWidget->addTab(hwTab, "Tăng tốc P.cứng");
    tabWidget->addTab(utilsTab, "Tiện ích");

    QDialogButtonBox *buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttonBox, &QDialogButtonBox::accepted, &settingsDialog, &QDialog::accept);
    connect(buttonBox, &QDialogButtonBox::rejected, &settingsDialog, &QDialog::reject);
    mainLayout->addWidget(tabWidget);
    mainLayout->addWidget(buttonBox);

    if (settingsDialog.exec() == QDialog::Accepted) {
        m_sceneThreshold = sceneDetectThreshSpinBox->value();
        m_blackFrameThreshold = blackFrameThreshSpinBox->value();
        m_blackBorderPixelThreshold = blackBorderPixelThreshSpinBox->value();
        m_useHwAccel = hwAccelCheck->isChecked();
        m_hwAccelType = hwAccelTypeCombo->currentText();
        saveSettings();
    }
}

void VideoWidget::openFile(const QString &path)
{
    currentVideoPath = path;
    videoPathEdit->setText(QDir::toNativeSeparators(path));
    statusLabel->setText("Đã chọn file. Sẵn sàng phân tích.");
    resultsModel->removeRows(0, resultsModel->rowCount());
    currentResults.clear();
    progressBar->setValue(0);
    progressBar->setMaximum(100);
}

void VideoWidget::onSelectFileClicked()
{
    QString p = QFileDialog::getOpenFileName(this, "Chọn file video", "", "Video Files (*.mp4 *.mov *.avi *.mkv);;All Files (*)");
    if (!p.isEmpty()) {
        openFile(p);
    }
}

void VideoWidget::onAnalyzeClicked()
{
    if (currentVideoPath.isEmpty()) {
        QMessageBox::warning(this, "Chưa chọn file", "Vui lòng chọn một file video để phân tích.");
        return;
    }
    
    if (m_isAnalysisInProgress) {
        QMessageBox::warning(this, "Đang xử lý", "Một quá trình phân tích khác đang chạy. Vui lòng đợi hoàn tất.");
        return;
    }
    
    m_analysisError = false;
    resultsModel->removeRows(0, resultsModel->rowCount());
    currentResults.clear();
    saveSettings();

    QVariantMap settings;
    settings["detectBlackFrames"] = detectBlackFramesCheck->isChecked();
    settings["detectBlackBorders"] = detectBlackBordersCheck->isChecked();
    settings["detectOrphanFrames"] = detectOrphanFramesCheck->isChecked();
    settings["borderTop"] = borderTopEdit->text().toDouble();
    settings["borderBottom"] = borderBottomEdit->text().toDouble();
    settings["borderLeft"] = borderLeftEdit->text().toDouble();
    settings["borderRight"] = borderRightEdit->text().toDouble();
    settings["orphanThreshold"] = orphanFrameThreshEdit->text().toInt();
    settings["sceneThreshold"] = m_sceneThreshold;
    settings["useHwAccel"] = m_useHwAccel;
    settings["hwAccelType"] = m_hwAccelType;
    settings["blackFrameThreshold"] = m_blackFrameThreshold;
    settings["blackBorderPixelThreshold"] = m_blackBorderPixelThreshold;

    emit startAnalysis(currentVideoPath, settings);
}

void VideoWidget::onStopClicked()
{
    if (m_isAnalysisInProgress) {
        statusLabel->setText("Đang yêu cầu dừng...");
        stopButton->setEnabled(false);
        emit stopAnalysisRequested();
    }
}

void VideoWidget::loadSettings()
{
    QSettings settings("MyCompany", "QCVideo");
    detectBlackFramesCheck->setChecked(settings.value("detectBlackFrames", true).toBool());
    detectBlackBordersCheck->setChecked(settings.value("detectBlackBorders", true).toBool());
    detectOrphanFramesCheck->setChecked(settings.value("detectOrphanFrames", true).toBool());
    borderTopEdit->setText(settings.value("borderTop", "0.2").toString());
    borderBottomEdit->setText(settings.value("borderBottom", "0.2").toString());
    borderLeftEdit->setText(settings.value("borderLeft", "0.2").toString());
    borderRightEdit->setText(settings.value("borderRight", "0.2").toString());
    orphanFrameThreshEdit->setText(settings.value("orphanThreshold", "5").toString());
    m_sceneThreshold = settings.value("sceneThreshold", 30.0).toDouble();
    m_useHwAccel = settings.value("useHwAccel", false).toBool();
    m_hwAccelType = settings.value("hwAccelType", "auto").toString();
    m_blackFrameThreshold = settings.value("blackFrameThreshold", 5.0).toDouble();
    m_blackBorderPixelThreshold = settings.value("blackBorderPixelThreshold", 5.0).toDouble();
}

void VideoWidget::saveSettings()
{
    QSettings settings("MyCompany", "QCVideo");
    settings.setValue("detectBlackFrames", detectBlackFramesCheck->isChecked());
    settings.setValue("detectBlackBorders", detectBlackBordersCheck->isChecked());
    settings.setValue("detectOrphanFrames", detectOrphanFramesCheck->isChecked());
    settings.setValue("borderTop", borderTopEdit->text());
    settings.setValue("borderBottom", borderBottomEdit->text());
    settings.setValue("borderLeft", borderLeftEdit->text());
    settings.setValue("borderRight", borderRightEdit->text());
    settings.setValue("orphanThreshold", orphanFrameThreshEdit->text());
    settings.setValue("sceneThreshold", m_sceneThreshold);
    settings.setValue("useHwAccel", m_useHwAccel);
    settings.setValue("hwAccelType", m_hwAccelType);
    settings.setValue("blackFrameThreshold", m_blackFrameThreshold);
    settings.setValue("blackBorderPixelThreshold", m_blackBorderPixelThreshold);
}

void VideoWidget::handleAnalysisStarted(){
    m_analysisError = false;
    m_isAnalysisInProgress = true;
    settingsButton->setEnabled(false);
    
    analysisButtonStack->setCurrentWidget(stopButton);
    stopButton->setEnabled(true);

    statusLabel->setText("Bắt đầu phân tích...");
    progressBar->setValue(0);
    progressBar->setMaximum(100);
}

void VideoWidget::updateStatus(const QString &status){ statusLabel->setText(status); }
void VideoWidget::updateProgress(int value, int max){ if (progressBar->maximum() != max) progressBar->setMaximum(max); progressBar->setValue(value); }

void VideoWidget::handleResults(const QList<AnalysisResult> &results){
    if (!m_isAnalysisInProgress) return;
    currentResults.append(results);
    std::sort(currentResults.begin(), currentResults.end(), [](const auto& a, const auto& b){ return a.startFrame < b.startFrame; });
    
    resultsModel->removeRows(0, resultsModel->rowCount());
    for (const auto &res : std::as_const(currentResults)) {
        QList<QStandardItem *> row;
        row.append(new QStandardItem(res.timecode));
        row.append(new QStandardItem(res.duration));
        row.append(new QStandardItem(res.errorType));
        row.append(new QStandardItem(res.details));
        resultsModel->appendRow(row);
    }
}

void VideoWidget::handleAnalysisFinished() {
    m_isAnalysisInProgress = false;
    settingsButton->setEnabled(true);

    analysisButtonStack->setCurrentWidget(analyzeButton);

    if (m_analysisError) {
        statusLabel->setText("Hoàn thành với lỗi.");
    } else {
        statusLabel->setText("Phân tích hoàn tất!");
        if (currentResults.isEmpty()) {
            QMessageBox::information(this, "Hoàn tất", "Quá trình phân tích đã hoàn tất.\nKhông tìm thấy lỗi nào với cấu hình hiện tại.");
        } else {
            QMessageBox::information(this, "Hoàn tất", QString("Quá trình phân tích đã hoàn tất.\nTìm thấy %1 lỗi.").arg(currentResults.count()));
        }
    }
}

void VideoWidget::handleAnalysisStopped()
{
    m_isAnalysisInProgress = false;
    settingsButton->setEnabled(true);

    analysisButtonStack->setCurrentWidget(analyzeButton);
    
    statusLabel->setText("Tác vụ đã được người dùng dừng.");
    progressBar->setValue(0);
}


void VideoWidget::handleError(const QString &error) {
    m_isAnalysisInProgress = false;
    m_analysisError = true;
    QMessageBox::critical(this, "Lỗi Phân Tích", error);
    
    settingsButton->setEnabled(true);
    analysisButtonStack->setCurrentWidget(analyzeButton);

    statusLabel->setText("Đã xảy ra lỗi nghiêm trọng!");
    progressBar->setValue(0);
}

void VideoWidget::onExportTxt() {
    if (currentResults.isEmpty()){ QMessageBox::warning(this, "Không có dữ liệu", "Không có dữ liệu để xuất."); return; }
    QString p = QFileDialog::getSaveFileName(this, "Lưu file Text", "", "Text Files (*.txt)");
    if (p.isEmpty()) return;
    QFile f(p);
    if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QTextStream out(&f);
        out.setEncoding(QStringConverter::Utf8);
        out << QString("%1\t%2\t%3\t%4\n").arg("Timecode", -15).arg("Thời lượng", -15).arg("Loại lỗi", -20).arg("Chi tiết");
        out << QString(80, '-') << "\n";
        for (const auto &res : std::as_const(currentResults)) {
            out << QString("%1\t%2\t%3\t%4\n").arg(res.timecode, -15).arg(res.duration, -15).arg(res.errorType, -20).arg(res.details);
        }
        f.close();
        QMessageBox::information(this, "Thành công", "Đã xuất file TXT thành công.");
    } else {
        QMessageBox::critical(this, "Lỗi", "Không thể lưu file TXT.");
    }
}

void VideoWidget::onCopyToClipboard() {
    if (currentResults.isEmpty()){ QMessageBox::warning(this, "Không có dữ liệu", "Không có dữ liệu để sao chép."); return; }
    QString s;
    QTextStream ss(&s);
    ss << "Timecode\tThời lượng\tLoại lỗi\tChi tiết\n";
    for (const auto &res : std::as_const(currentResults)) {
        ss << res.timecode << "\t" << res.duration << "\t" << res.errorType << "\t" << res.details << "\n";
    }
    QApplication::clipboard()->setText(s);
    QMessageBox::information(this, "Thành công", "Đã sao chép kết quả vào clipboard.");
}

void VideoWidget::onSettingsClicked() {
    openSettingsDialog();
}
