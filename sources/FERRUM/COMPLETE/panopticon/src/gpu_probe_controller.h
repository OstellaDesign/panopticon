/*
 * gpu_probe_controller.h -- asynchronous single-flight NVIDIA telemetry.
 *
 * ARMISTICE Protocol // PANOPTICON
 */

#pragma once

#include "sys_metrics.h"

#include <QObject>
#include <QStringList>

class QProcess;
class QTimer;

namespace Panopticon {

struct GpuProbeConfig {
    QString program;
    QStringList arguments;
    int watchdogMs = 2000;
    int sampleIntervalMs = 1000;
    int initialRetryMs = 1000;
    int maximumRetryMs = 60000;
    int missesBeforeBackoff = 3;
    qsizetype outputLimit = 64 * 1024;
};

class GpuProbeController final : public QObject {
    Q_OBJECT
public:
    explicit GpuProbeController(GpuProbeConfig config = {},
                                QObject* parent = nullptr);
    ~GpuProbeController() override;

    static GpuProbeConfig productionConfig();
    static bool parseSample(const QByteArray& output, GpuSnapshot* sample);

    void start();
    void stop();
    bool requestProbe();

    bool probeActive() const { return m_active; }
    int launchCount() const { return m_launchCount; }
    int consecutiveMisses() const { return m_missCount; }
    QString lastFailure() const { return m_lastFailure; }

signals:
    void sampleReady(const Panopticon::GpuSnapshot& sample);
    void probeUnavailable(int consecutiveMisses, int retryMs);

private:
    void drainOutput();
    void finishSuccess(const GpuSnapshot& sample);
    void finishFailure(const QString& reason);
    int retryDelayMs() const;

    GpuProbeConfig m_config;
    QProcess* m_process = nullptr;
    QTimer* m_watchdog = nullptr;
    QTimer* m_retry = nullptr;
    QByteArray m_output;
    QString m_forcedFailure;
    QString m_lastFailure;
    bool m_active = false;
    bool m_stopping = false;
    int m_launchCount = 0;
    int m_missCount = 0;
};

}  // namespace Panopticon
