/*
 * PANOPTICON -- Main window
 *
 * Frameless sidebar + card grid. 1Hz metric refresh. Identity: CUSTOS.
 *
 * AUTHOR: Star Seeker
 */

#ifndef PANOPTICON_WINDOW_H
#define PANOPTICON_WINDOW_H

#include <QMainWindow>
#include <QHash>
#include <QList>

class QLabel;
class QTimer;
class QBoxLayout;
class QFrame;
class QGridLayout;
class QScrollArea;

class Toast;
class KeybindingOverlay;
class ArmisticeTitleBar;

namespace Armistice {
    class ArmisticeCard;
    class ArmisticeValueBar;
}

namespace Panopticon {
    class GpuProbeController;
}

class CoreSparkline;
class HistorySparkline;
class ProcessTable;

class PanopticonWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit PanopticonWindow(QWidget* parent = nullptr);
    ~PanopticonWindow() override;

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void closeEvent(QCloseEvent* event) override;

private:
    void buildUi();
    void buildSidebar(QLayout* parentLayout);
    void buildCards(QGridLayout* grid);
    void setGraphicsCardVisible(bool visible);
    void addStorageVolume(const QString& device);
    void tick();   // 1Hz metric refresh

    ArmisticeTitleBar* m_titleBar = nullptr;
    Toast*             m_toast    = nullptr;
    KeybindingOverlay* m_overlay  = nullptr;
    QScrollArea*       m_scroll   = nullptr;
    QGridLayout*       m_cardGrid = nullptr;
    QTimer*            m_timer    = nullptr;

    // Sidebar labels (mutable)
    QLabel* m_lblUptime = nullptr;
    HistorySparkline* m_cpuHistory = nullptr;
    ProcessTable*     m_procTable  = nullptr;

    // CPU card
    Armistice::ArmisticeCard* m_cardCpu = nullptr;
    QLabel* m_lblCpuName = nullptr;
    QLabel* m_lblCpuLoad = nullptr;
    QLabel* m_lblCpuFreq = nullptr;
    CoreSparkline* m_coreViz = nullptr;

    // RAM card
    Armistice::ArmisticeCard* m_cardRam = nullptr;
    QLabel* m_lblRamTot = nullptr;
    QLabel* m_lblRamUsd = nullptr;
    QLabel* m_lblRamPct = nullptr;
    Armistice::ArmisticeValueBar* m_barRam = nullptr;

    // GPU card (optional)
    Armistice::ArmisticeCard* m_cardGpu = nullptr;
    QLabel* m_lblGpuName = nullptr;
    QLabel* m_lblGpuLoad = nullptr;
    QLabel* m_lblGpuMem  = nullptr;
    QLabel* m_lblGpuTemp = nullptr;
    Armistice::ArmisticeValueBar* m_barGpu = nullptr;
    Panopticon::GpuProbeController* m_gpuProbe = nullptr;
    bool m_gpuHasSample = false;

    // Network card
    Armistice::ArmisticeCard* m_cardNet = nullptr;
    QBoxLayout* m_netMetrics = nullptr;
    QFrame* m_netSeparator = nullptr;
    QLabel* m_lblNetUp   = nullptr;
    QLabel* m_lblNetDown = nullptr;
    QLabel* m_lblNetTot  = nullptr;

    // Storage card
    Armistice::ArmisticeCard* m_cardDisk = nullptr;
    struct VolRow {
        QWidget* host = nullptr;
        Armistice::ArmisticeValueBar* bar = nullptr;
        QLabel* lbl = nullptr;
    };
    QHash<QString, VolRow> m_diskRows;

    int    m_escCount = 0;
    qint64 m_lastEscTime = 0;
};

// ── Tiny per-core vertical-bar sparkline ────────────────────────────────
#include <QWidget>
class CoreSparkline : public QWidget {
    Q_OBJECT
public:
    explicit CoreSparkline(QWidget* parent = nullptr);
    void setPercents(const QVector<double>& pcts);
protected:
    void paintEvent(QPaintEvent* event) override;
private:
    QVector<double> m_pcts;
};

// ── Rolling 60-sample CPU% history as a filled line graph ───────────────
class HistorySparkline : public QWidget {
    Q_OBJECT
public:
    explicit HistorySparkline(QWidget* parent = nullptr);
    void push(double pct);
protected:
    void paintEvent(QPaintEvent* event) override;
private:
    QVector<double> m_history;   // ring buffer, capped at m_capacity
    int m_capacity = 60;
};

// ── Top-N process table ─────────────────────────────────────────────────
class ProcessTable : public QWidget {
    Q_OBJECT
public:
    explicit ProcessTable(QWidget* parent = nullptr);
    // Each row: name (truncated), cpu%, mem (human). Rebuilt in place.
    void setRows(const QList<QStringList>& rows);
protected:
    void paintEvent(QPaintEvent* event) override;
private:
    QList<QStringList> m_rows;   // [name, cpu, mem]
    int m_rowH = 16;
    int m_padX = 4;
};

#endif
