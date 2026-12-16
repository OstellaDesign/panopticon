/*
 * PANOPTICON -- Main window implementation.
 *
 * Canonical ARMISTICE frameless layout: title bar + sidebar + scroll area
 * of hardware cards. 1Hz tick refreshes every metric except the CPU name
 * (cached at init).
 *
 * AUTHOR: Star Seeker
 */

#include "panopticon_window.h"
#include "gpu_probe_controller.h"
#include "sys_metrics.h"

#include "armistice/armistice_bootstrap.h"
#include "armistice/armistice_theme.h"
#include "armistice/armistice_chrome.h"
#include "armistice/armistice_widgets.h"
#include "armistice/armistice_toast.h"
#include "armistice/armistice_dialog.h"
#include "armistice/armistice_anim.h"

#include <QApplication>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QTimer>
#include <QPainter>
#include <QKeyEvent>
#include <QDateTime>
#include <QFrame>
#include <QCursor>
#include <QFontMetrics>

using namespace Armistice;

// ── color helper ────────────────────────────────────────────────────────
static QColor statusColor(double pct) {
    if (pct > 90.0) return Palette::RUBEDO;
    if (pct > 75.0) return Palette::FORNAX;
    if (pct > 50.0) return Palette::SULFUR;
    return Palette::VENENUM;
}

static QString tintStyle(const QColor& c, int pt = 13) {
    return QString(
        "color: %1; font-family: 'JetBrains Mono', monospace; "
        "font-weight: bold; font-size: %2px; border: none; background: transparent;")
        .arg(c.name()).arg(pt);
}

// ══════════════════════════════════════════════════════════════════════════
// CoreSparkline -- stacked vertical bars, one per logical CPU.
// ══════════════════════════════════════════════════════════════════════════

CoreSparkline::CoreSparkline(QWidget* parent) : QWidget(parent) {
    setFixedHeight(30);
}

void CoreSparkline::setPercents(const QVector<double>& pcts) {
    m_pcts = pcts;
    update();
}

void CoreSparkline::paintEvent(QPaintEvent*) {
    if (m_pcts.isEmpty()) return;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);

    const int w = width();
    const int h = height();
    // Baseline
    p.fillRect(0, h - 2, w, 2, QColor(255, 255, 255, 12));

    const int n = m_pcts.size();
    int barW = std::max(2, (w / n) - 2);
    double spacing = (n > 1) ? double(w - (barW * n)) / double(n - 1) : 0.0;
    for (int i = 0; i < n; ++i) {
        int x = int(i * (barW + spacing));
        int barH = std::max(2, int((m_pcts[i] / 100.0) * h));
        int y = h - barH;
        p.fillRect(x, y, barW, barH, statusColor(m_pcts[i]));
    }
}

// ══════════════════════════════════════════════════════════════════════════
// HistorySparkline -- 60-sample rolling CPU% line graph.
// ══════════════════════════════════════════════════════════════════════════

HistorySparkline::HistorySparkline(QWidget* parent) : QWidget(parent) {
    setMinimumHeight(80);
    setMaximumHeight(110);
    m_history.reserve(m_capacity);
}

void HistorySparkline::push(double pct) {
    if (m_history.size() >= m_capacity) m_history.removeFirst();
    m_history.append(std::clamp(pct, 0.0, 100.0));
    update();
}

