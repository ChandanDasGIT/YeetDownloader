#include <QColor>
#include <QGuiApplication>
#include <QPalette>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include "wrapper/downloadPanel/downloadPanelWrap.h"
#include "wrapper/update/updateWrap.h"

#include <QtGlobal>

int main(int argc, char *argv[])
{
    // The Linux packages' launcher (AppRun) points LD_LIBRARY_PATH at the bundled
    // libraries; this process has loaded with it already. Programs it starts
    // (yt-dlp, ffmpeg, tar) get the user's own value back, or they'd load ours.
    if (qEnvironmentVariableIsSet("YEETDOWNLOADER_BUNDLE")) {
        const QByteArray before = qgetenv("YEETDOWNLOADER_LD_LIBRARY_PATH");
        if (before.isEmpty())
            qunsetenv("LD_LIBRARY_PATH");
        else
            qputenv("LD_LIBRARY_PATH", before);
        qunsetenv("YEETDOWNLOADER_LD_LIBRARY_PATH");
        qunsetenv("YEETDOWNLOADER_BUNDLE");
    }

    QQuickStyle::setStyle("Material");

    QGuiApplication app(argc, argv);
    app.setApplicationName("YeetDownloader");
    app.setOrganizationName("YeetDownloader");
    // Links in Markdown (the update's release notes) take this colour: the app's teal, readable in both themes
    QPalette palette = app.palette();
    palette.setColor(QPalette::Link, QColor(0x26, 0xa6, 0x9a));
    app.setPalette(palette);

    // Created before the engine so it outlives the QML bindings that read it.
    downloadPanelWrap downloadPanel;
    updateWrap updater;

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("downloadPanel", &downloadPanel);
    engine.rootContext()->setContextProperty("updater", &updater);

    engine.loadFromModule("YeetDownloader", "Main");

    if (engine.rootObjects().isEmpty())
        return -1;

    updater.start();

    return app.exec();
}
