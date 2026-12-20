#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QTemporaryDir>
#include <QtTest>
#include <cmath>

#include "backend.h"
#include "theme.h"
#include "translator.h"

namespace {

QColor roleColor(const QVector<PaletteRole> &roles, const QString &key) {
    for (const auto &role : roles)
        if (role.key == key)
            return role.color;
    return {};
}

double luminance(const QColor &color) {
    auto linear = [](double v) { return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * linear(color.redF()) + 0.7152 * linear(color.greenF()) + 0.0722 * linear(color.blueF());
}

QImage stripes(const QVector<QPair<QColor, int>> &segments, int height = 100) {
    int total = 0;
    for (const auto &segment : segments)
        total += segment.second;
    QImage image(total, height, QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    int x = 0;
    for (const auto &segment : segments) {
        painter.fillRect(x, 0, segment.second, height, segment.first);
        x += segment.second;
    }
    return image;
}

void checkPalette(const QVector<PaletteRole> &roles, bool dark) {
    QCOMPARE(roles.size(), Backend::roleCount());
    for (int i = 0; i < roles.size(); ++i) {
        QCOMPARE(roles[i].key, Backend::roleKeyAt(i));
        QVERIFY(roles[i].color.isValid());
        QCOMPARE(roles[i].color.alpha(), 255);
    }

    const QColor bg = roleColor(roles, "background");
    const QColor surface = roleColor(roles, "surface");
    const QColor primary = roleColor(roles, "primary");
    const QColor secondary = roleColor(roles, "secondary");
    const QColor accent = roleColor(roles, "accent");
    const QColor onPrimary = roleColor(roles, "onPrimary");
    const QColor text = roleColor(roles, "text");
    const QColor muted = roleColor(roles, "textMuted");

    if (dark)
        QVERIFY2(luminance(bg) < 0.10, qPrintable(QString("dark bg luminance %1").arg(luminance(bg))));
    else
        QVERIFY2(luminance(bg) > 0.75, qPrintable(QString("light bg luminance %1").arg(luminance(bg))));

    QVERIFY2(Backend::contrastRatio(text, bg) >= 7.0 - 0.01, "text/background >= 7");
    QVERIFY2(Backend::contrastRatio(text, surface) >= 7.0 - 0.01, "text/surface >= 7");
    QVERIFY2(Backend::contrastRatio(muted, bg) >= 4.5 - 0.01, "muted/background >= 4.5");
    QVERIFY2(Backend::contrastRatio(muted, surface) >= 4.5 - 0.01, "muted/surface >= 4.5");
    QVERIFY2(Backend::contrastRatio(primary, bg) >= 3.0 - 0.01, "primary/background >= 3");
    QVERIFY2(Backend::contrastRatio(secondary, bg) >= 3.0 - 0.01, "secondary/background >= 3");
    QVERIFY2(Backend::contrastRatio(accent, bg) >= 3.0 - 0.01, "accent/background >= 3");
    QVERIFY2(Backend::contrastRatio(onPrimary, primary) >= 4.5 - 0.01, "onPrimary/primary >= 4.5");

    const QStringList semanticKeys{"success", "warning", "error", "info"};
    for (const QString &key : semanticKeys) {
        const QColor color = roleColor(roles, key);
        QVERIFY(color.isValid());
        QVERIFY2(Backend::contrastRatio(color, bg) >= 4.5 - 0.01, qPrintable(key + " contrast >= 4.5"));
    }
    QVERIFY(roleColor(roles, "primaryHover").isValid());
    QVERIFY(roleColor(roles, "border").isValid());
}

void writeFile(const QString &path, const QByteArray &contents) {
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(contents), contents.size());
}

} // namespace

class MatixTests : public QObject {
    Q_OBJECT

private slots:
    void roleKeysAreStable()
    {
        QCOMPARE(Backend::roleCount(), 14);
        QCOMPARE(Backend::roleKeyAt(0), QString("primary"));
        QCOMPARE(Backend::roleKeyAt(13), QString("info"));
        QCOMPARE(Backend::roleKeyAt(-1), QString());
        QCOMPARE(Backend::roleKeyAt(99), QString());
        QVERIFY(!Backend::roleLabel("primary").isEmpty());
        QCOMPARE(Backend::colorHex(QColor(255, 97, 13)), QString("#FF610D"));
    }

