// src/videoprocessor.cpp (v3.3 - Thêm chức năng Dừng)
#include "videoprocessor.h"
#include <QDebug>
#include <exception>
#include <stdexcept>
#include <cmath>
#include <algorithm>
#include <QElapsedTimer>

extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/imgutils.h>
#include <libswscale/swscale.h>
#include <libavutil/error.h>
#include <libavutil/hwcontext.h>
#include <libavutil/pixfmt.h>
}

#include <opencv2/opencv.hpp>

static AVHWDeviceType hw_device_type = AV_HWDEVICE_TYPE_NONE;
static AVPixelFormat hw_pix_fmt = AV_PIX_FMT_NONE;

static AVPixelFormat get_hw_format(AVCodecContext *ctx, const AVPixelFormat *pix_fmts) {
    const AVPixelFormat *p;
    for (p = pix_fmts; *p != -1; p++) {
        if (*p == hw_pix_fmt) return *p;
    }
    qWarning("Không thể lấy định dạng HW surface.");
    return AV_PIX_FMT_NONE;
}

bool VideoProcessor::isBlackFrame(const cv::Mat& frame, double threshold) {
    if (frame.empty()) return false;
    cv::Mat gray;
    cv::cvtColor(frame, gray, cv::COLOR_BGR2GRAY);
    cv::Scalar mean_val = cv::mean(gray);
    return mean_val[0] < threshold;
}

QString VideoProcessor::detectBlackBorders(const cv::Mat& frame, const QVariantMap &settings) {
    if (frame.empty()) return "";
    cv::Mat gray;
    cv::cvtColor(frame, gray, cv::COLOR_BGR2GRAY);
    const double threshTop = settings.value("borderTop", 0.2).toDouble() / 100.0;
    const double threshBottom = settings.value("borderBottom", 0.2).toDouble() / 100.0;
    const double threshLeft = settings.value("borderLeft", 0.2).toDouble() / 100.0;
    const double threshRight = settings.value("borderRight", 0.2).toDouble() / 100.0;
    const double pixel_thresh = m_blackBorderPixelThreshold;
    int height = frame.rows;
    int width = frame.cols;
    int top = 0, bottom = 0, left = 0, right = 0;
    for (int y = 0; y < height / 2; ++y) { if (cv::mean(gray.row(y))[0] > pixel_thresh) break; top++; }
    for (int y = height - 1; y > height / 2; --y) { if (cv::mean(gray.row(y))[0] > pixel_thresh) break; bottom++; }
    for (int x = 0; x < width / 2; ++x) { if (cv::mean(gray.col(x))[0] > pixel_thresh) break; left++; }
    for (int x = width - 1; x > width / 2; --x) { if (cv::mean(gray.col(x))[0] > pixel_thresh) break; right++; }
    
    QString currentDetails;
    if (top / (double)height > threshTop) {
        double percent = (top / (double)height) * 100.0;
        currentDetails += QString("Trên: %1px (%2%), ").arg(top).arg(percent, 0, 'f', 1);
    }
    if (bottom / (double)height > threshBottom) {
        double percent = (bottom / (double)height) * 100.0;
        currentDetails += QString("Dưới: %1px (%2%), ").arg(bottom).arg(percent, 0, 'f', 1);
    }
    if (left / (double)width > threshLeft) {
        double percent = (left / (double)width) * 100.0;
        currentDetails += QString("Trái: %1px (%2%), ").arg(left).arg(percent, 0, 'f', 1);
    }
    if (right / (double)width > threshRight) {
        double percent = (right / (double)width) * 100.0;
        currentDetails += QString("Phải: %1px (%2%), ").arg(right).arg(percent, 0, 'f', 1);
    }

    if (!currentDetails.isEmpty()) currentDetails.chop(2);
    return currentDetails;
}

void VideoProcessor::calculateHistogram(const cv::Mat& frame, cv::Mat& hist) {
    cv::Mat hsv;
    cv::cvtColor(frame, hsv, cv::COLOR_BGR2HSV);
    int h_bins = 50, s_bins = 60;
    int histSize[] = { h_bins, s_bins };
    float h_ranges[] = { 0, 180 };
    float s_ranges[] = { 0, 256 };
    const float* ranges[] = { h_ranges, s_ranges };
    int channels[] = { 0, 1 };
    cv::calcHist(&hsv, 1, channels, cv::Mat(), hist, 2, histSize, ranges, true, false);
    cv::normalize(hist, hist, 0, 1, cv::NORM_MINMAX, -1, cv::Mat());
}

