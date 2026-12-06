#pragma once

#include "backend/common/processRunner.h"
#include "backend/update/appUpdate.h"

#include <QFile>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QString>

class QNetworkReply;

// The app's own updates. At start (if "Check automatically" is on) it asks
// GitHub for the latest release; a newer one opens the update window. "Update
// now" downloads this copy's kind of file (carrying on from where an earlier
// download stopped), checks it against GitHub's SHA-256, then installs it:
// the AppImage is swapped, the tarball's install-app.sh runs, or on Windows
// the setup runs once the app has closed. A copy built from source is only
// told, with the release's page. A failed automatic check stays silent.
// If the next start is still the older version, it says the update didn't take.
class updateWrap : public QObject
{
    Q_OBJECT
    // "idle", "checking", "latest", "checkFailed", "available", "downloading",
    // "installing", "ready" (restart to use it), "failed"
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(QString currentVersion READ currentVersion CONSTANT)
    Q_PROPERTY(QString version READ version NOTIFY changed)
    Q_PROPERTY(QString notes READ notes NOTIFY changed)
    Q_PROPERTY(bool canInstall READ canInstall NOTIFY changed) // false: only the release page
    Q_PROPERTY(bool unfinished READ unfinished NOTIFY changed) // an earlier update didn't take
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged) // 0..1
    Q_PROPERTY(bool autoCheck READ autoCheck WRITE setAutoCheck NOTIFY changed)

public:
    explicit updateWrap(QObject *parent = nullptr);

    void start(); // once the window is up

    QString state() const { return m_state; }
    QString currentVersion() const { return QStringLiteral(APP_VERSION); }
    QString version() const { return QString::fromStdString(m_release.version); }
    QString notes() const { return QString::fromStdString(m_release.notes); }
    bool canInstall() const;
    bool unfinished() const { return m_unfinished; }
    QString error() const { return m_error; }
    double progress() const { return m_progress; }
    bool autoCheck() const;
    void setAutoCheck(bool on);

    Q_INVOKABLE void checkNow();
    Q_INVOKABLE void startUpdate();
    Q_INVOKABLE void cancel();          // what was downloaded stays, for next time
    Q_INVOKABLE void skipThisVersion(); // until a newer one comes out
    Q_INVOKABLE void openReleasePage();
    Q_INVOKABLE void restartNow();

signals:
    void changed();
    void progressChanged();
    void showWindow(); // something to say: open the update window

private:
    void check(bool byHand);
    void download(const UpdateAsset &asset);
    void downloadFinished();
    void install();
    void runTarballInstaller(const QString &unpacked);
    void fail(const QString &error);
    void setState(const QString &state);
    void removeOldDownloads();
    QString updateFolder() const;
    QNetworkReply *get(const QUrl &url, qint64 from = 0);

    QNetworkAccessManager m_net;
    InstallKind m_kind = InstallKind::None;
    UpdateRelease m_release;
    UpdateAsset m_asset;
    QString m_state = QStringLiteral("idle");
    QString m_error;
    double m_progress = 0.0;
    bool m_unfinished = false;
    bool m_byHand = false;

    QPointer<QNetworkReply> m_reply;
    QFile m_part;          // the download, as it arrives
    qint64 m_partStart = 0; // bytes it had before this request
    bool m_cancelled = false;

    ProcessRunner m_runner; // tar, then the tarball's install-app.sh
    QString m_runnerLast;   // its last line, for the error
    QString m_restartWith;  // the program to start after quitting (Linux)
    QString m_script;       // Windows: the install script
};
