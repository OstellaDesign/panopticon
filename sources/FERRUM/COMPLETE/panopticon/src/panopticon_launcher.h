/*
 * PANOPTICON LAUNCHER -- ArmisticeLauncher subclass.
 * Overrides launchAction() so [1] opens the monitor directly (no file picker).
 *
 * AUTHOR: Star Seeker
 * IDENTITY: Custos
 */

#pragma once

#include "armistice/armistice_launcher.h"

class PanopticonLauncher : public ArmisticeLauncher {
    Q_OBJECT
public:
    explicit PanopticonLauncher(const QString& identityLat);
    void launchAction() override;
};
