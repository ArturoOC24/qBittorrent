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

#include "downloadactions.h"

#include <QMessageBox>
#include <QPointer>
#include <QPushButton>

#include "base/bittorrent/session.h"
#include "base/bittorrent/torrent.h"
#include "base/downloads/mediadownload.h"
#include "base/downloads/mediadownloadmanager.h"
#include "base/preferences.h"
#include "gui/deletionconfirmationdialog.h"
#include "gui/utils.h"
#include "downloadtext.h"

namespace
{
    class DownloadActionsText
    {
        Q_DECLARE_TR_FUNCTIONS(DownloadActions)

    public:
        static QString duplicateTitle() { return tr("Link already added"); }
        static QString duplicateText(const QString &name, const QString &engine, const QString &state)
        {
            return tr("This link is already in the %1 list:\n\n%2\n(%3)").arg(engine, name, state);
        }
        static QString addAgain() { return tr("Add again"); }
        static QString resumeExisting() { return tr("Resume the existing one"); }

        static QString question(const int count, const QString &name)
        {
            return (count == 1)
                ? tr("Are you sure you want to remove '%1' from the download list?").arg(name.toHtmlEscaped())
                : tr("Are you sure you want to remove these %1 downloads from the download list?").arg(count);
        }
    };
}

void DownloadActions::start(const QList<Download::MediaDownload *> &downloads, const bool force)
{
    auto *manager = Download::MediaDownloadManager::instance();
    if (!manager)
        return;
    for (Download::MediaDownload *download : downloads)
        manager->startDownload(download, force);
}

void DownloadActions::stop(const QList<Download::MediaDownload *> &downloads)
{
    for (Download::MediaDownload *download : downloads)
    {
        if (!download->isFinished() || (download->state() == Download::DownloadState::Queued))
            download->stop();
    }
}

void DownloadActions::openFolders(const QList<Download::MediaDownload *> &downloads)
{
    for (const Download::MediaDownload *download : downloads)
        Utils::Gui::openPath(download->effectiveFolder());
}

void DownloadActions::openMainFiles(const QList<Download::MediaDownload *> &downloads)
{
    for (const Download::MediaDownload *download : downloads)
    {
        if (const Path file = download->mainFile(); !file.isEmpty())
            Utils::Gui::openPath(file);
    }
}

void DownloadActions::remove(QWidget *parent, const QList<Download::MediaDownload *> &downloads
    , const QList<BitTorrent::TorrentID> &torrents, const bool deleteFiles)
{
    const qsizetype count = downloads.size() + torrents.size();
    if (count == 0)
        return;

    // The downloads may go away while the dialog is open.
    QList<QPointer<Download::MediaDownload>> guarded;
    for (Download::MediaDownload *download : downloads)
        guarded.append(download);

    const auto doRemove = [guarded, torrents](const bool withFiles)
    {
        auto *session = BitTorrent::Session::instance();
        const auto option = withFiles ? BitTorrent::TorrentRemoveOption::RemoveContent : BitTorrent::TorrentRemoveOption::KeepContent;
        for (const BitTorrent::TorrentID &id : torrents)
            session->removeTorrent(id, option);

        if (auto *manager = Download::MediaDownloadManager::instance())
        {
            for (const QPointer<Download::MediaDownload> &download : guarded)
            {
                if (download)
                    manager->removeDownload(download, withFiles);
            }
        }
    };

    if (!Preferences::instance()->confirmTorrentDeletion())
    {
        doRemove(deleteFiles);
        return;
    }

    QString firstName;
    if (!downloads.isEmpty())
        firstName = downloads.first()->name();
    else if (const BitTorrent::Torrent *torrent = BitTorrent::Session::instance()->getTorrent(torrents.first()))
        firstName = torrent->name();

    auto *dialog = new DeletionConfirmationDialog(parent, static_cast<int>(count), firstName, deleteFiles);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setMessage(DownloadActionsText::question(static_cast<int>(count), firstName));
    QObject::connect(dialog, &DeletionConfirmationDialog::accepted, parent, [dialog, doRemove]
    {
        doRemove(dialog->isRemoveContentSelected());
    });
    dialog->open();
}

bool DownloadActions::confirmDuplicate(QWidget *parent, const QString &url)
{
    auto *manager = Download::MediaDownloadManager::instance();
    Download::MediaDownload *existing = manager ? manager->findDownload(url) : nullptr;
    if (!existing)
        return true;

    QMessageBox box {QMessageBox::Information, DownloadActionsText::duplicateTitle()
        , DownloadActionsText::duplicateText(existing->name(), existing->engineName(), DownloadText::state(existing->state()))
        , QMessageBox::NoButton, parent};
    QPushButton *resumeButton = nullptr;
    if (existing->canStart())
        resumeButton = box.addButton(DownloadActionsText::resumeExisting(), QMessageBox::AcceptRole);
    QPushButton *againButton = box.addButton(DownloadActionsText::addAgain(), QMessageBox::DestructiveRole);
    QPushButton *cancelButton = box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(resumeButton ? resumeButton : cancelButton);
    box.exec();

    if (resumeButton && (box.clickedButton() == resumeButton))
    {
        manager->startDownload(existing);
        return false;
    }
    return box.clickedButton() == againButton;
}
