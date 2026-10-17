#include "cookiecapturedialog.h"

#include <iterator>
#include <memory>

#include <QComboBox>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QProcess>
#include <QProcessEnvironment>
#include <QPushButton>
#include <QSet>
#include <QTimer>
#include <QVBoxLayout>

#ifdef Q_OS_WIN
#include <windows.h>
#include <tlhelp32.h>
#endif

#include "base/downloads/mediadownloadmanager.h"
#include "base/path.h"

using namespace Qt::Literals::StringLiterals;

namespace
{
    struct CookieStats
    {
        int count = 0;
        int sites = 0;
    };

    // Netscape cookies.txt: one cookie per line; "#HttpOnly_" lines are cookies too.
    CookieStats readStats(const QString &filePath)
    {
        CookieStats stats;
        QFile file {filePath};
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
            return stats;

        QSet<QString> sites;
        while (!file.atEnd())
        {
            QString line = QString::fromUtf8(file.readLine()).trimmed();
            if (line.startsWith(u"#HttpOnly_"))
                line = line.mid(10);
            else if (line.isEmpty() || line.startsWith(u'#'))
                continue;
            const QStringList fields = line.split(u'\t');
            if (fields.size() < 7)
                continue;
            ++stats.count;
            QString domain = fields.at(0);
            if (domain.startsWith(u'.'))
                domain = domain.mid(1);
            sites.insert(domain);
        }
        stats.sites = static_cast<int>(sites.size());
        return stats;
    }

    QString executableName(const QString &browser)
    {
        if (browser == u"edge")
            return u"msedge.exe"_s;
        return browser + u".exe"_s;
    }

    bool isChromium(const QString &browser)
    {
        return browser != u"firefox";
    }

    // Full path of a running process with the given executable name, or an
    // empty string when it is not running.
    QString runningProcessPath(const QString &exeName)
    {
#ifdef Q_OS_WIN
        QString result;
        const HANDLE snapshot = ::CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snapshot == INVALID_HANDLE_VALUE)
            return {};

        PROCESSENTRY32W entry {};
        entry.dwSize = sizeof(entry);
        for (BOOL ok = ::Process32FirstW(snapshot, &entry); ok; ok = ::Process32NextW(snapshot, &entry))
        {
            if (QString::fromWCharArray(entry.szExeFile).compare(exeName, Qt::CaseInsensitive) != 0)
                continue;

            result = exeName; // running, even if the path cannot be read
            if (const HANDLE process = ::OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ProcessID))
            {
                wchar_t buffer[MAX_PATH * 2] {};
                DWORD size = static_cast<DWORD>(std::size(buffer));
                if (::QueryFullProcessImageNameW(process, 0, buffer, &size))
                    result = QString::fromWCharArray(buffer, static_cast<int>(size));
                ::CloseHandle(process);
                if (result != exeName)
                    break;
            }
        }
        ::CloseHandle(snapshot);
        return result;
#else
        Q_UNUSED(exeName);
        return {};
#endif
    }

    void enableCookiesFile(const bool enable)
    {
        auto *manager = Download::MediaDownloadManager::instance();
        if (!manager)
            return;
        Download::MediaDownloadOptions options = manager->options();
        options.useCookiesFile = enable;
        manager->setOptions(options);
    }
}

CookieCaptureDialog::CookieCaptureDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("yt-dlp cookies"));
    resize(560, 0);

    auto *mainLayout = new QVBoxLayout(this);

    auto *intro = new QLabel(tr("Some sites only allow downloads while you are signed in (age-restricted or "
        "members-only videos, private playlists...). Capture the cookies of a browser where you are signed in; "
        "they are saved and used for every future download."), this);
    intro->setWordWrap(true);
    mainLayout->addWidget(intro);

    auto *form = new QFormLayout;
    m_browserCombo = new QComboBox(this);
    for (const QString &browser : {u"firefox"_s, u"chrome"_s, u"edge"_s, u"brave"_s, u"opera"_s, u"vivaldi"_s
            , u"chromium"_s, u"whale"_s})
        m_browserCombo->addItem(browser, browser);
    form->addRow(tr("Browser:"), m_browserCombo);
    m_statusLabel = new QLabel(this);
    m_statusLabel->setWordWrap(true);
    form->addRow(tr("Saved cookies:"), m_statusLabel);
    mainLayout->addLayout(form);

    auto *hint = new QLabel(tr("Tip: Firefox works best. Chrome, Edge and other Chromium browsers encrypt "
        "their cookies on Windows and usually must be closed first; if capturing still fails, export a "
        "cookies.txt file with a browser extension and import it."), this);
    hint->setWordWrap(true);
    hint->setEnabled(false);
    mainLayout->addWidget(hint);

    m_resultLabel = new QLabel(this);
    m_resultLabel->setWordWrap(true);
    m_resultLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    mainLayout->addWidget(m_resultLabel);

    auto *buttons = new QHBoxLayout;
    m_captureButton = new QPushButton(tr("Capture from browser"), this);
    m_importButton = new QPushButton(tr("Import cookies.txt..."), this);
    m_deleteButton = new QPushButton(tr("Delete saved cookies"), this);
    buttons->addWidget(m_captureButton);
    buttons->addWidget(m_importButton);
    buttons->addWidget(m_deleteButton);
    buttons->addStretch();
    mainLayout->addLayout(buttons);

    auto *closeBox = new QDialogButtonBox(QDialogButtonBox::Close, this);
    mainLayout->addWidget(closeBox);
    connect(closeBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_captureButton, &QPushButton::clicked, this, &CookieCaptureDialog::capture);
    connect(m_importButton, &QPushButton::clicked, this, &CookieCaptureDialog::importFile);
    connect(m_deleteButton, &QPushButton::clicked, this, &CookieCaptureDialog::deleteSaved);

    refreshStatus();
}

