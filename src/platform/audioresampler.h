#pragma once

#include <QByteArray>
#include <QString>

struct AVCodecContext;
struct AVFrame;

class AudioResampler
{
public:
    AudioResampler() = default;
    ~AudioResampler();

    bool open(AVCodecContext *codecContext, int targetChannels, QString *errorMessage = nullptr);
    void close();
    bool reset(QString *errorMessage = nullptr);
    bool convert(AVFrame *frame, QByteArray *outputBuffer, int *convertedSamples, QString *errorMessage = nullptr);

    int targetChannels() const;

private:
    void setError(QString *errorMessage, const QString &message) const;

    struct SwrContext *m_swrContext = nullptr;
    int m_targetChannels = 2;
};
