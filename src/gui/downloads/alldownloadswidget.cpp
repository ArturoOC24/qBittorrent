#include "alldownloadswidget.h"

#include <QHeaderView>
#include <QTreeView>
#include <QVBoxLayout>

#include "alldownloadsmodel.h"

AllDownloadsWidget::AllDownloadsWidget(QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    m_view = new QTreeView(this);
    m_view->setRootIsDecorated(false);
    m_view->setAlternatingRowColors(true);
    m_view->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_view->setUniformRowHeights(true);
    m_view->setEditTriggers(QAbstractItemView::NoEditTriggers);

    m_model = new AllDownloadsModel(this);
    m_view->setModel(m_model);
    m_view->header()->setStretchLastSection(false);
    m_view->header()->resizeSection(AllDownloadsModel::TR_NAME, 360);

    layout->addWidget(m_view);
}
