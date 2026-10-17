#pragma once

#include <QColor>
#include <QIcon>

#include "gui/uithememanager.h"

// Colors and icons for download states, shared with the transfer list's theme
// entries so every tab looks the same.
namespace DownloadVisuals
{
    enum class State
    {
        Queued,
        Downloading,
        Moving,
        Completed,
        Stopped,
        Errored
    };

    inline QColor color(const State state)
    {
        const auto *theme = UIThemeManager::instance();
        switch (state)
        {
        case State::Queued: return theme->getColor(QStringLiteral("TransferList.QueuedDownloading"));
        case State::Downloading: return theme->getColor(QStringLiteral("TransferList.Downloading"));
        case State::Moving: return theme->getColor(QStringLiteral("TransferList.Moving"));
        case State::Completed: return theme->getColor(QStringLiteral("TransferList.StoppedUploading"));
        case State::Stopped: return theme->getColor(QStringLiteral("TransferList.StoppedDownloading"));
        case State::Errored: return theme->getColor(QStringLiteral("TransferList.Error"));
        }
        return {};
    }

    inline QIcon icon(const State state)
    {
        const auto *theme = UIThemeManager::instance();
        switch (state)
        {
        case State::Queued: return theme->getIcon(QStringLiteral("queued"));
        case State::Downloading: return theme->getIcon(QStringLiteral("downloading"));
        case State::Moving: return theme->getIcon(QStringLiteral("set-location"));
        case State::Completed: return theme->getIcon(QStringLiteral("checked-completed"), QStringLiteral("completed"));
        case State::Stopped: return theme->getIcon(QStringLiteral("stopped"), QStringLiteral("media-playback-pause"));
        case State::Errored: return theme->getIcon(QStringLiteral("error"));
        }
        return {};
    }
}