    void extractsDominantColors()
    {
        const QImage image = stripes({{QColor("#FF0000"), 60}, {QColor("#00FF00"), 30}, {QColor("#0000FF"), 10}});
        const auto colors = Backend::extractColors(image, 8);
        QCOMPARE(colors.size(), 3);
        QVERIFY(std::fabs(colors[0].share - 0.6) < 0.01);
        QVERIFY(std::fabs(colors[1].share - 0.3) < 0.01);
        QVERIFY(std::fabs(colors[2].share - 0.1) < 0.01);
        QCOMPARE(Backend::colorHex(colors[0].color), QString("#FF0000"));
        QCOMPARE(Backend::colorHex(colors[1].color), QString("#00FF00"));
        QCOMPARE(Backend::colorHex(colors[2].color), QString("#0000FF"));
    }

    void extractsColorsWithKMeans()
    {
        QImage image(160, 160, QImage::Format_ARGB32);
        QPainter painter(&image);
        for (int x = 0; x < 160; ++x)
            painter.fillRect(x, 0, 1, 160, QColor::fromHsv((x * 359) / 160, 220, 230));
        painter.end();

        const auto colors = Backend::extractColors(image, 6);
        QVERIFY(colors.size() >= 2 && colors.size() <= 6);
        double sum = 0.0;
        for (const auto &entry : colors) {
            QVERIFY(entry.color.isValid());
            QVERIFY(entry.share > 0.0);
            sum += entry.share;
        }
        QVERIFY(std::fabs(sum - 1.0) < 0.01);
        for (int i = 1; i < colors.size(); ++i)
            QVERIFY(colors[i - 1].share >= colors[i].share);
    }

    void ignoresTransparentPixels()
    {
        QImage image(100, 100, QImage::Format_ARGB32);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        painter.fillRect(50, 0, 50, 100, QColor("#FF0000"));
        painter.end();

        const auto colors = Backend::extractColors(image, 5);
        QCOMPARE(colors.size(), 1);
        QCOMPARE(Backend::colorHex(colors[0].color), QString("#FF0000"));
        QVERIFY(std::fabs(colors[0].share - 1.0) < 0.001);

        QImage empty(20, 20, QImage::Format_ARGB32);
        empty.fill(Qt::transparent);
        QVERIFY(Backend::extractColors(empty, 5).isEmpty());
    }

    void paletteHasAccessibleRoles()
    {
        const QImage image = stripes({{QColor("#E63946"), 60}, {QColor("#1D3557"), 30}, {QColor("#2A9D8F"), 10}});
        const auto source = Backend::extractColors(image, 8);
        QVERIFY(!source.isEmpty());

        const auto light = Backend::buildPalette(source, {}, false);
        const auto dark = Backend::buildPalette(source, {}, true);
        checkPalette(light, false);
        checkPalette(dark, true);
        QVERIFY(luminance(roleColor(light, "background")) > luminance(roleColor(dark, "background")));

        const QColor primary = roleColor(light, "primary");
        QVERIFY(primary.red() > primary.green() && primary.red() > primary.blue());
    }

    void singleColorDerivesBrandRoles()
    {
        QImage image(80, 80, QImage::Format_ARGB32);
        image.fill(QColor("#FF610D"));
        const auto source = Backend::extractColors(image, 8);
        QCOMPARE(source.size(), 1);

        const auto light = Backend::buildPalette(source, {}, false);
        const auto dark = Backend::buildPalette(source, {}, true);
        checkPalette(light, false);
        checkPalette(dark, true);

        const QColor primary = roleColor(light, "primary");
        QVERIFY2(primary.red() > 180 && primary.red() > primary.green() && primary.green() > primary.blue(),
                 qPrintable(Backend::colorHex(primary)));
        QVERIFY(roleColor(light, "secondary") != primary);
        QVERIFY(roleColor(light, "accent") != primary);
    }

    void monochromeImageStillBuildsAccessiblePalette()
    {
        const QImage image = stripes({{QColor("#FFFFFF"), 80}, {QColor("#000000"), 20}});
        const auto source = Backend::extractColors(image, 8);
        QCOMPARE(source.size(), 2);

        const auto light = Backend::buildPalette(source, {}, false);
        const auto dark = Backend::buildPalette(source, {}, true);
        checkPalette(light, false);
        checkPalette(dark, true);
        QVERIFY(luminance(roleColor(light, "primary")) < 0.25);
    }

    void loadsImageFromDiskAndFileUrl()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("logo.png");
        stripes({{QColor("#FF0000"), 60}, {QColor("#00FF00"), 30}, {QColor("#0000FF"), 10}})
            .save(path, "PNG");

