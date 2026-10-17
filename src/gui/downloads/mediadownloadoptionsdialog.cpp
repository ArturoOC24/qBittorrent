#include "mediadownloadoptionsdialog.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

#include "base/downloads/mediadownloadmanager.h"
#include "base/path.h"

using namespace Qt::Literals::StringLiterals;

namespace
{
    // A line edit with a "Browse..." button that picks a file or a directory.
    QWidget *makePathPicker(QLineEdit *&edit, QWidget *parent, const bool pickDirectory, const QString &caption)
    {
        auto *container = new QWidget(parent);
        auto *layout = new QHBoxLayout(container);
        layout->setContentsMargins(0, 0, 0, 0);
        edit = new QLineEdit(container);
        auto *browse = new QPushButton(QObject::tr("Browse..."), container);
        layout->addWidget(edit);
        layout->addWidget(browse);
        QObject::connect(browse, &QPushButton::clicked, container, [edit, parent, pickDirectory, caption]
        {
            const QString picked = pickDirectory
                ? QFileDialog::getExistingDirectory(parent, caption, edit->text())
                : QFileDialog::getOpenFileName(parent, caption, edit->text());
            if (!picked.isEmpty())
                edit->setText(picked);
        });
        return container;
    }
}

MediaDownloadOptionsDialog::MediaDownloadOptionsDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Media download options"));

    auto *mainLayout = new QVBoxLayout(this);
    auto *form = new QFormLayout;

    form->addRow(tr("yt-dlp executable:"),
        makePathPicker(m_enginePathEdit, this, false, tr("Select the yt-dlp executable")));
    m_enginePathEdit->setPlaceholderText(tr("Leave empty to use yt-dlp from PATH"));

    m_useTorrentFolders = new QCheckBox(tr("Use the same folders as torrents"), this);
    form->addRow(QString(), m_useTorrentFolders);

    form->addRow(tr("Completed folder:"),
        makePathPicker(m_downloadFolderEdit, this, true, tr("Select the completed-downloads folder")));
    form->addRow(tr("Incomplete folder:"),
        makePathPicker(m_tempFolderEdit, this, true, tr("Select the temporary (incomplete) folder")));

    m_formatEdit = new QLineEdit(this);
    m_formatEdit->setPlaceholderText(u"bestvideo+bestaudio/best"_s);
    form->addRow(tr("Default format:"), m_formatEdit);

    mainLayout->addLayout(form);

    auto *note = new QLabel(tr("The format string is passed to yt-dlp's -f option. Leave empty for yt-dlp's default."), this);
    note->setWordWrap(true);
    note->setEnabled(false);
    mainLayout->addWidget(note);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    mainLayout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, [this] { saveSettings(); accept(); });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_useTorrentFolders, &QCheckBox::toggled, this, &MediaDownloadOptionsDialog::updateFolderFieldsEnabled);

    loadSettings();
}

void MediaDownloadOptionsDialog::updateFolderFieldsEnabled()
{
    const bool useTorrent = m_useTorrentFolders->isChecked();
    m_downloadFolderEdit->parentWidget()->setEnabled(!useTorrent);
    m_tempFolderEdit->parentWidget()->setEnabled(!useTorrent);
}

void MediaDownloadOptionsDialog::loadSettings()
{
    auto *manager = Download::MediaDownloadManager::instance();
    if (!manager)
        return;

    m_enginePathEdit->setText(manager->enginePath().toString());
    m_formatEdit->setText(manager->defaultFormat());

    const Path downloadOverride = manager->downloadFolderOverride();
    const Path tempOverride = manager->tempFolderOverride();
    const bool useTorrent = downloadOverride.isEmpty() && tempOverride.isEmpty();
    m_useTorrentFolders->setChecked(useTorrent);
    m_downloadFolderEdit->setText(downloadOverride.toString());
    m_tempFolderEdit->setText(tempOverride.toString());
    updateFolderFieldsEnabled();
}

void MediaDownloadOptionsDialog::saveSettings()
{
    auto *manager = Download::MediaDownloadManager::instance();
    if (!manager)
        return;

    manager->setEnginePath(Path(m_enginePathEdit->text().trimmed()));
    manager->setDefaultFormat(m_formatEdit->text().trimmed());

    if (m_useTorrentFolders->isChecked())
    {
        manager->setDownloadFolderOverride({});
        manager->setTempFolderOverride({});
    }
    else
    {
        manager->setDownloadFolderOverride(Path(m_downloadFolderEdit->text().trimmed()));
        manager->setTempFolderOverride(Path(m_tempFolderEdit->text().trimmed()));
    }
}
