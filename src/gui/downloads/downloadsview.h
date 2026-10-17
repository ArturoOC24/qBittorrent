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
#include <QString>
#include <QTreeView>

// Tree view used by the download tabs. It exists as its own class so the theme
// can style it exactly like the transfer list (QSS type selector), and it
// offers the same header menu to show/hide and resize columns.
class DownloadsView : public QTreeView
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(DownloadsView)

public:
    explicit DownloadsView(QWidget *parent = nullptr);

    // Call after setModel(): restores the saved header state under
    // `settingsKey` (or hides `hiddenByDefault` the first time) and enables
    // the column visibility menu on the header.
    void setupColumns(const QString &settingsKey, const QList<int> &hiddenByDefault);

protected:
    void showEvent(QShowEvent *event) override;

private:
    void showHeaderMenu();
    void saveHeaderState() const;
    int visibleColumnsCount() const;

    QString m_settingsKey;
};
