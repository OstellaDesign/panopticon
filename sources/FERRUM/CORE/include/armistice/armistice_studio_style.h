#pragma once

#include "armistice_theme.h"

namespace Armistice {

inline QString studioCommandCss(const QColor &accent, bool primary = false) {
    if (prefersHighContrast()) return {};
    return segmentedButtonCss(accent, ensureContrast(accent, Palette::SERAPH, 4.5),
                              primary, SegmentStyle::Tinted)
        + QStringLiteral("QPushButton:disabled {background:transparent;color:#89848e;"
                         "border-color:#28242c;}");
}

inline QString studioDangerCss() {
    return studioCommandCss(Palette::VISCERA);
}

} // namespace Armistice
