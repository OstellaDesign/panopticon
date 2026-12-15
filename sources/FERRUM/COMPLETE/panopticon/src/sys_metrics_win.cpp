/*
 * PANOPTICON -- Windows system metrics implementation.
 *
 * Uses direct Win32 + NTDLL calls for CPU / memory / disk / network so the
 * exe stays dependency-free (no WMI, no psutil equivalent). GPU process
 * ownership lives in the asynchronous gpu_probe_controller subsystem.
 *
 * AUTHOR: Star Seeker
 */

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif

#include "sys_metrics.h"
#include "network_rate_tracker.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <winternl.h>   // SYSTEM_PROCESSOR_PERFORMANCE_INFORMATION (NT-level)
#include <powerbase.h>  // CallNtPowerInformation
#include <ws2def.h>
#include <ws2ipdef.h>
#include <iphlpapi.h>   // GetIfTable2 / MIB_IF_ROW2 64-bit counters
#include <QByteArray>
#include <QStringList>
#include <QElapsedTimer>
#include <QSysInfo>
#include <QHash>
#include <vector>
#include <algorithm>
#include <cmath>

#pragma comment(lib, "powrprof.lib")
#pragma comment(lib, "iphlpapi.lib")
#pragma comment(lib, "ntdll.lib")

// NTDLL prototype (not in the public SDK headers at this SystemInformationClass).
extern "C" NTSTATUS NTAPI NtQuerySystemInformation(
    SYSTEM_INFORMATION_CLASS SystemInformationClass,
    PVOID SystemInformation,
    ULONG SystemInformationLength,
    PULONG ReturnLength);

// CallNtPowerInformation ProcessorInformation returns this per logical CPU:
typedef struct _PROCESSOR_POWER_INFORMATION {
    ULONG Number;
    ULONG MaxMhz;
    ULONG CurrentMhz;
    ULONG MhzLimit;
    ULONG MaxIdleState;
    ULONG CurrentIdleState;
} PROCESSOR_POWER_INFORMATION;

namespace Panopticon {

// ── Persistent state ─────────────────────────────────────────────────────
static bool                                    s_inited = false;
static QString                                 s_cpuName;
static int                                     s_cores = 0;
static std::vector<LARGE_INTEGER>              s_lastKernel, s_lastUser, s_lastIdle;
static QElapsedTimer                           s_netTimer;
static NetworkRateTracker                      s_networkTracker;

// ── bytesToHuman ─────────────────────────────────────────────────────────
QString bytesToHuman(double n)
{
    if (n < 1024.0) return QString::number(int(n)) + " B";
    static const char* suf[] = {"K", "M", "G", "T", "P", "E"};
    double v = n;
    int i = -1;
    while (v >= 1024.0 && i < 5) { v /= 1024.0; ++i; }
    if (i < 0) return QString::number(int(n)) + " B";
    return QString::number(v, 'f', 2) + " " + QString(suf[i]) + "B";
}

// ── Registry: CPU name ───────────────────────────────────────────────────
static QString readCpuNameFromRegistry()
{
    HKEY h = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
        L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
        0, KEY_READ, &h) != ERROR_SUCCESS) return QString();
    wchar_t buf[512] = {};
    DWORD sz = sizeof(buf);
    LONG rc = RegQueryValueExW(h, L"ProcessorNameString", nullptr, nullptr,
                               (LPBYTE)buf, &sz);
    RegCloseKey(h);
    if (rc != ERROR_SUCCESS) return QString();
    return QString::fromWCharArray(buf).trimmed();
}

// ── init ────────────────────────────────────────────────────────────────
void init()
{
    if (s_inited) return;
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    s_cores = int(si.dwNumberOfProcessors);
    if (s_cores <= 0) s_cores = 1;
    s_lastKernel.assign(s_cores, LARGE_INTEGER{});
    s_lastUser  .assign(s_cores, LARGE_INTEGER{});
    s_lastIdle  .assign(s_cores, LARGE_INTEGER{});
    s_cpuName = readCpuNameFromRegistry();
    s_netTimer.start();
    s_inited = true;
}

