#pragma once

#include <QByteArray>
#include <QString>

#include <atomic>

class PacketQueue;

struct AVFormatContext;
struct AVCodecContext;
struct SwsContext;
struct SwrContext;
struct AVFrame;

#ifdef Q_OS_WIN
#include <windows.h>
#endif

struct PlaybackSession
{
    // PlaybackSession 表示“当前已打开媒体”的全部底层资源。
    // 只要切换媒体，就整体销毁并重建，避免旧状态残留。
    QString sourcePath;
    AVFormatContext *formatContext = nullptr;
    AVCodecContext *videoCodecContext = nullptr;
    AVCodecContext *audioCodecContext = nullptr;
    SwsContext *swsContext = nullptr;
    SwrContext *swrContext = nullptr;
    AVFrame *rgbFrame = nullptr;
    int videoStreamIndex = -1;
    int audioStreamIndex = -1;
    QByteArray videoBuffer;
    int targetAudioChannels = 2;
    std::atomic<bool> stopRequested = false;
    std::atomic<bool> pauseRequested = false;
    std::atomic<bool> seekRequested = false;
    std::atomic<qint64> pendingSeekMs = 0;
    std::atomic<quint64> seekSerial = 0;
    std::atomic<qint64> audioClockMs = -1;
    PacketQueue *audioPacketQueue = nullptr;
    PacketQueue *videoPacketQueue = nullptr;

#ifdef Q_OS_WIN
    HWAVEOUT waveOut = nullptr;
#endif
};