#pragma once

#include <QDialog>

class QCheckBox;
class QLineEdit;

// Settings for the media (yt-dlp) download engine. Kept separate from the main
// Options dialog so the whole media-download feature stays self-contained and
// can be compiled out with the MEDIADL flag.
class MediaDownloadOptionsDialog final : public QDialog
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(MediaDownloadOptionsDialog)

public:
    explicit MediaDownloadOptionsDialog(QWidget *parent = nullptr);

private:
    void loadSettings();
    void saveSettings();
    void updateFolderFieldsEnabled();

    QLineEdit *m_enginePathEdit = nullptr;
    QCheckBox *m_useTorrentFolders = nullptr;
    QLineEdit *m_downloadFolderEdit = nullptr;
    QLineEdit *m_tempFolderEdit = nullptr;
    QLineEdit *m_formatEdit = nullptr;
};
