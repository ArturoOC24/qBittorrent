/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2026  qBittorrent Modern UI fork contributors
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 *
 * In addition, as a special exception, the copyright holders give permission to
 * link this program with the OpenSSL project's "OpenSSL" library (or with
 * modified versions of it that use the same license as the "OpenSSL" library),
 * and distribute the linked executables. You must obey the GNU General Public
 * License in all respects for all of the code used other than "OpenSSL".  If you
 * modify file(s), you may extend this exception to your version of the file(s),
 * but you are not obligated to do so. If you do not wish to do so, delete this
 * exception statement from your version.
 */

#include "downloadvisuals.h"

#include "gui/uithememanager.h"

using namespace Qt::Literals::StringLiterals;

QColor DownloadVisuals::color(const Download::DownloadState state)
{
    const auto *theme = UIThemeManager::instance();
    switch (state)
    {
    case Download::DownloadState::Queued: return theme->getColor(u"TransferList.QueuedDownloading"_s);
    case Download::DownloadState::Downloading: return theme->getColor(u"TransferList.Downloading"_s);
    case Download::DownloadState::Moving: return theme->getColor(u"TransferList.Moving"_s);
    case Download::DownloadState::Completed: return theme->getColor(u"TransferList.StoppedUploading"_s);
    case Download::DownloadState::Stopped: return theme->getColor(u"TransferList.StoppedDownloading"_s);
    case Download::DownloadState::Errored: return theme->getColor(u"TransferList.Error"_s);
    }
    return {};
}

QIcon DownloadVisuals::icon(const Download::DownloadState state)
{
    const auto *theme = UIThemeManager::instance();
    switch (state)
    {
    case Download::DownloadState::Queued: return theme->getIcon(u"queued"_s);
    case Download::DownloadState::Downloading: return theme->getIcon(u"downloading"_s);
    case Download::DownloadState::Moving: return theme->getIcon(u"set-location"_s);
    case Download::DownloadState::Completed: return theme->getIcon(u"checked-completed"_s, u"completed"_s);
    case Download::DownloadState::Stopped: return theme->getIcon(u"stopped"_s, u"media-playback-pause"_s);
    case Download::DownloadState::Errored: return theme->getIcon(u"error"_s);
    }
    return {};
}