        Backend backend;
        QVERIFY(!backend.hasImage());
        QVERIFY(backend.roles().isEmpty());
        QVERIFY(backend.loadImage(path));
        QVERIFY(backend.hasImage());
        QCOMPARE(backend.imageName(), QString("logo.png"));
        QCOMPARE(backend.sourceColors().size(), 3);
        QCOMPARE(backend.roles().size(), Backend::roleCount());
        QCOMPARE(backend.selectedRole(), QString("primary"));
        QVERIFY(backend.imageUrl().isLocalFile());
        QVERIFY(!backend.statusMessage().isEmpty());

        // Loading via a file:// URL (as QML file dialogs and drops pass it) works too.
        QVERIFY(backend.loadImage(QUrl::fromLocalFile(path).toString()));
        QCOMPARE(backend.sourceColors().size(), 3);
    }

    void loadsSvgAndHandlesMissingFiles()
    {
        QTemporaryDir dir;
        const QString svgPath = dir.filePath("logo.svg");
        writeFile(svgPath, "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"120\" height=\"80\">"
                           "<rect width=\"120\" height=\"80\" fill=\"#336699\"/></svg>");

        Backend backend;
        QVERIFY(backend.loadImage(svgPath));
        const QVariantList colors = backend.sourceColors();
        QCOMPARE(colors.size(), 1);
        const QColor extracted(colors.first().toMap().value("hex").toString());
        QVERIFY(std::abs(extracted.red() - 0x33) <= 3);
        QVERIFY(std::abs(extracted.green() - 0x66) <= 3);
        QVERIFY(std::abs(extracted.blue() - 0x99) <= 3);

        Backend fresh;
        const QString missing = dir.filePath("does-not-exist.png");
        QVERIFY(!fresh.loadImage(missing));
        QVERIFY(!fresh.hasImage());
        QVERIFY(!fresh.statusMessage().isEmpty());

        const QString badSvg = dir.filePath("broken.svg");
        writeFile(badSvg, "<svg>not really svg</svg>");
        QVERIFY(!fresh.loadImage(badSvg));
        QVERIFY(!fresh.hasImage());
    }

    void overridesAdjustAndReset()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("logo.png");
        stripes({{QColor("#E63946"), 60}, {QColor("#1D3557"), 30}, {QColor("#2A9D8F"), 10}})
            .save(path, "PNG");

        Backend backend;
        QVERIFY(backend.loadImage(path));
        const QString autoPrimary = backend.roles().first().toMap().value("hex").toString();
        QVERIFY(!autoPrimary.isEmpty());
        QVERIFY(backend.overriddenRoles().isEmpty());

        backend.assignRole("primary", "#7C3AED");
        QCOMPARE(backend.roles().first().toMap().value("hex").toString(), QString("#7C3AED"));
        QCOMPARE(backend.roles().first().toMap().value("overridden").toBool(), true);
        QCOMPARE(backend.overriddenRoles(), QStringList{"primary"});

        QVector<PaletteRole> roles;
        for (const QVariant &value : backend.roles()) {
            const QVariantMap map = value.toMap();
            roles.append({map.value("key").toString(), QColor(map.value("hex").toString()),
                          map.value("overridden").toBool()});
        }
        const QColor primary("#7C3AED");
        QVERIFY(Backend::contrastRatio(roleColor(roles, "onPrimary"), primary) >= 4.5 - 0.01);
        QVERIFY(Backend::contrastRatio(roleColor(roles, "primaryHover"), roleColor(roles, "background")) >= 3.0 - 0.01);

        // Overriding the background makes the automatic text roles flip polarity.
        backend.assignRole("background", "#000000");
        QCOMPARE(backend.overriddenRoles(), (QStringList{"primary", "background"}));
        for (const QVariant &value : backend.roles()) {
            const QVariantMap map = value.toMap();
            if (map.value("key") == "background")
                QCOMPARE(map.value("hex").toString(), QString("#000000"));
        }
        roles.clear();
        for (const QVariant &value : backend.roles()) {
            const QVariantMap map = value.toMap();
            roles.append({map.value("key").toString(), QColor(map.value("hex").toString()),
                          map.value("overridden").toBool()});
        }
        const QColor black("#000000");
        QVERIFY(Backend::contrastRatio(roleColor(roles, "text"), black) >= 7.0 - 0.01);
        QVERIFY(Backend::contrastRatio(roleColor(roles, "textMuted"), black) >= 4.5 - 0.01);

