#include "downloadprogressdelegate.h"

#include <QModelIndex>

void DownloadProgressDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    if (index.column() != m_progressColumn)
    {
        QStyledItemDelegate::paint(painter, option, index);
        return;
    }

    const int progress = index.data(Qt::UserRole).toInt();
    m_progressBarPainter.paint(painter, option, index.data().toString(), progress);
}