void HistorySparkline::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const int w = width();
    const int h = height();

    // Hairline frame + axis.
    p.setPen(QColor(255, 255, 255, 22));
    p.drawRect(0, 0, w - 1, h - 1);
    p.fillRect(0, h - 2, w, 2, QColor(255, 255, 255, 10));

    if (m_history.size() < 2) return;

    // Inset the trace so the newest point stays inside the frame.
    const double inset = 4;
    if (w <= 2 * inset || h <= 2 * inset) return;
    const double bottom = h - inset;
    const double dx = (w - 2 * inset) / (m_capacity - 1);
    QPolygonF line;
    line.reserve(m_history.size());
    for (int i = 0; i < m_history.size(); ++i) {
        double x = inset + dx * (m_capacity - m_history.size() + i);
        double y = bottom - (m_history[i] / 100.0) * (h - 2 * inset);
        line << QPointF(x, y);
    }

    // Area fill under the line -- identity accent with low alpha.
    const QColor topC = Palette::VENENUM;
    QLinearGradient fill(0, 0, 0, h);
    fill.setColorAt(0.0, QColor(topC.red(), topC.green(), topC.blue(), 70));
    fill.setColorAt(1.0, QColor(topC.red(), topC.green(), topC.blue(),  0));
    QPolygonF poly = line;
    poly << QPointF(line.last().x(), bottom)
         << QPointF(line.first().x(), bottom);
    p.setPen(Qt::NoPen);
    p.setBrush(fill);
    p.drawPolygon(poly);

    // Line on top.
    QPen pen(topC, 1.2);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    p.drawPolyline(line);

    // Current-value tick.
    double lastX = line.last().x();
    double lastY = line.last().y();
    p.setPen(Qt::NoPen);
    p.setBrush(statusColor(m_history.last()));
    p.drawEllipse(QPointF(lastX, lastY), 2.2, 2.2);
}

// ══════════════════════════════════════════════════════════════════════════
// ProcessTable -- compact name / cpu / mem rows
// ══════════════════════════════════════════════════════════════════════════

ProcessTable::ProcessTable(QWidget* parent) : QWidget(parent) {
    setMinimumHeight(m_rowH + 4);
}

void ProcessTable::setRows(const QList<QStringList>& rows) {
    m_rows = rows;
    setFixedHeight((int(rows.size()) + 1) * m_rowH + 4);
    update();
}

void ProcessTable::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QFont mono("JetBrains Mono");
    mono.setPixelSize(11);
    p.setFont(mono);

    const int w = width();
    const QFontMetrics fm(mono);
    int memW = std::max(68, fm.horizontalAdvance(QStringLiteral("9999.99M")) + 8);
    const int cpuW = std::max(52, fm.horizontalAdvance(QStringLiteral("100.0%")) + 8);
    for (const auto& row : m_rows)
        if (row.size() >= 3) memW = std::max(memW, fm.horizontalAdvance(row[2]) + 8);
    const int gap = 8;
    const int nameW = std::max(0, w - 2 * m_padX - cpuW - memW - 2 * gap);
    const int cpuX = m_padX + nameW + gap;
    const int memX = w - m_padX - memW;
    auto nameRect = [&](int y) { return QRect(m_padX, y, nameW, m_rowH); };
    auto cpuRect = [&](int y) { return QRect(cpuX, y, cpuW, m_rowH); };
    auto memRect = [&](int y) { return QRect(memX, y, memW, m_rowH); };
    p.setPen(Theme::DIM);
    p.drawText(nameRect(2), Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("PROCESS"));
    p.drawText(cpuRect(2), Qt::AlignRight | Qt::AlignVCenter, QStringLiteral("CPU"));
    p.drawText(memRect(2), Qt::AlignRight | Qt::AlignVCenter, QStringLiteral("MEM"));

    for (int i = 0; i < m_rows.size(); ++i) {
        const auto& r = m_rows[i];
        if (r.size() < 3) continue;
        int y = 2 + (i + 1) * m_rowH;
        // Alternating row tint for legibility.
        if (i % 2 == 1) {
            p.fillRect(0, y, w, m_rowH, QColor(255, 255, 255, 6));
        }
        // Name (elide right)
        QString name = fm.elidedText(r[0], Qt::ElideRight, nameW);
        p.setPen(Theme::TEXT);
        p.drawText(nameRect(y), Qt::AlignLeft | Qt::AlignVCenter, name);
        // CPU% (status-tinted)
        double cpu = r[1].toDouble();
        p.setPen(statusColor(cpu));
        p.drawText(cpuRect(y), Qt::AlignRight | Qt::AlignVCenter, QString::number(cpu, 'f', 1) + "%");
        // Mem
        p.setPen(Theme::DIM);
        p.drawText(memRect(y), Qt::AlignRight | Qt::AlignVCenter, r[2]);
    }
}

// ══════════════════════════════════════════════════════════════════════════
// PanopticonWindow
// ══════════════════════════════════════════════════════════════════════════

