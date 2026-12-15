/*
 * network_rate_tracker.cpp -- stable-adapter 64-bit network deltas.
 *
 * ARMISTICE Protocol // PANOPTICON
 */

#include "network_rate_tracker.h"

#include <limits>

namespace Panopticon {
namespace {

quint64 saturatedAdd(quint64 left, quint64 right)
{
    const quint64 maximum = std::numeric_limits<quint64>::max();
    return right > maximum - left ? maximum : left + right;
}

}  // namespace

NetworkCounterSample NetworkRateTracker::update(
    const QList<InterfaceCounters>& interfaces)
{
    NetworkCounterSample out;
    QHash<quint64, Previous> next;
    next.reserve(interfaces.size());

    for (const InterfaceCounters& current : interfaces) {
        if (current.luid == 0 || next.contains(current.luid)) continue;
        next.insert(current.luid, {current.sent, current.received});
        out.totalSent = saturatedAdd(out.totalSent, current.sent);
        out.totalReceived = saturatedAdd(out.totalReceived, current.received);

        const auto prior = m_previous.constFind(current.luid);
        if (prior == m_previous.cend()) continue;
        if (current.sent >= prior->sent) {
            out.deltaSent = saturatedAdd(
                out.deltaSent, current.sent - prior->sent);
        }
        if (current.received >= prior->received) {
            out.deltaReceived = saturatedAdd(
                out.deltaReceived, current.received - prior->received);
        }
        /* A decrease is an adapter reset, not unsigned wrap. The next sample
           begins at this new baseline for the exact stable LUID. */
    }

    m_previous = std::move(next);
    return out;
}

void NetworkRateTracker::reset()
{
    m_previous.clear();
}

}  // namespace Panopticon
