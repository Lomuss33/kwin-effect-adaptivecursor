/*
    SPDX-FileCopyrightText: 2026 Lovro Music
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "settings_window.h"

#include <KAboutData>
#include <KLocalizedString>

#include <QApplication>
#include <QCommandLineParser>
#include <QIcon>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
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

    app.setDesktopFileName(QStringLiteral("org.kde.adaptivecursor"));
    app.setWindowIcon(QIcon(QStringLiteral(":/adaptivecursor/adaptive-cursor-logo.svg")));

    QCommandLineParser parser;
    aboutData.setupCommandLine(&parser);
    parser.process(app);
    aboutData.processCommandLine(&parser);

    AdaptiveCursorApp::SettingsWindow window;
    window.show();
    return app.exec();
}
