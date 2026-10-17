#include "downloaddetailspanel.h"

#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QStackedLayout>
#include <QSplitter>
#include <QTabWidget>
#include <QToolButton>

#include "base/bittorrent/infohash.h"
#include "base/bittorrent/torrent.h"
#include "base/downloads/mediadownload.h"
#include "base/utils/misc.h"
#include "gui/collapsiblesplitter.h"
#include "gui/uithememanager.h"

using namespace Qt::Literals::StringLiterals;

namespace
{
    QString sizeText(const qint64 size)
    {
        return (size >= 0) ? Utils::Misc::friendlyUnit(size) : u"-"_s;
    }

    QString speedText(const qint64 speed)
    {
        return (speed > 0) ? Utils::Misc::friendlyUnit(speed, true) : u"-"_s;
    }

    QString etaText(const qint64 eta)
    {
        return (eta > 0) ? Utils::Misc::userFriendlyDuration(eta) : u"-"_s;
    }
}

DownloadDetailsPanel::DownloadDetailsPanel(QWidget *parent)
    : QWidget(parent)
{
    // Same object name as the torrent properties panel so it inherits its card styling.
    setObjectName(u"propertiesPanel"_s);

    auto *outer = new QHBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);

    auto *tabs = new QTabWidget(this);
    outer->addWidget(tabs);

    auto *page = new QWidget(tabs);
    m_stack = new QStackedLayout(page);

    m_placeholder = new QLabel(tr("Select a download to see its details."), page);
    m_placeholder->setAlignment(Qt::AlignCenter);
    m_placeholder->setEnabled(false);
    m_stack->addWidget(m_placeholder);

    m_content = new QWidget(page);
    auto *columns = new QHBoxLayout(m_content);
    columns->setContentsMargins(0, 0, 0, 0);
    columns->setSpacing(10);

    const auto makeSection = [this, columns](Section &section, const QString &title)
    {
        section.box = new QGroupBox(title, m_content);
        section.grid = new QGridLayout(section.box);
        section.grid->setColumnStretch(1, 1);
        section.grid->setRowStretch(100, 1);
        columns->addWidget(section.box, 1);
    };
    makeSection(m_transfer, tr("Transfer"));
    makeSection(m_info, tr("Information"));

    m_stack->addWidget(m_content);
    tabs->addTab(page, tr("General"));
    clear();
}

QSplitter *DownloadDetailsPanel::createSplitter(QWidget *view, DownloadDetailsPanel *panel, QWidget *parent)
{
    auto *splitter = new CollapsibleSplitter(Qt::Vertical, parent);
    splitter->setChildrenCollapsible(false);
    splitter->setHandleWidth(15);
    splitter->setFrameShape(QFrame::NoFrame);
    splitter->addWidget(view);
    splitter->addWidget(panel);
    splitter->setCollapsible(1, true);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 2);

    if (auto *handle = qobject_cast<CollapsibleSplitterHandle *>(splitter->handle(1)))
    {
        QToolButton *pill = handle->toggleButton();
        const auto refresh = [splitter, pill]
        {
            const bool hidden = (splitter->sizes().value(1) == 0);
            pill->setIcon(UIThemeManager::instance()->getIcon(hidden ? u"sort-asc"_s : u"sort-desc"_s));
            pill->setToolTip(hidden ? tr("Show details panel") : tr("Hide details panel"));
        };
        refresh();
        QObject::connect(splitter, &QSplitter::splitterMoved, pill, refresh);
        QObject::connect(pill, &QToolButton::clicked, splitter, [splitter, refresh]
        {
            const int total = splitter->height();
            if (splitter->sizes().value(1) == 0)
                splitter->setSizes({(total * 3) / 5, (total * 2) / 5});
            else
                splitter->setSizes({total, 0});
            refresh();
        });
    }
    return splitter;
}

void DownloadDetailsPanel::clear()
{
    m_stack->setCurrentWidget(m_placeholder);
}

void DownloadDetailsPanel::setFields(Section &section, const Fields &fields)
{
    QStringList captions;
    for (const auto &field : fields)
        captions.append(field.first);

    if (captions != section.captions)
    {
        qDeleteAll(section.box->findChildren<QLabel *>(QString(), Qt::FindDirectChildrenOnly));
        section.values.clear();
        section.captions = captions;

        for (int i = 0; i < fields.size(); ++i)
        {
            auto *caption = new QLabel(fields.at(i).first + u":"_s, section.box);
            caption->setEnabled(false);
            auto *value = new QLabel(section.box);
            value->setTextInteractionFlags(Qt::TextSelectableByMouse);
            value->setWordWrap(true);
            section.grid->addWidget(caption, i, 0, Qt::AlignTop);
            section.grid->addWidget(value, i, 1, Qt::AlignTop);
            section.values.append(value);
        }
    }

    for (int i = 0; i < fields.size(); ++i)
        section.values.at(i)->setText(fields.at(i).second);
}

void DownloadDetailsPanel::showFields(const Fields &transfer, const Fields &info)
{
    setFields(m_transfer, transfer);
    setFields(m_info, info);
    m_stack->setCurrentWidget(m_content);
}

void DownloadDetailsPanel::showMedia(const Download::MediaDownload *d, const QString &status)
{
    const Fields transfer {
        {tr("Status"), status},
        {tr("Progress"), u"%1%"_s.arg(d->progress())},
        {tr("Downloaded"), sizeText(d->downloadedSize())},
        {tr("Size"), sizeText(d->totalSize())},
        {tr("Speed"), speedText(d->downloadSpeed())},
        {tr("ETA"), etaText(d->eta())}
    };
    Fields info {
        {tr("Name"), d->name()},
        {tr("Type"), u"yt-dlp"_s},
        {tr("Link"), d->url()},
        {tr("Save path"), d->savePath().toString()}
    };
    if (!d->errorMessage().isEmpty())
        info.append({tr("Error"), d->errorMessage()});
    showFields(transfer, info);
}

void DownloadDetailsPanel::showTorrent(const BitTorrent::Torrent *t, const QString &status)
{
    const Fields transfer {
        {tr("Status"), status},
        {tr("Progress"), u"%1%"_s.arg(static_cast<int>(t->progress() * 100))},
        {tr("Downloaded"), sizeText(t->totalDownload())},
        {tr("Size"), sizeText(t->totalSize())},
        {tr("Speed"), speedText(t->downloadPayloadRate())},
        {tr("ETA"), etaText(t->eta())}
    };
    const Fields info {
        {tr("Name"), t->name()},
        {tr("Type"), tr("Torrent")},
        {tr("Hash"), t->id().toString()},
        {tr("Save path"), t->savePath().toString()}
    };
    showFields(transfer, info);
}