PanopticonWindow::PanopticonWindow(QWidget* parent) : QMainWindow(parent) {
    Panopticon::init();

    setWindowTitle("PANOPTICON // The Steward");
    // Default size fits the full grid (PROCESSOR/MEMORY row + GRAPHICS/
    // NETWORK row + full-width STORAGE VOLUMES row) without a scrollbar.
    // Width: sidebar 320 + 2 cards (~420 each) + gaps + margins.
    // Height: title bar + 2 card rows (~290 each) + disk row (~150) + gaps.
    applyWindowPreset(this, WindowPreset::Standard);
    armisticeFramelessSetup(this);
    setStatusBar(nullptr);
    setStyleSheet(QString(
        "QMainWindow { background-color: %1; }"
        "QScrollArea { border: none; background-color: transparent; }")
        .arg(Theme::BG_VOID.name()));

    buildUi();

    /* GPU telemetry owns one asynchronous QProcess. A watchdog kills a hung
       helper, misses back off but never become sticky, and the last good
       sample remains visible during a transient failure. */
    m_gpuProbe = new Panopticon::GpuProbeController(
        Panopticon::GpuProbeController::productionConfig(), this);
    connect(m_gpuProbe, &Panopticon::GpuProbeController::sampleReady,
            this, [this](const Panopticon::GpuSnapshot& gpu) {
        m_gpuHasSample = true;
        setGraphicsCardVisible(true);
        m_cardGpu->setToolTip(QString());
        m_lblGpuName->setText(gpu.name);
        m_lblGpuLoad->setText(QString::number(int(gpu.loadPct)) + "%");
        m_lblGpuLoad->setStyleSheet(tintStyle(statusColor(gpu.loadPct)));
        m_lblGpuMem->setText(QString("%1 MB / %2 MB")
                                 .arg(gpu.memUsedMB).arg(gpu.memTotalMB));
        const QColor tcol = (gpu.tempC < 75) ? Palette::VENENUM
                          : (gpu.tempC < 85) ? Palette::FORNAX
                                             : Palette::RUBEDO;
        m_lblGpuTemp->setText(QString::number(int(gpu.tempC)) + " \u00B0C");
        m_lblGpuTemp->setStyleSheet(tintStyle(tcol));
        m_barGpu->setValue(gpu.vramPct);
    });
    connect(m_gpuProbe, &Panopticon::GpuProbeController::probeUnavailable,
            this, [this](int misses, int retryMs) {
        if (m_gpuHasSample) {
            m_cardGpu->setToolTip(QString("GPU sample unavailable; retrying in %1 s")
                                      .arg(qMax(1, retryMs / 1000)));
            return;
        }
        m_lblGpuName->setText(QString("Unavailable -- retrying in %1 s")
                                  .arg(qMax(1, retryMs / 1000)));
        if (misses >= 3) setGraphicsCardVisible(false);
    });
    m_gpuProbe->start();

    m_toast   = new Toast(this);
    m_overlay = new KeybindingOverlay(this);
    m_overlay->setBindings(QList<KeybindingOverlay::Binding>{
        {"F / F11", "fullscreen"},
        {"X",       "terminate"},
        {"ESC ESC", "terminate"},
        {"?",       "keybindings"},
    });

    m_timer = new QTimer(this);
    connect(m_timer, &QTimer::timeout, this, &PanopticonWindow::tick);
    m_timer->start(1000);
    tick();    // seed

    // Restore any persisted window geometry (size, position, maximized state).
    ArmisticeGeometry::restore(this);
}

PanopticonWindow::~PanopticonWindow() = default;