// ── readCpu ─────────────────────────────────────────────────────────────
CpuSnapshot readCpu()
{
    if (!s_inited) init();
    CpuSnapshot out;
    out.name = s_cpuName;
    out.logicalCores = s_cores;
    out.perCorePct.resize(s_cores);

    // Per-core kernel/user/idle times via NtQuerySystemInformation.
    std::vector<SYSTEM_PROCESSOR_PERFORMANCE_INFORMATION> info(s_cores);
    ULONG retLen = 0;
    NTSTATUS st = NtQuerySystemInformation(
        (SYSTEM_INFORMATION_CLASS)8 /* SystemProcessorPerformanceInformation */,
        info.data(),
        ULONG(info.size() * sizeof(info[0])),
        &retLen);
    if (st == 0 /* STATUS_SUCCESS */) {
        double totalBusy = 0.0;
        for (int i = 0; i < s_cores; ++i) {
            LARGE_INTEGER k = info[i].KernelTime;
            LARGE_INTEGER u = info[i].UserTime;
            LARGE_INTEGER id = info[i].IdleTime;
            quint64 dK = k.QuadPart - s_lastKernel[i].QuadPart;
            quint64 dU = u.QuadPart - s_lastUser[i].QuadPart;
            quint64 dI = id.QuadPart - s_lastIdle[i].QuadPart;
            quint64 totalTime = dK + dU;    // kernel already includes idle
            double pct = 0.0;
            if (totalTime > 0) {
                quint64 busy = (totalTime > dI) ? (totalTime - dI) : 0;
                pct = (double)busy * 100.0 / (double)totalTime;
            }
            if (pct < 0) pct = 0;
            if (pct > 100) pct = 100;
            out.perCorePct[i] = pct;
            totalBusy += pct;
            s_lastKernel[i] = k;
            s_lastUser[i]   = u;
            s_lastIdle[i]   = id;
        }
        out.totalPct = totalBusy / double(std::max(s_cores, 1));
    }

    // Frequency via CallNtPowerInformation.
    std::vector<PROCESSOR_POWER_INFORMATION> ppi(s_cores);
    if (CallNtPowerInformation(ProcessorInformation, nullptr, 0,
                               ppi.data(),
                               ULONG(ppi.size() * sizeof(ppi[0]))) == 0) {
        double avg = 0.0;
        for (auto& p : ppi) avg += double(p.CurrentMhz);
        out.freqMHz = avg / double(std::max(s_cores, 1));
    }

    return out;
}

// ── readMem ─────────────────────────────────────────────────────────────
MemSnapshot readMem()
{
    MEMORYSTATUSEX ms = {};
    ms.dwLength = sizeof(ms);
    MemSnapshot out;
    if (GlobalMemoryStatusEx(&ms)) {
        out.total = ms.ullTotalPhys;
        out.used  = ms.ullTotalPhys - ms.ullAvailPhys;
        out.pct   = ms.ullTotalPhys > 0
            ? (double)out.used * 100.0 / (double)out.total : 0.0;
    }
    return out;
}

// ── readNet (GetIfTable2; stable-LUID 64-bit counters) ──────────────────
NetSnapshot readNet()
{
    if (!s_inited) init();
    NetSnapshot out;

    PMIB_IF_TABLE2 table = nullptr;
    if (GetIfTable2(&table) != NO_ERROR || !table) return out;
    QList<InterfaceCounters> counters;
    counters.reserve(static_cast<qsizetype>(table->NumEntries));
    for (ULONG i = 0; i < table->NumEntries; ++i) {
        const MIB_IF_ROW2& row = table->Table[i];
        if (row.Type == IF_TYPE_SOFTWARE_LOOPBACK) continue;
        if (row.OperStatus != IfOperStatusUp) continue;
        counters.append(InterfaceCounters{
            row.InterfaceLuid.Value,
            static_cast<quint64>(row.OutOctets),
            static_cast<quint64>(row.InOctets)});
    }
    FreeMibTable(table);

    const NetworkCounterSample sample = s_networkTracker.update(counters);
    out.bytesSent = sample.totalSent;
    out.bytesRecv = sample.totalReceived;

    qint64 elapsedMs = s_netTimer.restart();
    if (elapsedMs > 0) {
        double secs = double(elapsedMs) / 1000.0;
        out.upBps = static_cast<double>(sample.deltaSent) / secs;
        out.downBps = static_cast<double>(sample.deltaReceived) / secs;
    }
    return out;
}

