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

#include <QJsonArray>
#include <QStringList>
#include <QTreeWidget>

// Lists what a media link offers: yt-dlp formats (the downloaded ones marked),
// playlist entries or gallery-dl files (both checkable). Used by the details
// panel and the add dialog.
class FormatsTree final : public QTreeWidget
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(FormatsTree)

public:
    enum class Mode
    {
        Formats,
        PlaylistEntries,
        GalleryFiles
    };

    explicit FormatsTree(QWidget *parent = nullptr);

    Mode mode() const;
    void setFormats(const QJsonArray &formats, const QStringList &markedIds = {});
    void setEntries(Mode mode, const QJsonArray &entries);
    void clearContents();

    // Index (into the array given above) of each selected format row.
    QList<int> selectedRows() const;
    // Index of each checked entry (playlist / gallery modes).
    QList<int> checkedIndexes() const;
    void setAllChecked(bool checked);

private:
    void resizeColumns();

    Mode m_mode = Mode::Formats;
    QString m_contentKey;
};
