// matix — Matix — brand color palette generator from a logo or image.

#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QUrl>

#include "backend.h"
#include "theme.h"
#include "translator.h"

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    app.setApplicationName("matix");
    app.setApplicationVersion("0.2.0");

    // Matches matix.desktop so the compositor and launcher pick up the icon.
    app.setDesktopFileName("matix");
    app.setWindowIcon(QIcon::fromTheme("matix"));

    QQuickStyle::setStyle("Material");

    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    Backend backend;

    if (argc > 1) {
        const QString arg = QString::fromLocal8Bit(argv[1]);
        if (!arg.startsWith('-'))
            backend.loadImage(arg);
    }

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    return app.exec();
}
