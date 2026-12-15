/*
 * PANOPTICON -- entry point.
 *
 * CUSTOS-tinted phyllotactic bloom -> PanopticonWindow.
 *
 * ARMISTICE Protocol // CUSTOS // THE STEWARD
 * AUTHOR: Star Seeker
 */

#include <QApplication>
#include <QDebug>
#include "armistice/armistice_runtime.h"
#include <QObject>
#include <QIcon>

// Static Qt6: import platform + style plugins
#ifdef QT_STATICPLUGIN
#include <QtPlugin>
Q_IMPORT_PLUGIN(QWindowsIntegrationPlugin)
Q_IMPORT_PLUGIN(QModernWindowsStylePlugin)
#endif

#include "panopticon_window.h"
#include "panopticon_launcher.h"
#include "armistice/armistice_launcher.h"
#include "armistice/armistice_theme.h"
#include "armistice/armistice_bootstrap.h"
#include "armistice/armistice_chrome.h"
#include "armistice/armistice_lifecycle.h"
#include "armistice/armistice_logging.h"

int main(int argc, char* argv[])
{
    QApplication::setHighDpiScaleFactorRoundingPolicy(
        Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
    QApplication app(argc, argv);
    app.setApplicationName("Panopticon");
    app.setOrganizationName("Armistice");
    if (!Armistice::Runtime::initialize(QStringLiteral("panopticon"))) {
        qCritical().noquote() << Armistice::Runtime::error();
        return 2;
    }
    app.setApplicationDisplayName("PANOPTICON // The Steward");
    app.setWindowIcon(QIcon(QStringLiteral(":/panopticon/panopticon.ico")));
    app.setStyleSheet(Armistice::mundaneCss());

    Armistice::Logger::init("PANOPTICON");

    if (!Armistice::Lifecycle::acquireInstance("PANOPTICON"))
        return 0;

    QObject::connect(&app, &QCoreApplication::aboutToQuit, &app, []() {
        Armistice::Lifecycle::markCleanShutdown("PANOPTICON");
    });

    const QString lat = Armistice::resolveIdentityLat("CUSTOS");

    auto* launcher = new PanopticonLauncher(lat);

    QObject::connect(launcher, &ArmisticeLauncher::launched,
        [](const QString& /*filepath*/) {
            auto* w = new PanopticonWindow;
            w->setAttribute(Qt::WA_DeleteOnClose);   // free window + child tree on close (QA-swarm leak)
            w->show();
        });

    launcher->show();
    return app.exec();
}
