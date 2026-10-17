#pragma once

#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QSpinBox;

// "yt-dlp" page of the Options dialog: engine, folders, quality and
// post-processing settings for media downloads.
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
    // Network and queue
    QSpinBox *m_maxActiveSpin = nullptr;
    QSpinBox *m_rateLimitSpin = nullptr;
    QSpinBox *m_fragmentsSpin = nullptr;
    QComboBox *m_cookiesCombo = nullptr;
    QCheckBox *m_useCookiesFile = nullptr;
    QLabel *m_cookiesStatus = nullptr;
    // Advanced
    QLineEdit *m_extraArgsEdit = nullptr;
};
