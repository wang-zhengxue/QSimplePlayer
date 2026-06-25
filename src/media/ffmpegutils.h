#pragma once

#include <QString>

struct AVDictionary;
struct AVFrame;
struct AVStream;
struct AVFormatContext;

QString ffmpegErrorString(int errorCode);
QString metadataValue(const AVDictionary *metadata, const char *key);
void logStreamInfo(const AVFormatContext *formatContext);
double streamPtsSeconds(const AVFrame *frame, const AVStream *stream);
double streamFrameDurationSeconds(const AVFrame *frame, const AVStream *stream);

constexpr float kMinVolume = 0.0f;
constexpr float kMaxVolume = 1.0f;
constexpr float kMinPlaybackSpeed = 0.25f;
constexpr float kMaxPlaybackSpeed = 4.0f;
constexpr int kTargetAudioSampleRate = 48000;