// ── readDisks ───────────────────────────────────────────────────────────
QList<DiskVolume> readDisks()
{
    QList<DiskVolume> out;
    const DWORD mask = GetLogicalDrives();
    for (int bit = 0; bit < 26; ++bit) {
        if (!(mask & (1u << bit))) continue;
        wchar_t letter[4] = { wchar_t(L'A' + bit), L':', L'\\', 0 };
        UINT dt = GetDriveTypeW(letter);
        // Match the old ANIMA/psutil panel: local storage only. A disconnected
        // mapped drive can make GetDiskFreeSpaceExW block for ~10 seconds,
        // freezing both first paint and every telemetry refresh.
        if (dt != DRIVE_FIXED) continue;
        ULARGE_INTEGER freeToCaller{}, total{}, free{};
        if (!GetDiskFreeSpaceExW(letter, &freeToCaller, &total, &free)) continue;
        DiskVolume v;
        v.device = QString(QChar(QChar::fromLatin1(char('A' + bit)))) + ":";
        v.mountpoint = v.device + "/";
        v.total = total.QuadPart;
        v.free  = free.QuadPart;
        quint64 used = (v.total > v.free) ? v.total - v.free : 0;
        v.pct = v.total > 0 ? double(used) * 100.0 / double(v.total) : 0.0;
        out.append(v);
    }
    return out;
}

// ── readTopProcesses ────────────────────────────────────────────────────
// Uses NtQuerySystemInformation(SystemProcessInformation) which returns the
// full process table + per-process kernel/user time in a single syscall.
// Layout is a linked list of SYSTEM_PROCESS_INFORMATION structs where
// NextEntryOffset advances to the next entry; 0 terminates.

struct ProcTimeSample { quint64 totalTime = 0; };
static QHash<quint32, ProcTimeSample> s_procLastTimes;
static QElapsedTimer                  s_procTimer;
static bool                           s_procFirst = true;

// Minimal SYSTEM_PROCESS_INFORMATION -- Windows SDK defines the full struct
// but hides it behind _WIN32_WINNT gates. Only the fields we need:
typedef struct _SYS_PROC_INFO_MIN {
    ULONG NextEntryOffset;
    ULONG NumberOfThreads;
    LARGE_INTEGER SpareLi[3];
    LARGE_INTEGER CreateTime;
    LARGE_INTEGER UserTime;
    LARGE_INTEGER KernelTime;
    UNICODE_STRING ImageName;
    LONG BasePriority;
    HANDLE UniqueProcessId;
    HANDLE InheritedFromUniqueProcessId;
    ULONG HandleCount;
    ULONG SessionId;
    ULONG_PTR PageDirectoryBase;
    SIZE_T PeakVirtualSize;
    SIZE_T VirtualSize;
    ULONG PageFaultCount;
    SIZE_T PeakWorkingSetSize;
    SIZE_T WorkingSetSize;
} SYS_PROC_INFO_MIN;