// ── Chrome ──────────────────────────────────────────────────────────────
// Plain QMainWindow shell (matches Hermes). Title bar goes first with
// 1px side/bottom margins so the edge grips installed by armisticeFramelessSetup
// stay clickable. Then a horizontal body split: sidebar (fixed 300) + scrollable
// card grid.
void PanopticonWindow::buildUi() {
    auto* central = new QWidget(this);
    auto* root = new QVBoxLayout(central);
    root->setContentsMargins(1, 0, 1, 1);
    root->setSpacing(0);
    setCentralWidget(central);

    m_titleBar = new ArmisticeTitleBar(this, "PANOPTICON", "CUSTOS");
    root->addWidget(m_titleBar);
    connect(m_titleBar, &ArmisticeTitleBar::minimizeClicked, this, [this]() {
        ArmisticeAnim::minimize(this);
    });
    connect(m_titleBar, &ArmisticeTitleBar::maximizeClicked, this, [this]() {
        if (isMaximized()) ArmisticeAnim::unmaximize(this);
        else               ArmisticeAnim::maximize(this);
    });
    connect(m_titleBar, &ArmisticeTitleBar::closeClicked, this, [this]() {
        ArmisticeAnim::closeFade(this);   // fade-to-void, mirror of minimize
    });

    auto* body = new QWidget;
    root->addWidget(body, 1);

    auto* hbox = new QHBoxLayout(body);
    hbox->setContentsMargins(0, 0, 0, 0);
    hbox->setSpacing(0);

    // NB: ArmisticeSidebar already owns its layout -- ask it for the
    // contentLayout() accessor rather than attaching a new QVBoxLayout
    // (which would silently orphan every widget we tried to add).
    auto* sidebar = new ArmisticeSidebar("CUSTOS", 292);
    if (!prefersHighContrast()) {
        const QColor rail(0x07, 0x06, 0x0a);
        const QColor custos = identityColors("CUSTOS").first;
        sidebar->setStyleSheet(QStringLiteral(
            "ArmisticeSidebar { background: qradialgradient(cx:0.50, cy:0.08, radius:0.58,"
            " fx:0.50, fy:0.08, stop:0 %1, stop:0.40 %2, stop:0.85 %3, stop:1 %3);"
            " border:none; border-right:1px solid %4; }")
            .arg(blend(rail, custos, 0.14).name(), blend(rail, custos, 0.04).name(),
                 rail.name(), blend(rail, custos, 0.35).name()));
    }
    auto* sLay = sidebar->contentLayout();
    sLay->setContentsMargins(28, 28, 28, 24);
    sLay->setSpacing(12);
    hbox->addWidget(sidebar);
    buildSidebar(sLay);

    m_scroll = new QScrollArea;
    m_scroll->setWidgetResizable(true);
    // ARMISTICE-styled scrollbars (applied inline; mundaneCss() provides
    // the global default but the scroll area needs its own cascade when
    // the central widget overrides QWidget styling).
    m_scroll->setStyleSheet(
        "QScrollArea { border: none; background-color: transparent; }"
        + Armistice::scrollBarCss());
    hbox->addWidget(m_scroll, 1);

    auto* content = new QWidget;
    content->setStyleSheet("background: transparent;");
    m_scroll->setWidget(content);

    m_cardGrid = new QGridLayout(content);
    m_cardGrid->setContentsMargins(24, 24, 24, 24);
    m_cardGrid->setSpacing(18);
    m_cardGrid->setColumnStretch(0, 1);
    m_cardGrid->setColumnStretch(1, 1);
    buildCards(m_cardGrid);
}

