#pragma once

#include <QCoreApplication>
#include <QList>
#include <QString>

// Quality presets offered for yt-dlp (options page and add dialog). The last
// entry ("Custom") means a free-form format string.
struct MediaFormatPreset
{
    Q_DECLARE_TR_FUNCTIONS(MediaFormatPreset)

public:
    const char *label;
    QString format;
};

inline const QList<MediaFormatPreset> &mediaFormatPresets()
{
    static const QList<MediaFormatPreset> presets {
        {QT_TRANSLATE_NOOP("MediaFormatPreset", "Best available"), {}},
        {QT_TRANSLATE_NOOP("MediaFormatPreset", "Up to 2160p (4K)"), QStringLiteral("bv*[height<=2160]+ba/b[height<=2160]/b")},
        {QT_TRANSLATE_NOOP("MediaFormatPreset", "Up to 1440p"), QStringLiteral("bv*[height<=1440]+ba/b[height<=1440]/b")},
        {QT_TRANSLATE_NOOP("MediaFormatPreset", "Up to 1080p"), QStringLiteral("bv*[height<=1080]+ba/b[height<=1080]/b")},
        {QT_TRANSLATE_NOOP("MediaFormatPreset", "Up to 720p"), QStringLiteral("bv*[height<=720]+ba/b[height<=720]/b")},
        {QT_TRANSLATE_NOOP("MediaFormatPreset", "Up to 480p"), QStringLiteral("bv*[height<=480]+ba/b[height<=480]/b")},
        {QT_TRANSLATE_NOOP("MediaFormatPreset", "Audio only"), QStringLiteral("ba/b")},
        {QT_TRANSLATE_NOOP("MediaFormatPreset", "Custom"), {}}
    };
    return presets;
}
