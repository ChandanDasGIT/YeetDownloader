#pragma once

#include "backend/downloadPanel/processRunner.h"
#include "backend/downloadPanel/ytdlpCommand.h"
#include "backend/downloadPanel/ytdlpOutputParser.h"

#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QUrl>
#include <QVariantList>

#include <optional>

class downloadPanelWrap : public QObject
{
    Q_OBJECT
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(bool isBusy READ isBusy NOTIFY isBusyChanged)
    Q_PROPERTY(QString downloadPath READ downloadPath WRITE setDownloadPath NOTIFY downloadPathChanged)

public:
    explicit downloadPanelWrap(QObject *parent = nullptr);

    Q_INVOKABLE void downloadVideo(const QString &url, const QString &resolution, bool pauseBetweenVideos);
    Q_INVOKABLE void downloadAudio(const QString &url, const QString &quality, bool pauseBetweenVideos);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void openDownloadFolder();

    // For the folder picker. Paths use "/" on every platform.
    Q_INVOKABLE QString localPath(const QUrl &url) const;
    Q_INVOKABLE QUrl folderUrl(const QString &path) const;
    Q_INVOKABLE QString displayPath(const QString &path) const; // the platform's separators ("C:\Music")
    Q_INVOKABLE bool isFolder(const QString &path) const;
    Q_INVOKABLE bool isRootFolder(const QString &path) const;
    Q_INVOKABLE QString parentFolder(const QString &path) const;
    Q_INVOKABLE QVariantList pathParts(const QString &path) const; // [{ name, path }], root first
    Q_INVOKABLE QVariantList otherDrives() const;                  // [{ name, path }]

    double progress() const { return m_progress; }
    QString status() const { return m_status; }
    bool isBusy() const { return m_isBusy; }
    QString downloadPath() const { return m_downloadPath; }
    void setDownloadPath(const QString &path);

signals:
    void progressChanged();
    void statusChanged();
    void isBusyChanged();
    void downloadPathChanged();

private:
    void fetchYtdlp();
    void runUpdateCheck();
    void request(DownloadRequest request);
    void startDownload(const DownloadRequest &request);
    void preparationDone();

    void setStatus(const QString &status);
    void setProgress(double progress);
    void setBusy(bool busy);

    QNetworkAccessManager m_net;
    ProcessRunner m_updater;
    ProcessRunner m_downloader;
    YtdlpOutputParser m_parser;

    bool m_preparing = false; // fetching or updating yt-dlp
    std::optional<DownloadRequest> m_waiting;
    QString m_updateLastLine;

    double m_progress = 0.0;
    QString m_status = "Initializing...";
    bool m_isBusy = false;
    QString m_downloadPath;
};
