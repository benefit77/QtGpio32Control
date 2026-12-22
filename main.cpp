#include "gpiopwndriver.h"
#include "mainwindow.h"

#include <QApplication>
#include <QCoreApplication>
#include <QFont>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QTextStream>

static QString loadBundledFont()
{
    const int fontId =
            QFontDatabase::addApplicationFont(QStringLiteral(":/fonts/wqy-microhei.ttc"));
    if (fontId < 0) {
        return QString();
    }

    const QStringList families =
            QFontDatabase::applicationFontFamilies(fontId);
    for (const QString &family : families) {
        if (family == QStringLiteral("WenQuanYi Micro Hei")) {
            return family;
        }
    }
    return families.isEmpty() ? QString() : families.first();
}

static int checkLibraries()
{
    QTextStream output(stdout);
    GpioDriver driver;
    bool success = true;
    const GpioDriver::ApiVersion versions[] = {
        GpioDriver::ApiVersion::Hid,
        GpioDriver::ApiVersion::WinUsb
    };

    for (GpioDriver::ApiVersion version : versions) {
        QString error;
        if (!driver.load(version, &error)) {
            output << "FAIL: " << error << '\n';
            success = false;
            continue;
        }
        output << "OK: " << driver.apiVersionName()
               << " -> " << driver.libraryPath()
               << " (extended="
               << (driver.supportsExtendedApi() ? "yes" : "no")
               << ")\n";
        driver.unload();
    }
    output.flush();
    return success ? 0 : 1;
}

int main(int argc, char *argv[])
{
    bool checkOnly = false;
    bool checkFont = false;
    for (int i = 1; i < argc; ++i) {
        const QString argument = QString::fromLocal8Bit(argv[i]);
        if (argument == QStringLiteral("--check-libraries")) {
            checkOnly = true;
        } else if (argument == QStringLiteral("--check-font")) {
            checkFont = true;
        }
    }

    if (checkOnly) {
        QCoreApplication coreApp(argc, argv);
        return checkLibraries();
    }

    QApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("benefit77"));
    app.setApplicationName(QStringLiteral("QtGpioControl"));
    app.setApplicationVersion(QStringLiteral("2.0.0"));

    const QString bundledFont = loadBundledFont();
    if (!bundledFont.isEmpty()) {
        QFont font = app.font();
        font.setFamily(bundledFont);
        app.setFont(font);
    }

    if (checkFont) {
        const bool hasChineseGlyph =
                QFontMetrics(app.font()).inFont(QChar(0x63A7)); // 控
        QTextStream output(stdout);
        output << (hasChineseGlyph ? "OK: " : "FAIL: ")
               << "font=" << app.font().family()
               << ", chinese_glyph="
               << (hasChineseGlyph ? "yes" : "no")
               << '\n';
        output.flush();
        return hasChineseGlyph ? 0 : 1;
    }

    MainWindow window;
    window.show();
    return app.exec();
}
