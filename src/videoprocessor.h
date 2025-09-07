// src/videoprocessor.h (v1.5 - Thêm chức năng Dừng)
#ifndef VIDEOPROCESSOR_H
#define VIDEOPROCESSOR_H

#include <QObject>
#include <QString>
#include <QVariantMap>
#include <QList>
#include <QPair>
#include <atomic>
#include "types.h"

// Forward-declare lớp Mat của OpenCV để tăng tốc độ biên dịch.
namespace cv {
    class Mat;
}

class VideoProcessor : public QObject
{
    Q_OBJECT

public:
    explicit VideoProcessor(QObject *parent = nullptr);

signals:
    void analysisStarted();
    void progressUpdated(int value, int max);
    void statusUpdated(const QString &status);
    void resultsReady(const QList<AnalysisResult> &results);
    void analysisFinished();
    void analysisStopped(); // Thêm signal mới
    void errorOccurred(const QString &error);

public slots:
    void doWork(const QString &filePath, const QVariantMap &settings);
    void requestStop(); // Thêm slot để nhận yêu cầu dừng

private:
    // Các hàm phân tích lõi
    bool isBlackFrame(const cv::Mat& frame, double threshold);
    QString detectBlackBorders(const cv::Mat& frame, const QVariantMap &settings);
    double compareHistograms(const cv::Mat& h1, const cv::Mat& h2);
    void calculateHistogram(const cv::Mat& frame, cv::Mat& hist);
    
    // Hàm tiện ích
    QString framesToTimecode(int frameCount);

    // Biến thành viên
    QString m_filePath;
    double m_fps = 0.0;
    
    // Cờ để dừng luồng một cách an toàn
    std::atomic<bool> m_stopRequested{false};

    // Các ngưỡng có thể cấu hình, được truyền từ UI
    double m_blackFrameThreshold = 5.0;
    double m_blackBorderPixelThreshold = 5.0;
};

#endif // VIDEOPROCESSOR_H
