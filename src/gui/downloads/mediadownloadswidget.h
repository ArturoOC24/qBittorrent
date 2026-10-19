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
#include <QWidget>

#include "base/downloads/downloadtypes.h"
#include "base/downloads/mediadownloadmanager.h"

class DownloadDetailsPanel;
class DownloadsView;
class MediaDownloadsModel;

namespace Download
{
    class MediaDownload;
}

// A media engine tab ("yt-dlp", "gallery-dl"): lists that engine's downloads
// with the same actions as the transfer list.
class MediaDownloadsWidget final : public QWidget
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(MediaDownloadsWidget)

public:
    explicit MediaDownloadsWidget(Download::EngineType engine, QWidget *parent = nullptr);

    Download::EngineType engine() const;

    // Toolbar / keyboard actions on the current selection.
    void removeSelected(bool deleteFiles);
    void startSelected(bool force = false);
    void stopSelected();
    void openSelectedFolder();
    void moveSelected(Download::MediaDownloadManager::QueueMove move);
    // Asks for a link and downloads it with this tab's engine, whatever the site.
    void promptAddLink();

    // The details panel is owned by the main window and shared between tabs.
    void setDetailsPanel(DownloadDetailsPanel *panel);
    void refreshDetails();

private:
    QList<Download::MediaDownload *> selectedDownloads() const;
    void showContextMenu(const QPoint &pos);
    void updateQueueColumn();

    Download::EngineType m_engine;
    DownloadsView *m_view = nullptr;
    DownloadDetailsPanel *m_details = nullptr;
    MediaDownloadsModel *m_model = nullptr;
};
