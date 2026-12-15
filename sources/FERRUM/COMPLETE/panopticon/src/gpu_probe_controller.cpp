/*
 * gpu_probe_controller.cpp -- asynchronous single-flight NVIDIA telemetry.
 *
 * ARMISTICE Protocol // PANOPTICON
 */

#include "gpu_probe_controller.h"

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QTimer>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace Panopticon {

GpuProbeConfig GpuProbeController::productionConfig()
{
    GpuProbeConfig config;
    wchar_t systemDirectory[MAX_PATH + 1]{};
    const UINT length = GetSystemDirectoryW(systemDirectory, MAX_PATH);
    if (length > 0 && length < MAX_PATH) {
        config.program = QDir(QString::fromWCharArray(
            systemDirectory, static_cast<qsizetype>(length)))
            .filePath(QStringLiteral("nvidia-smi.exe"));
    }
    config.arguments = {
        QStringLiteral("--query-gpu=name,utilization.gpu,memory.used,memory.total,temperature.gpu"),
        QStringLiteral("--format=csv,noheader,nounits")
    };
    return config;
}

GpuProbeController::GpuProbeController(GpuProbeConfig config, QObject* parent)
    : QObject(parent), m_config(std::move(config))
{
    if (m_config.program.isEmpty()) m_config = productionConfig();
    m_config.watchdogMs = std::max(50, m_config.watchdogMs);
    m_config.sampleIntervalMs = std::max(10, m_config.sampleIntervalMs);
    m_config.initialRetryMs = std::max(10, m_config.initialRetryMs);
    m_config.maximumRetryMs = std::max(
        m_config.initialRetryMs, m_config.maximumRetryMs);
    m_config.missesBeforeBackoff = std::max(1, m_config.missesBeforeBackoff);
    m_config.outputLimit = std::max<qsizetype>(1024, m_config.outputLimit);

    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::SeparateChannels);
    m_watchdog = new QTimer(this);
    m_watchdog->setSingleShot(true);
    m_retry = new QTimer(this);
    m_retry->setSingleShot(true);

    connect(m_retry, &QTimer::timeout, this, [this]() { requestProbe(); });
    connect(m_watchdog, &QTimer::timeout, this, [this]() {
        if (!m_active || m_process->state() == QProcess::NotRunning) return;
        m_forcedFailure = QStringLiteral("nvidia-smi watchdog expired");
        m_process->kill();
    });
    connect(m_process, &QProcess::readyReadStandardOutput,
            this, &GpuProbeController::drainOutput);
    connect(m_process, &QProcess::readyReadStandardError, this, [this]() {
        (void)m_process->readAllStandardError();
    });
    connect(m_process, &QProcess::errorOccurred, this,
            [this](QProcess::ProcessError error) {
        if (!m_active || error != QProcess::FailedToStart) return;
        finishFailure(QStringLiteral("nvidia-smi failed to start: %1")
                          .arg(m_process->errorString()));
    });
    connect(m_process,
            qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
            this, [this](int exitCode, QProcess::ExitStatus exitStatus) {
        if (!m_active) return;
        drainOutput();
        GpuSnapshot sample;
        if (m_forcedFailure.isEmpty()
                && exitStatus == QProcess::NormalExit && exitCode == 0
                && parseSample(m_output, &sample)) {
            finishSuccess(sample);
            return;
        }
        QString reason = m_forcedFailure;
        if (reason.isEmpty()) {
            reason = QStringLiteral("nvidia-smi exited without a valid sample");
        }
        finishFailure(reason);
    });
}

GpuProbeController::~GpuProbeController()
{
    stop();
}

bool GpuProbeController::parseSample(const QByteArray& output,
                                     GpuSnapshot* sample)
{
    if (!sample) return false;
    const QString firstLine = QString::fromLocal8Bit(output)
                                  .trimmed().split(QLatin1Char('\n')).value(0);
    const QStringList fields = firstLine.split(QLatin1Char(','));
    if (fields.size() < 5) return false;

    bool loadOk = false;
    bool usedOk = false;
    bool totalOk = false;
    bool tempOk = false;
    const double load = fields[1].trimmed().toDouble(&loadOk);
    const double used = fields[2].trimmed().toDouble(&usedOk);
    const double total = fields[3].trimmed().toDouble(&totalOk);
    const double temp = fields[4].trimmed().toDouble(&tempOk);
    const double maxCounter = static_cast<double>(
        std::numeric_limits<quint64>::max());
    if (fields[0].trimmed().isEmpty() || !loadOk || !usedOk || !totalOk
            || !tempOk || !std::isfinite(load) || !std::isfinite(used)
            || !std::isfinite(total) || !std::isfinite(temp)
            || load < 0.0 || load > 100.0 || used < 0.0 || total <= 0.0
            || used > total || used >= maxCounter || total >= maxCounter
            || temp < -100.0 || temp > 250.0) {
        return false;
    }
    sample->name = fields[0].trimmed().left(256);
    sample->loadPct = load;
    sample->memUsedMB = static_cast<quint64>(used);
    sample->memTotalMB = static_cast<quint64>(total);
    sample->tempC = temp;
    sample->vramPct = used * 100.0 / total;
    sample->available = true;
    return true;
}

void GpuProbeController::start()
{
    if (m_active || m_retry->isActive()) return;
    m_stopping = false;
    requestProbe();
}

void GpuProbeController::stop()
{
    m_stopping = true;
    m_retry->stop();
    m_watchdog->stop();
    m_active = false;
    if (m_process && m_process->state() != QProcess::NotRunning) {
        m_process->kill();
        m_process->waitForFinished(1000);
    }
}

bool GpuProbeController::requestProbe()
{
    if (m_stopping || m_active || m_process->state() != QProcess::NotRunning)
        return false;
    m_retry->stop();
    m_output.clear();
    m_forcedFailure.clear();
    m_active = true;
    ++m_launchCount;
    m_process->setProgram(m_config.program);
    m_process->setArguments(m_config.arguments);
    m_process->start(QIODevice::ReadOnly);
    m_watchdog->start(m_config.watchdogMs);
    return true;
}

void GpuProbeController::drainOutput()
{
    const QByteArray chunk = m_process->readAllStandardOutput();
    if (chunk.isEmpty() || !m_active) return;
    if (m_output.size() > m_config.outputLimit - chunk.size()) {
        m_forcedFailure = QStringLiteral("nvidia-smi output exceeded limit");
        if (m_process->state() != QProcess::NotRunning) m_process->kill();
        return;
    }
    m_output.append(chunk);
}

void GpuProbeController::finishSuccess(const GpuSnapshot& sample)
{
    m_watchdog->stop();
    m_active = false;
    m_missCount = 0;
    m_lastFailure.clear();
    emit sampleReady(sample);
    if (!m_stopping) m_retry->start(m_config.sampleIntervalMs);
}

void GpuProbeController::finishFailure(const QString& reason)
{
    m_watchdog->stop();
    m_active = false;
    m_lastFailure = reason;
    ++m_missCount;
    const int delay = retryDelayMs();
    emit probeUnavailable(m_missCount, delay);
    if (!m_stopping) m_retry->start(delay);
}

int GpuProbeController::retryDelayMs() const
{
    const int exponent = std::clamp(
        m_missCount - m_config.missesBeforeBackoff, 0, 20);
    qint64 delay = m_config.initialRetryMs;
    delay *= (qint64(1) << exponent);
    return static_cast<int>(std::min<qint64>(
        delay, m_config.maximumRetryMs));
}

}  // namespace Panopticon