// ── Sidebar: identity panel + host info + uptime + terminate ────────────
// Canonical ARMISTICE rhythm: 2 dividers (top with diamond node, bottom
// with sparkle node before the action button). Logical sections between
// them are separated by whitespace, not more divider lines -- we tried
// five and it read as beads-on-a-string. Matches Ananke's cadence.
void PanopticonWindow::buildSidebar(QLayout* parentLayout) {
    auto* lay = static_cast<QVBoxLayout*>(parentLayout);
    const auto colors = Armistice::identityColors("CUSTOS");

    /* Centered identity sigil -- hash-derived procedural glyph for CUSTOS */
    lay->addWidget(new Armistice::ArmisticeIdentityHeader("PANOPTICON", "CUSTOS"));

    auto* liveLayout = lay;
    auto* hostFacts = new ArmisticeDisclosure("HOST DETAILS", {}, colors.first);
    auto* hostBody = new QWidget;
    lay = new QVBoxLayout(hostBody);
    lay->setContentsMargins(0, 4, 0, 0);

    auto row = [&](const QString& title, const QString& val) {
        lay->addWidget(new ArmisticeSectionLabel(title));
        auto* v = new QLabel(val);
        v->setStyleSheet(QString(
            "color: %1; font-family: 'JetBrains Mono', monospace; font-size: 12px; "
            "border: none; background: transparent;").arg(Theme::TEXT.name()));
        v->setWordWrap(true);
        lay->addWidget(v);
    };

    // Static host facts -- three tight rows, grouped.
    const auto sys = Panopticon::readSystemInfo();
    row("HOST", sys.hostname);
    row("OS",   sys.os);
    row("ARCH", sys.arch);
    hostFacts->setBody(hostBody);
    liveLayout->addWidget(hostFacts);
    lay = liveLayout;

    lay->addSpacing(14);

    lay->addWidget(new ArmisticeSectionLabel("UPTIME"));
    m_lblUptime = new QLabel("--");
    m_lblUptime->setStyleSheet(tintStyle(colors.first, 14));
    lay->addWidget(m_lblUptime);

    lay->addSpacing(14);

    // CPU HISTORY -- rolling 60s line graph
    lay->addWidget(new ArmisticeSectionLabel("CPU HISTORY · 60 S"));
    m_cpuHistory = new HistorySparkline;
    lay->addWidget(m_cpuHistory);

    lay->addSpacing(14);

    // TOP PROCESSES -- live top-5 by CPU
    lay->addWidget(new ArmisticeSectionLabel("TOP PROCESSES"));
    m_procTable = new ProcessTable;
    lay->addWidget(m_procTable);

    // No bottom sparkle divider: the sidebar content (5-row process table
    // + CPU history sparkline + header + system facts) is tall enough that
    // on default window height addStretch() collapses to zero and the
    // divider's node rendered on top of the last process row. Let the
    // terminate button carry the visual weight at the bottom on its own.
    lay->addStretch();

    auto* btnQuit = new QPushButton("CLOSE MONITOR");
    btnQuit->setStyleSheet(ghostButtonCss(colors.first));
    btnQuit->setCursor(Qt::PointingHandCursor);
    connect(btnQuit, &QPushButton::clicked, this, &QMainWindow::close);
    lay->addWidget(btnQuit);
}

