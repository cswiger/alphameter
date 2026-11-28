// alphameter — a biofeedback meter for alpha brainwaves from a BrainBit headband.

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QUrl>
#include <cstdio>
#include <memory>
#include <unistd.h>

#include "backend.h"
#include "demosource.h"
#include "headband.h"
#include "theme.h"
#include "translator.h"

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    app.setApplicationName("alphameter");
    app.setApplicationVersion("0.1.0");

    // Matches the window to alphameter.desktop, so the compositor (Wayland
    // app_id) and the launcher pick up the installed icon.
    app.setDesktopFileName("alphameter");
    app.setWindowIcon(QIcon::fromTheme("alphameter"));

    QCommandLineParser parser;
    parser.setApplicationDescription("Alpha brainwave biofeedback meter for the BrainBit headband.");
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption demoOption("demo", "Use a simulated headband.");
    parser.addOption(demoOption);
    parser.process(app);

    QQuickStyle::setStyle("Material");

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    std::unique_ptr<Source> source;
    if (parser.isSet(demoOption)) source = std::make_unique<DemoSource>();
    else source = std::make_unique<Headband>();
    Backend backend(source.get());

    int code = 1;
    {
        QQmlApplicationEngine engine;
        QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        if (!engine.rootObjects().isEmpty()) {
            backend.start();
            code = app.exec();
        }
    }

    // Disconnect cleanly so the headband is free for the next session, then
    // leave without running global destructors: libneurosdk2 corrupts the heap
    // tearing down its logger at exit.
    source->shutdown();
    fflush(stdout);
    fflush(stderr);
    _exit(code);
}
