#include "audioresampler.h"

#include "../media/ffmpegutils.h"

#include <algorithm>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/channel_layout.h>
#include <libavutil/samplefmt.h>
#include <libswresample/swresample.h>
}

namespace
{
constexpr AVSampleFormat kTargetAudioSampleFormat = AV_SAMPLE_FMT_S16;
}

AudioResampler::~AudioResampler()
{
    close();
}

bool AudioResampler::open(AVCodecContext *codecContext, int targetChannels, QString *errorMessage)
{
    close();

    if (!codecContext) {
        setError(errorMessage, QStringLiteral("音频解码器上下文无效"));
        return false;
    }

    m_targetChannels = std::max(1, targetChannels);

    AVChannelLayout outputLayout;
    av_channel_layout_default(&outputLayout, m_targetChannels);

    const int swrResult = swr_alloc_set_opts2(
        &m_swrContext,
        &outputLayout,
        kTargetAudioSampleFormat,
        kTargetAudioSampleRate,
        &codecContext->ch_layout,
        codecContext->sample_fmt,
        codecContext->sample_rate,
        0,
        nullptr);
    av_channel_layout_uninit(&outputLayout);

    if (swrResult < 0 || !m_swrContext) {
        setError(errorMessage, QStringLiteral("音频重采样上下文创建失败: %1").arg(ffmpegErrorString(swrResult)));
        close();
        return false;
    }

    const int initResult = swr_init(m_swrContext);
    if (initResult < 0) {
        setError(errorMessage, QStringLiteral("音频重采样初始化失败: %1").arg(ffmpegErrorString(initResult)));
        close();
        return false;
    }

    return true;
}

void AudioResampler::close()
{
    if (m_swrContext) {
        swr_free(&m_swrContext);
    }
    m_targetChannels = 2;
}

bool AudioResampler::reset(QString *errorMessage)
{
    if (!m_swrContext) {
        return true;
    }

    swr_close(m_swrContext);
    const int initResult = swr_init(m_swrContext);
    if (initResult < 0) {
        setError(errorMessage, QStringLiteral("音频重采样器重置失败: %1").arg(ffmpegErrorString(initResult)));
        return false;
    }

    return true;
}

bool AudioResampler::convert(AVFrame *frame, QByteArray *outputBuffer, int *convertedSamples, QString *errorMessage)
{
    if (convertedSamples) {
        *convertedSamples = 0;
    }
    if (!m_swrContext || !frame || !outputBuffer) {
        setError(errorMessage, QStringLiteral("音频重采样输入无效"));
        return false;
    }
    // 计算每个通道重采样后采样点数
    const int outputSamples = av_rescale_rnd(
        // 获取重采样上下文中缓存的延迟采样数（由于重采样是异步的，内部可能积压未输出的数据）
        // 参数 frame->sample_rate 用于将延迟值折算到输入采样率的时间基准
        swr_get_delay(m_swrContext, frame->sample_rate) + frame->nb_samples,
        kTargetAudioSampleRate,
        frame->sample_rate,
        AV_ROUND_UP);
    // 根据声道数、采样数、采样格式计算所需的字节数
    const int outputBytes = av_samples_get_buffer_size(
        nullptr,
        m_targetChannels,
        outputSamples,
        kTargetAudioSampleFormat,
        1);
    if (outputBytes <= 0) {
        setError(errorMessage, QStringLiteral("音频重采样输出缓冲区大小计算失败"));
        return false;
    }

    outputBuffer->resize(outputBytes);
    uint8_t *outputData[1] = {
        reinterpret_cast<uint8_t *>(outputBuffer->data())
    };

    const int sampleCount = swr_convert(
        m_swrContext,
        outputData,
        outputSamples,
        const_cast<const uint8_t **>(frame->extended_data),
        frame->nb_samples);
    if (sampleCount < 0) {
        setError(errorMessage, QStringLiteral("音频重采样失败: %1").arg(ffmpegErrorString(sampleCount)));
        return false;
    }

    const int convertedBytes = av_samples_get_buffer_size(
        nullptr,
        m_targetChannels,
        sampleCount,
        kTargetAudioSampleFormat,
        1);
    if (convertedBytes <= 0) {
        setError(errorMessage, QStringLiteral("音频重采样结果大小计算失败"));
        return false;
    }

    outputBuffer->resize(convertedBytes);
    if (convertedSamples) {
        *convertedSamples = sampleCount;
    }
    return true;
}

int AudioResampler::targetChannels() const
{
    return m_targetChannels;
}

void AudioResampler::setError(QString *errorMessage, const QString &message) const
{
    if (errorMessage) {
        *errorMessage = message;
    }
}
