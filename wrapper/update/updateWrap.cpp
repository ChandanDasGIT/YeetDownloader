#include "updateWrap.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>

#include <optional>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {

const char *const latestReleaseUrl = "https://api.github.com/repos/ChandanDasGIT/YeetDownloader/releases/latest";
const char *const releasesPage = "https://github.com/ChandanDasGIT/YeetDownloader/releases/latest";

QString releaseUrl()
{
#ifndef NDEBUG
    // Tests only: debug builds can ask a stand-in server (release builds always ask GitHub)
    const QString custom = qEnvironmentVariable("YEETDOWNLOADER_UPDATE_URL");
    if (!custom.isEmpty())
        return custom;
#endif
    return QString::fromLatin1(latestReleaseUrl);
}

std::string utf8(const QString &text)
{
    return text.toStdString();
}

std::optional<UpdateRelease> parseRelease(const QByteArray &json)
{
    const QJsonObject o = QJsonDocument::fromJson(json).object();
    UpdateRelease r;
    r.version = appUpdate::versionOfTag(utf8(o.value("tag_name").toString()));
    if (r.version.empty())
        return std::nullopt;
    r.pageUrl = utf8(o.value("html_url").toString());
    r.notes = utf8(o.value("body").toString());
    for (const QJsonValue &v : o.value("assets").toArray()) {
        const QJsonObject a = v.toObject();
        const QString digest = a.value("digest").toString();
        r.assets.push_back({utf8(a.value("name").toString()), utf8(a.value("browser_download_url").toString()),
                            a.value("size").toInteger(),
                            digest.startsWith("sha256:") ? utf8(digest.mid(7).toLower()) : std::string()});
    }
    return r;
}

} // namespace

updateWrap::updateWrap(QObject *parent) : QObject(parent)
{
    m_kind = appUpdate::installKind(utf8(qEnvironmentVariable("APPIMAGE")),
                                    utf8(QCoreApplication::applicationDirPath()), utf8(QDir::homePath()));
}

QString updateWrap::updateFolder() const
{
    return QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/update");
}

void updateWrap::start()
{
    removeOldDownloads();
    if (m_kind == InstallKind::Tarball) // the copy an update replaced (kept while it ran)
        QDir(QString::fromStdString(appUpdate::tarballFolder(utf8(QDir::homePath()))) + QStringLiteral(".old"))
            .removeRecursively();

    // An update handed over before the restart: done if this is that version (or newer)
    QSettings settings;
    const QString pending = settings.value("Update/pendingVersion").toString();
    settings.remove("Update/pendingVersion");
    if (!pending.isEmpty() && appUpdate::isNewer(utf8(pending), APP_VERSION)) {
        m_unfinished = true;
        check(false);
        return;
    }
    if (autoCheck())
        check(false);
}

void updateWrap::removeOldDownloads()
{
    QDir folder(updateFolder());
    if (!folder.exists())
        return;
    QDir(folder.filePath(QStringLiteral("unpacked"))).removeRecursively();
    QFile::remove(folder.filePath(QStringLiteral("install-update.cmd")));
    for (const QFileInfo &file : folder.entryInfoList(QDir::Files)) {
        const std::string version = appUpdate::versionInAssetName(utf8(file.fileName()));
        if (!appUpdate::isNewer(version, APP_VERSION))
            QFile::remove(file.filePath());
    }
}

bool updateWrap::autoCheck() const
{
    return QSettings().value("Update/autoCheck", true).toBool();
}

void updateWrap::setAutoCheck(bool on)
{
    if (on != autoCheck()) {
        QSettings().setValue("Update/autoCheck", on);
        emit changed();
    }
}

bool updateWrap::canInstall() const
{
    return m_kind != InstallKind::None && !m_asset.url.empty() && !m_asset.sha256.empty();
}

QNetworkReply *updateWrap::get(const QUrl &url, qint64 from)
{
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("YeetDownloader/" APP_VERSION));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    // Over HTTP/2, GitHub's redirect makes Qt log "QIODevice::read (QSslSocket): device not open"
    request.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);
    if (from > 0)
        request.setRawHeader("Range", "bytes=" + QByteArray::number(from) + "-");
    return m_net.get(request);
}

void updateWrap::checkNow()
{
    check(true);
}

