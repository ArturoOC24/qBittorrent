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

#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QSpinBox;
class EngineStatusWidget;

// "yt-dlp" page of the Options dialog: yt-dlp settings plus the settings
// shared by every media engine (folders, queue, cookies, notifications).
class MediaDownloadOptionsPage final : public QWidget
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(MediaDownloadOptionsPage)

public:
    explicit MediaDownloadOptionsPage(QWidget *parent = nullptr);

    void load();
    void save() const;

signals:
    void settingsChanged();

private:
    void updateEnabledState();
    void watch(QWidget *widget);

    // Engine
    QLineEdit *m_enginePathEdit = nullptr;
    QLineEdit *m_ffmpegPathEdit = nullptr;
    EngineStatusWidget *m_engineStatus = nullptr;
    // Saving
    QCheckBox *m_useTorrentFolders = nullptr;
    QLineEdit *m_downloadFolderEdit = nullptr;
    QLineEdit *m_tempFolderEdit = nullptr;
    QLineEdit *m_filenameTemplateEdit = nullptr;
    // Quality
    QComboBox *m_qualityCombo = nullptr;
    QCheckBox *m_showAddDialog = nullptr;
    QLineEdit *m_customFormatEdit = nullptr;
    QComboBox *m_mergeFormatCombo = nullptr;
    QCheckBox *m_extractAudio = nullptr;
    QComboBox *m_audioFormatCombo = nullptr;
    // Subtitles and metadata
    QCheckBox *m_writeSubs = nullptr;
    QCheckBox *m_writeAutoSubs = nullptr;
    QLineEdit *m_subLangsEdit = nullptr;
    QCheckBox *m_embedSubs = nullptr;
    QCheckBox *m_writeThumbnail = nullptr;
    QCheckBox *m_embedThumbnail = nullptr;
    QCheckBox *m_embedMetadata = nullptr;
    QCheckBox *m_embedChapters = nullptr;
    QCheckBox *m_sponsorBlock = nullptr;
    // Queue and network (shared)
    QSpinBox *m_maxActiveSpin = nullptr;
    QSpinBox *m_maxPerSiteSpin = nullptr;
    QSpinBox *m_engineMaxSpin = nullptr;
    QSpinBox *m_rateLimitSpin = nullptr;
    QSpinBox *m_fragmentsSpin = nullptr;
    QCheckBox *m_watchClipboard = nullptr;
    QCheckBox *m_notifyOnCompletion = nullptr;
    // Cookies (shared)
    QCheckBox *m_useCookiesFile = nullptr;
    QLabel *m_cookiesStatus = nullptr;
    QComboBox *m_cookiesCombo = nullptr;
    // Advanced
    QLineEdit *m_extraArgsEdit = nullptr;
};
