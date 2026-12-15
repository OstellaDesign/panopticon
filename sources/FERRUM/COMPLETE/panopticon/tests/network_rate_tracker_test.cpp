#include "network_rate_tracker.h"

#include <QCoreApplication>

#include <cstdio>
#include <limits>

namespace {

bool check(bool condition, const char* message)
{
    if (!condition) std::fprintf(stderr, "FAIL: %s\n", message);
    return condition;
}

}  // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    Q_UNUSED(app);
    bool ok = true;
    Panopticon::NetworkRateTracker tracker;

    auto sample = tracker.update({{11, 0xffffff00ULL, 0xffffff00ULL}});
    ok &= check(sample.deltaSent == 0 && sample.deltaReceived == 0,
                "first observation establishes a baseline");
    sample = tracker.update({{11, 0x100000100ULL, 0x100000300ULL}});
    ok &= check(sample.deltaSent == 0x200ULL
                    && sample.deltaReceived == 0x400ULL,
                "64-bit counters cross 4 GiB without wrapping");

    sample = tracker.update({{11, 7, 9}});
    ok &= check(sample.deltaSent == 0 && sample.deltaReceived == 0,
                "adapter reset cannot become an unsigned rate spike");
    sample = tracker.update({{11, 17, 29}});
    ok &= check(sample.deltaSent == 10 && sample.deltaReceived == 20,
                "post-reset sample resumes from the new baseline");

    sample = tracker.update({{22, 500000, 900000}});
    ok &= check(sample.deltaSent == 0 && sample.deltaReceived == 0,
                "adapter replacement cannot inherit removed adapter history");
    sample = tracker.update({{22, 500100, 900200}, {33, 8000000, 9000000}});
    ok &= check(sample.deltaSent == 100 && sample.deltaReceived == 200,
                "new adapter lifetime totals do not create a launch spike");

    sample = tracker.update({{22, 500110, 900220}, {22, 9999999, 9999999}});
    ok &= check(sample.deltaSent == 10 && sample.deltaReceived == 20,
                "duplicate LUID rows are not double-counted");

    tracker.reset();
    const quint64 maximum = std::numeric_limits<quint64>::max();
    sample = tracker.update({{1, maximum - 2, maximum - 3}, {2, 100, 100}});
    ok &= check(sample.totalSent == maximum && sample.totalReceived == maximum,
                "aggregate lifetime totals saturate instead of overflowing");

    if (ok)
        std::puts("PASS: Panopticon uses stable 64-bit network counter deltas");
    return ok ? 0 : 1;
}