void updateWrap::check(bool byHand)
{
    if (m_state == "checking" || m_state == "downloading" || m_state == "installing" || m_state == "ready") {
        if (byHand) // (already under way: its window again)
            emit showWindow();
        return;
    }
    m_byHand = byHand;
    m_error.clear();
    if (byHand) {
        setState("checking");
        emit showWindow();
    }

    QNetworkReply *reply = get(QUrl(releaseUrl()));
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        const bool show = m_byHand || m_unfinished;
        const auto release = reply->error() == QNetworkReply::NoError ? parseRelease(reply->readAll()) : std::nullopt;
        if (!release) {
            if (!show) // offline, or GitHub busy: nothing to say
                return setState("idle");
            m_error = reply->error() != QNetworkReply::NoError ? reply->errorString()
                                                                : QStringLiteral("GitHub's answer couldn't be read.");
            setState("checkFailed");
            return emit showWindow();
        }

        if (!appUpdate::isNewer(release->version, APP_VERSION)) {
            m_unfinished = false;
            setState(m_byHand ? "latest" : "idle");
            if (m_byHand)
                emit showWindow();
            return;
        }
        if (!show && QSettings().value("Update/skippedVersion").toString() == QString::fromStdString(release->version))
            return setState("idle");

        m_release = *release;
        const UpdateAsset *asset = m_release.asset(appUpdate::assetSuffix(m_kind));
        m_asset = asset ? *asset : UpdateAsset{};
        setState("available");
        emit showWindow();
    });
}

void updateWrap::startUpdate()
{
    if (!canInstall() || (m_state != "available" && m_state != "failed"))
        return;
    m_error.clear();
    QDir().mkpath(updateFolder());
    const QString target = updateFolder() + "/" + QString::fromStdString(m_asset.name);
    if (appUpdate::downloadComplete(utf8(target), m_asset))
        return install();
    download(m_asset);
}

void updateWrap::download(const UpdateAsset &asset)
{
    const QString target = updateFolder() + "/" + QString::fromStdString(asset.name);
    m_part.setFileName(target + ".part");
    if (m_part.exists() && m_part.size() >= asset.size)
        m_part.remove(); // (can't carry on from a whole or bigger file)
    if (!m_part.open(QIODevice::WriteOnly | QIODevice::Append))
        return fail("Couldn't save the update in " + updateFolder() + ".");
    m_partStart = m_part.size();
    m_cancelled = false;
    m_progress = asset.size > 0 ? double(m_partStart) / double(asset.size) : 0.0;
    emit progressChanged();
    setState("downloading");

    m_reply = get(QUrl(QString::fromStdString(asset.url)), m_partStart);
    connect(m_reply, &QNetworkReply::metaDataChanged, this, [this] {
        // The server sent the whole file instead of the rest: start over
        if (m_partStart > 0 && m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200) {
            m_part.resize(0);
            m_partStart = 0;
        }
    });
    connect(m_reply, &QNetworkReply::readyRead, this, [this] {
        m_part.write(m_reply->readAll());
        if (m_asset.size > 0) {
            m_progress = double(m_part.size()) / double(m_asset.size);
            emit progressChanged();
        }
    });
    connect(m_reply, &QNetworkReply::finished, this, &updateWrap::downloadFinished);
}

void updateWrap::downloadFinished()
{
    QNetworkReply *reply = m_reply;
    reply->deleteLater();
    if (reply->isOpen()) // (not after cancel: abort() closes it)
        m_part.write(reply->readAll());
    m_part.close();

    if (m_cancelled)
        return setState("available");
    if (reply->error() != QNetworkReply::NoError)
        return fail("The download stopped: " + reply->errorString() + ". Try again to carry on from there.");

    const QString target = updateFolder() + "/" + QString::fromStdString(m_asset.name);
    QFile::remove(target);
    if (!m_part.rename(target))
        return fail("Couldn't save the update in " + updateFolder() + ".");
    if (!appUpdate::downloadComplete(utf8(target), m_asset)) {
        QFile::remove(target);
        return fail("The download doesn't match the release's checksum, so it wasn't installed. Try again.");
    }
    install();
}

