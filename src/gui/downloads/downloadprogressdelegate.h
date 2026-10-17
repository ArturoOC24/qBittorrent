#pragma once

#include <QStyledItemDelegate>

#include "gui/progressbarpainter.h"

// Draws a flat progress bar (matching the transfer list) in the given column;
// the model exposes the 0..100 progress as an int under Qt::UserRole.
class DownloadProgressDelegate final : public QStyledItemDelegate
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(DownloadProgressDelegate)

public:
    explicit DownloadProgressDelegate(const int progressColumn, QObject *parent = nullptr)
        : QStyledItemDelegate(parent)
        , m_progressColumn {progressColumn}
    {
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;

private:
    int m_progressColumn = 0;
    ProgressBarPainter m_progressBarPainter;
};