double VideoProcessor::compareHistograms(const cv::Mat& h1, const cv::Mat& h2) {
    if (h1.empty() || h2.empty()) return 1.0;
    return cv::compareHist(h1, h2, cv::HISTCMP_CORREL);
}

VideoProcessor::VideoProcessor(QObject *parent) : QObject(parent) {}

void VideoProcessor::requestStop() {
    m_stopRequested = true;
}

QString VideoProcessor::framesToTimecode(int frameCount) {
    if (m_fps <= 0) return "00:00:00:00";
    int total_seconds = static_cast<int>(frameCount / m_fps);
    int h = total_seconds / 3600;
    int m = (total_seconds % 3600) / 60;
    int s = total_seconds % 60;
    int f = frameCount % static_cast<int>(std::round(m_fps));
    return QString("%1:%2:%3:%4").arg(h, 2, 10, QChar('0')).arg(m, 2, 10, QChar('0')).arg(s, 2, 10, QChar('0')).arg(f, 2, 10, QChar('0'));
}

void cleanup(AVFormatContext* &formatCtx, AVCodecContext* &codecCtx, SwsContext* &swsCtx, AVFrame* &rawFrame, AVFrame* &swFrame, AVPacket* &packet, AVBufferRef* &hw_device_ctx) {
    if (swFrame) av_frame_free(&swFrame);
    if (rawFrame) av_frame_free(&rawFrame);
    if (packet) av_packet_free(&packet);
    if (codecCtx) avcodec_free_context(&codecCtx);
    if (formatCtx) avformat_close_input(&formatCtx);
    if (swsCtx) sws_freeContext(swsCtx);
    if (hw_device_ctx) av_buffer_unref(&hw_device_ctx);
}


