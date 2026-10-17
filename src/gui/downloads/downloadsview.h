#pragma once

#include <QHeaderView>
#include <QTreeView>

// Plain tree view used by the download tabs. It exists as its own class so the
// theme can style it exactly like the transfer list (QSS type selector).
class DownloadsView : public QTreeView
{
    Q_OBJECT

public:
    explicit DownloadsView(QWidget *parent = nullptr)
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
};
