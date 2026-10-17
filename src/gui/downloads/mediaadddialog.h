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

#include "base/downloads/downloadengine.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class FormatsTree;

namespace Download
{
    class MediaProbe;
}

// Shown when a media link is added: asks the engine what the link offers
// (title, metadata, formats, playlist entries or gallery files) and lets the
// user pick the engine, quality, entries and folder before downloading, like
// the torrent "add" dialog.
class MediaAddDialog final : public QDialog
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(MediaAddDialog)

public:
    MediaAddDialog(const QString &url, Download::EngineType engine, QWidget *parent = nullptr);

private:
    Download::EngineType currentEngine() const;
    void startProbe();
    void onProbeFinished(const Download::ProbeResult &result);
    void loadThumbnail(const QString &url);
    void onFormatSelectionChanged();
    void updateControls();
    void updateSummary();
    QString selectedFormat() const;
    // gallery-dl --range from the checked files ("1-3,7"); empty = all.
    QString selectedRange() const;
    void accept() override;

    QString m_url;
    Download::MediaProbe *m_probe = nullptr;
    Download::ProbeResult m_result;
    bool m_updatingSelection = false;

    QLabel *m_thumbnail = nullptr;
    QLabel *m_titleLabel = nullptr;
    QLabel *m_metaLabel = nullptr;
    QLabel *m_statusLabel = nullptr;
    QProgressBar *m_busy = nullptr;
    QComboBox *m_engineCombo = nullptr;
    QComboBox *m_qualityCombo = nullptr;
    QPushButton *m_reloadButton = nullptr;
    QPushButton *m_checkAllButton = nullptr;
    FormatsTree *m_formatsTree = nullptr;
    QLabel *m_summaryLabel = nullptr;
    QLineEdit *m_savePathEdit = nullptr;
    QCheckBox *m_subfolderCheck = nullptr;
    QCheckBox *m_dontShowAgain = nullptr;
};
