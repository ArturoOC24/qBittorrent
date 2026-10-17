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

#include "enginestatuswidget.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>

#include "base/downloads/downloadengine.h"
#include "base/downloads/engineprocess.h"
#include "base/downloads/mediadownloadmanager.h"
#include "base/net/downloadmanager.h"
#include "base/preferences.h"
#include "base/utils/fs.h"

using namespace Qt::Literals::StringLiterals;

EngineStatusWidget::EngineStatusWidget(const Download::Engine *engine, QString downloadUrl, QString exeName
        , std::function<void (const Path &)> onDownloaded, QWidget *parent)
    : QWidget(parent)
    , m_engine {engine}
    , m_downloadUrl {std::move(downloadUrl)}
    , m_exeName {std::move(exeName)}
    , m_onDownloaded {std::move(onDownloaded)}
    , m_process {new Download::EngineProcess(this)}
{
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    m_statusLabel = new QLabel(this);
    m_statusLabel->setWordWrap(true);
    m_statusLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_updateButton = new QPushButton(this);
    m_downloadButton = new QPushButton(tr("Download"), this);
    m_downloadButton->setToolTip(tr("Download the latest release into qBittorrent's data folder"));
    layout->addWidget(m_statusLabel, 1);
    layout->addWidget(m_updateButton);
    layout->addWidget(m_downloadButton);
#ifndef Q_OS_WIN
    m_downloadButton->hide();
#endif

    connect(m_updateButton, &QPushButton::clicked, this, [this]
    {
        const QStringList args = m_engine->updateArguments();
        if (!args.isEmpty())
            runEngine(args, true);
    });
    connect(m_downloadButton, &QPushButton::clicked, this, &EngineStatusWidget::downloadEngine);

    refresh();
}

void EngineStatusWidget::refresh()
{
    const Download::EngineCommand command = m_engine->command();
    m_updateButton->setText((m_engine->type() == Download::EngineType::YtDlp) ? tr("Update") : tr("Check for updates"));
    m_updateButton->setEnabled(!command.isEmpty());
    if (command.isEmpty())
    {
        m_statusLabel->setText(tr("%1 was not found.").arg(m_engine->displayName()));
        return;
    }
    m_statusLabel->setText(tr("Checking version..."));
    runEngine(m_engine->versionArguments(), false);
}

void EngineStatusWidget::runEngine(const QStringList &arguments, const bool isUpdate)
{
    m_output.clear();
    m_process->disconnect(this, nullptr);
    connect(m_process, &Download::EngineProcess::outputLine, this, [this](const QString &line) { m_output += line + u'\n'; });
    connect(m_process, &Download::EngineProcess::errorLine, this, [this](const QString &line) { m_output += line + u'\n'; });
    connect(m_process, &Download::EngineProcess::finished, this, [this, isUpdate](const int exitCode)
    {
        const QString output = m_output.trimmed();
        if (isUpdate)
        {
            QMessageBox::information(this, m_engine->displayName(), output.isEmpty() ? tr("Exit code %1").arg(exitCode) : output);
            refresh();
            return;
        }
        const QString version = output.section(u'\n', 0, 0);
        const QString program = m_engine->command().program;
        m_statusLabel->setText(tr("Version %1 (%2)").arg(version, program));
    });
    connect(m_process, &Download::EngineProcess::failedToStart, this, [this]
    {
        m_statusLabel->setText(tr("%1 could not be started.").arg(m_engine->displayName()));
    });
    if (isUpdate)
        m_updateButton->setEnabled(false);
    m_process->start(m_engine->command(), arguments);
}

void EngineStatusWidget::downloadEngine()
{
    const auto *manager = Download::MediaDownloadManager::instance();
    if (!manager || m_downloadUrl.isEmpty())
        return;

    m_downloadButton->setEnabled(false);
    m_statusLabel->setText(tr("Downloading %1...").arg(m_exeName));
    const Path target = manager->enginesFolder() / Path(m_exeName);
    Net::DownloadManager::instance()->download(Net::DownloadRequest(m_downloadUrl).saveToFile(true).limit(200 * 1024 * 1024)
        , Preferences::instance()->useProxyForGeneralPurposes(), this, [this, target](const Net::DownloadResult &result)
    {
        m_downloadButton->setEnabled(true);
        if (result.status != Net::DownloadStatus::Success)
        {
            m_statusLabel->setText(tr("Download failed: %1").arg(result.errorString));
            return;
        }
        Utils::Fs::mkpath(target.parentPath());
        Utils::Fs::removeFile(target);
        if (!Utils::Fs::renameFile(result.filePath, target) && !Utils::Fs::copyFile(result.filePath, target))
        {
            m_statusLabel->setText(tr("Could not save %1").arg(target.toString()));
            return;
        }
        if (m_onDownloaded)
            m_onDownloaded(target);
        refresh();
    });
}
