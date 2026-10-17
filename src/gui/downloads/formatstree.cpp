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

#include "formatstree.h"

#include <QHeaderView>
#include <QJsonObject>

#include "base/utils/misc.h"
#include "downloadtext.h"
#include "gui/uithememanager.h"

using namespace Qt::Literals::StringLiterals;

FormatsTree::FormatsTree(QWidget *parent)
    : QTreeWidget(parent)
{
    setRootIsDecorated(false);
    setUniformRowHeights(true);
    setFrameShape(QFrame::NoFrame);
    setSelectionBehavior(QAbstractItemView::SelectRows);
}

FormatsTree::Mode FormatsTree::mode() const
{
    return m_mode;
}

void FormatsTree::clearContents()
{
    clear();
    m_contentKey.clear();
}

void FormatsTree::setFormats(const QJsonArray &formats, const QStringList &markedIds)
{
    // Rebuild only when something changed (the panel refreshes on every progress tick).
    QStringList keyParts;
    for (const QJsonValue &value : formats)
        keyParts.append(value.toObject().value(u"format_id"_s).toString());
    const QString key = u"F|"_s + keyParts.join(u',') + u'|' + markedIds.join(u',');
    if ((m_mode == Mode::Formats) && (key == m_contentKey))
        return;
    m_mode = Mode::Formats;
    m_contentKey = key;

    clear();
    setHeaderLabels({tr("ID"), tr("Container"), tr("Resolution"), tr("FPS"), tr("Video codec"), tr("Audio codec")
        , tr("Bitrate"), tr("Size"), tr("Dynamic range"), tr("Protocol"), tr("Note")});

    // yt-dlp lists formats worst to best: show the best first.
    for (qsizetype i = formats.size() - 1; i >= 0; --i)
    {
        const QJsonObject f = formats.at(i).toObject();
        const QString id = f.value(u"format_id"_s).toString();
        const qint64 size = DownloadText::formatSize(f);
        auto *item = new QTreeWidgetItem(this, {
            id,
            f.value(u"ext"_s).toString(),
            f.value(u"resolution"_s).toString(),
            DownloadText::frameRate(f.value(u"fps"_s).toDouble()),
            DownloadText::codec(f.value(u"vcodec"_s).toString()),
            DownloadText::codec(f.value(u"acodec"_s).toString()),
            DownloadText::bitrate(f.value(u"tbr"_s).toDouble()),
            DownloadText::size(size > 0 ? size : -1),
            f.value(u"dynamic_range"_s).toString(),
            f.value(u"protocol"_s).toString(),
            f.value(u"format_note"_s).toString()});
        item->setData(0, Qt::UserRole, static_cast<int>(i));
        if (markedIds.contains(id))
        {
            QFont font = item->font(0);
            font.setBold(true);
            for (int col = 0; col < columnCount(); ++col)
                item->setFont(col, font);
            item->setIcon(0, UIThemeManager::instance()->getIcon(u"checked-completed"_s, u"completed"_s));
            item->setToolTip(0, tr("Downloaded format"));
        }
    }
    resizeColumns();
}

void FormatsTree::setEntries(const Mode mode, const QJsonArray &entries)
{
    m_mode = mode;
    m_contentKey.clear();
    clear();

    if (mode == Mode::PlaylistEntries)
        setHeaderLabels({u"#"_s, tr("Title"), tr("Duration"), tr("Uploader")});
    else
        setHeaderLabels({u"#"_s, tr("File"), tr("Resolution"), tr("Size")});

    for (qsizetype i = 0; i < entries.size(); ++i)
    {
        const QJsonObject e = entries.at(i).toObject();
        QStringList columns {QString::number(i + 1)};
        if (mode == Mode::PlaylistEntries)
        {
            columns << e.value(u"title"_s).toString()
                    << DownloadText::duration(e.value(u"duration"_s).toVariant().toLongLong())
                    << e.value(u"uploader"_s).toString();
        }
        else
        {
            const qint64 size = e.value(u"size"_s).toVariant().toLongLong();
            columns << e.value(u"name"_s).toString() << e.value(u"resolution"_s).toString()
                    << DownloadText::size((size > 0) ? size : -1);
        }
        auto *item = new QTreeWidgetItem(this, columns);
        item->setData(0, Qt::UserRole, static_cast<int>(i));
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(0, Qt::Checked);
    }
    resizeColumns();
}

QList<int> FormatsTree::selectedRows() const
{
    QList<int> result;
    for (const QTreeWidgetItem *item : selectedItems())
        result.append(item->data(0, Qt::UserRole).toInt());
    return result;
}

QList<int> FormatsTree::checkedIndexes() const
{
    QList<int> result;
    for (int i = 0; i < topLevelItemCount(); ++i)
    {
        const QTreeWidgetItem *item = topLevelItem(i);
        if (item->checkState(0) == Qt::Checked)
            result.append(item->data(0, Qt::UserRole).toInt());
    }
    return result;
}

void FormatsTree::setAllChecked(const bool checked)
{
    for (int i = 0; i < topLevelItemCount(); ++i)
        topLevelItem(i)->setCheckState(0, checked ? Qt::Checked : Qt::Unchecked);
}

void FormatsTree::resizeColumns()
{
    for (int col = 0; col < columnCount(); ++col)
        resizeColumnToContents(col);
}
