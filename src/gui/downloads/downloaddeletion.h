#pragma once

#include <functional>

#include <QWidget>

#include "base/preferences.h"
#include "gui/deletionconfirmationdialog.h"

// Shows the same removal confirmation as the torrent list (when enabled in the
// preferences) and then calls `remove(deleteFiles)`.
inline void confirmDownloadRemoval(QWidget *parent, const int count, const QString &firstName
    , const bool deleteFiles, std::function<void(bool)> remove)
{
    if (count <= 0)
        return;

    if (!Preferences::instance()->confirmTorrentDeletion())
    {
        remove(deleteFiles);
        return;
    }

    auto *dialog = new DeletionConfirmationDialog(parent, count, firstName, deleteFiles);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setMessage((count == 1)
        ? QObject::tr("Are you sure you want to remove '%1' from the download list?").arg(firstName.toHtmlEscaped())
        : QObject::tr("Are you sure you want to remove these %1 downloads from the download list?").arg(count));
    QObject::connect(dialog, &DeletionConfirmationDialog::accepted, parent
        , [dialog, remove = std::move(remove)] { remove(dialog->isRemoveContentSelected()); });
    dialog->open();
}
