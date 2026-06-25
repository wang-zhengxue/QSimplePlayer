#pragma once

#include <QByteArray>
#include <QString>

#include <list>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

class AudioOutput
{
public:
    AudioOutput() = default;
    ~AudioOutput();

    bool open(int channels, int sampleRate, QString *errorMessage = nullptr);
    void close();
    void reset();
    void cleanupProcessedBuffers();
    int queuedAudioMs() const;
    bool enqueueBuffer(const QByteArray &data, int sampleCount);
    bool isOpen() const;

private:
#ifdef Q_OS_WIN
    struct PendingBuffer
    {
        QByteArray data;
        WAVEHDR header = {};
        int sampleCount = 0;
        bool prepared = false;
    };

    void cleanupBuffers(bool force);

    HWAVEOUT m_waveOut = nullptr;
    std::list<PendingBuffer> m_pendingBuffers;
    int m_sampleRate = 48000;
#endif
};
