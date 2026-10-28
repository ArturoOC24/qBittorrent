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

#pragma once

#include <QList>

#include "base/bittorrent/infohash.h"

class QWidget;

namespace Download
{
    class MediaDownload;
}

// Actions shared by the download tabs (toolbar, context menus, keys).
namespace DownloadActions
{
    // Starts (or queues, respecting the simultaneous limit) the downloads that can start.
    void start(const QList<Download::MediaDownload *> &downloads, bool force = false);
    void stop(const QList<Download::MediaDownload *> &downloads);
    void openFolders(const QList<Download::MediaDownload *> &downloads);
    void openMainFiles(const QList<Download::MediaDownload *> &downloads);
    // When `url` is already in the list, tells the user and asks what to do:
    // returns true to add it again. Resumes the existing one if asked to.
    bool confirmDuplicate(QWidget *parent, const QString &url);
    // Asks with the same dialog as the transfer list (when enabled in the
    // preferences), then removes the downloads and/or torrents.
    void remove(QWidget *parent, const QList<Download::MediaDownload *> &downloads
        , const QList<BitTorrent::TorrentID> &torrents, bool deleteFiles);
}