QList<ProcEntry> readTopProcesses(int n)
{
    if (!s_inited) init();
    QList<ProcEntry> result;
    if (n <= 0) return result;

    // Grow the buffer until it fits.
    std::vector<char> buf(256 * 1024);
    ULONG need = 0;
    for (int tries = 0; tries < 6; ++tries) {
        NTSTATUS st = NtQuerySystemInformation(
            (SYSTEM_INFORMATION_CLASS)5 /* SystemProcessInformation */,
            buf.data(), ULONG(buf.size()), &need);
        if (st == 0) break;                 // STATUS_SUCCESS
        if (st == (NTSTATUS)0xC0000004L     // STATUS_INFO_LENGTH_MISMATCH
         || st == (NTSTATUS)0xC0000023L) {  // STATUS_BUFFER_TOO_SMALL
            buf.resize(std::max<size_t>(buf.size() * 2, need + 4096));
            continue;
        }
        return result;
    }

    // Compute elapsed seconds since last call for CPU% deltas.
    qint64 elapsedMs = s_procFirst ? 0 : s_procTimer.restart();
    if (s_procFirst) s_procTimer.start();
    const double secs = double(elapsedMs) / 1000.0;
    const int cores = std::max(s_cores, 1);

    struct Candidate { QString name; quint32 pid; double cpuPct; quint64 mem; };
    std::vector<Candidate> scan;
    scan.reserve(256);

    QHash<quint32, ProcTimeSample> nextTimes;

    const char* p = buf.data();
    while (p) {
        auto* info = reinterpret_cast<const SYS_PROC_INFO_MIN*>(p);
        const quint32 pid = (quint32)(uintptr_t)info->UniqueProcessId;

        // Skip System Idle (PID 0) and the Windows kernel (PID 4).
        // System Idle's "CPU%" is the inverse of real usage -- it sits at
        // ~99% on a quiet box and drowns out every user-visible process
        // in the top-N list. Filtering them makes the table show what
        // the user actually cares about.
        if (pid == 0 || pid == 4) {
            if (info->NextEntryOffset == 0) break;
            p += info->NextEntryOffset;
            continue;
        }

        Candidate c;
        c.pid = pid;
        if (info->ImageName.Buffer && info->ImageName.Length > 0) {
            c.name = QString::fromWCharArray(info->ImageName.Buffer,
                info->ImageName.Length / sizeof(wchar_t));
        } else {
            c.name = QString("(%1)").arg(pid);
        }
        c.mem = quint64(info->WorkingSetSize);

        quint64 totalTime = quint64(info->KernelTime.QuadPart) + quint64(info->UserTime.QuadPart);
        nextTimes.insert(pid, { totalTime });
        c.cpuPct = 0.0;
        if (!s_procFirst && secs > 0.0) {
            auto it = s_procLastTimes.constFind(pid);
            if (it != s_procLastTimes.constEnd()) {
                quint64 delta = (totalTime > it->totalTime) ? (totalTime - it->totalTime) : 0;
                // totalTime is in 100-ns units; elapsed cpu-100ns per process
                // across N cores: pct = delta / (secs * 1e7 * cores) * 100
                double pct = double(delta) / (secs * 1.0e7 * double(cores)) * 100.0;
                if (pct > 100.0) pct = 100.0;
                c.cpuPct = pct;
            }
        }
        scan.push_back(std::move(c));

        if (info->NextEntryOffset == 0) break;
        p += info->NextEntryOffset;
    }

    s_procLastTimes = std::move(nextTimes);
    s_procFirst = false;

    // Top-N by cpuPct (stable: break ties by working-set size).
    std::partial_sort(scan.begin(),
        scan.begin() + std::min<size_t>(scan.size(), size_t(n)),
        scan.end(),
        [](const Candidate& a, const Candidate& b) {
            if (a.cpuPct != b.cpuPct) return a.cpuPct > b.cpuPct;
            return a.mem > b.mem;
        });

    const int take = std::min<int>(n, int(scan.size()));
    for (int i = 0; i < take; ++i) {
        ProcEntry e;
        e.name = scan[i].name;
        e.pid  = scan[i].pid;
        e.cpuPct = scan[i].cpuPct;
        e.memBytes = scan[i].mem;
        result.append(std::move(e));
    }
    return result;
}

// ── readSystemInfo ──────────────────────────────────────────────────────
SystemInfo readSystemInfo()
{
    SystemInfo out;
    out.hostname = QSysInfo::machineHostName();
    out.os       = QSysInfo::prettyProductName();
    out.arch     = QSysInfo::currentCpuArchitecture();
    out.uptimeSec = qint64(GetTickCount64() / 1000ULL);
    return out;
}

}  // namespace Panopticon
