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

protected:
    void showEvent(QShowEvent *event) override
    {
        QTreeView::showEvent(event);
        // With uniform row heights the row height is cached on the first layout,
        // which for a tab created hidden happens before the theme's item padding
        // is applied; lay out again once visible so rows match the transfer list.
        doItemsLayout();
    }
};
