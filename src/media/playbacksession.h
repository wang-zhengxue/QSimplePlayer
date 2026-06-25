#pragma once

#include <QByteArray>
#include <QString>

#include <atomic>

class AudioOutput;
class AudioResampler;
class FrameQueue;
class PacketQueue;
class VideoScaler;

struct AVFormatContext;
struct AVCodecContext;

struct PlaybackSession
{
    // PlaybackSession 表示“当前已打开媒体”的全部底层资源。
    // 只要切换媒体，就整体销毁并重建，避免旧状态残留。
    QString sourcePath;
    AVFormatContext *formatContext = nullptr;
    AVCodecContext *videoCodecContext = nullptr;
    AVCodecContext *audioCodecContext = nullptr;
    int videoStreamIndex = -1;
    int audioStreamIndex = -1;
    std::atomic<bool> stopRequested = false;
    std::atomic<bool> pauseRequested = false;
    std::atomic<bool> seekRequested = false;
    std::atomic<qint64> pendingSeekMs = 0;
    std::atomic<quint64> seekSerial = 0;
    std::atomic<qint64> audioClockMs = -1;
    PacketQueue *audioPacketQueue = nullptr;
    PacketQueue *videoPacketQueue = nullptr;
    FrameQueue *audioFrameQueue = nullptr;
    FrameQueue *videoFrameQueue = nullptr;

    AudioOutput *audioOutput = nullptr;
    AudioResampler *audioResampler = nullptr;
    VideoScaler *videoScaler = nullptr;
};
