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

#include "gallerydloptionspage.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

#include "base/downloads/gallerydlengine.h"
#include "base/downloads/mediadownloadmanager.h"
#include "enginestatuswidget.h"
#include "optionspagehelpers.h"

using namespace Qt::Literals::StringLiterals;

GalleryDlOptionsPage::GalleryDlOptionsPage(QWidget *parent)
    : QWidget(parent)
{
    auto *mainLayout = new QVBoxLayout(this);
    auto *manager = Download::MediaDownloadManager::instance();

    auto *intro = new QLabel(tr("gallery-dl downloads image galleries and collections (Pixiv, DeviantArt, boorus, Imgur...). "
        "Folders, the download queue, the rate limit and cookies are shared with yt-dlp (see the yt-dlp page)."), this);
    intro->setWordWrap(true);
    mainLayout->addWidget(intro);

    // --- Engine
    QFormLayout *engine = OptionsPageHelpers::addGroup(this, mainLayout, tr("Engine"));
    engine->addRow(tr("gallery-dl executable:"), OptionsPageHelpers::makePathPicker(m_executableEdit, this, false, tr("Select the gallery-dl executable")));
    m_executableEdit->setPlaceholderText(tr("Leave empty to use gallery-dl from PATH (or the Python package)"));
    m_engineStatus = new EngineStatusWidget(manager->galleryDl()
        , u"https://github.com/mikf/gallery-dl/releases/latest/download/gallery-dl.exe"_s, u"gallery-dl.exe"_s
        , [this, manager](const Path &path)
    {
        // Applied right away so the status can check the new executable.
        Download::GalleryDlOptions options = manager->galleryDl()->options();
        options.executable = path;
        manager->galleryDl()->setOptions(options);
        m_executableEdit->setText(path.toString());
    }, this);
    engine->addRow(tr("Status:"), m_engineStatus);

    // --- Queue
    QFormLayout *queue = OptionsPageHelpers::addGroup(this, mainLayout, tr("Queue"));
    m_maxActiveSpin = new QSpinBox(this);
    m_maxActiveSpin->setRange(0, 50);
    m_maxActiveSpin->setSpecialValueText(tr("Only the global limit"));
    m_maxActiveSpin->setToolTip(tr("The limit for all engines together is on the yt-dlp page."));
    queue->addRow(tr("Maximum simultaneous gallery-dl downloads:"), m_maxActiveSpin);
    m_maxPerSiteSpin = new QSpinBox(this);
    m_maxPerSiteSpin->setRange(0, 50);
    m_maxPerSiteSpin->setSpecialValueText(tr("Unlimited"));
    m_maxPerSiteSpin->setToolTip(tr("Downloads from the same site (e.g. two albums of the same site) wait for each other beyond this number; other sites are not held up."));
    queue->addRow(tr("Maximum simultaneous downloads per site:"), m_maxPerSiteSpin);

    // --- Downloads
    QFormLayout *downloads = OptionsPageHelpers::addGroup(this, mainLayout, tr("Downloads"));
    m_filenameEdit = new QLineEdit(this);
    m_filenameEdit->setPlaceholderText(tr("gallery-dl default, e.g. {category}_{id}.{extension}"));
    downloads->addRow(tr("File name format:"), m_filenameEdit);
    m_useArchive = new QCheckBox(tr("Remember downloaded files and skip them next time (download archive)"), this);
    downloads->addRow(m_useArchive);
    m_retriesSpin = new QSpinBox(this);
    m_retriesSpin->setRange(-1, 100);
    m_retriesSpin->setSpecialValueText(tr("Infinite"));
    m_retriesSpin->setToolTip(tr("Attempts per file when a connection fails (gallery-dl -R)."));
    downloads->addRow(tr("Retries per file:"), m_retriesSpin);
    m_autoRetriesSpin = new QSpinBox(this);
    m_autoRetriesSpin->setRange(0, 20);
    m_autoRetriesSpin->setSpecialValueText(tr("Never"));
    m_autoRetriesSpin->setSuffix(tr(" times"));
    m_autoRetriesSpin->setToolTip(tr("When some files fail, run the download again this many times. "
        "Partial files continue where they stopped and finished files are skipped."));
    downloads->addRow(tr("Retry incomplete files automatically:"), m_autoRetriesSpin);
    m_sleepSpin = new QDoubleSpinBox(this);
    m_sleepSpin->setRange(0, 600);
    m_sleepSpin->setDecimals(1);
    m_sleepSpin->setSuffix(tr(" s"));
    m_sleepSpin->setToolTip(tr("Wait between files, to avoid being rate limited by the site."));
    downloads->addRow(tr("Pause between files:"), m_sleepSpin);
    m_ugoiraCombo = new QComboBox(this);
    m_ugoiraCombo->addItem(tr("Keep original"), QString());
    for (const QString &format : {u"mp4"_s, u"webm"_s, u"gif"_s, u"zip"_s})
        m_ugoiraCombo->addItem(format, format);
    m_ugoiraCombo->setToolTip(tr("Convert Pixiv animations (needs FFmpeg)."));
    downloads->addRow(tr("Pixiv animations:"), m_ugoiraCombo);

    // --- Routing
    QFormLayout *routing = OptionsPageHelpers::addGroup(this, mainLayout, tr("Links"));
    auto *builtIn = new QLabel(Download::GalleryDlEngine::defaultPreferredSites(), this);
    builtIn->setWordWrap(true);
    builtIn->setEnabled(false);
    builtIn->setTextInteractionFlags(Qt::TextSelectableByMouse);
    routing->addRow(tr("Built-in sites:"), builtIn);
    m_sitesEdit = new QPlainTextEdit(this);
    m_sitesEdit->setMaximumHeight(70);
    m_sitesEdit->setPlaceholderText(u"example.com, othersite.*"_s);
    m_sitesEdit->setToolTip(tr("Links to these sites (comma-separated) also go to gallery-dl; \"name.*\" matches any domain ending. "
        "Everything else goes to yt-dlp. A tab's \"Add link\" and \"Switch to\" choose the engine by hand."));
    routing->addRow(tr("Additional sites:"), m_sitesEdit);

    // --- Advanced
    QFormLayout *advanced = OptionsPageHelpers::addGroup(this, mainLayout, tr("Advanced"));
    m_extraArgsEdit = new QLineEdit(this);
    m_extraArgsEdit->setPlaceholderText(u"-o extractor.pixiv.include=artworks"_s);
    advanced->addRow(tr("Extra gallery-dl arguments:"), m_extraArgsEdit);

    mainLayout->addStretch();

    load();

    connect(m_executableEdit, &QLineEdit::textChanged, this, &GalleryDlOptionsPage::settingsChanged);
    connect(m_filenameEdit, &QLineEdit::textChanged, this, &GalleryDlOptionsPage::settingsChanged);
    connect(m_useArchive, &QCheckBox::toggled, this, &GalleryDlOptionsPage::settingsChanged);
    connect(m_retriesSpin, &QSpinBox::valueChanged, this, &GalleryDlOptionsPage::settingsChanged);
    connect(m_autoRetriesSpin, &QSpinBox::valueChanged, this, &GalleryDlOptionsPage::settingsChanged);
    connect(m_maxActiveSpin, &QSpinBox::valueChanged, this, &GalleryDlOptionsPage::settingsChanged);
    connect(m_maxPerSiteSpin, &QSpinBox::valueChanged, this, &GalleryDlOptionsPage::settingsChanged);
    connect(m_sleepSpin, &QDoubleSpinBox::valueChanged, this, &GalleryDlOptionsPage::settingsChanged);
    connect(m_ugoiraCombo, &QComboBox::currentIndexChanged, this, &GalleryDlOptionsPage::settingsChanged);
    connect(m_sitesEdit, &QPlainTextEdit::textChanged, this, &GalleryDlOptionsPage::settingsChanged);
    connect(m_extraArgsEdit, &QLineEdit::textChanged, this, &GalleryDlOptionsPage::settingsChanged);
}