void VideoProcessor::doWork(const QString &filePath, const QVariantMap &settings)
{
    emit analysisStarted();
    m_stopRequested = false; // Reset cờ khi bắt đầu
    m_filePath = filePath;

    bool useHwAccel = settings.value("useHwAccel", false).toBool();
    QString hwAccelTypeStr = settings.value("hwAccelType", "auto").toString();
    bool checkBlackFrames = settings.value("detectBlackFrames").toBool();
    bool checkBlackBorders = settings.value("detectBlackBorders").toBool();
    bool checkOrphanFrames = settings.value("detectOrphanFrames").toBool();
    m_blackFrameThreshold = settings.value("blackFrameThreshold", 5.0).toDouble();
    m_blackBorderPixelThreshold = settings.value("blackBorderPixelThreshold", 5.0).toDouble();

    AVFormatContext* formatCtx = nullptr;
    AVCodecContext* codecCtx = nullptr;
    SwsContext* swsCtx = nullptr;
    AVFrame* rawFrame = nullptr, *swFrame = nullptr;
    AVPacket* packet = nullptr;
    AVBufferRef *hw_device_ctx = nullptr;
    int videoStreamIndex = -1;
    qint64 frameCountTotal = 0;
    qint64 durationTotalMs = 0;
    char errbuf[AV_ERROR_MAX_STRING_SIZE] = {0};

    try {
        emit statusUpdated("Đang mở file...");
        if (avformat_open_input(&formatCtx, filePath.toUtf8().constData(), nullptr, nullptr) != 0) throw std::runtime_error("FFmpeg: Không thể mở file video.");
        if (avformat_find_stream_info(formatCtx, nullptr) < 0) throw std::runtime_error("FFmpeg: Không thể tìm thông tin stream.");

        const AVCodec* codec = nullptr;
        videoStreamIndex = av_find_best_stream(formatCtx, AVMEDIA_TYPE_VIDEO, -1, -1, &codec, 0);
        if (videoStreamIndex < 0) throw std::runtime_error("Không tìm thấy video stream trong file.");
        if (!codec) throw std::runtime_error("Không tìm thấy bộ giải mã phù hợp.");

        AVStream* video = formatCtx->streams[videoStreamIndex];
        m_fps = av_q2d(video->r_frame_rate);
        if (m_fps <= 0) m_fps = av_q2d(video->avg_frame_rate);
        if (m_fps <= 0) m_fps = 25.0;

        frameCountTotal = video->nb_frames;
        durationTotalMs = (formatCtx->duration * 1000) / AV_TIME_BASE;

        if (frameCountTotal <= 0 && durationTotalMs <= 0) {
            emit statusUpdated("Cảnh báo: Không xác định được tổng số frame hoặc thời lượng. Thanh tiến trình có thể không chính xác.");
            emit progressUpdated(0, 100);
        } else if (frameCountTotal > 0) {
            emit progressUpdated(0, frameCountTotal);
        } else {
            emit progressUpdated(0, durationTotalMs);
        }

        emit statusUpdated("Khởi tạo bộ giải mã...");
        codecCtx = avcodec_alloc_context3(codec);
        if (!codecCtx) throw std::runtime_error("Không thể tạo codec context.");
        if (avcodec_parameters_to_context(codecCtx, video->codecpar) < 0) throw std::runtime_error("Lỗi sao chép context.");

        if (useHwAccel) {
            hw_device_type = av_hwdevice_find_type_by_name(hwAccelTypeStr.toUtf8().constData());
            if (hw_device_type != AV_HWDEVICE_TYPE_NONE) {
                bool hw_supported = false;
                for (int i = 0;; i++) {
                    const AVCodecHWConfig *config = avcodec_get_hw_config(codec, i);
                    if (!config) break;
                    if (config->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX && config->device_type == hw_device_type) {
                        hw_pix_fmt = config->pix_fmt;
                        hw_supported = true;
                        break;
                    }
                }
                if (hw_supported) {
                    if (av_hwdevice_ctx_create(&hw_device_ctx, hw_device_type, NULL, NULL, 0) < 0) {
                        emit statusUpdated(QString("CẢNH BÁO: Không thể tạo context cho %1. Chuyển về CPU.").arg(hwAccelTypeStr));
                        useHwAccel = false;
                    } else {
                        codecCtx->hw_device_ctx = av_buffer_ref(hw_device_ctx);
                        codecCtx->get_format = get_hw_format;
                    }
                } else {
                    emit statusUpdated(QString("CẢNH BÁO: GPU không hỗ trợ %1. Chuyển về CPU.").arg(hwAccelTypeStr));
                    useHwAccel = false;
                }
            } else {
                 emit statusUpdated(QString("CẢNH BÁO: Không tìm thấy loại HW %1. Chuyển về CPU.").arg(hwAccelTypeStr));
                 useHwAccel = false;
            }
        }

        if (avcodec_open2(codecCtx, codec, nullptr) < 0) throw std::runtime_error("Không thể mở codec.");
        if (useHwAccel) emit statusUpdated(QString("Đang dùng tăng tốc: %1").arg(av_hwdevice_get_type_name(hw_device_type)));

        emit statusUpdated("Bắt đầu phân tích video...");

        if (!useHwAccel) {
            swsCtx = sws_getContext(codecCtx->width, codecCtx->height, codecCtx->pix_fmt,
                                    codecCtx->width, codecCtx->height, AV_PIX_FMT_BGR24,
                                    SWS_BILINEAR, nullptr, nullptr, nullptr);
            if (!swsCtx) throw std::runtime_error("Không thể khởi tạo bộ chuyển đổi màu sắc cho CPU.");
        }

        rawFrame = av_frame_alloc();
        packet = av_packet_alloc();
        if (useHwAccel) swFrame = av_frame_alloc();
        if (!rawFrame || !packet || (useHwAccel && !swFrame)) throw std::runtime_error("Không thể cấp phát bộ nhớ cho frame/packet.");

        cv::Mat frameBgr(codecCtx->height, codecCtx->width, CV_8UC3);
        int frameCounter = 0;

        QList<QPair<int, int>> blackSegments;
        QList<AnalysisResult> borderResults;
        QList<int> scene_cuts = {0};
        int blackSegmentStart = -1, borderSegmentStart = -1;
        QString lastBorderDetails = "";
        cv::Mat prevHist;

        auto process_frame = [&](AVFrame* frame) {
            frameCounter++;
             if (frameCountTotal > 0) {
                emit progressUpdated(frameCounter, frameCountTotal);
            } else if (durationTotalMs > 0) {
                qint64 current_pts_ms = (frame->pts * 1000 * video->time_base.num) / video->time_base.den;
                emit progressUpdated(current_pts_ms, durationTotalMs);
            }

            uint8_t* d[1] = { frameBgr.data }; int ds[1] = { (int)frameBgr.step };
            sws_scale(swsCtx, (const uint8_t* const*)frame->data, frame->linesize, 0, codecCtx->height, d, ds);

            bool is_black = checkBlackFrames ? isBlackFrame(frameBgr, m_blackFrameThreshold) : false;
            if (is_black) { if (blackSegmentStart == -1) blackSegmentStart = frameCounter; }
            else { if (blackSegmentStart != -1) { blackSegments.append({blackSegmentStart, frameCounter - 1}); blackSegmentStart = -1; } }

            if (checkBlackBorders && !is_black) {
                QString details = detectBlackBorders(frameBgr, settings);
                if (!details.isEmpty()) {
                    if (borderSegmentStart == -1) { borderSegmentStart = frameCounter; lastBorderDetails = details; }
                    else if (details != lastBorderDetails) { borderResults.append({framesToTimecode(borderSegmentStart), QString("%1 frames").arg(frameCounter - borderSegmentStart), "Viền Đen", lastBorderDetails, borderSegmentStart}); borderSegmentStart = frameCounter; lastBorderDetails = details; }
                } else { if (borderSegmentStart != -1) { borderResults.append({framesToTimecode(borderSegmentStart), QString("%1 frames").arg(frameCounter - borderSegmentStart), "Viền Đen", lastBorderDetails, borderSegmentStart}); borderSegmentStart = -1; } }
            }

            if (checkOrphanFrames && !is_black) {
                cv::Mat currentHist;
                calculateHistogram(frameBgr, currentHist);
                if (!prevHist.empty()) {
                    if (compareHistograms(currentHist, prevHist) < (1.0 - settings.value("sceneThreshold", 30.0).toDouble() / 100.0)) {
                         if (!scene_cuts.contains(frameCounter - 1)) scene_cuts.append(frameCounter - 1);
                    }
                }
                prevHist = currentHist.clone();
            }
        };

        int ret = 0;
        while (av_read_frame(formatCtx, packet) >= 0) {
            if (m_stopRequested) {
                break;
            }

            if (packet->stream_index == videoStreamIndex) {
                ret = avcodec_send_packet(codecCtx, packet);
                if (ret < 0) {
                    av_strerror(ret, errbuf, AV_ERROR_MAX_STRING_SIZE);
                    throw std::runtime_error(QString("Lỗi khi gửi packet đến bộ giải mã: %1").arg(errbuf).toStdString());
                }

                while (ret >= 0) {
                    if (m_stopRequested) break;
                    ret = avcodec_receive_frame(codecCtx, rawFrame);
                    if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) {
                        break;
                    } else if (ret < 0) {
                        av_strerror(ret, errbuf, AV_ERROR_MAX_STRING_SIZE);
                        throw std::runtime_error(QString("Lỗi khi giải mã frame: %1. Video có thể bị hỏng.").arg(errbuf).toStdString());
                    }

                    AVFrame* frameToProcess = rawFrame;
                    if (useHwAccel) {
                        if (av_hwframe_transfer_data(swFrame, rawFrame, 0) < 0) {
                            throw std::runtime_error("Lỗi nghiêm trọng khi chuyển frame từ VRAM về RAM.");
                        }
                        frameToProcess = swFrame;

                        if (!swsCtx) {
                            AVPixelFormat source_pix_fmt = (AVPixelFormat)frameToProcess->format;
                            swsCtx = sws_getContext(codecCtx->width, codecCtx->height, source_pix_fmt,
                                                    codecCtx->width, codecCtx->height, AV_PIX_FMT_BGR24,
                                                    SWS_BILINEAR, nullptr, nullptr, nullptr);
                            if (!swsCtx) {
                                 throw std::runtime_error("Không thể khởi tạo bộ chuyển đổi màu sắc cho HW.");
                            }
                            emit statusUpdated(QString("Định dạng HW: %1. Đã khởi tạo bộ chuyển đổi.").arg(av_get_pix_fmt_name(source_pix_fmt)));
                        }
                    }

                    if (!swsCtx) continue;

                    process_frame(frameToProcess);
                }
            }
            av_packet_unref(packet);
        }

        if (m_stopRequested) {
            cleanup(formatCtx, codecCtx, swsCtx, rawFrame, swFrame, packet, hw_device_ctx);
            emit statusUpdated("Đã dừng bởi người dùng.");
            emit analysisStopped();
            return;
        }
        
        ret = avcodec_send_packet(codecCtx, nullptr);
        while (ret >= 0) {
            ret = avcodec_receive_frame(codecCtx, rawFrame);
            if (ret == AVERROR_EOF || ret == AVERROR(EAGAIN)) {
                break;
            } else if (ret < 0) {
                 throw std::runtime_error("Lỗi khi rút frame cuối cùng.");
            }

            AVFrame* frameToProcess = rawFrame;
            if (useHwAccel) {
                if (av_hwframe_transfer_data(swFrame, rawFrame, 0) < 0) {
                    qWarning("Lỗi chuyển frame cuối cùng từ VRAM về RAM.");
                    continue;
                }
                frameToProcess = swFrame;
            }

            if (!swsCtx) continue;
            process_frame(frameToProcess);
        }

        if (frameCountTotal <= 0) frameCountTotal = frameCounter;

        if (blackSegmentStart != -1) blackSegments.append({blackSegmentStart, frameCounter});
        if (borderSegmentStart != -1) borderResults.append({framesToTimecode(borderSegmentStart), QString("%1 frames").arg(frameCounter - borderSegmentStart), "Viền Đen", lastBorderDetails, borderSegmentStart});
        if (!borderResults.isEmpty()) emit resultsReady(borderResults);

        if (checkBlackFrames) {
            QList<AnalysisResult> blackFrameResults;
            for(const auto& seg : blackSegments) blackFrameResults.append({framesToTimecode(seg.first), QString("%1 frames").arg(seg.second - seg.first + 1), "Frame Đen", "Frame tối hoàn toàn", seg.first});
            if (!blackFrameResults.isEmpty()) emit resultsReady(blackFrameResults);
        }

        if (checkOrphanFrames) {
            QList<AnalysisResult> orphanFrameResults;
            scene_cuts.append(frameCountTotal);
            std::sort(scene_cuts.begin(), scene_cuts.end());
            
            int orphanThreshold = settings.value("orphanThreshold", 5).toInt();
            size_t i = 0;
            while (i < scene_cuts.size() - 1) {
                int start_frame = scene_cuts[i];
                int end_frame = scene_cuts[i + 1];
                int duration = end_frame - start_frame;

                if (duration > 0 && duration <= orphanThreshold) {
                    size_t lookahead_index = i + 1;
                    while (lookahead_index < scene_cuts.size() - 1) {
                        int next_duration = scene_cuts[lookahead_index + 1] - scene_cuts[lookahead_index];
                        if (next_duration > 0 && next_duration <= orphanThreshold) {
                            lookahead_index++;
                        } else {
                            break;
                        }
                    }

                    if (lookahead_index == i + 1) {
                        bool inBlack = false;
                        for(const auto& seg : blackSegments) {
                            if (start_frame >= seg.first && end_frame <= seg.second) {
                                inBlack = true;
                                break;
                            }
                        }
                        if (!inBlack) {
                            orphanFrameResults.append({framesToTimecode(start_frame), QString("%1 frames").arg(duration), "Frame Dư", "Cảnh ngắn bất thường", start_frame});
                        }
                    }
                    i = lookahead_index;
                } else {
                    i++;
                }
            }
            if (!orphanFrameResults.isEmpty()) emit resultsReady(orphanFrameResults);
        }

    } catch (const std::runtime_error& ex) {
        emit errorOccurred(QString("Lỗi xử lý: %1").arg(ex.what()));
    } catch (...) {
        emit errorOccurred("Đã xảy ra một lỗi không xác định.");
    }

    cleanup(formatCtx, codecCtx, swsCtx, rawFrame, swFrame, packet, hw_device_ctx);

    emit statusUpdated("Phân tích hoàn tất!");
    emit progressUpdated(frameCountTotal > 0 ? frameCountTotal : (durationTotalMs > 0 ? durationTotalMs : 100),
                         frameCountTotal > 0 ? frameCountTotal : (durationTotalMs > 0 ? durationTotalMs : 100));
    emit analysisFinished();
}