void updateWrap::install()
{
    setState("installing");
    const QString target = updateFolder() + "/" + QString::fromStdString(m_asset.name);

    switch (m_kind) {
    case InstallKind::AppImage: {
        const QString appImage = qEnvironmentVariable("APPIMAGE");
        const std::string problem = appUpdate::replaceAppImage(utf8(target), utf8(appImage));
        if (!problem.empty())
            return fail(QString::fromStdString(problem));
        m_restartWith = appImage;
        return setState("ready");
    }
    case InstallKind::Tarball: {
        const QString tar = QStandardPaths::findExecutable(QStringLiteral("tar"));
        if (tar.isEmpty())
            return fail("Couldn't unpack the update: the tar program isn't installed.");
        const QString unpacked = updateFolder() + "/unpacked";
        QDir(unpacked).removeRecursively();
        QDir().mkpath(unpacked);
        m_runnerLast.clear();
        const bool started = m_runner.start(
            {utf8(tar), "-xJf", utf8(target), "-C", utf8(unpacked)}, {},
            [this](const std::string &line) {
                const QString text = QString::fromStdString(line).trimmed();
                QMetaObject::invokeMethod(this, [this, text] { m_runnerLast = text; }, Qt::QueuedConnection);
            },
            [this, unpacked](int exitCode, bool) {
                QMetaObject::invokeMethod(this, [this, exitCode, unpacked] {
                    if (exitCode != 0) {
                        QDir(unpacked).removeRecursively();
                        return fail("Couldn't unpack the update" + (m_runnerLast.isEmpty() ? QString() : ": " + m_runnerLast));
                    }
                    runTarballInstaller(unpacked);
                }, Qt::QueuedConnection);
            });
        if (!started)
            fail("Couldn't unpack the update: tar didn't start.");
        return;
    }
    case InstallKind::WindowsSetup: {
        m_script = updateFolder() + "/install-update.cmd";
        QFile script(m_script);
        const std::string text = appUpdate::windowsInstallScript(QCoreApplication::applicationPid(), utf8(target),
                                                                 utf8(QCoreApplication::applicationFilePath()));
        if (!script.open(QIODevice::WriteOnly | QIODevice::Truncate)
            || script.write(text.data(), qint64(text.size())) != qint64(text.size()))
            return fail("Couldn't prepare the update.");
        return setState("ready");
    }
    case InstallKind::None:
        break;
    }
    fail("This copy of the app can't update itself.");
}

void updateWrap::runTarballInstaller(const QString &unpacked)
{
    const QString installer = QString::fromStdString(appUpdate::findTarballInstaller(utf8(unpacked)));
    if (installer.isEmpty()) {
        QDir(unpacked).removeRecursively();
        return fail("The update has no installer (install-app.sh).");
    }
    const QString bash = QStandardPaths::findExecutable(QStringLiteral("bash"));
    if (bash.isEmpty()) {
        QDir(unpacked).removeRecursively();
        return fail("The update's installer needs bash, which isn't installed.");
    }
    m_runnerLast.clear();
    const bool started = m_runner.start(
        {utf8(bash), utf8(installer)}, utf8(QFileInfo(installer).path()),
        [this](const std::string &line) {
            const QString text = QString::fromStdString(line).trimmed();
            QMetaObject::invokeMethod(this, [this, text] { m_runnerLast = text; }, Qt::QueuedConnection);
        },
        [this, unpacked](int exitCode, bool) {
            QMetaObject::invokeMethod(this, [this, exitCode, unpacked] {
                QDir(unpacked).removeRecursively();
                if (exitCode != 0)
                    return fail("The update's installer failed" + (m_runnerLast.isEmpty() ? QString() : ": " + m_runnerLast));
                QFile::remove(updateFolder() + "/" + QString::fromStdString(m_asset.name));
                m_restartWith = QString::fromStdString(appUpdate::tarballFolder(utf8(QDir::homePath()))) + "/AppRun";
                setState("ready");
            }, Qt::QueuedConnection);
        });
    if (!started) {
        QDir(unpacked).removeRecursively();
        fail("The update's installer didn't start.");
    }
}

void updateWrap::cancel()
{
    if (m_state == "downloading" && m_reply) {
        m_cancelled = true;
        m_reply->abort();
    }
}

void updateWrap::skipThisVersion()
{
    QSettings().setValue("Update/skippedVersion", version());
}

void updateWrap::openReleasePage()
{
    QDesktopServices::openUrl(QUrl(m_release.pageUrl.empty() ? QString::fromLatin1(releasesPage)
                                                             : QString::fromStdString(m_release.pageUrl)));
}

void updateWrap::restartNow()
{
    if (m_state != "ready")
        return;
    QSettings().setValue("Update/pendingVersion", version());
    bool started = false;
#ifdef Q_OS_WIN
    QProcess process;
    process.setProgram(QStringLiteral("cmd.exe"));
    process.setArguments({QStringLiteral("/c"), QDir::toNativeSeparators(m_script)});
    process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *args) {
        args->flags |= CREATE_NO_WINDOW; // (the setup shows its own progress)
    });
    started = process.startDetached();
#else
    started = QProcess::startDetached(m_restartWith, {});
#endif
    if (!started) {
        QSettings().remove("Update/pendingVersion");
        return fail("The update is installed, but the app couldn't start again: start it yourself.");
    }
    QCoreApplication::quit();
}

void updateWrap::fail(const QString &error)
{
    m_error = error;
    setState("failed");
    emit showWindow();
}

void updateWrap::setState(const QString &state)
{
    m_state = state;
    emit changed();
}
