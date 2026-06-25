#pragma once

#include <QImage>
#include <QString>

struct AVCodecContext;
struct AVFrame;

class VideoScaler
{
public:
    VideoScaler() = default;
    ~VideoScaler();

    bool open(AVCodecContext *codecContext, QString *errorMessage = nullptr);
    void close();
    bool convert(const AVFrame *frame, QImage *image, QString *errorMessage = nullptr);

private:
    void setError(QString *errorMessage, const QString &message) const;

    struct SwsContext *m_swsContext = nullptr;
    AVFrame *m_rgbFrame = nullptr;
    QByteArray m_videoBuffer;
    int m_width = 0;
    int m_height = 0;
};