// ── Cards: CPU / RAM / GPU / NET / DISK ─────────────────────────────────
// Each card ends its content with addStretch() so any excess height
// forced by the grid (rows stretch to the tallest card) ends up at the
// bottom rather than distributed between rows. Without this the shorter
// cards (MEMORY, NETWORK) had visibly more line-height than their
// siblings (PROCESSOR, GRAPHICS), throwing off cross-card alignment.
void PanopticonWindow::buildCards(QGridLayout* grid) {
    // Preserve room for both columns when Windows reports long device names or I/O totals.
    auto wrapValue = [](QLabel* label) {
        label->setWordWrap(true);
        label->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    };

    // CPU
    m_cardCpu = new ArmisticeCard("PROCESSOR", 100);
    m_lblCpuName = m_cardCpu->addRow("MODEL",        "Loading...");
    wrapValue(m_lblCpuName);
    m_lblCpuLoad = m_cardCpu->addRow("GLOBAL LOAD",  "0%");
    m_lblCpuFreq = m_cardCpu->addRow("FREQUENCY",    "0 MHz");
    auto* coreLbl = new ArmisticeSectionLabel("CORE TOPOLOGY");
    coreLbl->setStyleSheet(coreLbl->styleSheet() + " margin-top: 15px;");
    m_cardCpu->contentLayout()->addWidget(coreLbl);
    m_coreViz = new CoreSparkline;
    m_cardCpu->contentLayout()->addWidget(m_coreViz);
    m_cardCpu->contentLayout()->addStretch();
    grid->addWidget(m_cardCpu, 0, 0);

    // RAM
    m_cardRam = new ArmisticeCard("MEMORY", 200);
    m_lblRamTot = m_cardRam->addRow("TOTAL CAPACITY", "0 GB");
    m_lblRamUsd = m_cardRam->addRow("ALLOCATED",      "0 GB");
    m_lblRamPct = m_cardRam->addRow("LOAD FACTOR",    "0%");
    {
        auto pair = m_cardRam->addProgressBar("PHYSICAL MEMORY UTILIZATION");
        m_barRam = pair.first;
    }
    m_cardRam->contentLayout()->addStretch();
    grid->addWidget(m_cardRam, 0, 1);

    // GPU (always build the card; hide if unavailable after first tick)
    m_cardGpu = new ArmisticeCard("GRAPHICS", 300);
    m_lblGpuName = m_cardGpu->addRow("MODEL",          "Detecting...");
    wrapValue(m_lblGpuName);
    m_lblGpuLoad = m_cardGpu->addRow("CORE LOAD",      "0%");
    m_lblGpuMem  = m_cardGpu->addRow("VRAM ALLOCATED", "0 MB");
    wrapValue(m_lblGpuMem);
    m_lblGpuTemp = m_cardGpu->addRow("THERMALS",       "0 \u00B0C");
    {
        auto pair = m_cardGpu->addProgressBar("VRAM UTILIZATION");
        m_barGpu = pair.first;
    }
    m_cardGpu->contentLayout()->addStretch();
    grid->addWidget(m_cardGpu, 1, 0);

    // NET
    m_cardNet = new ArmisticeCard("NETWORK", 400);
    m_lblNetUp   = m_cardNet->addRow("UPLINK",   "0 B/s");
    m_lblNetDown = m_cardNet->addRow("DOWNLINK", "0 B/s");
    m_lblNetTot = m_cardNet->addRow("LIFETIME I/O", "0 GB");
    wrapValue(m_lblNetTot);
    auto* netContent = m_cardNet->contentLayout();
    m_netMetrics = new QBoxLayout(QBoxLayout::TopToBottom);
    m_netMetrics->setSpacing(netContent->spacing());
    for (auto* value : {m_lblNetUp, m_lblNetDown, m_lblNetTot}) {
        auto* row = value->parentWidget();
        netContent->removeWidget(row);
        m_netMetrics->addWidget(row);
    }
    m_netSeparator = new QFrame;
    m_netSeparator->setFixedHeight(1);
    m_netSeparator->setStyleSheet("background-color: rgba(255,255,255,0.05); border: none; margin: 15px 0;");
    m_netMetrics->insertWidget(2, m_netSeparator);
    netContent->addLayout(m_netMetrics);
    netContent->addStretch();
    grid->addWidget(m_cardNet, 1, 1);

    // DISK (full-width row)
    m_cardDisk = new ArmisticeCard("STORAGE VOLUMES", 500);
    const auto disks = Panopticon::readDisks();
    for (const auto& v : disks) addStorageVolume(v.device);
    grid->addWidget(m_cardDisk, 2, 0, 1, 2);
}