CookieCaptureDialog::~CookieCaptureDialog()
{
    if (m_process && (m_process->state() != QProcess::NotRunning))
    {
        m_process->kill();
        m_process->waitForFinished(1000);
    }
    if (!m_tempFile.isEmpty())
        QFile::remove(m_tempFile);
    // Closed mid-capture: still give the user their browser back.
    relaunchBrowser();
}

QString CookieCaptureDialog::savedCookiesSummary()
{
    const auto *manager = Download::MediaDownloadManager::instance();
    if (!manager)
        return {};

    const QString path = manager->cookiesFile().data();
    const QFileInfo info {path};
    if (!info.exists())
        return tr("None");

    const CookieStats stats = readStats(path);
    return tr("%1 cookies from %2 sites, saved %3")
        .arg(QString::number(stats.count), QString::number(stats.sites)
            , QLocale().toString(info.lastModified(), QLocale::ShortFormat));
}

void CookieCaptureDialog::refreshStatus()
{
    m_statusLabel->setText(savedCookiesSummary());
    const auto *manager = Download::MediaDownloadManager::instance();
    m_deleteButton->setEnabled(manager && manager->cookiesFile().exists());
}

void CookieCaptureDialog::setBusy(const bool busy)
{
    m_captureButton->setEnabled(!busy);
    m_importButton->setEnabled(!busy);
    m_browserCombo->setEnabled(!busy);
    m_captureButton->setText(busy ? tr("Capturing...") : tr("Capture from browser"));
}

void CookieCaptureDialog::capture()
{
    const QString browser = m_browserCombo->currentData().toString();
    const QString exeName = executableName(browser);
    const QString runningPath = runningProcessPath(exeName);
    if (!runningPath.isEmpty())
    {
        // A running browser keeps its cookie database locked (Chromium) or
        // may not have flushed recent sign-ins to disk yet.
        QMessageBox box {QMessageBox::Question, tr("Browser is running")
            , tr("%1 is running and its cookies may be locked. Close it to capture them?\n\n"
                 "It will be reopened afterwards with your tabs restored.").arg(m_browserCombo->currentText())
            , QMessageBox::NoButton, this};
        QPushButton *closeButton = box.addButton(tr("Close and capture"), QMessageBox::AcceptRole);
        QPushButton *anywayButton = box.addButton(tr("Capture without closing"), QMessageBox::ActionRole);
        box.addButton(QMessageBox::Cancel);
        box.setDefaultButton(closeButton);
        box.exec();

        if (box.clickedButton() == closeButton)
        {
            m_relaunchPath = (runningPath != exeName) ? runningPath : QString();
            m_relaunchArgs = isChromium(browser) ? QStringList {u"--restore-last-session"_s} : QStringList {};
            closeBrowserThenCapture(exeName);
            return;
        }
        if (box.clickedButton() != anywayButton)
            return;
    }

    startCapture();
}

// Asks the browser to close (so it saves its session), then forces whatever
// is left (background processes) after a few seconds, then captures.
void CookieCaptureDialog::closeBrowserThenCapture(const QString &exeName)
{
    m_resultLabel->setText(tr("Closing the browser..."));
    setBusy(true);
    // Firefox restores its tabs automatically after an abrupt exit (its session
    // file is saved continuously), while a normal close may not reopen them.
    // Chromium browsers save the session on a normal close and reopen it with
    // --restore-last-session.
    if (exeName.compare(u"firefox.exe"_s, Qt::CaseInsensitive) == 0)
        QProcess::execute(u"taskkill"_s, {u"/F"_s, u"/IM"_s, exeName, u"/T"_s});
    else
        QProcess::execute(u"taskkill"_s, {u"/IM"_s, exeName, u"/T"_s});

    auto *timer = new QTimer(this);
    timer->setInterval(500);
    auto elapsed = std::make_shared<int>(0);
    connect(timer, &QTimer::timeout, this, [this, timer, exeName, elapsed]
    {
        *elapsed += timer->interval();
        const bool running = !runningProcessPath(exeName).isEmpty();
        if (running && (*elapsed == 6000))
            QProcess::execute(u"taskkill"_s, {u"/F"_s, u"/IM"_s, exeName, u"/T"_s});
        if (running && (*elapsed < 10000))
            return;

        timer->deleteLater();
        if (running)
        {
            setBusy(false);
            m_resultLabel->setText(tr("The browser could not be closed."));
            relaunchBrowser();
            return;
        }
        // Give the browser a moment to release its files.
        QTimer::singleShot(500, this, &CookieCaptureDialog::startCapture);
    });
    timer->start();
}

