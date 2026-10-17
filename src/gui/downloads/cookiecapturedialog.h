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

#include <QDialog>
#include <QStringList>

class QComboBox;
class QLabel;
class QPushButton;

namespace Download
{
    class EngineProcess;
}

// Captures a browser's cookies through yt-dlp (or imports a cookies.txt file)
// and stores them for every future media download, so sites that need a
// signed-in session (age-restricted, members-only...) keep working.
class CookieCaptureDialog final : public QDialog
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(CookieCaptureDialog)

public:
    explicit CookieCaptureDialog(QWidget *parent = nullptr);
    ~CookieCaptureDialog() override;

    // "42 cookies from 3 sites, captured 2026-10-17 10:30" or a "none" text.
    static QString savedCookiesSummary();

private:
    void capture();
    void closeBrowserThenCapture(const QString &exeName);
    void startCapture();
    void relaunchBrowser();
    void onCaptureFinished();
    void importFile();
    void deleteSaved();
    void refreshStatus();
    void setBusy(bool busy);

    Download::EngineProcess *m_process = nullptr;
    QString m_errorReason;
    QString m_tempFile;
    // Browser closed for the capture, reopened afterwards with its session.
    QString m_relaunchPath;
    QStringList m_relaunchArgs;
    QComboBox *m_browserCombo = nullptr;
    QLabel *m_statusLabel = nullptr;
    QLabel *m_resultLabel = nullptr;
    QPushButton *m_captureButton = nullptr;
    QPushButton *m_importButton = nullptr;
    QPushButton *m_deleteButton = nullptr;
};