void PanopticonWindow::setGraphicsCardVisible(bool visible) {
    if (m_cardGpu->isHidden() == !visible) return;

    m_cardGpu->setVisible(visible);
    m_cardGrid->removeWidget(m_cardNet);
    m_netMetrics->setDirection(visible ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
    m_netMetrics->setSpacing(visible ? m_cardNet->contentLayout()->spacing() : 18);
    m_netSeparator->setVisible(visible);
    for (auto* value : {m_lblNetUp, m_lblNetDown, m_lblNetTot}) {
        auto* row = value->parentWidget();
        auto* metric = static_cast<QBoxLayout*>(row->layout());
        metric->setDirection(visible ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
        metric->setSpacing(visible ? -1 : 4);
        value->setAlignment(Qt::AlignVCenter | (visible ? Qt::AlignRight : Qt::AlignLeft));
        m_netMetrics->setStretchFactor(row, visible ? 0 : (value == m_lblNetTot ? 2 : 1));
    }
    // Compact rows keep their natural height; spare height belongs below Storage.
    m_cardGrid->setRowStretch(3, visible ? 0 : 1);
    if (visible) {
        m_cardGrid->addWidget(m_cardNet, 1, 1);
    } else {
        m_cardGrid->addWidget(m_cardNet, 1, 0, 1, 2);
    }
}

void PanopticonWindow::addStorageVolume(const QString& device) {
    auto* row = new QWidget;
    row->setStyleSheet("background: transparent; border: none;");
    auto* lay = new QHBoxLayout(row);
    lay->setContentsMargins(0, 0, 0, 0);

    auto* lblDev = new QLabel("VOLUME " + device);
    lblDev->setStyleSheet(QString(
        "color: %1; font-family: 'Inter', sans-serif; font-size: 11px; "
        "font-weight: bold; letter-spacing: 1px;").arg(Theme::TEXT.name()));
    auto* lblStat = new QLabel("--");
    lblStat->setStyleSheet(QString(
        "color: %1; font-family: 'JetBrains Mono', monospace; font-size: 11px;")
        .arg(Theme::DIM.name()));
    lblStat->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    lay->addWidget(lblDev);
    lay->addWidget(lblStat);

    m_cardDisk->contentLayout()->addWidget(row);
    auto* bar = new ArmisticeValueBar;
    m_cardDisk->contentLayout()->addWidget(bar);
    m_cardDisk->contentLayout()->addSpacing(10);

    m_diskRows.insert(device, { bar, lblStat });
}

// ── 1Hz tick ────────────────────────────────────────────────────────────
void PanopticonWindow::tick() {
    using namespace Panopticon;

    // Uptime
    const auto sys = readSystemInfo();
    qint64 up = sys.uptimeSec;
    const qint64 d = up / 86400; up %= 86400;
    const qint64 h = up / 3600;  up %= 3600;
    const qint64 m = up / 60;
    if (m_lblUptime) m_lblUptime->setText(QString("%1d %2h %3m").arg(d).arg(h).arg(m));

    // CPU
    const auto cpu = readCpu();
    if (!cpu.name.isEmpty() && m_lblCpuName)
        m_lblCpuName->setText(cpu.name);
    m_lblCpuLoad->setText(QString::number(int(cpu.totalPct)) + "%");
    m_lblCpuLoad->setStyleSheet(tintStyle(statusColor(cpu.totalPct)));
    if (cpu.freqMHz > 0)
        m_lblCpuFreq->setText(QString::number(int(cpu.freqMHz)) + " MHz");
    m_coreViz->setPercents(cpu.perCorePct);
    if (m_cpuHistory) m_cpuHistory->push(cpu.totalPct);

    // RAM
    const auto mem = readMem();
    m_lblRamTot->setText(bytesToHuman(double(mem.total)));
    m_lblRamUsd->setText(bytesToHuman(double(mem.used)));
    m_lblRamPct->setText(QString::number(int(mem.pct)) + "%");
    m_lblRamPct->setStyleSheet(tintStyle(statusColor(mem.pct)));
    m_barRam->setValue(mem.pct);

    // NET
    const auto net = readNet();
    m_lblNetUp  ->setText(bytesToHuman(net.upBps)   + "/s");
    m_lblNetDown->setText(bytesToHuman(net.downBps) + "/s");
    const QString sent = bytesToHuman(double(net.bytesSent)).replace(u' ', QChar::Nbsp);
    const QString received = bytesToHuman(double(net.bytesRecv)).replace(u' ', QChar::Nbsp);
    m_lblNetTot->setText(QStringLiteral("TX:\u00A0%1    RX:\u00A0%2").arg(sent, received));

    // Disks
    const auto disks = readDisks();
    for (const auto& v : disks) {
        auto it = m_diskRows.find(v.device);
        if (it == m_diskRows.end()) continue;
        it->bar->setValue(v.pct);
        it->lbl->setText(QString("%1 FREE / %2")
            .arg(bytesToHuman(double(v.free)))
            .arg(bytesToHuman(double(v.total))));
    }

    // Top processes (CPU%-sorted)
    if (m_procTable) {
        const auto procs = readTopProcesses(5);
        QList<QStringList> rows;
        for (const auto& pr : procs) {
            rows.append({
                pr.name,
                QString::number(pr.cpuPct, 'f', 1),
                bytesToHuman(double(pr.memBytes))
            });
        }
        m_procTable->setRows(rows);
    }
}

// ── Input ───────────────────────────────────────────────────────────────
void PanopticonWindow::keyPressEvent(QKeyEvent* event) {
    if (handleStandardKeys(this, event, m_overlay, &m_escCount, &m_lastEscTime))
        return;
    QMainWindow::keyPressEvent(event);
}

void PanopticonWindow::closeEvent(QCloseEvent* event) {
    if (m_timer) m_timer->stop();
    QMainWindow::closeEvent(event);
}
