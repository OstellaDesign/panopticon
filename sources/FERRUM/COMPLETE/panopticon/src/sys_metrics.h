/*
 * PANOPTICON -- System Metrics Provider
 *
 * Platform-agnostic interface; Windows implementation in sys_metrics_win.cpp.
 * Every accessor is cheap (cached where possible) -- the UI polls ~1Hz.
 *
 * AUTHOR: Star Seeker
 * IDENTITY: CUSTOS
 */

#ifndef PANOPTICON_SYS_METRICS_H
#define PANOPTICON_SYS_METRICS_H

#include <QString>
#include <QVector>
#include <QList>

namespace Panopticon {

struct CpuSnapshot {
    double      totalPct = 0.0;        // 0-100 across all cores
    QVector<double> perCorePct;        // per logical core
    double      freqMHz = 0.0;         // current frequency (across all cores, averaged)
    QString     name;                  // CPU model string (cached, never changes)
    int         logicalCores = 0;
};

struct MemSnapshot {
    quint64 total = 0;
    quint64 used  = 0;
    double  pct   = 0.0;               // 0-100
};

struct GpuSnapshot {
    QString name;
    double  loadPct = 0.0;             // 0-100
    quint64 memUsedMB  = 0;
    quint64 memTotalMB = 0;
    double  vramPct = 0.0;
    double  tempC = 0.0;
    bool    available = false;         // false = no GPU / nvidia-smi missing
};

struct NetSnapshot {
    quint64 bytesSent = 0;
    quint64 bytesRecv = 0;
    double  upBps   = 0.0;             // computed from last sample
    double  downBps = 0.0;
};

struct DiskVolume {
    QString device;                     // e.g. "C:"
    QString mountpoint;                 // e.g. "C:/"
    quint64 total = 0;
    quint64 free  = 0;
    double  pct   = 0.0;
};

struct SystemInfo {
    QString hostname;
    QString os;                         // e.g. "Windows 11"
    QString arch;                       // e.g. "AMD64"
    qint64  uptimeSec = 0;
};

struct ProcEntry {
    QString name;
    quint32 pid = 0;
    double  cpuPct = 0.0;               // 0-100 across all cores (delta since last readProcesses())
    quint64 memBytes = 0;
};

// Initialize any persistent handles (registry reads, PDH counters, etc).
// Safe to call multiple times; first call does the work.
void init();

// One-shot reads. Call at your desired cadence.
CpuSnapshot readCpu();
MemSnapshot readMem();
NetSnapshot readNet();             // stateful -- computes delta from last call
QList<DiskVolume> readDisks();
SystemInfo  readSystemInfo();
// Top N processes by CPU% (delta-computed across calls). Caller typically
// keeps N small (5-10). First call returns zeros for CPU% (no delta yet).
QList<ProcEntry> readTopProcesses(int n = 5);

// Utility: 12345678 -> "11.77 MB"
QString bytesToHuman(double n);

}  // namespace Panopticon

#endif