void CookieCaptureDialog::relaunchBrowser()
{
    if (m_relaunchPath.isEmpty())
        return;
    QProcess::startDetached(m_relaunchPath, m_relaunchArgs);
    m_relaunchPath.clear();
    m_relaunchArgs.clear();
}

void CookieCaptureDialog::startCapture()
{
    const auto *manager = Download::MediaDownloadManager::instance();
    if (!manager)
        return;

    // yt-dlp reads the browser's cookies and writes them to the --cookies jar.
    // It complains that no URL was given, but the jar is saved anyway.
    m_tempFile = manager->cookiesFile().data() + u".capture"_s;
    QFile::remove(m_tempFile);

    m_process = new QProcess(this);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(u"PYTHONUTF8"_s, u"1"_s);
    m_process->setProcessEnvironment(env);
    m_process->setProgram(manager->resolvedEnginePath().toString());
    m_process->setArguments({u"--cookies-from-browser"_s, m_browserCombo->currentData().toString()
        , u"--cookies"_s, m_tempFile});
    connect(m_process, &QProcess::finished, this, &CookieCaptureDialog::onCaptureFinished);
    connect(m_process, &QProcess::errorOccurred, this, [this](const QProcess::ProcessError error)
    {
        if (error == QProcess::FailedToStart)
        {
            setBusy(false);
            m_resultLabel->setText(tr("Could not start yt-dlp."));
            relaunchBrowser();
        }
    });

    m_resultLabel->clear();
    setBusy(true);
    m_process->start(QIODevice::ReadOnly);
}

void CookieCaptureDialog::onCaptureFinished()
{
    setBusy(false);
    relaunchBrowser();
    const auto *manager = Download::MediaDownloadManager::instance();
    const CookieStats stats = readStats(m_tempFile);
    if (!manager || (stats.count == 0))
    {
        // Show yt-dlp's own reason (e.g. a locked or encrypted cookie database).
        const QString output = QString::fromUtf8(m_process->readAllStandardError());
        QString reason;
        for (const QString &line : output.split(u'\n'))
        {
            if (line.startsWith(u"ERROR:"))
                reason = line.mid(6).trimmed();
        }
        if (reason.isEmpty())
            reason = tr("no cookies were found");
        m_resultLabel->setText(tr("Capture failed: %1").arg(reason));
        QFile::remove(m_tempFile);
        m_tempFile.clear();
        return;
    }

    const QString target = manager->cookiesFile().data();
    QFile::remove(target);
    QFile::rename(m_tempFile, target);
    m_tempFile.clear();
    enableCookiesFile(true);
    m_resultLabel->setText(tr("Captured %1 cookies from %2 sites. They will be used for future downloads.")
        .arg(QString::number(stats.count), QString::number(stats.sites)));
    refreshStatus();
}

void CookieCaptureDialog::importFile()
{
    const auto *manager = Download::MediaDownloadManager::instance();
    if (!manager)
        return;

    const QString source = QFileDialog::getOpenFileName(this, tr("Import cookies.txt")
        , {}, tr("Cookie files") + u" (*.txt);;" + tr("All files") + u" (*)");
    if (source.isEmpty())
        return;

    const CookieStats stats = readStats(source);
    if (stats.count == 0)
    {
        m_resultLabel->setText(tr("The selected file is not a Netscape cookies.txt file or has no cookies."));
        return;
    }

    const QString target = manager->cookiesFile().data();
    QFile::remove(target);
    if (!QFile::copy(source, target))
    {
        m_resultLabel->setText(tr("Could not save the cookies file."));
        return;
    }
    enableCookiesFile(true);
    m_resultLabel->setText(tr("Imported %1 cookies from %2 sites.").arg(QString::number(stats.count), QString::number(stats.sites)));
    refreshStatus();
}

void CookieCaptureDialog::deleteSaved()
{
    const auto *manager = Download::MediaDownloadManager::instance();
    if (!manager)
        return;

    if (QMessageBox::question(this, tr("Delete saved cookies"), tr("Delete the saved cookies?")) != QMessageBox::Yes)
        return;
    QFile::remove(manager->cookiesFile().data());
    m_resultLabel->setText(tr("Saved cookies deleted."));
    refreshStatus();
}
