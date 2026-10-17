#pragma once

#include <QDialog>
#include <QJsonArray>
#include <QJsonObject>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QProcess;
class QProgressBar;
class QPushButton;
class QTreeWidget;

// Shown when a media link is added: asks yt-dlp what the link offers (title,
// metadata, formats) and lets the user pick the quality or exact formats and
// the folder before the download starts, like the torrent "add" dialog.
class MediaAddDialog final : public QDialog
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(MediaAddDialog)

public:
    explicit MediaAddDialog(const QString &url, QWidget *parent = nullptr);
    ~MediaAddDialog() override;

private:
    void startProbe();
    void onProbeFinished(int exitCode);
    void loadThumbnail(const QString &url);
    void populateFormats();
    void onSelectionChanged();
    void updateSummary();
    QString selectedFormat() const;
    void accept() override;

    QString m_url;
    QProcess *m_probe = nullptr;
    QJsonObject m_info;
    QJsonArray m_formats;
    bool m_updatingSelection = false;

    QLabel *m_thumbnail = nullptr;
    QLabel *m_titleLabel = nullptr;
    QLabel *m_metaLabel = nullptr;
    QLabel *m_statusLabel = nullptr;
    QProgressBar *m_busy = nullptr;
    QComboBox *m_qualityCombo = nullptr;
    QPushButton *m_reloadButton = nullptr;
    QTreeWidget *m_formatsTree = nullptr;
    QLabel *m_summaryLabel = nullptr;
    QLineEdit *m_savePathEdit = nullptr;
    QCheckBox *m_dontShowAgain = nullptr;
};
