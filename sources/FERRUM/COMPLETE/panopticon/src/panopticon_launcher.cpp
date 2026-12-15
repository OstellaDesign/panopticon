/*
 * PANOPTICON LAUNCHER -- implementation.
 * AUTHOR: Star Seeker
 */

#include "panopticon_launcher.h"

PanopticonLauncher::PanopticonLauncher(const QString& identityLat)
    : ArmisticeLauncher(
          "ARMISTICE // PANOPTICON",
          "SYSTEM STEWARD",
          identityLat,
          "[1] INVOKE STEWARD")
{
}

void PanopticonLauncher::launchAction()
{
    // No file picker -- go straight to the monitor.
    emit launched(QString());
    close();
}
