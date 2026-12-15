#include "gpu_probe_controller.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QTemporaryDir>
#include <QTimer>

#include <cstdio>
#include <functional>

namespace {

bool check(bool condition, const char* message)
{
    if (!condition) std::fprintf(stderr, "FAIL: %s\n", message);
    return condition;
}

bool waitUntil(const std::function<bool()>& predicate,
               int timeoutMs,
               int* heartbeatCount)
{
    QElapsedTimer elapsed;
    elapsed.start();
    QEventLoop loop;
    QTimer poll;
    poll.setInterval(5);
    QObject::connect(&poll, &QTimer::timeout, &loop, [&]() {
        if (predicate() || elapsed.elapsed() >= timeoutMs) loop.quit();
    });
    QTimer heartbeat;
    heartbeat.setInterval(10);
    QObject::connect(&heartbeat, &QTimer::timeout, &loop, [&]() {
        if (heartbeatCount) ++*heartbeatCount;
    });
    poll.start();
    heartbeat.start();
    loop.exec();
    return predicate();
}

Panopticon::GpuProbeConfig configFor(const QString& helper,
                                     const QStringList& arguments)
{
    Panopticon::GpuProbeConfig config;
    config.program = helper;
    config.arguments = arguments;
    config.watchdogMs = 150;
    config.sampleIntervalMs = 10000;
    config.initialRetryMs = 10000;
    config.maximumRetryMs = 10000;
    config.missesBeforeBackoff = 1;
    config.outputLimit = 64 * 1024;
    return config;
}

}  // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    bool ok = true;
    if (argc < 2) {
        std::fprintf(stderr, "FAIL: fake helper path missing\n");
        return 2;
    }
    const QString helper = app.arguments().value(1);

    Panopticon::GpuSnapshot parsed;
    ok &= check(Panopticon::GpuProbeController::parseSample(
                    QByteArrayLiteral("NVIDIA TEST GPU, 42, 2048, 16384, 61\n"),
                    &parsed)
                    && parsed.available && parsed.name == QStringLiteral("NVIDIA TEST GPU")
                    && parsed.loadPct == 42.0 && parsed.memUsedMB == 2048
                    && parsed.memTotalMB == 16384 && parsed.tempC == 61.0,
                "strict valid sample parses");
    ok &= check(!Panopticon::GpuProbeController::parseSample(
                    QByteArrayLiteral("GPU, nan, -1, 0, 900"), &parsed),
                "nonfinite and impossible telemetry rejects");

    {
        Panopticon::GpuProbeController controller(
            configFor(helper, {QStringLiteral("hang")}));
        bool unavailable = false;
        QObject::connect(&controller,
                         &Panopticon::GpuProbeController::probeUnavailable,
                         &app, [&](int, int) { unavailable = true; });
        controller.start();
        for (int i = 0; i < 20; ++i)
            ok &= check(!controller.requestProbe(),
                        "active GPU probe rejects overlapping request");
        int heartbeats = 0;
        ok &= check(waitUntil([&]() { return unavailable; }, 2000, &heartbeats),
                    "hung helper reaches watchdog failure");
        ok &= check(heartbeats >= 5,
                    "hung helper does not block the event-loop heartbeat");
        ok &= check(controller.launchCount() == 1 && !controller.probeActive()
                    && controller.lastFailure().contains(QStringLiteral("watchdog")),
                    "hung helper is single-flight, killed, and terminally reaped");
        controller.stop();
    }

    {
        QElapsedTimer destruction;
        destruction.start();
        {
            Panopticon::GpuProbeController controller(
                configFor(helper, {QStringLiteral("hang")}));
            controller.start();
            int heartbeats = 0;
            waitUntil([&]() { return controller.probeActive(); }, 100, &heartbeats);
        }
        ok &= check(destruction.elapsed() < 500,
                    "destruction kills and reaps an active helper promptly");
    }

    {
        QTemporaryDir temp(QDir::tempPath()
            + QStringLiteral("/panopticon GPU recovery \u03a9 XXXXXX"));
        ok &= check(temp.isValid(), "recovery fixture directory is valid");
        const QString state = temp.filePath(QStringLiteral("attempt.txt"));
        ok &= check(state.contains(QChar(0x03a9)) && state.contains(QLatin1Char(' ')),
                    "recovery fixture path includes Unicode and spaces");
        auto config = configFor(
            helper, {QStringLiteral("recover"), state});
        config.watchdogMs = 500;
        config.initialRetryMs = 20;
        config.maximumRetryMs = 40;
        bool recovered = false;
        int misses = 0;
        Panopticon::GpuSnapshot sample;
        Panopticon::GpuProbeController controller(config);
        QObject::connect(&controller,
                         &Panopticon::GpuProbeController::probeUnavailable,
                         &app, [&](int, int) { ++misses; });
        QObject::connect(&controller,
                         &Panopticon::GpuProbeController::sampleReady,
                         &app, [&](const Panopticon::GpuSnapshot& value) {
            recovered = true;
            sample = value;
        });
        controller.start();
        int heartbeats = 0;
        ok &= check(waitUntil([&]() { return recovered; }, 3000, &heartbeats),
                    "transient absence is re-probed into recovery");
        ok &= check(misses == 3 && controller.launchCount() == 4
                    && sample.name == QStringLiteral("NVIDIA TEST GPU")
                    && controller.consecutiveMisses() == 0,
                    "three misses do not become sticky GPU absence");
        ok &= check(heartbeats >= 3,
                    "recovery sequence preserves GUI-style heartbeat");
        controller.stop();
    }

    {
        auto config = configFor(helper, {QStringLiteral("flood")});
        config.watchdogMs = 1000;
        config.outputLimit = 1024;
        Panopticon::GpuProbeController controller(config);
        bool unavailable = false;
        QObject::connect(&controller,
                         &Panopticon::GpuProbeController::probeUnavailable,
                         &app, [&](int, int) { unavailable = true; });
        controller.start();
        int heartbeats = 0;
        ok &= check(waitUntil([&]() { return unavailable; }, 2000, &heartbeats),
                    "output-flood helper reaches bounded failure");
        ok &= check(controller.lastFailure().contains(QStringLiteral("output exceeded")),
                    "helper output cap is enforced before unbounded buffering");
        controller.stop();
    }

    if (ok)
        std::puts("PASS: Panopticon GPU probing is asynchronous, single-flight, bounded, and recoverable");
    return ok ? 0 : 1;
}
