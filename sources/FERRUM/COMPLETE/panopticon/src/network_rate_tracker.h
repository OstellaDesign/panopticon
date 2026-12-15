/*
 * network_rate_tracker.h -- stable-adapter 64-bit network deltas.
 *
 * ARMISTICE Protocol // PANOPTICON
 */

#pragma once

#include <QHash>
#include <QList>
#include <QtGlobal>

namespace Panopticon {

struct InterfaceCounters {
    quint64 luid = 0;
    quint64 sent = 0;
    quint64 received = 0;
};

struct NetworkCounterSample {
    quint64 totalSent = 0;
    quint64 totalReceived = 0;
    quint64 deltaSent = 0;
    quint64 deltaReceived = 0;
};

class NetworkRateTracker final {
public:
    NetworkCounterSample update(const QList<InterfaceCounters>& interfaces);
    void reset();

private:
    struct Previous {
        quint64 sent = 0;
        quint64 received = 0;
    };
    QHash<quint64, Previous> m_previous;
};

}  // namespace Panopticon