void GalleryDlOptionsPage::load()
{
    const auto *manager = Download::MediaDownloadManager::instance();
    if (!manager)
        return;

    const Download::GalleryDlOptions o = manager->galleryDl()->options();
    m_executableEdit->setText(o.executable.toString());
    m_filenameEdit->setText(o.filenameFormat);
    m_useArchive->setChecked(o.useArchive);
    m_retriesSpin->setValue(o.retries);
    m_autoRetriesSpin->setValue(o.autoRetries);
    m_maxActiveSpin->setValue(o.maxActiveDownloads);
    m_maxPerSiteSpin->setValue(o.maxActivePerSite);
    m_sleepSpin->setValue(o.sleepSeconds);
    m_ugoiraCombo->setCurrentIndex(std::max(0, m_ugoiraCombo->findData(o.ugoiraFormat)));
    m_sitesEdit->setPlainText(o.preferredSites);
    m_extraArgsEdit->setText(o.extraArguments);
}

void GalleryDlOptionsPage::save() const
{
    auto *manager = Download::MediaDownloadManager::instance();
    if (!manager)
        return;

    Download::GalleryDlOptions o;
    o.executable = Path(m_executableEdit->text().trimmed());
    o.filenameFormat = m_filenameEdit->text().trimmed();
    o.useArchive = m_useArchive->isChecked();
    o.retries = m_retriesSpin->value();
    o.autoRetries = m_autoRetriesSpin->value();
    o.maxActiveDownloads = m_maxActiveSpin->value();
    o.maxActivePerSite = m_maxPerSiteSpin->value();
    o.sleepSeconds = m_sleepSpin->value();
    o.ugoiraFormat = m_ugoiraCombo->currentData().toString();
    o.preferredSites = m_sitesEdit->toPlainText().simplified();
    o.extraArguments = m_extraArgsEdit->text().trimmed();
    manager->galleryDl()->setOptions(o);
    manager->notifyOptionsChanged();

    m_engineStatus->refresh();
}
