#include <QCoreApplication>
#include <QGuiApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QQuickView>
#include <QScreen>
#include <QWindow>
#include <memory>
#include <QColor>
#include <QPalette>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QTimer>
#include <QUrl>
#include <cstdlib>
#include <QQmlContext>
#include "Vehicle.h"
#include "MapNetwork.h"
#include "UiSettings.h"
#include "DesktopActions.h"

// Basic controls use Light/Midlight for hover and press, not just Highlight.
// Install a complete palette before QML creates any windows or shared tooltips.
static void installDarkPalette(QGuiApplication &app)
{
    QPalette palette = app.palette();
    const auto set = [&palette](QPalette::ColorRole role, const char *hex) {
        palette.setColor(role, QColor(QString::fromLatin1(hex)));
    };
    set(QPalette::Window, "#182331");
    set(QPalette::WindowText, "#edf4fc");
    set(QPalette::Base, "#101925");
    set(QPalette::AlternateBase, "#223043");
    set(QPalette::Text, "#edf4fc");
    set(QPalette::Button, "#29394c");
    set(QPalette::ButtonText, "#edf4fc");
    set(QPalette::Light, "#374b63");
    set(QPalette::Midlight, "#265269");
    set(QPalette::Mid, "#49617a");
    set(QPalette::Dark, "#90a8be");
    set(QPalette::Shadow, "#080f18");
    set(QPalette::Highlight, "#155270");
    set(QPalette::HighlightedText, "#edf4fc");
    set(QPalette::BrightText, "#ffffff");
    set(QPalette::PlaceholderText, "#afc2d5");
    set(QPalette::ToolTipBase, "#101925");
    set(QPalette::ToolTipText, "#edf4fc");
    set(QPalette::Link, "#ffad76");
    set(QPalette::LinkVisited, "#cbb1e8");
    for (const auto role : {QPalette::WindowText, QPalette::Text,
                            QPalette::ButtonText, QPalette::HighlightedText})
        palette.setColor(QPalette::Disabled, role, QColor(QStringLiteral("#91a3b8")));
    app.setPalette(palette);
}

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("ArduPlanner"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.1.0"));
    QCoreApplication::setOrganizationName(QStringLiteral("ArduPlanner"));
    QQuickStyle::setStyle(QStringLiteral("Basic"));
    installDarkPalette(app);

    bool testMode = false;
    for (const auto &arg : app.arguments())
        if (arg.endsWith(QStringLiteral("smoke-test"))) testMode = true;
    // Present the splash before constructing/loading the main UI. Keep existing
    // smoke tests fast and independent of the startup delay.
    constexpr int minimumSplashMs = 7000;
    std::unique_ptr<QQuickView> splash;
    QElapsedTimer splashClock;
    if (!testMode) {
        splash = std::make_unique<QQuickView>();
        splash->setFlags(Qt::SplashScreen | Qt::WindowStaysOnTopHint);
        splash->setTitle(QStringLiteral("Welcome to ArduPlanner"));
        splash->setColor(QColor(QStringLiteral("#182331")));
        splash->setResizeMode(QQuickView::SizeRootObjectToView);
        splash->setSource(QUrl(QStringLiteral("qrc:/startup/StartupSplash.qml")));
        if (splash->status() != QQuickView::Ready) {
            splash.reset(); // A missing splash must not prevent startup.
        } else {
            if (auto *screen = QGuiApplication::primaryScreen()) {
                const QRect area = screen->availableGeometry();
                const int side = qMax(1, qMin(520, qMin(area.width(), area.height()) - 40));
                splash->resize(side, side);
                splash->setPosition(area.center() - QPoint(side / 2, side / 2));
            } else {
                splash->resize(520, 520);
            }
            // Wait briefly for the first presented frame before blocking on QML
            // construction. The timeout also supports non-presenting backends.
            QEventLoop firstFrame;
            QObject::connect(splash.get(), &QQuickView::frameSwapped, &firstFrame, [&] {
                splashClock.start();
                firstFrame.quit();
            }, Qt::QueuedConnection);
            QTimer::singleShot(1000, &firstFrame, &QEventLoop::quit);
            splash->show();
            firstFrame.exec();
        }
    }
    UiSettings uiSettings(!testMode);
    DesktopActions desktopActions;
    Vehicle vehicle;
    MapNetworkFactory mapFactory;
    QQmlApplicationEngine engine;
    engine.setNetworkAccessManagerFactory(&mapFactory);
    engine.rootContext()->setContextProperty("startupSplashActive", bool(splash));
    engine.rootContext()->setContextProperty("vehicle", &vehicle);
    engine.rootContext()->setContextProperty("desktopActions", &desktopActions);
    engine.rootContext()->setContextProperty("uiSettings", &uiSettings);
    engine.rootContext()->setContextProperty("mapInitiallyOnline", !testMode && !app.arguments().contains(QStringLiteral("--offline-map")));
    const QUrl entry(QStringLiteral("qrc:/qt/qml/ArduPlanner/Main.qml"));
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreated, &app,
        [entry](QObject *object, const QUrl &url) {
            if (!object && url == entry)
                QCoreApplication::exit(EXIT_FAILURE);
        }, Qt::QueuedConnection);
    engine.load(entry);
    if (engine.rootObjects().isEmpty())
        return EXIT_FAILURE;
    if (splash) {
        auto *mainWindow = qobject_cast<QWindow *>(engine.rootObjects().first());
        if (!mainWindow)
            return EXIT_FAILURE;
        // If startup took longer than seven seconds, reveal the main window
        // immediately. If no frame was reported, allow the full delay now.
        const int remaining = splashClock.isValid()
            ? int(qMax<qint64>(0, minimumSplashMs - splashClock.elapsed()))
            : minimumSplashMs;
        QTimer::singleShot(remaining, Qt::PreciseTimer, &app, [mainWindow, &engine, &splash] {
            engine.rootContext()->setContextProperty("startupSplashActive", false);
            mainWindow->show();
            splash->hide();
            splash.reset();
        });
    }
    if (!testMode && !app.arguments().contains(QStringLiteral("--no-auto-connect")) && uiSettings.read("autoConnect",true).toBool())
        vehicle.setAutoDiscovery(true,14550,true);
    if (app.arguments().contains(QStringLiteral("--plan-smoke-test"))) {
        QObject *window=engine.rootObjects().first();window->setProperty("page",QStringLiteral("PLAN"));
        auto *mission=qobject_cast<MissionStore*>(vehicle.missionObject());
        bool ok=mission && mission->add(16,0,29.0,52.0,1500) && mission->add(16,3,29.001,52.001,20);
        QTimer::singleShot(600,&app,[window,ok]{
            auto *page=window->findChild<QObject*>(QStringLiteral("planPage"));
            auto *map=window->findChild<QObject*>(QStringLiteral("missionMap"));
            QCoreApplication::exit(ok&&page&&map&&page->property("visible").toBool()?EXIT_SUCCESS:EXIT_FAILURE);
        });
    }
    if (app.arguments().contains(QStringLiteral("--setup-smoke-test"))) {
        QObject *window=engine.rootObjects().first();
        window->setProperty("page",QStringLiteral("SETUP"));
        QObject *page=window->findChild<QObject *>(QStringLiteral("setupPage"));
        QTimer::singleShot(200,&app,[page]{if(page)page->setProperty("selected",QStringLiteral("Accel Calibration"));});
        QTimer::singleShot(400,&app,[page]{if(page)page->setProperty("selected",QStringLiteral("Compass"));});
        QTimer::singleShot(600,&app,[page]{if(page)page->setProperty("selected",QStringLiteral("Radio Calibration"));});
        QTimer::singleShot(800,&app,[page]{if(page)page->setProperty("selected",QStringLiteral("USB Joystick"));});
        QTimer::singleShot(1000,&app,[page]{if(page)page->setProperty("selected",QStringLiteral("Battery Monitor"));});
        QTimer::singleShot(1200,&app,[page]{if(page)page->setProperty("selected",QStringLiteral("Battery Monitor 2"));});
        QTimer::singleShot(1400,&app,[page]{if(page)page->setProperty("selected",QStringLiteral("Servo Output"));});
        QTimer::singleShot(1600,&app,[page]{if(page)page->setProperty("selected",QStringLiteral("Motor Test"));});
        QTimer::singleShot(1800,&app,[page]{QCoreApplication::exit(page?EXIT_SUCCESS:EXIT_FAILURE);});
    }
    if (app.arguments().contains(QStringLiteral("--config-smoke-test"))) {
        QObject *window = engine.rootObjects().first();
        window->setProperty("page",QStringLiteral("CONFIG"));
        QObject *configPage = window->findChild<QObject *>(QStringLiteral("configPage"));
        QTimer::singleShot(300, &app, [configPage] {
            if (!configPage || !configPage->setProperty("selected", QStringLiteral("Full Parameter Tree")))
                QCoreApplication::exit(EXIT_FAILURE);
        });
        QTimer::singleShot(1000, &app, [configPage] {
            QCoreApplication::exit(configPage && configPage->property("browsing").toBool()
                ? EXIT_SUCCESS : EXIT_FAILURE);
        });
    }
    if (app.arguments().contains(QStringLiteral("--ftp-smoke-test"))) {
        QObject *window = engine.rootObjects().first();
        window->setProperty("page",QStringLiteral("MAVFTP"));
        QTimer::singleShot(1000, &app, [window] {
            auto *page = window->findChild<QObject *>(QStringLiteral("ftpPage"));
            auto *panel = window->findChild<QObject *>(QStringLiteral("ftpTerminalPanel"));
            auto *hide = window->findChild<QObject *>(QStringLiteral("ftpTerminalHide"));
            auto *toggle = window->findChild<QObject *>(QStringLiteral("ftpTerminalToggle"));
            auto *input = window->findChild<QObject *>(QStringLiteral("terminalInput"));
            auto *output = window->findChild<QObject *>(QStringLiteral("ftpTerminalOutput"));
            if (!page || !panel || !hide || !toggle || !input || !output) {
                QCoreApplication::exit(EXIT_FAILURE);
                return;
            }
            const QString draft = QStringLiteral("draft input");
            const QString originalOutput = output->property("text").toString();
            input->setProperty("text", draft);
            bool ok = page->property("terminalVisible").toBool() && panel->property("visible").toBool();
            ok = ok && QMetaObject::invokeMethod(hide, "clicked") &&
                !page->property("terminalVisible").toBool() && !panel->property("visible").toBool() &&
                toggle->property("visible").toBool();
            ok = ok && QMetaObject::invokeMethod(toggle, "clicked") &&
                page->property("terminalVisible").toBool() && panel->property("visible").toBool() &&
                input->property("text").toString() == draft && output->property("text").toString() == originalOutput;
            QCoreApplication::exit(ok ? EXIT_SUCCESS : EXIT_FAILURE);
        });
    }
    if (app.arguments().contains(QStringLiteral("--data-tabs-smoke-test"))) {
        QObject *window=engine.rootObjects().first();
        window->setProperty("dataTab",QStringLiteral("Messages"));
        QTimer::singleShot(300, &app, [window]{ window->setProperty("dataTab",QStringLiteral("Gauges")); });
        QTimer::singleShot(600, &app, [window]{ window->setProperty("dataTab",QStringLiteral("Status")); });
        QTimer::singleShot(850, &app, [window]{ window->setProperty("dataTab",QStringLiteral("Quick")); });
        QTimer::singleShot(1200, &app, &QCoreApplication::quit);
    }
    if (app.arguments().contains(QStringLiteral("--ux-smoke-test"))) {
        QObject *window=engine.rootObjects().first();
        QTimer::singleShot(0, &app, [window]{
            window->setProperty("page",QStringLiteral("CONFIG"));
            bool ok=QMetaObject::invokeMethod(window,"openFtp") &&
                window->property("page").toString()==QStringLiteral("MAVFTP") &&
                window->property("ftpReturnPage").toString()==QStringLiteral("CONFIG");
            ok=ok && QMetaObject::invokeMethod(window,"openFtp") &&
                window->property("ftpReturnPage").toString()==QStringLiteral("CONFIG");
            ok=ok && QMetaObject::invokeMethod(window,"returnFromFtp") &&
                window->property("page").toString()==QStringLiteral("CONFIG");
            QCoreApplication::exit(ok ? EXIT_SUCCESS : EXIT_FAILURE);
        });
    }
    if (app.arguments().contains(QStringLiteral("--gestures-smoke-test"))) {
        QObject *window = engine.rootObjects().first();
        QTimer::singleShot(300, &app, [window, &desktopActions] {
            bool ok = QMetaObject::invokeMethod(window, "toggleHudFocus") && window->property("hudFocused").toBool();
            ok = ok && QMetaObject::invokeMethod(window, "toggleHudFocus") && !window->property("hudFocused").toBool();
            ok = ok && QMetaObject::invokeMethod(window, "toggleHudFocus");
            window->setProperty("page", QStringLiteral("CONFIG"));
            ok = ok && !window->property("hudFocused").toBool();
            ok = ok && desktopActions.copyText(QStringLiteral("Altitude: 1.2 m"));
            ok = ok && QGuiApplication::clipboard()->text() == QStringLiteral("Altitude: 1.2 m");
            QCoreApplication::exit(ok ? EXIT_SUCCESS : EXIT_FAILURE);
        });
    }
    if (app.arguments().contains(QStringLiteral("--smoke-test")))
        QTimer::singleShot(1000, &app, &QCoreApplication::quit);
    return app.exec();
}