        // Invalid colors and unknown roles are ignored.
        backend.assignRole("primary", "not-a-color");
        QCOMPARE(backend.overriddenRoles(), (QStringList{"primary", "background"}));
        backend.assignRole("unknownRole", "#112233");
        QCOMPARE(backend.overriddenRoles(), (QStringList{"primary", "background"}));

        backend.resetRole("primary");
        QCOMPARE(backend.overriddenRoles(), QStringList{"background"});
        QCOMPARE(backend.roles().first().toMap().value("hex").toString(), autoPrimary);

        backend.resetAll();
        QVERIFY(backend.overriddenRoles().isEmpty());
        QCOMPARE(backend.roles().first().toMap().value("hex").toString(), autoPrimary);

        backend.setDarkMode(true);
        QVERIFY(backend.darkMode());
        const QColor darkBg(backend.roles().at(5).toMap().value("hex").toString()); // background role
        QVERIFY(luminance(darkBg) < 0.10);
        backend.setDarkMode(false);
        const QColor lightBg(backend.roles().at(5).toMap().value("hex").toString());
        QVERIFY(luminance(lightBg) > 0.75);
    }

    void exportsPdfWithPalette()
    {
        QTemporaryDir dir;
        const QString imagePath = dir.filePath("logo.png");
        stripes({{QColor("#E63946"), 60}, {QColor("#1D3557"), 30}, {QColor("#2A9D8F"), 10}})
            .save(imagePath, "PNG");

        Backend backend;
        QVERIFY(backend.loadImage(imagePath));
        backend.assignRole("accent", "#0EA5E9");

        const QString pdfPath = dir.filePath("paleta-marca.pdf");
        QVERIFY2(backend.exportPdf(pdfPath), qPrintable(backend.statusMessage()));
        QVERIFY(QFile::exists(pdfPath));
        QFile file(pdfPath);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QByteArray contents = file.readAll();
        QVERIFY(contents.size() > 4000);
        QVERIFY(contents.startsWith("%PDF-"));
        QVERIFY(contents.trimmed().endsWith("%%EOF"));
        QVERIFY(backend.statusMessage().contains("paleta-marca.pdf"));

        // file:// URLs are accepted too (QML file dialog).
        const QString urlPath = dir.filePath("desde-url.pdf");
        QVERIFY(backend.exportPdf(QUrl::fromLocalFile(urlPath).toString()));
        QVERIFY(QFile::exists(urlPath));

        // A backend without image cannot export.
        Backend empty;
        QVERIFY(!empty.exportPdf(dir.filePath("empty.pdf")));
        QVERIFY(!QFile::exists(dir.filePath("empty.pdf")));
        QVERIFY(!empty.statusMessage().isEmpty());

        // An unwritable destination fails cleanly.
        const QString badPath = dir.filePath("missing-folder/out.pdf");
        QVERIFY(!backend.exportPdf(badPath));
    }

    void exportsCssVariablesForLightAndDark()
    {
        const QImage image = stripes({{QColor("#E63946"), 60}, {QColor("#1D3557"), 30}, {QColor("#2A9D8F"), 10}});
        const auto source = Backend::extractColors(image, 8);
        const auto light = Backend::buildPalette(source, {}, false);
        const auto dark = Backend::buildPalette(source, {}, true);

        QCOMPARE(Backend::cssVariableName("primary"), QString("--matix-primary"));
        QCOMPARE(Backend::cssVariableName("primaryHover"), QString("--matix-primary-hover"));
        QCOMPARE(Backend::cssVariableName("onPrimary"), QString("--matix-on-primary"));
        QCOMPARE(Backend::cssVariableName("textMuted"), QString("--matix-text-muted"));

        const QString css = Backend::paletteCss(light, dark);
        QVERIFY(css.startsWith("/* Matix palette */\n:root {\n"));
        QVERIFY(css.contains("  --matix-primary: " + Backend::colorHex(roleColor(light, "primary")) + ";\n"));
        QVERIFY(css.contains("  --matix-text-muted: " + Backend::colorHex(roleColor(light, "textMuted")) + ";\n"));
        QVERIFY(css.contains("\n@media (prefers-color-scheme: dark) {\n  :root {\n"));
        QVERIFY(css.contains("    --matix-primary: " + Backend::colorHex(roleColor(dark, "primary")) + ";\n"));
        QVERIFY(css.endsWith("  }\n}\n"));
        for (int i = 0; i < Backend::roleCount(); ++i)
            QVERIFY2(css.contains(Backend::cssVariableName(Backend::roleKeyAt(i)) + ": "),
                     qPrintable(Backend::roleKeyAt(i)));
        QCOMPARE(css.count("--matix-"), 2 * Backend::roleCount());
        // Safe to paste as-is into a Moodle Raw SCSS field or a plain stylesheet.
        QVERIFY(!css.contains("//"));

        const auto lightEmpty = QVector<PaletteRole>{};
        const auto darkEmpty = QVector<PaletteRole>{};
        QVERIFY(!Backend::paletteCss(lightEmpty, darkEmpty).contains("@media"));
    }

    void copiesCssToClipboard()
    {
        Backend empty;
        QVERIFY(!empty.copyCss());
        QVERIFY(!empty.statusMessage().isEmpty());

        QTemporaryDir dir;
        const QString imagePath = dir.filePath("logo.png");
        stripes({{QColor("#E63946"), 60}, {QColor("#1D3557"), 30}, {QColor("#2A9D8F"), 10}})
            .save(imagePath, "PNG");

        Backend backend;
        QVERIFY(backend.loadImage(imagePath));
        backend.assignRole("accent", "#0EA5E9");
        QVERIFY(backend.copyCss());
        QCOMPARE(backend.statusMessage(), QString("CSS copied to clipboard"));
        if (QClipboard *clipboard = QGuiApplication::clipboard();
            clipboard && clipboard->text().startsWith("/* Matix palette */")) {
            QVERIFY(clipboard->text().contains("--matix-accent: #0EA5E9;"));
            QVERIFY(clipboard->text().contains("@media (prefers-color-scheme: dark)"));
        }
    }

    void themeReadsOmarchyAccent()
    {
        QTemporaryDir dir;
        Theme fallback(dir.path());
        QCOMPARE(fallback.accent(), QString("#FFD60A"));
        QCOMPARE(fallback.accentForeground(), QString("black"));

        QDir(dir.path()).mkpath("theme");
        QFile colors(dir.path() + "/theme/colors.toml");
        QVERIFY(colors.open(QIODevice::WriteOnly));
        colors.write("accent = \"#112233\"\n");
        colors.close();

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#112233"));
        QCOMPARE(theme.accentForeground(), QString("white"));
    }

    void translatorReadsCatalogsAndFollowsLanguage()
    {
        QTemporaryDir dir;
        const QString languageFile = dir.filePath("language");
        writeFile(languageFile, "es-MX\n");
        writeFile(dir.filePath("es.json"), "{\"Open image\": \"Abrir imagen\", \"Primary\": \"Primario\"}");
        writeFile(dir.filePath("es-MX.json"), "{\"Open image\": \"Abrir imagen (MX)\"}");

        Translator translator(languageFile, dir.path());
        QCOMPARE(translator.language(), QString("es-MX"));
        QCOMPARE(translator.translate("Main", "Open image"), QString("Abrir imagen (MX)"));
        // Missing regional key falls back to the base language.
        QCOMPARE(translator.translate("Main", "Primary"), QString("Primario"));
        QVERIFY(translator.translate("Main", "Nonexistent").isNull());
    }

    void bundledSpanishCatalogLoads()
    {
        QTemporaryDir dir;
        const QString languageFile = dir.filePath("language");
        writeFile(languageFile, "es\n");
        Translator translator(languageFile, ":/i18n");
        QCOMPARE(translator.language(), QString("es"));
        QCOMPARE(translator.translate("Main", "Open image"), QString("Abrir imagen"));
        QCOMPARE(translator.translate("Backend", "Primary"), QString("Primario"));
        QCOMPARE(translator.translate("Main", "Export palette as PDF"), QString("Exportar paleta como PDF"));
    }

    void translatorFallsBackToEnvironmentLanguage()
    {
        const QByteArray oldLang = qgetenv("LANG");
        qputenv("LANG", "C");
        QTemporaryDir dir;
        {
            Translator translator(dir.filePath("missing-language"), dir.path());
            QCOMPARE(translator.language(), QString("en"));
            QVERIFY(translator.translate("Main", "Open image").isNull());
        }
        qputenv("LANG", "es_CL.UTF-8");
        writeFile(dir.path() + "/es.json", "{\"Open image\": \"Abrir imagen\"}");
        {
            Translator translator(dir.filePath("missing-language"), dir.path());
            QCOMPARE(translator.language(), QString("es"));
            QCOMPARE(translator.translate("Main", "Open image"), QString("Abrir imagen"));
        }
        if (oldLang.isEmpty())
            qunsetenv("LANG");
        else
            qputenv("LANG", oldLang);
    }
};

QTEST_MAIN(MatixTests)
#include "matix_tests.moc"
