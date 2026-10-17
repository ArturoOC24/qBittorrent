#include "alldownloadswidget.h"

#include <QHeaderView>
#include <QItemSelectionModel>
#include <QSplitter>
#include <QVBoxLayout>

#include "alldownloadsmodel.h"
#include "downloaddetailspanel.h"
#include "downloadprogressdelegate.h"
#include "downloadsview.h"

AllDownloadsWidget::AllDownloadsWidget(QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_view = new DownloadsView(this);
    m_model = new AllDownloadsModel(this);
    m_view->setModel(m_model);
    m_view->setItemDelegate(new DownloadProgressDelegate(AllDownloadsModel::TR_PROGRESS, m_view));
    m_view->header()->resizeSection(AllDownloadsModel::TR_NAME, 360);

    m_details = new DownloadDetailsPanel(this);
    layout->addWidget(DownloadDetailsPanel::createSplitter(m_view, m_details, this), 1);

    connect(m_view->selectionModel(), &QItemSelectionModel::currentRowChanged, this, &AllDownloadsWidget::refreshDetails);
    connect(m_model, &QAbstractItemModel::dataChanged, this, &AllDownloadsWidget::refreshDetails);
    connect(m_model, &QAbstractItemModel::rowsRemoved, this, &AllDownloadsWidget::refreshDetails);
}

void AllDownloadsWidget::refreshDetails()
{
    const QModelIndex current = m_view->currentIndex();
    if (!current.isValid())
    {
        m_details->clear();
        return;
    }

    const QString status = m_model->index(current.row(), AllDownloadsModel::TR_STATUS).data().toString();
    if (const auto *torrent = m_model->torrentForRow(current.row()))
        m_details->showTorrent(torrent, status);
    else if (const auto *media = m_model->mediaForRow(current.row()))
        m_details->showMedia(media, status);
    else
        m_details->clear();
}
