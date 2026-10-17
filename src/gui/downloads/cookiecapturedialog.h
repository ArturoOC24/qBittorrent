#pragma once

#include <QDialog>
#include <QStringList>

class QComboBox;
class QLabel;
class QProcess;
class QPushButton;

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

    QProcess *m_process = nullptr;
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
