/*
    SPDX-FileCopyrightText: 2026 Lovro Music
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "cli_controller.h"
#include "settings_window.h"

#include <KAboutData>
#include <KLocalizedString>

#include <QApplication>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QIcon>
#include <QTextStream>

#include <cstdio>
#include <memory>

int main(int argc, char *argv[])
{
    const bool headless = AdaptiveCursorApp::hasHeadlessCliFlags(argc, argv);
    std::unique_ptr<QCoreApplication> app;
    if (headless) {
        app = std::make_unique<QCoreApplication>(argc, argv);
    } else {
        app = std::make_unique<QApplication>(argc, argv);
    }

    KLocalizedString::setApplicationDomain("kwin_effect_adaptivecursor");

    KAboutData aboutData(
        QStringLiteral("adaptivecursor-settings"),
        i18n("Adaptive Cursor"),
        QStringLiteral(ADAPTIVECURSOR_VERSION),
        i18n("Real-time per-pixel contrasting pointer studio for KDE Plasma Wayland"),
        KAboutLicense::GPL_V2,
        i18n("(c) 2026 Lovro Music"));
    aboutData.addAuthor(i18n("Lovro Music"), i18n("Author"));
    aboutData.setHomepage(QStringLiteral("https://github.com/Lomuss33/kwin-effect-adaptivecursor"));
    aboutData.setDesktopFileName(QStringLiteral("org.kde.adaptivecursor"));
    KAboutData::setApplicationData(aboutData);

    if (!headless) {
        auto *guiApp = static_cast<QApplication *>(app.get());
        guiApp->setDesktopFileName(QStringLiteral("org.kde.adaptivecursor"));
        guiApp->setWindowIcon(QIcon(QStringLiteral(":/adaptivecursor/adaptive-cursor-logo.svg")));
    }

    QCommandLineParser parser;
    aboutData.setupCommandLine(&parser);
    AdaptiveCursorApp::registerCliOptions(parser);
    parser.process(*app);
    aboutData.processCommandLine(&parser);

    if (const auto result = AdaptiveCursorApp::dispatchCliCommand(parser)) {
        if (!result->stdoutText.isEmpty()) {
            QTextStream out(stdout);
            out << result->stdoutText;
        }
        if (!result->stderrText.isEmpty()) {
            QTextStream err(stderr);
            err << result->stderrText;
        }
        return result->exitCode;
    }

    if (headless) {
        return 0;
    }

    AdaptiveCursorApp::SettingsWindow window;
    window.show();
    return app->exec();
}
