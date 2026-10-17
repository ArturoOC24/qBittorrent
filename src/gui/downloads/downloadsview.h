#pragma once

#include <QList>
#include <QString>
#include <QTreeView>

// Tree view used by the download tabs. It exists as its own class so the theme
// can style it exactly like the transfer list (QSS type selector), and it
// offers the same header menu to show/hide and resize columns.
class DownloadsView : public QTreeView
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(DownloadsView)

public:
    explicit DownloadsView(QWidget *parent = nullptr);

    // Call after setModel(): restores the saved header state under
    // `settingsKey` (or hides `hiddenByDefault` the first time) and enables
    // the column visibility menu on the header.
    void setupColumns(const QString &settingsKey, const QList<int> &hiddenByDefault);

protected:
    void showEvent(QShowEvent *event) override;

private:
    void showHeaderMenu();
    void saveHeaderState() const;
    int visibleColumnsCount() const;

    QString m_settingsKey;
};
