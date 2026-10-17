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

#include <QCoreApplication>
#include <QString>

#include "base/downloads/downloadtypes.h"

class QJsonObject;

namespace BitTorrent
{
    class Torrent;
}

// Display texts shared by the download tables, the details panel and the add
// dialog. Tables leave unknown values empty; the panel shows "-".
class DownloadText
{
    Q_DECLARE_TR_FUNCTIONS(DownloadText)

public:
    static QString state(Download::DownloadState state);
    // The simplified state a torrent shows in the unified tab.
    static Download::DownloadState torrentState(const BitTorrent::Torrent *torrent);

    static QString size(qint64 bytes, const QString &unknown = {});
    static QString speed(qint64 bytesPerSecond, const QString &unknown = {});
    static QString eta(qint64 seconds, const QString &unknown = {});
    static QString duration(qint64 seconds);

    // yt-dlp format fields
    static QString codec(const QString &codec);
    static QString bitrate(double kbps);
    static QString frameRate(double fps);
    static qint64 formatSize(const QJsonObject &format);
};
