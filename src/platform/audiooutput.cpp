#include "audiooutput.h"

#ifdef Q_OS_WIN
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")
#endif

AudioOutput::~AudioOutput()
{
    close();
}

bool AudioOutput::open(int channels, int sampleRate, QString *errorMessage)
{
    close();

#ifdef Q_OS_WIN
    WAVEFORMATEX waveFormat = {};
    waveFormat.wFormatTag = WAVE_FORMAT_PCM;
    waveFormat.nChannels = static_cast<WORD>(channels);
    waveFormat.nSamplesPerSec = sampleRate;
    waveFormat.wBitsPerSample = 16;
    waveFormat.nBlockAlign = static_cast<WORD>(waveFormat.nChannels * waveFormat.wBitsPerSample / 8);
    waveFormat.nAvgBytesPerSec = waveFormat.nSamplesPerSec * waveFormat.nBlockAlign;
    waveFormat.cbSize = 0;

    const MMRESULT waveResult = waveOutOpen(&m_waveOut, WAVE_MAPPER, &waveFormat, 0, 0, CALLBACK_NULL);
    if (waveResult != MMSYSERR_NOERROR) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("音频输出设备打开失败");
        }
        m_waveOut = nullptr;
        return false;
    }

    m_sampleRate = sampleRate;
    return true;
#else
    Q_UNUSED(channels)
    Q_UNUSED(sampleRate)
    if (errorMessage) {
        *errorMessage = QStringLiteral("当前平台暂未实现音频输出");
    }
    return false;
#endif
}

void AudioOutput::close()
{
#ifdef Q_OS_WIN
    if (!m_waveOut) {
        m_pendingBuffers.clear();
        return;
    }

    cleanupBuffers(true);
    waveOutClose(m_waveOut);
    m_waveOut = nullptr;
    m_pendingBuffers.clear();
#endif
}

void AudioOutput::reset()
{
#ifdef Q_OS_WIN
    cleanupBuffers(true);
#endif
}

void AudioOutput::cleanupProcessedBuffers()
{
#ifdef Q_OS_WIN
    cleanupBuffers(false);
#endif
}

int AudioOutput::queuedAudioMs() const
{
#ifdef Q_OS_WIN
    int queuedSamples = 0;
    for (const PendingBuffer &buffer : m_pendingBuffers) {
        queuedSamples += buffer.sampleCount;
    }
    return m_sampleRate > 0 ? queuedSamples * 1000 / m_sampleRate : 0;
#else
    return 0;
#endif
}

bool AudioOutput::enqueueBuffer(const QByteArray &data, int sampleCount)
{
#ifdef Q_OS_WIN
    if (!m_waveOut) {
        return false;
    }

    m_pendingBuffers.emplace_back();
    PendingBuffer &pendingBuffer = m_pendingBuffers.back();
    pendingBuffer.data = data;
    pendingBuffer.sampleCount = sampleCount;
    pendingBuffer.header.lpData = pendingBuffer.data.data();
    pendingBuffer.header.dwBufferLength = static_cast<DWORD>(pendingBuffer.data.size());

    MMRESULT prepareResult = waveOutPrepareHeader(m_waveOut, &pendingBuffer.header, sizeof(pendingBuffer.header));
    if (prepareResult != MMSYSERR_NOERROR) {
        m_pendingBuffers.pop_back();
        return false;
    }
    pendingBuffer.prepared = true;

    MMRESULT writeResult = waveOutWrite(m_waveOut, &pendingBuffer.header, sizeof(pendingBuffer.header));
    if (writeResult != MMSYSERR_NOERROR) {
        waveOutUnprepareHeader(m_waveOut, &pendingBuffer.header, sizeof(pendingBuffer.header));
        m_pendingBuffers.pop_back();
        return false;
    }

    return true;
#else
    Q_UNUSED(data)
    Q_UNUSED(sampleCount)
    return false;
#endif
}

bool AudioOutput::isOpen() const
{
#ifdef Q_OS_WIN
    return m_waveOut != nullptr;
#else
    return false;
#endif
}

#ifdef Q_OS_WIN
void AudioOutput::cleanupBuffers(bool force)
{
    if (!m_waveOut) {
        m_pendingBuffers.clear();
        return;
    }

    if (force && !m_pendingBuffers.empty()) {
        waveOutReset(m_waveOut);
    }

    for (auto it = m_pendingBuffers.begin(); it != m_pendingBuffers.end();) {
        if (!force && (it->header.dwFlags & WHDR_DONE) == 0) {
            ++it;
            continue;
        }

        if (it->prepared) {
            waveOutUnprepareHeader(m_waveOut, &it->header, sizeof(it->header));
        }
        it = m_pendingBuffers.erase(it);
    }
}
#endif
