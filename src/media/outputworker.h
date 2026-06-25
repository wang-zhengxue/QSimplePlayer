#pragma once

#include <QByteArray>
#include <QElapsedTimer>
#include <QObject>
#include <QPointer>

class PlayerCore;
class VideoFrameProvider;
class FrameQueue;
struct PlaybackSession;
struct AVFrame;
struct AVStream;

class OutputWorker : public QObject
{
    Q_OBJECT

public:
    enum class StreamType {
        Audio,
        Video
    };

    explicit OutputWorker(PlayerCore *playerCore,
                          PlaybackSession *session,
                          VideoFrameProvider *videoFrameProvider,
                          StreamType streamType);

    void run();
    bool reachedEnd() const;

private:
    bool isAudio() const;
    FrameQueue *frameQueue() const;
    AVStream *stream() const;
    bool handleFrame(AVFrame *frame);
    void resetPlaybackClock();
    qint64 playbackElapsedMs();
    void updatePauseAccounting();
    bool waitForVideoPresentation(double ptsSeconds);
    void presentVideoFrame(const AVFrame *frame);
    bool playAudioFrame(AVFrame *frame, qint64 ptsMs);

    QPointer<PlayerCore> m_playerCore;
    PlaybackSession *m_session = nullptr;
    VideoFrameProvider *m_videoFrameProvider = nullptr;
    StreamType m_streamType = StreamType::Video;
    QByteArray m_audioBuffer;
    QElapsedTimer m_playbackClock;
    quint64 m_observedSeekSerial = 0;
    double m_playbackClockBasePtsSeconds = -1.0;
    qint64 m_accumulatedPausedMs = 0;
    qint64 m_pauseStartedElapsedMs = 0;
    bool m_pauseAccountingActive = false;
    double m_nextVideoPtsSeconds = 0.0;
    bool m_reachedEnd = false;

    static constexpr int kMaxQueuedAudioMs = 240;
};
