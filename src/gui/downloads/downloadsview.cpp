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

#include "downloadsview.h"

#include <QHeaderView>
#include <QMenu>

#include "base/settingsstorage.h"

DownloadsView::DownloadsView(QWidget *parent)
    : QTreeView(parent)
{
    setRootIsDecorated(false);
    setAlternatingRowColors(false);
    setSelectionBehavior(QAbstractItemView::SelectRows);
    setSelectionMode(QAbstractItemView::ExtendedSelection);
    setUniformRowHeights(true);
    setEditTriggers(QAbstractItemView::NoEditTriggers);
    setFrameShape(QFrame::NoFrame);
    header()->setStretchLastSection(false);
}

void DownloadsView::setupColumns(const QString &settingsKey, const QList<int> &hiddenByDefault)
{
    m_settingsKey = settingsKey;

    const QByteArray state = SettingsStorage::instance()->loadValue<QByteArray>(m_settingsKey);
    if (state.isEmpty() || !header()->restoreState(state))
    {
        for (const int column : hiddenByDefault)
            setColumnHidden(column, true);
    }

    header()->setContextMenuPolicy(Qt::CustomContextMenu);
    header()->setSectionsMovable(true);
    connect(header(), &QWidget::customContextMenuRequested, this, &DownloadsView::showHeaderMenu);
    connect(header(), &QHeaderView::sectionMoved, this, &DownloadsView::saveHeaderState);
    connect(header(), &QHeaderView::sectionResized, this, &DownloadsView::saveHeaderState);
}

void DownloadsView::showEvent(QShowEvent *event)
{
    QTreeView::showEvent(event);
    // With uniform row heights the row height is cached on the first layout,
    // which for a tab created hidden happens before the theme's item padding
    // is applied; lay out again once visible so rows match the transfer list.
    doItemsLayout();
}

int DownloadsView::visibleColumnsCount() const
{
    int count = 0;
    for (int i = 0; i < header()->count(); ++i)
    {
        if (!isColumnHidden(i))
            ++count;
    }
    return count;
}

void DownloadsView::saveHeaderState() const
{
    if (!m_settingsKey.isEmpty())
        SettingsStorage::instance()->storeValue(m_settingsKey, header()->saveState());
}

// Same menu as the transfer list header: one checkable entry per column plus
// "Resize columns".
void DownloadsView::showHeaderMenu()
{
    if (!model())
        return;

    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->setTitle(tr("Column visibility"));
    menu->setToolTipsVisible(true);

    for (int i = 0; i < model()->columnCount(); ++i)
    {
        const QString name = model()->headerData(i, Qt::Horizontal, Qt::DisplayRole).toString();
        QAction *action = menu->addAction(name, this, [this, i](const bool checked)
        {
            if (!checked && (visibleColumnsCount() <= 1))
                return;

            setColumnHidden(i, !checked);
            if (checked && (columnWidth(i) <= 5))
                resizeColumnToContents(i);
            saveHeaderState();
        });
        action->setCheckable(true);
        action->setChecked(!isColumnHidden(i));
        const QVariant toolTip = model()->headerData(i, Qt::Horizontal, Qt::ToolTipRole);
        if (!toolTip.isNull())
            action->setToolTip(toolTip.toString());
    }

    menu->addSeparator();
    QAction *resizeAction = menu->addAction(tr("Resize columns"), this, [this]
    {
        for (int i = 0; i < header()->count(); ++i)
        {
            if (!isColumnHidden(i))
                resizeColumnToContents(i);
        }
        saveHeaderState();
    });
    resizeAction->setToolTip(tr("Resize all non-hidden columns to the size of their contents"));

    menu->popup(QCursor::pos());
}
