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
#include <QPair>
#include <QStringList>
#include <QWidget>

#include "base/path.h"

class QFileSystemModel;
class QGridLayout;
class QGroupBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QStackedLayout;
class QTreeView;
class FormatsTree;

namespace BitTorrent
{
    class Torrent;
}

namespace Download
{
    class MediaDownload;
}

// Bottom details card shared by the download tabs, styled like the torrent
// properties panel (General / Formats / Files / Preview / Log tabs).
class DownloadDetailsPanel final : public QWidget
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(DownloadDetailsPanel)

public:
    using Fields = QList<QPair<QString, QString>>;

    explicit DownloadDetailsPanel(QWidget *parent = nullptr);

    void clear();
    void showMedia(const Download::MediaDownload *download);
    void showTorrent(const BitTorrent::Torrent *torrent);

private:
    struct Section
    {
        QGroupBox *box = nullptr;
        QGridLayout *grid = nullptr;
        QStringList captions;
        QList<QLabel *> values;
    };

    void setFields(Section &section, const Fields &fields);
    void showFields(const Fields &transfer, const Fields &info, const Fields &format = {});
    // `onlyFile` restricts the Files tab to one file (single-file torrents).
    void setContent(const Path &folder, const QString &onlyFile = {}, const Path &finalFile = {});
    void updatePreview();
    void setLog(const QStringList &lines);

    QStackedLayout *m_stack = nullptr;
    QLabel *m_placeholder = nullptr;
    QWidget *m_content = nullptr;
    Section m_transfer;
    Section m_format;
    Section m_info;

    QStackedLayout *m_formatsStack = nullptr;
    FormatsTree *m_formatsTree = nullptr;

    Path m_folder;
    QString m_onlyFile;
    QString m_contentKey;     // folder + final file: the preview is rescanned when it changes
    QString m_previewFile;
    QStackedLayout *m_filesStack = nullptr;
    QTreeView *m_filesView = nullptr;
    QFileSystemModel *m_filesModel = nullptr;
    QLabel *m_previewImage = nullptr;
    QLabel *m_previewInfo = nullptr;
    QPushButton *m_openButton = nullptr;
    QPushButton *m_openFolderButton = nullptr;

    QPlainTextEdit *m_log = nullptr;
    int m_logLines = -1;
};
