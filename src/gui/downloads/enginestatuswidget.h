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

#pragma once

#include <functional>

#include <QWidget>

#include "base/path.h"

class QLabel;
class QPushButton;

namespace Download
{
    class Engine;
    class EngineProcess;
}

// Shows whether an engine is installed and its version, and offers to update
// it or (Windows) download it into the application's data folder.
class EngineStatusWidget final : public QWidget
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(EngineStatusWidget)

public:
    // `onDownloaded` receives the path of a freshly downloaded executable.
    EngineStatusWidget(const Download::Engine *engine, QString downloadUrl, QString exeName
        , std::function<void (const Path &)> onDownloaded, QWidget *parent = nullptr);

    void refresh();

private:
    void runEngine(const QStringList &arguments, bool isUpdate);
    void downloadEngine();

    const Download::Engine *m_engine = nullptr;
    QString m_downloadUrl;
    QString m_exeName;
    std::function<void (const Path &)> m_onDownloaded;
    Download::EngineProcess *m_process = nullptr;
    QString m_output;
    QLabel *m_statusLabel = nullptr;
    QPushButton *m_updateButton = nullptr;
    QPushButton *m_downloadButton = nullptr;
};
