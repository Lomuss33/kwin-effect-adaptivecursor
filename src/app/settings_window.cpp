/*
    SPDX-FileCopyrightText: 2026 Lovro Music
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "settings_window.h"

#include "adaptivecursor_preview.h"
#include "adaptivecursorconfig.h"
#include "profile_card.h"
#include "telemetry_widgets.h"
#include "user_profiles.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QApplication>
#include <QButtonGroup>
#include <QClipboard>
#include <QCloseEvent>
#include <QComboBox>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QFontDatabase>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QInputDialog>
#include <QKeySequence>
#include <QLabel>
#include <QLayout>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QResizeEvent>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSlider>
#include <QSplitter>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStyle>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <cmath>

namespace AdaptiveCursorApp
{

namespace
{

// Visual system: flat panels with sharp 90° corners. Containers, strips, and
// controls run edge-to-edge inside each column; only text keeps a small
// reading inset so it never touches the window or splitter edge.
constexpr int TextInset = 8;
constexpr int BandHeight = 34; // Stage header band and tab bar share one baseline.
constexpr int SectionBarHeight = 30;
constexpr int StageMinWidth = 320;
constexpr int PanelMinWidth = 360;
constexpr int StackBodyBelowWidth = 720;

// Single-line label that elides instead of forcing its parent wider.
class ElidedLabel final : public QLabel
{
public:
    explicit ElidedLabel(Qt::TextElideMode mode, QWidget *parent = nullptr)
        : QLabel(parent)
        , m_mode(mode)
    {
        setTextFormat(Qt::PlainText);
        setWordWrap(false);
        setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    }

    [[nodiscard]] QSize minimumSizeHint() const override
    {
        const QMargins m = contentsMargins();
        return QSize(m.left() + m.right() + fontMetrics().horizontalAdvance(QStringLiteral("M…")),
                     QLabel::minimumSizeHint().height());
    }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        QFrame::paintEvent(event);
        QPainter painter(this);
        const QRect area = contentsRect();
        painter.setFont(font());
        painter.setPen(palette().color(isEnabled() ? QPalette::Active : QPalette::Disabled, foregroundRole()));
        painter.drawText(area,
                         alignment().toInt() | Qt::TextSingleLine,
                         fontMetrics().elidedText(text(), m_mode, area.width()));
    }

private:
    Qt::TextElideMode m_mode;
};

QColor blendColors(const QColor &from, const QColor &to, qreal amount)
{
    const qreal t = std::clamp(amount, 0.0, 1.0);
    return QColor::fromRgbF(float(from.redF() * (1.0 - t) + to.redF() * t),
                            float(from.greenF() * (1.0 - t) + to.greenF() * t),
                            float(from.blueF() * (1.0 - t) + to.blueF() * t));
}

double relativeLuminance(const QColor &color)
{
    const auto channel = [](float c) {
        return c <= 0.03928f ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * channel(color.redF()) + 0.7152 * channel(color.greenF()) + 0.0722 * channel(color.blueF());
}

double contrastRatio(const QColor &a, const QColor &b)
{
    const double la = relativeLuminance(a);
    const double lb = relativeLuminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

// Pulls `fg` toward `towards` until it reaches WCAG AA contrast on `bg`, so
// accent-tinted text stays readable under any system palette.
QColor readableOn(QColor fg, const QColor &bg, const QColor &towards)
{
    for (int i = 0; i < 12 && contrastRatio(fg, bg) < 4.5; ++i) {
        fg = blendColors(fg, towards, 0.2);
    }
    return fg;
}

QFrame *makeCardFrame(const QString &objectName, QWidget *parent = nullptr)
{
    auto *card = new QFrame(parent);
    card->setObjectName(objectName);
    card->setProperty("studioCard", true);
    card->setFrameShape(QFrame::NoFrame);
    return card;
}

// Joined group: the frame paints the separator colour and its layout uses 1 px
// spacing, so adjacent children share a single crisp hairline in any
// arrangement (row, column, or grid) without per-item border bookkeeping.
QFrame *makeJoinedGroup(const QString &objectName, QWidget *parent)
{
    auto *group = new QFrame(parent);
    group->setObjectName(objectName);
    group->setProperty("joinedGroup", true);
    group->setFrameShape(QFrame::NoFrame);
    return group;
}

QGridLayout *makeJoinedGrid(QFrame *group, bool bleed)
{
    auto *grid = new QGridLayout(group);
    grid->setSpacing(1);
    // Full-bleed groups only draw top/bottom hairlines; inset groups are boxed.
    grid->setContentsMargins(bleed ? 0 : 1, 1, bleed ? 0 : 1, 1);
    return grid;
}

void markJoined(QWidget *widget)
{
    widget->setProperty("joinedItem", true);
    widget->setSizePolicy(QSizePolicy::Expanding, widget->sizePolicy().verticalPolicy());
}

// Places items row-major into `columns` equal columns. Returns true when the
// arrangement actually changed so callers can relayout only when needed.
bool reflowGrid(QGridLayout *grid, const QVector<QWidget *> &items, int columns)
{
    if (!grid) {
        return false;
    }
    columns = std::clamp(columns, 1, std::max(1, int(items.size())));
    QWidget *host = grid->parentWidget();
    if (host && host->property("reflowColumns").toInt() == columns) {
        return false;
    }
    while (QLayoutItem *item = grid->takeAt(0)) {
        delete item;
    }
    for (int c = 0; c < grid->columnCount(); ++c) {
        grid->setColumnStretch(c, 0);
    }
    for (int i = 0; i < items.size(); ++i) {
        grid->addWidget(items[i], i / columns, i % columns);
    }
    for (int c = 0; c < columns; ++c) {
        grid->setColumnStretch(c, 1);
    }
    if (host) {
        host->setProperty("reflowColumns", columns);
    }
    grid->invalidate();
    return true;
}

QLabel *makeSectionHeading(const QString &text, QWidget *parent = nullptr)
{
    auto *label = new ElidedLabel(Qt::ElideRight, parent);
    label->setText(text);
    label->setToolTip(text);
    label->setProperty("sectionHeading", true);
    QFont f = label->font();
    f.setBold(true);
    label->setFont(f);
    return label;
}

QLabel *makeMutedHint(const QString &text, QWidget *parent = nullptr)
{
    auto *label = new QLabel(text, parent);
    label->setWordWrap(true);
    label->setProperty("mutedText", true);
    QFont f = label->font();
    f.setPointSizeF(std::max(8.0, f.pointSizeF() - 0.8));
    label->setFont(f);
    return label;
}

// Wrapped helper text inside a full-bleed section body.
QLabel *makeBodyHint(const QString &text, QWidget *parent)
{
    auto *label = makeMutedHint(text, parent);
    label->setContentsMargins(TextInset, 0, TextInset, 0);
    label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    return label;
}

QLabel *makeFormLabel(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setContentsMargins(TextInset, 0, 4, 0);
    return label;
}

QFormLayout *makeFlushForm(const QString &objectName = QString())
{
    auto *form = new QFormLayout();
    if (!objectName.isEmpty()) {
        form->setObjectName(objectName);
    }
    form->setContentsMargins(0, 0, 0, 0);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    form->setFormAlignment(Qt::AlignLeft | Qt::AlignTop);
    form->setHorizontalSpacing(8);
    form->setVerticalSpacing(5);
    return form;
}

struct Section {
    QFrame *card = nullptr;
    QFrame *bar = nullptr;
    QHBoxLayout *barLayout = nullptr;
    QVBoxLayout *body = nullptr;
};

// Section = full-width header bar (title, optional meta / tiles) + flush body.
Section makeSection(const QString &objectName, const QString &title, QWidget *parent, bool first)
{
    Section s;
    s.card = makeCardFrame(objectName, parent);
    auto *cardLayout = new QVBoxLayout(s.card);
    cardLayout->setContentsMargins(0, 0, 0, 0);
    cardLayout->setSpacing(0);

    s.bar = new QFrame(s.card);
    s.bar->setObjectName(objectName + QStringLiteral("Bar"));
    s.bar->setProperty("sectionBar", true);
    s.bar->setProperty("firstSection", first);
    s.bar->setFrameShape(QFrame::NoFrame);
    s.bar->setFixedHeight(SectionBarHeight);
    s.barLayout = new QHBoxLayout(s.bar);
    s.barLayout->setContentsMargins(TextInset, 0, 0, 0);
    s.barLayout->setSpacing(8);
    s.barLayout->addWidget(makeSectionHeading(title, s.bar));
    cardLayout->addWidget(s.bar);

    s.body = new QVBoxLayout();
    s.body->setContentsMargins(0, 6, 0, 8);
    s.body->setSpacing(6);
    cardLayout->addLayout(s.body, 1);
    return s;
}

QLabel *addSectionMeta(Section &section, const QString &objectName = QString())
{
    auto *meta = new ElidedLabel(Qt::ElideRight, section.bar);
    if (!objectName.isEmpty()) {
        meta->setObjectName(objectName);
    }
    meta->setProperty("cardMetaPill", true);
    meta->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    meta->setContentsMargins(0, 0, TextInset, 0);
    section.barLayout->addWidget(meta, 1);
    return meta;
}

// Full-height tiles flush to the right edge of a bar, separated by hairlines.
QFrame *addBarTiles(QHBoxLayout *barLayout, QWidget *bar, const QString &objectName,
                    const QVector<QPushButton *> &tiles, const char *tileKind)
{
    auto *group = makeJoinedGroup(objectName, bar);
    auto *row = new QHBoxLayout(group);
    row->setContentsMargins(1, 0, 0, 0);
    row->setSpacing(1);
    for (QPushButton *tile : tiles) {
        tile->setParent(group);
        tile->setProperty("tile", QString::fromLatin1(tileKind));
        tile->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
        tile->setCursor(Qt::PointingHandCursor);
        row->addWidget(tile);
    }
    group->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Expanding);
    barLayout->addWidget(group);
    return group;
}

QPalette makeStudioDarkPalette()
{
    QPalette pal;
    pal.setColor(QPalette::Window, QColor("#13171e"));
    pal.setColor(QPalette::WindowText, QColor("#e5ecf4"));
    pal.setColor(QPalette::Base, QColor("#0d1117"));
    pal.setColor(QPalette::AlternateBase, QColor("#181e27"));
    pal.setColor(QPalette::ToolTipBase, QColor("#1e2530"));
    pal.setColor(QPalette::ToolTipText, QColor("#e5ecf4"));
    pal.setColor(QPalette::Text, QColor("#e5ecf4"));
    pal.setColor(QPalette::Button, QColor("#1e2530"));
    pal.setColor(QPalette::ButtonText, QColor("#e5ecf4"));
    pal.setColor(QPalette::BrightText, Qt::white);
    pal.setColor(QPalette::Link, QColor("#7aa2f7"));
    pal.setColor(QPalette::Highlight, QColor("#2f6fed"));
    pal.setColor(QPalette::HighlightedText, QColor("#ffffff"));
    pal.setColor(QPalette::Mid, QColor("#273140"));
    pal.setColor(QPalette::Dark, QColor("#0a0d12"));
    pal.setColor(QPalette::Light, QColor("#334155"));
    return pal;
}

QPalette makeDaylightPalette()
{
    QPalette pal;
    pal.setColor(QPalette::Window, QColor("#f5f7fa"));
    pal.setColor(QPalette::WindowText, QColor("#141920"));
    pal.setColor(QPalette::Base, QColor("#ffffff"));
    pal.setColor(QPalette::AlternateBase, QColor("#edf1f6"));
    pal.setColor(QPalette::ToolTipBase, QColor("#ffffff"));
    pal.setColor(QPalette::ToolTipText, QColor("#141920"));
    pal.setColor(QPalette::Text, QColor("#141920"));
    pal.setColor(QPalette::Button, QColor("#e7ecf2"));
    pal.setColor(QPalette::ButtonText, QColor("#141920"));
    pal.setColor(QPalette::BrightText, Qt::black);
    pal.setColor(QPalette::Link, QColor("#2563eb"));
    pal.setColor(QPalette::Highlight, QColor("#2563eb"));
    pal.setColor(QPalette::HighlightedText, Qt::white);
    pal.setColor(QPalette::Mid, QColor("#d2dae4"));
    pal.setColor(QPalette::Dark, QColor("#94a3b8"));
    pal.setColor(QPalette::Light, QColor("#ffffff"));
    return pal;
}

CursorSettingsState readConfigState()
{
    auto *cfg = KWin::AdaptiveCursorConfig::self();
    if (const auto shared = cfg->sharedConfig()) {
        shared->reparseConfiguration();
    }
    cfg->read();
    CursorSettingsState state;
    state.preset = int(cfg->preset());
    state.geometryMode = int(cfg->geometryMode());
    state.renderMode = int(cfg->renderMode());
    state.outlineStyle = int(cfg->outlineStyle());
    state.outlineWidth = cfg->outlineWidth();
    state.decisionGranularity = int(cfg->decisionGranularity());
    state.minimumContrast = cfg->minimumContrast();
    state.transitionSoftness = cfg->transitionSoftness();
    state.inversionStrength = cfg->inversionStrength();
    state.adaptiveThreshold = cfg->adaptiveThreshold();
    state.adaptiveSoftness = cfg->adaptiveSoftness();
    state.regionalRadius = cfg->regionalRadius();
    state.decisionHysteresis = cfg->decisionHysteresis();
    state.automaticComplexityThreshold = cfg->automaticComplexityThreshold();
    return state;
}

void writeConfigState(const CursorSettingsState &state)
{
    auto *cfg = KWin::AdaptiveCursorConfig::self();
    if (const auto shared = cfg->sharedConfig()) {
        shared->reparseConfiguration();
    }
    cfg->read();
    cfg->setPreset(static_cast<uint>(std::max(0, state.preset)));
    cfg->setGeometryMode(static_cast<uint>(std::max(0, state.geometryMode)));
    cfg->setRenderMode(static_cast<uint>(std::max(0, state.renderMode)));
    cfg->setOutlineStyle(static_cast<uint>(std::max(0, state.outlineStyle)));
    cfg->setOutlineWidth(state.outlineWidth);
    cfg->setDecisionGranularity(static_cast<uint>(std::max(0, state.decisionGranularity)));
    cfg->setMinimumContrast(state.minimumContrast);
    cfg->setTransitionSoftness(state.transitionSoftness);
    cfg->setInversionStrength(state.inversionStrength);
    cfg->setAdaptiveThreshold(state.adaptiveThreshold);
    cfg->setAdaptiveSoftness(state.adaptiveSoftness);
    cfg->setRegionalRadius(state.regionalRadius);
    cfg->setDecisionHysteresis(state.decisionHysteresis);
    cfg->setAutomaticComplexityThreshold(state.automaticComplexityThreshold);
    cfg->save();
}

QByteArray readFileBytes(const QString &path)
{
    if (path.isEmpty()) {
        return {};
    }
    const QFileInfo info(path);
    if (!info.exists() || !info.isFile()) {
        return {};
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    constexpr qint64 MaxWatchedConfigBytes = 2 * 1024 * 1024;
    return file.read(MaxWatchedConfigBytes);
}

int showPlainMessageBox(QWidget *parent,
                        QMessageBox::Icon icon,
                        const QString &title,
                        const QString &text,
                        QMessageBox::StandardButtons buttons = QMessageBox::Ok,
                        QMessageBox::StandardButton defaultButton = QMessageBox::NoButton)
{
    QMessageBox box(icon, title, text, buttons, parent);
    box.setTextFormat(Qt::PlainText);
    if (defaultButton != QMessageBox::NoButton) {
        box.setDefaultButton(defaultButton);
    }
    return box.exec();
}

} // namespace

SettingsWindow::SettingsWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_systemPalette(qApp ? qApp->palette() : palette())
{
    KWin::AdaptiveCursorConfig::instance(KSharedConfig::openConfig(QStringLiteral("kwinrc")));

    setWindowTitle(i18n("Adaptive Cursor"));
    const QIcon icon(QStringLiteral(":/adaptivecursor/adaptive-cursor-logo.svg"));
    if (!icon.isNull()) {
        setWindowIcon(icon);
    }
    setMinimumSize(360, 480);

    m_liveApplyTimer = new QTimer(this);
    m_liveApplyTimer->setSingleShot(true);
    m_liveApplyTimer->setInterval(120);
    connect(m_liveApplyTimer, &QTimer::timeout, this, [this]() {
        saveAndApply();
    });

    buildUi();
    setupShortcuts();

    {
        auto appCfg = KSharedConfig::openConfig(QStringLiteral("adaptivecursorrc"));
        appCfg->reparseConfiguration();
        const KConfigGroup winGroup(appCfg, QStringLiteral("Window"));
        const int savedTheme = std::clamp(winGroup.readEntry("ThemeMode", int(SystemTheme)), 0, 2);
        if (savedTheme != int(SystemTheme)) {
            setThemeMode(ThemeMode(savedTheme));
        } else {
            applyPaletteStyling();
        }
    }

    loadFromDisk();
    setupConfigWatcher();
    refreshCompositorStatus();
    applyInitialWindowSize();
}

SettingsWindow::~SettingsWindow() = default;

SettingsWindow::ThemeMode SettingsWindow::themeMode() const
{
    return m_themeMode;
}

void SettingsWindow::setThemeMode(ThemeMode mode)
{
    m_themeMode = mode;
    {
        auto appCfg = KSharedConfig::openConfig(QStringLiteral("adaptivecursorrc"));
        appCfg->reparseConfiguration();
        KConfigGroup winGroup(appCfg, QStringLiteral("Window"));
        winGroup.writeEntry("ThemeMode", int(mode));
        appCfg->sync();
    }
    QPalette targetPal = m_systemPalette;
    switch (mode) {
    case StudioDarkTheme:
        targetPal = makeStudioDarkPalette();
        m_themeModeButton->setText(i18n("Theme: Studio"));
        break;
    case DaylightTheme:
        targetPal = makeDaylightPalette();
        m_themeModeButton->setText(i18n("Theme: Light"));
        break;
    case SystemTheme:
    default:
        targetPal = m_systemPalette;
        m_themeModeButton->setText(i18n("Theme: Auto"));
        break;
    }
    // Drop the style sheet first so Qt restores any rule-derived palettes, then
    // theme through the application palette only. Explicit per-widget palettes
    // are cleared: under a style sheet they get saved/restored by Qt's
    // style-sheet engine and can resurrect the previous theme.
    setStyleSheet(QString());
    if (qApp) {
        qApp->setPalette(targetPal);
    }
    const auto allChildren = findChildren<QWidget *>();
    if (testAttribute(Qt::WA_SetPalette)) {
        setPalette(QPalette());
    }
    for (QWidget *w : allChildren) {
        if (w->testAttribute(Qt::WA_SetPalette)) {
            w->setPalette(QPalette());
        }
    }
    if (!qApp) {
        setPalette(targetPal);
    }
    applyPaletteStyling();
    m_preview->update();
    m_pixelLoupe->update();
    m_contrastScope->update();
    update();
}

CursorSettingsState SettingsWindow::currentState() const
{
    return m_state;
}

bool SettingsWindow::isLiveApplyEnabled() const
{
    return m_liveApply;
}

bool SettingsWindow::hasUnsavedChanges() const
{
    return !m_state.equals(m_savedState);
}

void SettingsWindow::closeEvent(QCloseEvent *event)
{
    if (m_liveApply && m_liveApplyTimer->isActive()) {
        m_liveApplyTimer->stop();
        saveAndApply();
    }
    QMainWindow::closeEvent(event);
}

bool SettingsWindow::eventFilter(QObject *watched, QEvent *event)
{
    if ((watched == m_stageColumn
         || watched == m_controlsColumn
         || (m_presetsScroll && watched == m_presetsScroll->viewport())
         || (m_tuningScroll && watched == m_tuningScroll->viewport())
         || (m_systemScroll && watched == m_systemScroll->viewport()))
        && event
        && event->type() == QEvent::Resize) {
        updateResponsiveLayout();
    }
    return QMainWindow::eventFilter(watched, event);
}

void SettingsWindow::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
    updateResponsiveLayout();
}

void SettingsWindow::buildUi()
{
    m_adaptiveForms.clear();
    m_formsInitialized = false;

    auto *central = new QWidget(this);
    central->setObjectName(QStringLiteral("studioCentral"));
    auto *rootLayout = new QVBoxLayout(central);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    m_headerBar = buildHeaderBar();
    rootLayout->addWidget(m_headerBar);

    m_bodySplitter = new QSplitter(Qt::Horizontal, central);
    m_bodySplitter->setObjectName(QStringLiteral("studioBodySplitter"));
    m_bodySplitter->setChildrenCollapsible(false);
    m_bodySplitter->setOpaqueResize(true);
    m_bodySplitter->setHandleWidth(3);

    m_stageColumn = buildPreviewStageColumn();
    m_controlsColumn = buildControlsColumn();
    m_stageColumn->installEventFilter(this);
    m_controlsColumn->installEventFilter(this);
    for (QScrollArea *scroll : {m_presetsScroll, m_tuningScroll, m_systemScroll}) {
        if (scroll && scroll->viewport()) {
            scroll->viewport()->installEventFilter(this);
        }
    }
    m_bodySplitter->addWidget(m_stageColumn);
    m_bodySplitter->addWidget(m_controlsColumn);
    m_bodySplitter->setStretchFactor(0, 1);
    m_bodySplitter->setStretchFactor(1, 1);
    connect(m_bodySplitter, &QSplitter::splitterMoved, this, [this](int, int) {
        updateResponsiveLayout();
    });

    rootLayout->addWidget(m_bodySplitter, 1);
    setCentralWidget(central);
    setBodyStacked(false);

    for (QFormLayout *form : std::as_const(m_adaptiveForms)) {
        for (int row = 0; row < form->rowCount(); ++row) {
            if (QLayoutItem *item = form->itemAt(row, QFormLayout::LabelRole); item && item->widget()) {
                item->widget()->setProperty("adaptiveFormLabel", true);
            }
        }
    }
}

void SettingsWindow::harmonizeFieldMetrics()
{
    // One value-column width for every spin box and one label column for every
    // adaptive form, so slider tracks and values line up across all sections.
    const auto spins = findChildren<QDoubleSpinBox *>();
    int spinW = 92;
    for (QDoubleSpinBox *spin : spins) {
        spin->setMinimumWidth(0);
        spin->setMaximumWidth(QWIDGETSIZE_MAX);
        spinW = std::max(spinW, spin->sizeHint().width());
    }
    for (QDoubleSpinBox *spin : spins) {
        spin->setFixedWidth(spinW);
    }

    const auto labels = findChildren<QLabel *>();
    int labelW = 0;
    for (QLabel *label : labels) {
        if (label->property("adaptiveFormLabel").toBool()) {
            label->setMinimumWidth(0);
            labelW = std::max(labelW, label->sizeHint().width());
        }
    }
    for (QLabel *label : labels) {
        if (label->property("adaptiveFormLabel").toBool()) {
            label->setMinimumWidth(labelW);
        }
    }
}

void SettingsWindow::applyInitialWindowSize()
{
    // Qt's offscreen QPA provides a synthetic virtual screen (800x800 in Qt 6);
    // skip clamping there so headless tests and renders use the real desktop default.
    const QScreen *screen = QGuiApplication::primaryScreen();
    const QRect screenAvail = screen ? screen->availableGeometry() : QRect();
    const bool useScreenBounds = screenAvail.isValid()
        && QGuiApplication::platformName() != QLatin1String("offscreen")
        && screenAvail.width() >= minimumWidth()
        && screenAvail.height() >= minimumHeight();

    int targetW = 1100;
    if (useScreenBounds) {
        if (screenAvail.width() >= 1800) {
            targetW = std::clamp(int(screenAvail.width() * 0.62), 1100, 1280);
        } else {
            targetW = std::clamp(int(screenAvail.width() * 0.92), minimumWidth(), 1100);
        }
    }

    // Fonts and metrics from the style sheet only settle once widgets are
    // polished; measuring before that under-sizes the pages.
    ensurePolished();

    // Arrange every responsive element for the target width before measuring.
    resize(targetW, std::max(height(), 600));
    if (QWidget *central = centralWidget(); central && central->layout()) {
        central->layout()->activate();
    }
    m_bodyInitialized = false;
    updateResponsiveLayout();

    const int handle = m_bodySplitter ? m_bodySplitter->handleWidth() : 3;
    const int panelW = m_bodyStacked ? targetW : std::max(PanelMinWidth, (targetW - handle) / 2);
    // Measure at the scrollbar-reduced width: wrapped text only grows when
    // narrower, so a page that fits there never triggers its own scrollbar.
    const int scrollbarW = m_presetsScroll ? m_presetsScroll->verticalScrollBar()->sizeHint().width() : 8;
    const int measureW = std::max(1, panelW - scrollbarW);

    int maxPageH = 0;
    for (QScrollArea *scroll : {m_presetsScroll, m_tuningScroll, m_systemScroll}) {
        if (!scroll || !scroll->widget()) {
            continue;
        }
        QWidget *page = scroll->widget();
        const auto childLayouts = page->findChildren<QLayout *>();
        for (QLayout *l : childLayouts) {
            l->invalidate();
        }
        if (page->layout()) {
            page->layout()->invalidate();
            page->layout()->activate();
        }
        const int sh = page->sizeHint().height();
        const int msh = page->minimumSizeHint().height();
        const int hfw = page->hasHeightForWidth() ? page->heightForWidth(measureW) : 0;
        maxPageH = std::max({maxPageH, sh, msh, hfw});
    }

    const int headerH = m_headerBar ? m_headerBar->sizeHint().height() : 46;
    // Allow one additional control row when style-dependent minimum widths
    // force a grid to wrap after the scroll area receives its final geometry.
    const int chromeH = headerH + BandHeight + 46;
    int targetH = std::max(580, chromeH + maxPageH);
    if (m_bodyStacked) {
        // The stage sits above the panel instead of beside it.
        targetH += 320;
    }

    if (useScreenBounds) {
        targetH = std::clamp(targetH, minimumHeight(),
                             std::max(minimumHeight(), int(screenAvail.height() * 0.94)));
    }
    resize(targetW, targetH);
    m_bodyInitialized = false;
    updateResponsiveLayout();
}

void SettingsWindow::setBodyStacked(bool stacked)
{
    if (!m_bodySplitter || !m_stageColumn || !m_controlsColumn) {
        return;
    }
    const bool changed = !m_bodyInitialized || m_bodyStacked != stacked;
    if (!changed) {
        return;
    }
    m_bodyInitialized = true;
    m_bodyStacked = stacked;

    m_bodySplitter->setOrientation(stacked ? Qt::Vertical : Qt::Horizontal);
    if (stacked) {
        // Stage on top, controls below; both span the full window width.
        m_stageColumn->setMinimumSize(0, 200);
        m_controlsColumn->setMinimumSize(0, 180);
        if (m_preview) {
            m_preview->setMinimumHeight(140);
        }
    } else {
        m_stageColumn->setMinimumSize(StageMinWidth, 0);
        m_controlsColumn->setMinimumSize(PanelMinWidth, 0);
        if (m_preview) {
            m_preview->setMinimumHeight(200);
        }
    }

    const int handle = m_bodySplitter->handleWidth();
    if (stacked) {
        const int headerH = m_headerBar ? m_headerBar->sizeHint().height() : 46;
        const int bodyH = std::max(380, height() - headerH);
        const int stageH = std::clamp(int(bodyH * 0.46), 200, std::max(200, bodyH - 180 - handle));
        m_bodySplitter->setSizes({stageH, std::max(180, bodyH - stageH - handle)});
    } else {
        const int half = std::max(StageMinWidth, (width() - handle) / 2);
        m_bodySplitter->setSizes({half, std::max(PanelMinWidth, width() - handle - half)});
    }
}

void SettingsWindow::updateFormWrapping(bool stacked)
{
    if (m_formsInitialized && m_formsStacked == stacked) {
        return;
    }
    for (QFormLayout *form : std::as_const(m_adaptiveForms)) {
        if (!form) {
            continue;
        }
        form->setRowWrapPolicy(stacked ? QFormLayout::WrapAllRows : QFormLayout::DontWrapRows);
        form->setVerticalSpacing(stacked ? 3 : 5);
        form->invalidate();
    }
    // Stacked rows span the whole column: slider tracks and field hints pick up
    // the text inset so they never touch the window edge; segmented strips,
    // combos, and spin boxes stay flush.
    const auto insetWidgets = findChildren<QWidget *>();
    for (QWidget *w : insetWidgets) {
        const QString inset = w->property("insetWhenStacked").toString();
        if (inset == QLatin1String("row")) {
            w->setContentsMargins(stacked ? TextInset : 0, 0, 0, 0);
        } else if (inset == QLatin1String("text")) {
            w->setContentsMargins(stacked ? TextInset : 1, 0, TextInset, 0);
        }
    }
    m_formsInitialized = true;
    m_formsStacked = stacked;
}

void SettingsWindow::updateHeaderLayout(int windowWidth)
{
    if (!m_headerTopLayout || !m_headerRootLayout || !m_headerActionStrip || !m_headerActionGrid) {
        return;
    }
    const int spacing = m_headerTopLayout->spacing();
    int stripW = 1;
    for (QPushButton *action : std::as_const(m_headerActions)) {
        stripW += action->sizeHint().width() + 1;
    }
    const int titleW = m_headerTitleLabel ? m_headerTitleLabel->sizeHint().width() : 140;
    const int subtitleW = m_headerSubtitleLabel ? m_headerSubtitleLabel->sizeHint().width() : 0;
    const int enableW = (m_enableEffectButton && !m_enableEffectButton->isHidden())
        ? m_enableEffectButton->sizeHint().width() + spacing
        : 0;
    const int fixedW = m_headerTopLayout->contentsMargins().left()
        + m_kwinStatusPill->sizeHint().width() + spacing
        + enableW
        + (m_headerLogoLabel ? m_headerLogoLabel->minimumWidth() : 44);
    const int singleRowNeed = fixedW + titleW + spacing + 24 + stripW;
    const bool twoRow = windowWidth < singleRowNeed;

    if (!m_headerInitialized || twoRow != m_headerTwoRow) {
        m_headerTopLayout->removeWidget(m_headerActionStrip);
        m_headerRootLayout->removeWidget(m_headerActionStrip);
        if (twoRow) {
            // Actions become a full-width joined strip under the title row.
            m_headerActionGrid->setContentsMargins(0, 1, 0, 0);
            m_headerActionStrip->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
            m_headerRootLayout->addWidget(m_headerActionStrip);
        } else {
            m_headerActionGrid->setContentsMargins(1, 0, 0, 0);
            m_headerActionStrip->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Expanding);
            m_headerTopLayout->insertWidget(m_headerTopLayout->indexOf(m_headerLogoLabel), m_headerActionStrip);
        }
        for (QPushButton *action : std::as_const(m_headerActions)) {
            action->setMinimumHeight(twoRow ? 32 : 0);
        }
        m_headerTwoRow = twoRow;
        m_headerInitialized = true;
    }

    QVector<QWidget *> actions;
    for (QPushButton *action : std::as_const(m_headerActions)) {
        actions.append(action);
    }
    reflowGrid(m_headerActionGrid, actions, (twoRow && windowWidth < 480) ? 2 : 4);

    if (m_headerSubtitleLabel) {
        const int subtitleExtra = std::max(0, subtitleW - titleW);
        const bool showSubtitle = twoRow
            ? windowWidth >= fixedW + std::max(titleW, subtitleW) + 32
            : windowWidth >= singleRowNeed + subtitleExtra + 40;
        m_headerSubtitleLabel->setVisible(showSubtitle);
    }
}

bool SettingsWindow::updatePanelLayout(int panelWidth)
{
    bool changed = false;

    const bool compactTabs = panelWidth < 470;
    for (QPushButton *tab : {m_tabPresetsButton, m_tabTuningButton, m_tabSystemButton}) {
        if (!tab) {
            continue;
        }
        const QString wanted = tab->property(compactTabs ? "compactText" : "fullText").toString();
        if (!wanted.isEmpty() && tab->text() != wanted) {
            tab->setText(wanted);
        }
    }

    const bool stackForms = panelWidth < 470;
    changed |= !m_formsInitialized || m_formsStacked != stackForms;
    updateFormWrapping(stackForms);

    changed |= reflowGrid(m_profileGrid,
                          {m_smartCard, m_compactCard, m_exactCard, m_nativeCard},
                          panelWidth >= 440 ? 2 : 1);
    if (m_shapeNativeButton && m_shapeMinimalButton) {
        const int shapeNeed = m_shapeNativeButton->minimumSizeHint().width()
            + m_shapeMinimalButton->minimumSizeHint().width() + 3;
        changed |= reflowGrid(m_shapeGrid, {m_shapeNativeButton, m_shapeMinimalButton},
                              panelWidth >= shapeNeed ? 2 : 1);
    }
    changed |= reflowGrid(m_granularityGrid,
                          {m_granularityPerPixelBtn, m_granularityRegionalBtn,
                           m_granularityWholeBtn, m_granularityAutoBtn},
                          panelWidth >= 420 ? 4 : 2);

    QVector<QWidget *> stages;
    for (QFrame *stage : m_pipelineStageCards) {
        stages.append(stage);
    }
    changed |= reflowGrid(m_pipelineStageGrid, stages,
                          panelWidth >= 520 ? 4 : (panelWidth >= 300 ? 2 : 1));

    QVector<QWidget *> chips;
    for (QPushButton *chip : std::as_const(m_thicknessChips)) {
        chips.append(chip);
    }
    const int thicknessFieldW = stackForms ? panelWidth : panelWidth - 170;
    int chipsNeed = 7; // Grid margins and separators.
    for (QPushButton *chip : std::as_const(m_thicknessChips)) {
        chipsNeed += chip->minimumSizeHint().width();
    }
    changed |= reflowGrid(m_thicknessChipGrid, chips, thicknessFieldW >= chipsNeed ? 6 : 3);

    const auto stripDirection = panelWidth >= 460 ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom;
    if (m_sysButtonStrip && m_sysButtonStrip->direction() != stripDirection) {
        m_sysButtonStrip->setDirection(stripDirection);
        changed = true;
    }

    const bool cliHintVisible = panelWidth >= 460;
    if (m_cliHintLabel && m_cliHintLabel->isHidden() == cliHintVisible) {
        m_cliHintLabel->setVisible(cliHintVisible);
        changed = true;
    }
    return changed;
}

void SettingsWindow::relayoutScrollPages(bool forceInvalidate)
{
    if (forceInvalidate) {
        for (QScrollArea *scroll : {m_presetsScroll, m_tuningScroll, m_systemScroll}) {
            if (!scroll || !scroll->widget()) {
                continue;
            }
            QWidget *page = scroll->widget();
            const auto childLayouts = page->findChildren<QLayout *>();
            for (QLayout *l : childLayouts) {
                l->invalidate();
            }
            if (QLayout *topLayout = page->layout()) {
                topLayout->invalidate();
                topLayout->activate();
            }
        }
    }

    for (QScrollArea *scroll : {m_presetsScroll, m_tuningScroll, m_systemScroll}) {
        if (!scroll || !scroll->widget() || !scroll->isVisible()) {
            continue;
        }
        QWidget *page = scroll->widget();
        const QSize vpSize = scroll->viewport()->size();
        if (page->width() > vpSize.width()) {
            const auto childLayouts = page->findChildren<QLayout *>();
            for (QLayout *l : childLayouts) {
                l->invalidate();
            }
        }
        if (page->layout()) {
            page->layout()->invalidate();
            page->layout()->activate();
        }
        const int targetPageW = std::max(vpSize.width(), page->minimumSizeHint().width());
        const int targetPageH = std::max(
            vpSize.height(),
            page->hasHeightForWidth() ? page->heightForWidth(targetPageW) : page->minimumSizeHint().height());
        if (page->width() != targetPageW || page->height() != targetPageH) {
            page->resize(targetPageW, targetPageH);
        }
    }
}

void SettingsWindow::updateResponsiveLayout()
{
    if (m_inResponsiveUpdate || !m_bodySplitter || !m_stageColumn || !m_controlsColumn) {
        return;
    }
    struct UpdateGuard {
        bool &flag;
        ~UpdateGuard() { flag = false; }
    };
    m_inResponsiveUpdate = true;
    const UpdateGuard guard{m_inResponsiveUpdate};

    const int w = width();
    const int h = height();

    updateHeaderLayout(w);

    // Narrow or portrait windows stack the stage above the controls.
    const bool portrait = h > int(w * 1.2) && w < 1000;
    const bool stackBody = w < StackBodyBelowWidth || portrait;
    const bool orientationChanged = !m_bodyInitialized || m_bodyStacked != stackBody;
    setBodyStacked(stackBody);

    const int handle = m_bodySplitter->handleWidth();
    const int headerH = m_headerBar ? m_headerBar->sizeHint().height() : 46;
    const int bodyH = std::max(0, h - headerH);
    const bool liveGeometry = !orientationChanged && isVisible()
        && m_stageColumn->width() > 0 && m_controlsColumn->width() > 0;

    int stageW = w;
    int stageH = bodyH;
    int panelW = w;
    if (stackBody) {
        stageH = liveGeometry ? m_stageColumn->height() : int(bodyH * 0.46);
    } else {
        stageW = liveGeometry ? m_stageColumn->width() : std::max(StageMinWidth, (w - handle) / 2);
        panelW = liveGeometry ? m_controlsColumn->width() : std::max(PanelMinWidth, w - handle - stageW);
    }

    const bool compactTelemetry = stackBody || h < 630 || stageW < 410;
    if (m_pixelLoupe) {
        m_pixelLoupe->setCompactMode(compactTelemetry);
    }
    if (m_contrastScope) {
        m_contrastScope->setCompactMode(compactTelemetry);
    }
    if (m_telemetryDock) {
        // A short stacked stage gives the canvas priority over the telemetry dock.
        m_telemetryDock->setVisible(!stackBody || stageH >= 380);
    }

    // Reserve room for a possible vertical scrollbar before deciding how many
    // controls fit; otherwise a page can make itself too wide for its viewport.
    const int scrollbarW = m_presetsScroll ? m_presetsScroll->verticalScrollBar()->sizeHint().width() : 0;
    const bool panelChanged = updatePanelLayout(std::max(1, panelW - scrollbarW));
    relayoutScrollPages(panelChanged || orientationChanged);
}

QWidget *SettingsWindow::buildHeaderBar()
{
    auto *bar = new QFrame(this);
    bar->setObjectName(QStringLiteral("studioHeaderBar"));
    m_headerRootLayout = new QVBoxLayout(bar);
    m_headerRootLayout->setContentsMargins(0, 0, 0, 0);
    m_headerRootLayout->setSpacing(0);

    m_headerTopLayout = new QHBoxLayout();
    m_headerTopLayout->setContentsMargins(10, 0, 0, 0);
    m_headerTopLayout->setSpacing(8);
    m_headerRootLayout->addLayout(m_headerTopLayout);

    auto *titleCol = new QVBoxLayout();
    titleCol->setContentsMargins(0, 6, 0, 6);
    titleCol->setSpacing(0);
    m_headerTitleLabel = new QLabel(i18n("Adaptive Cursor"), bar);
    m_headerTitleLabel->setObjectName(QStringLiteral("headerTitleLabel"));
    QFont tf = m_headerTitleLabel->font();
    tf.setBold(true);
    tf.setPointSizeF(tf.pointSizeF() + 1.5);
    m_headerTitleLabel->setFont(tf);
    m_headerSubtitleLabel = makeMutedHint(i18n("Live per-pixel contrast studio"), bar);
    m_headerSubtitleLabel->setWordWrap(false);
    titleCol->addWidget(m_headerTitleLabel);
    titleCol->addWidget(m_headerSubtitleLabel);
    m_headerTopLayout->addLayout(titleCol);

    m_kwinStatusPill = new QLabel(bar);
    m_kwinStatusPill->setObjectName(QStringLiteral("kwinStatusPill"));
    m_kwinStatusPill->setAlignment(Qt::AlignCenter);
    m_kwinStatusPill->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    m_headerTopLayout->addWidget(m_kwinStatusPill, 0, Qt::AlignVCenter);

    m_enableEffectButton = new QPushButton(i18n("Enable Effect"), bar);
    m_enableEffectButton->setObjectName(QStringLiteral("headerEnableEffectButton"));
    m_enableEffectButton->setProperty("primaryAction", true);
    m_enableEffectButton->setVisible(false);
    connect(m_enableEffectButton, &QPushButton::clicked, this, &SettingsWindow::enableEffectInKwin);
    m_headerTopLayout->addWidget(m_enableEffectButton, 0, Qt::AlignVCenter);

    m_headerTopLayout->addStretch(1);

    m_headerActionStrip = makeJoinedGroup(QStringLiteral("headerActionStrip"), bar);
    m_headerActionGrid = new QGridLayout(m_headerActionStrip);
    m_headerActionGrid->setSpacing(1);
    m_headerActionGrid->setContentsMargins(1, 0, 0, 0);

    const auto makeTile = [&](const QString &objectName, const QString &text) {
        auto *tile = new QPushButton(text, m_headerActionStrip);
        tile->setObjectName(objectName);
        tile->setProperty("tile", QStringLiteral("header"));
        tile->setCursor(Qt::PointingHandCursor);
        tile->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
        return tile;
    };

    m_themeModeButton = makeTile(QStringLiteral("themeModeButton"), i18n("Theme: Auto"));
    m_themeModeButton->setToolTip(i18n("Cycle window theme between System Auto, Studio Dark, and Daylight (Ctrl+T)."));
    connect(m_themeModeButton, &QPushButton::clicked, this, [this]() {
        setThemeMode(ThemeMode((int(m_themeMode) + 1) % 3));
    });

    m_liveApplyButton = makeTile(QStringLiteral("liveApplyButton"), i18n("Live: On"));
    m_liveApplyButton->setCheckable(true);
    m_liveApplyButton->setProperty("toggleButton", true);
    m_liveApplyButton->setChecked(true);
    m_liveApplyButton->setToolTip(i18n("Automatically save changes and reconfigure the active KWin effect as you edit."));
    connect(m_liveApplyButton, &QPushButton::toggled, this, [this](bool enabled) {
        m_liveApply = enabled;
        m_liveApplyButton->setText(enabled ? i18n("Live: On") : i18n("Live: Off"));
        if (enabled && hasUnsavedChanges()) {
            saveAndApply();
        }
        updateActionButtons();
    });

    m_revertButton = makeTile(QStringLiteral("revertButton"), i18n("Revert"));
    m_revertButton->setToolTip(i18n("Discard unapplied edits and reload saved settings (Ctrl+Z)."));
    connect(m_revertButton, &QPushButton::clicked, this, &SettingsWindow::revertChanges);

    m_applyButton = makeTile(QStringLiteral("applyButton"), i18n("✓ Synced"));
    m_applyButton->setMinimumWidth(92);
    m_applyButton->setProperty("primaryAction", true);
    m_applyButton->setToolTip(i18n("Save configuration and reconfigure KWin immediately (Ctrl+S)."));
    connect(m_applyButton, &QPushButton::clicked, this, &SettingsWindow::saveAndApply);

    m_headerActions = {m_themeModeButton, m_liveApplyButton, m_revertButton, m_applyButton};
    QVector<QWidget *> actions;
    for (QPushButton *action : std::as_const(m_headerActions)) {
        actions.append(action);
    }
    reflowGrid(m_headerActionGrid, actions, 4);
    m_headerActionStrip->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Expanding);
    m_headerTopLayout->addWidget(m_headerActionStrip);

    m_headerLogoLabel = new QLabel(bar);
    m_headerLogoLabel->setObjectName(QStringLiteral("headerLogoLabel"));
    m_headerLogoLabel->setFixedWidth(44);
    m_headerLogoLabel->setMinimumHeight(34);
    m_headerLogoLabel->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    m_headerLogoLabel->setAlignment(Qt::AlignCenter);
    const QIcon icon(QStringLiteral(":/adaptivecursor/adaptive-cursor-logo.svg"));
    if (!icon.isNull()) {
        m_headerLogoLabel->setPixmap(icon.pixmap(26, 26));
    }
    m_headerTopLayout->addWidget(m_headerLogoLabel);

    m_headerTwoRow = false;
    m_headerInitialized = true;
    return bar;
}

QWidget *SettingsWindow::buildPreviewStageColumn()
{
    auto *col = new QWidget(this);
    col->setMinimumWidth(StageMinWidth);
    auto *colLayout = new QVBoxLayout(col);
    colLayout->setContentsMargins(0, 0, 0, 0);
    colLayout->setSpacing(0);

    auto *stageCard = makeCardFrame(QStringLiteral("stageCard"), col);
    auto *stageLayout = new QVBoxLayout(stageCard);
    stageLayout->setContentsMargins(0, 0, 0, 0);
    stageLayout->setSpacing(0);

    // Band aligned with the tab bar of the controls column.
    m_stageBand = new QFrame(stageCard);
    m_stageBand->setObjectName(QStringLiteral("stageBand"));
    m_stageBand->setProperty("bandBar", true);
    m_stageBand->setFrameShape(QFrame::NoFrame);
    m_stageBand->setFixedHeight(BandHeight);
    auto *bandLayout = new QHBoxLayout(m_stageBand);
    bandLayout->setContentsMargins(TextInset, 0, 0, 0);
    bandLayout->setSpacing(8);
    bandLayout->addWidget(makeSectionHeading(i18n("Live Interactive Stage"), m_stageBand));
    // Quiet note naming the preset or saved profile that drives the stage.
    m_stageModeBadge = new ElidedLabel(Qt::ElideRight, m_stageBand);
    m_stageModeBadge->setObjectName(QStringLiteral("stageModeBadge"));
    m_stageModeBadge->setProperty("cardMetaPill", true);
    m_stageModeBadge->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_stageModeBadge->setContentsMargins(0, 0, TextInset, 0);
    m_stageModeBadge->setToolTip(i18n("Preset or saved profile currently shown on the stage"));
    bandLayout->addWidget(m_stageModeBadge, 1);
    stageLayout->addWidget(m_stageBand);

    m_preview = new AdaptiveCursorPreview(stageCard);
    m_preview->setObjectName(QStringLiteral("appearancePreview"));
    m_preview->setBackgroundRole(QPalette::Window);
    m_preview->setShowInspectorBar(false);
    m_preview->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_preview->setMinimumHeight(200);
    stageLayout->addWidget(m_preview, 1);

    // Loupe and scope share one hairline and run flush to both column edges.
    m_telemetryDock = makeJoinedGroup(QStringLiteral("telemetryDock"), stageCard);
    auto *dockLayout = new QHBoxLayout(m_telemetryDock);
    dockLayout->setContentsMargins(0, 0, 0, 0);
    dockLayout->setSpacing(1);
    m_pixelLoupe = new PixelLoupeWidget(m_telemetryDock);
    m_pixelLoupe->setObjectName(QStringLiteral("pixelLoupeWidget"));
    m_contrastScope = new ContrastScopeWidget(m_telemetryDock);
    m_contrastScope->setObjectName(QStringLiteral("contrastScopeWidget"));
    dockLayout->addWidget(m_pixelLoupe);
    dockLayout->addWidget(m_contrastScope, 1);
    stageLayout->addWidget(m_telemetryDock);

    connect(m_preview, &AdaptiveCursorPreview::telemetryUpdated,
            this, [this](const AdaptiveCursorPreview::Telemetry &t) {
                m_pixelLoupe->setTelemetry(t);
                m_contrastScope->setTelemetry(t);
            });

    colLayout->addWidget(stageCard, 1);
    return col;
}

QWidget *SettingsWindow::buildControlsColumn()
{
    auto *col = new QWidget(this);
    col->setMinimumWidth(PanelMinWidth);
    auto *colLayout = new QVBoxLayout(col);
    colLayout->setContentsMargins(0, 0, 0, 0);
    colLayout->setSpacing(0);

    m_tabContainer = new QFrame(col);
    m_tabContainer->setObjectName(QStringLiteral("segmentedTabBar"));
    m_tabContainer->setProperty("bandBar", true);
    m_tabContainer->setFrameShape(QFrame::NoFrame);
    m_tabContainer->setFixedHeight(BandHeight);
    auto *tabLayout = new QHBoxLayout(m_tabContainer);
    tabLayout->setContentsMargins(0, 0, 0, 0);
    tabLayout->setSpacing(0);

    m_tabGroup = new QButtonGroup(this);
    m_tabGroup->setExclusive(true);

    const auto makeTab = [&](const QString &name, const QString &fullText, const QString &compactText, int id) {
        auto *btn = new QPushButton(fullText, m_tabContainer);
        btn->setObjectName(name);
        btn->setCheckable(true);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setProperty("segmentedTab", true);
        btn->setProperty("fullText", fullText);
        btn->setProperty("compactText", compactText);
        btn->setToolTip(QString(fullText).replace(QStringLiteral("&&"), QStringLiteral("&")));
        btn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        m_tabGroup->addButton(btn, id);
        tabLayout->addWidget(btn, 1);
        return btn;
    };

    m_tabPresetsButton = makeTab(QStringLiteral("tabPresetsButton"), i18n("Presets && Style"), i18n("Presets"), 0);
    m_tabTuningButton = makeTab(QStringLiteral("tabTuningButton"), i18n("Fine Tuning"), i18n("Tuning"), 1);
    m_tabSystemButton = makeTab(QStringLiteral("tabSystemButton"), i18n("System && Pipeline"), i18n("System"), 2);
    m_tabPresetsButton->setChecked(true);

    colLayout->addWidget(m_tabContainer);

    m_pagesStack = new QStackedWidget(col);
    m_pagesStack->setObjectName(QStringLiteral("pagesStack"));
    m_pagesStack->addWidget(buildPresetsPage());
    m_pagesStack->addWidget(buildTuningPage());
    m_pagesStack->addWidget(buildSystemPage());

    connect(m_tabGroup, &QButtonGroup::idClicked, m_pagesStack, &QStackedWidget::setCurrentIndex);

    colLayout->addWidget(m_pagesStack, 1);
    return col;
}

QWidget *SettingsWindow::buildPresetsPage()
{
    auto *scroll = new QScrollArea(this);
    m_presetsScroll = scroll;
    scroll->setObjectName(QStringLiteral("presetsScrollArea"));
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidgetResizable(true);

    auto *page = new QWidget(scroll);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    // Section 1: Quick profiles (full-bleed joined grid) + named preset / saved profiles
    Section profiles = makeSection(QStringLiteral("profilesCard"), i18n("Quick Profiles"), page, true);
    profiles.barLayout->addStretch(1);
    m_defaultsButton = new QPushButton(i18n("Reset"));
    m_defaultsButton->setObjectName(QStringLiteral("defaultsButton"));
    m_defaultsButton->setToolTip(i18n("Reset all settings to the factory default preset (Adaptive — Recommended)."));
    connect(m_defaultsButton, &QPushButton::clicked, this, &SettingsWindow::restoreDefaults);
    addBarTiles(profiles.barLayout, profiles.bar, QStringLiteral("profilesBarTiles"), {m_defaultsButton}, "band");
    profiles.body->setContentsMargins(0, 0, 0, 8);

    auto *profileGridFrame = makeJoinedGroup(QStringLiteral("profileGrid"), profiles.card);
    m_profileGrid = makeJoinedGrid(profileGridFrame, true);
    m_profileGrid->setContentsMargins(0, 0, 0, 1);

    m_smartCard = new ProfileCard(
        ProfileCard::SmartSplitEdge,
        i18n("Smart Contrast"),
        i18n("Minimal arrow · RGB invert · 1 px split edge"),
        i18n("Best"),
        profileGridFrame);
    m_smartCard->setObjectName(QStringLiteral("smartProfileCard"));

    m_compactCard = new ProfileCard(
        ProfileCard::BoldSplitEdge,
        i18n("Compact Bold"),
        i18n("Minimal arrow · RGB invert · 2 px split edge"),
        i18n("2 px"),
        profileGridFrame);
    m_compactCard->setObjectName(QStringLiteral("compactProfileCard"));

    m_exactCard = new ProfileCard(
        ProfileCard::ExactComplement,
        i18n("Exact Inversion"),
        i18n("Native shape · Windows RGB complement"),
        i18n("RGB"),
        profileGridFrame);
    m_exactCard->setObjectName(QStringLiteral("exactProfileCard"));

    m_nativeCard = new ProfileCard(
        ProfileCard::NativeClassic,
        i18n("Native Pointer"),
        i18n("Standard Plasma cursor untouched"),
        i18n("Off"),
        profileGridFrame);
    m_nativeCard->setObjectName(QStringLiteral("nativeProfileCard"));

    reflowGrid(m_profileGrid, {m_smartCard, m_compactCard, m_exactCard, m_nativeCard}, 2);
    profiles.body->addWidget(profileGridFrame);

    connect(m_smartCard, &QAbstractButton::clicked, this, [this]() {
        applyNamedPreset(SmartContrastPresetIndex);
        commitPendingChange();
    });
    connect(m_compactCard, &QAbstractButton::clicked, this, [this]() {
        m_state = compactRecommendedState();
        applyStateToWidgets(m_state);
        commitPendingChange();
    });
    connect(m_exactCard, &QAbstractButton::clicked, this, [this]() {
        applyNamedPreset(ExactInversionPresetIndex);
        commitPendingChange();
    });
    connect(m_nativeCard, &QAbstractButton::clicked, this, [this]() {
        m_state = nativePassthroughState();
        applyStateToWidgets(m_state);
        commitPendingChange();
    });

    auto *quickForm = makeFlushForm(QStringLiteral("quickProfilesFormLayout"));
    m_adaptiveForms.append(quickForm);

    m_presetCombo = new QComboBox(profiles.card);
    m_presetCombo->setObjectName(QStringLiteral("presetCombo"));
    m_presetCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_presetCombo->setMinimumContentsLength(12);
    m_presetCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_presetCombo->setToolTip(i18n("All named ABI presets plus automatic Custom state."));
    m_presetCombo->addItems({
        i18n("Windows Inverted"),
        i18n("Maximum Contrast"),
        i18n("Adaptive — Recommended"),
        i18n("Minimal"),
        i18n("Custom"),
        i18n("Ultimate Adaptive"),
        i18n("Smart Contrast (preferred)"),
    });
    connect(m_presetCombo, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (m_updatingWidgets) {
            return;
        }
        applyNamedPreset(index);
        commitPendingChange();
    });
    quickForm->addRow(makeFormLabel(i18n("Preset:"), profiles.card), m_presetCombo);

    auto *savedGroup = makeJoinedGroup(QStringLiteral("savedProfilesGroup"), profiles.card);
    auto *savedRow = new QHBoxLayout(savedGroup);
    savedRow->setContentsMargins(1, 1, 1, 1);
    savedRow->setSpacing(1);

    m_userProfileCombo = new QComboBox(savedGroup);
    m_userProfileCombo->setObjectName(QStringLiteral("userProfileCombo"));
    m_userProfileCombo->setProperty("joinedItem", true);
    m_userProfileCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_userProfileCombo->setMinimumContentsLength(8);
    m_userProfileCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_userProfileCombo->setToolTip(i18n("Saved custom profiles (max 12; also usable with --preset <name>)."));
    connect(m_userProfileCombo, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (m_updatingWidgets || index <= 0) {
            m_deleteProfileButton->setEnabled(index > 0);
            return;
        }
        const QString name = m_userProfileCombo->itemData(index).toString();
        if (!applyUserProfileByName(name)) {
            refreshUserProfilesCombo();
        }
    });

    m_saveProfileButton = new QPushButton(i18n("Save…"), savedGroup);
    m_saveProfileButton->setObjectName(QStringLiteral("saveProfileButton"));
    m_saveProfileButton->setProperty("joinedItem", true);
    m_saveProfileButton->setToolTip(i18n("Save current settings as a named custom profile."));
    connect(m_saveProfileButton, &QPushButton::clicked, this, &SettingsWindow::saveCurrentAsUserProfile);

    m_deleteProfileButton = new QPushButton(i18n("Delete"), savedGroup);
    m_deleteProfileButton->setObjectName(QStringLiteral("deleteProfileButton"));
    m_deleteProfileButton->setProperty("joinedItem", true);
    m_deleteProfileButton->setToolTip(i18n("Delete the currently selected custom profile."));
    m_deleteProfileButton->setEnabled(false);
    connect(m_deleteProfileButton, &QPushButton::clicked, this, &SettingsWindow::deleteSelectedUserProfile);

    savedRow->addWidget(m_userProfileCombo, 1);
    savedRow->addWidget(m_saveProfileButton);
    savedRow->addWidget(m_deleteProfileButton);
    quickForm->addRow(makeFormLabel(i18n("Saved:"), profiles.card), savedGroup);
    profiles.body->addLayout(quickForm);
    layout->addWidget(profiles.card);

    // Section 2: Appearance & behaviour
    Section style = makeSection(QStringLiteral("styleCard"), i18n("Appearance & Behavior"), page, false);
    m_styleSummaryPill = addSectionMeta(style, QStringLiteral("styleSummaryPill"));

    auto *styleLayout = makeFlushForm(QStringLiteral("styleFormLayout"));
    m_adaptiveForms.append(styleLayout);

    auto *shapeField = new QWidget(style.card);
    auto *shapeFieldLayout = new QVBoxLayout(shapeField);
    shapeFieldLayout->setContentsMargins(0, 0, 0, 0);
    shapeFieldLayout->setSpacing(3);

    auto *shapePillBox = makeJoinedGroup(QStringLiteral("shapeSegmentedBox"), shapeField);
    auto *shapePillLayout = makeJoinedGrid(shapePillBox, false);
    m_shapeGrid = shapePillLayout;
    m_shapeGroup = new QButtonGroup(this);
    m_shapeGroup->setExclusive(true);

    m_shapeNativeButton = new QPushButton(i18n("Native semantic"), shapePillBox);
    m_shapeNativeButton->setObjectName(QStringLiteral("shapeNativeButton"));
    m_shapeNativeButton->setCheckable(true);
    m_shapeNativeButton->setCursor(Qt::PointingHandCursor);
    markJoined(m_shapeNativeButton);
    m_shapeNativeButton->setProperty("optionChoice", true);

    m_shapeMinimalButton = new QPushButton(i18n("Minimal arrow"), shapePillBox);
    m_shapeMinimalButton->setObjectName(QStringLiteral("shapeMinimalButton"));
    m_shapeMinimalButton->setCheckable(true);
    m_shapeMinimalButton->setCursor(Qt::PointingHandCursor);
    markJoined(m_shapeMinimalButton);
    m_shapeMinimalButton->setProperty("optionChoice", true);

    m_shapeGroup->addButton(m_shapeNativeButton, 0);
    m_shapeGroup->addButton(m_shapeMinimalButton, 1);
    reflowGrid(shapePillLayout, {m_shapeNativeButton, m_shapeMinimalButton}, 2);

    connect(m_shapeGroup, &QButtonGroup::idClicked, this, [this](int mode) {
        // Re-clicking the active choice must not demote a named preset to Custom.
        if (m_updatingWidgets || m_state.geometryMode == mode) {
            return;
        }
        m_state.geometryMode = mode;
        onIndividualControlChanged();
    });

    auto *shapeHint = makeMutedHint(
        i18n("Minimal only overrides a verified static arrow; I-beams, resize handles, hands, spinners, and Wayland surface cursors remain native."),
        shapeField);
    shapeHint->setObjectName(QStringLiteral("shapeHintLabel"));
    shapeHint->setProperty("insetWhenStacked", QStringLiteral("text"));
    shapeHint->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    shapeFieldLayout->addWidget(shapePillBox);
    shapeFieldLayout->addWidget(shapeHint);
    styleLayout->addRow(makeFormLabel(i18n("Cursor shape:"), style.card), shapeField);

    m_renderModeCombo = new QComboBox(style.card);
    m_renderModeCombo->setObjectName(QStringLiteral("renderModeCombo"));
    m_renderModeCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_renderModeCombo->setMinimumContentsLength(14);
    m_renderModeCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_renderModeCombo->addItems({
        i18n("Native cursor"),
        i18n("Exact Windows-style RGB inversion"),
        i18n("Pure black/white contrast"),
        i18n("Inversion with minimum contrast correction"),
        i18n("Hybrid inversion with binary fallback"),
    });
    connect(m_renderModeCombo, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (m_updatingWidgets) {
            return;
        }
        m_state.renderMode = index;
        onIndividualControlChanged();
    });
    styleLayout->addRow(makeFormLabel(i18n("Interior rendering:"), style.card), m_renderModeCombo);

    m_outlineStyleCombo = new QComboBox(style.card);
    m_outlineStyleCombo->setObjectName(QStringLiteral("outlineStyleCombo"));
    m_outlineStyleCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_outlineStyleCombo->setMinimumContentsLength(14);
    m_outlineStyleCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_outlineStyleCombo->addItems({
        i18n("Adaptive black/white"),
        i18n("Black"),
        i18n("White"),
        i18n("Dual white/black"),
        i18n("None"),
        i18n("Opposite interior polarity"),
        i18n("Exact RGB complement of interior"),
        i18n("Local Adaptive B/W (split perimeter)"),
    });
    connect(m_outlineStyleCombo, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (m_updatingWidgets) {
            return;
        }
        m_state.outlineStyle = index;
        onIndividualControlChanged();
    });
    styleLayout->addRow(makeFormLabel(i18n("Perimeter style:"), style.card), m_outlineStyleCombo);

    auto *widthField = new QWidget(style.card);
    auto *widthFieldLayout = new QVBoxLayout(widthField);
    widthFieldLayout->setContentsMargins(0, 0, 0, 0);
    widthFieldLayout->setSpacing(4);

    auto *widthRowWidget = new QWidget(widthField);
    widthRowWidget->setProperty("insetWhenStacked", QStringLiteral("row"));
    auto *widthRow = new QHBoxLayout(widthRowWidget);
    widthRow->setContentsMargins(0, 0, 0, 0);
    widthRow->setSpacing(8);
    m_outlineWidthSlider = new QSlider(Qt::Horizontal, widthRowWidget);
    m_outlineWidthSlider->setObjectName(QStringLiteral("outlineWidthSlider"));
    m_outlineWidthSlider->setRange(0, 32);
    m_outlineWidthSlider->setSingleStep(1);
    m_outlineWidthSlider->setPageStep(4);

    m_outlineWidthSpin = new QDoubleSpinBox(widthRowWidget);
    m_outlineWidthSpin->setObjectName(QStringLiteral("outlineWidthSpin"));
    m_outlineWidthSpin->setRange(0.0, 8.0);
    m_outlineWidthSpin->setSingleStep(0.25);
    m_outlineWidthSpin->setDecimals(2);
    m_outlineWidthSpin->setSuffix(i18n(" px"));
    m_outlineWidthSpin->setMinimumWidth(92);

    connect(m_outlineWidthSlider, &QSlider::valueChanged, this, [this](int steps) {
        if (m_updatingWidgets) {
            return;
        }
        m_state.outlineWidth = steps * 0.25;
        onIndividualControlChanged();
    });
    connect(m_outlineWidthSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this](double val) {
                if (m_updatingWidgets) {
                    return;
                }
                m_state.outlineWidth = val;
                onIndividualControlChanged();
            });

    widthRow->addWidget(m_outlineWidthSlider, 1);
    widthRow->addWidget(m_outlineWidthSpin);
    widthFieldLayout->addWidget(widthRowWidget);

    auto *chipBox = makeJoinedGroup(QStringLiteral("thicknessChipStrip"), widthField);
    m_thicknessChipGrid = makeJoinedGrid(chipBox, false);
    m_thicknessChips.clear();
    static constexpr std::array<double, 6> ChipValues = {0.0, 0.5, 1.0, 2.0, 3.0, 4.0};
    for (size_t i = 0; i < ChipValues.size(); ++i) {
        const double val = ChipValues[i];
        const QString numStr = (std::abs(val - std::round(val)) < 0.01)
            ? QString::number(int(std::round(val)))
            : QString::number(val, 'f', 1);
        auto *chip = new QPushButton(i18n("%1 px", numStr), chipBox);
        chip->setObjectName(QStringLiteral("thicknessChip_%1").arg(int(i)));
        chip->setCheckable(true);
        chip->setCursor(Qt::PointingHandCursor);
        chip->setProperty("quickChip", true);
        chip->setProperty("optionChoice", true);
        chip->setProperty("thicknessValue", val);
        markJoined(chip);
        connect(chip, &QPushButton::clicked, this, [this, chip, val]() {
            if (m_updatingWidgets) {
                return;
            }
            if (std::abs(m_state.outlineWidth - val) < 0.005) {
                // Chips are checkable: re-clicking the active one would uncheck
                // it and demote a named preset to Custom. Keep it selected instead.
                const QSignalBlocker blocker(chip);
                chip->setChecked(true);
                return;
            }
            m_state.outlineWidth = val;
            onIndividualControlChanged();
        });
        m_thicknessChips.append(chip);
    }
    {
        QVector<QWidget *> chips;
        for (QPushButton *chip : std::as_const(m_thicknessChips)) {
            chips.append(chip);
        }
        reflowGrid(m_thicknessChipGrid, chips, 6);
    }
    widthFieldLayout->addWidget(chipBox);
    styleLayout->addRow(makeFormLabel(i18n("Perimeter thickness:"), style.card), widthField);

    style.body->addLayout(styleLayout);
    style.body->addStretch(1);
    layout->addWidget(style.card, 1);

    // Section 3: KDE cursor theme footer row, anchored to the bottom edge.
    auto *desktopPointerCard = new QFrame(page);
    desktopPointerCard->setObjectName(QStringLiteral("desktopPointerCard"));
    desktopPointerCard->setProperty("footerRow", true);
    desktopPointerCard->setFrameShape(QFrame::NoFrame);
    auto *dpLayout = new QHBoxLayout(desktopPointerCard);
    dpLayout->setContentsMargins(TextInset, 0, 0, 0);
    dpLayout->setSpacing(8);

    auto *dpTextCol = new QVBoxLayout();
    dpTextCol->setContentsMargins(0, 7, 0, 7);
    dpTextCol->setSpacing(1);
    dpTextCol->addWidget(makeSectionHeading(i18n("KDE Cursor Theme & Size"), desktopPointerCard));
    auto *dpHint = makeMutedHint(
        i18n("Configure base cursor size and Plasma cursor theme"),
        desktopPointerCard);
    dpHint->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    dpTextCol->addWidget(dpHint);
    dpLayout->addLayout(dpTextCol, 1);

    m_presetsThemeButton = new QPushButton(i18n("KDE Cursors…"));
    m_presetsThemeButton->setObjectName(QStringLiteral("presetsThemeButton"));
    m_presetsThemeButton->setToolTip(i18n("Configure pointer theme (such as optional Bibata Original Ice) and base cursor size in KDE System Settings."));
    connect(m_presetsThemeButton, &QPushButton::clicked, this, &SettingsWindow::openCursorThemeSettings);
    addBarTiles(dpLayout, desktopPointerCard, QStringLiteral("desktopPointerTiles"), {m_presetsThemeButton}, "band");
    layout->addWidget(desktopPointerCard);

    scroll->setWidget(page);
    return scroll;
}

QWidget *SettingsWindow::buildTuningPage()
{
    auto *scroll = new QScrollArea(this);
    m_tuningScroll = scroll;
    scroll->setObjectName(QStringLiteral("tuningScrollArea"));
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidgetResizable(true);

    auto *page = new QWidget(scroll);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    const auto addSliderSpinRow = [&](QWidget *card,
                                      QFormLayout *form,
                                      const QString &rowLabel,
                                      QSlider *&outSlider,
                                      QDoubleSpinBox *&outSpin,
                                      const QString &spinObjectName,
                                      int sliderMin,
                                      int sliderMax,
                                      double stepSize,
                                      double minVal,
                                      double maxVal,
                                      double spinStep,
                                      int decimals,
                                      const QString &suffix,
                                      double &targetField) {
        auto *rowWidget = new QWidget(card);
        rowWidget->setProperty("insetWhenStacked", QStringLiteral("row"));
        auto *row = new QHBoxLayout(rowWidget);
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(8);
        outSlider = new QSlider(Qt::Horizontal, rowWidget);
        outSlider->setRange(sliderMin, sliderMax);
        outSpin = new QDoubleSpinBox(rowWidget);
        outSpin->setObjectName(spinObjectName);
        outSpin->setRange(minVal, maxVal);
        outSpin->setSingleStep(spinStep);
        outSpin->setDecimals(decimals);
        if (!suffix.isEmpty()) {
            outSpin->setSuffix(suffix);
        }
        outSpin->setMinimumWidth(92);
        connect(outSlider, &QSlider::valueChanged, this, [this, stepSize, &targetField](int steps) {
            if (m_updatingWidgets) {
                return;
            }
            targetField = steps * stepSize;
            onIndividualControlChanged();
        });
        connect(outSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
                this, [this, &targetField](double val) {
                    if (m_updatingWidgets) {
                        return;
                    }
                    targetField = val;
                    onIndividualControlChanged();
                });
        row->addWidget(outSlider, 1);
        row->addWidget(outSpin);
        form->addRow(makeFormLabel(rowLabel, card), rowWidget);
    };

    // Section 1: Spatial decision granularity
    Section spatial = makeSection(QStringLiteral("spatialCard"), i18n("Spatial Decision Granularity"), page, true);
    m_spatialStatusPill = addSectionMeta(spatial);
    spatial.body->addWidget(makeBodyHint(
        i18n("Groups nearby background samples to prevent perimeter flicker while preserving split edges."),
        spatial.card));

    auto *granBox = makeJoinedGroup(QStringLiteral("granularitySegmentedBox"), spatial.card);
    m_granularityGrid = makeJoinedGrid(granBox, true);
    m_granularityGroup = new QButtonGroup(this);
    m_granularityGroup->setExclusive(true);

    const auto makeGranBtn = [&](const QString &name, const QString &text, int id) {
        auto *btn = new QPushButton(text, granBox);
        btn->setObjectName(name);
        btn->setCheckable(true);
        btn->setCursor(Qt::PointingHandCursor);
        markJoined(btn);
        btn->setProperty("optionChoice", true);
        m_granularityGroup->addButton(btn, id);
        return btn;
    };
    m_granularityPerPixelBtn = makeGranBtn(QStringLiteral("granPerPixelBtn"), i18n("Per Pixel"), 0);
    m_granularityRegionalBtn = makeGranBtn(QStringLiteral("granRegionalBtn"), i18n("Regional"), 1);
    m_granularityWholeBtn = makeGranBtn(QStringLiteral("granWholeBtn"), i18n("Whole Cursor"), 2);
    m_granularityAutoBtn = makeGranBtn(QStringLiteral("granAutoBtn"), i18n("Auto"), 3);
    reflowGrid(m_granularityGrid,
               {m_granularityPerPixelBtn, m_granularityRegionalBtn, m_granularityWholeBtn, m_granularityAutoBtn},
               4);

    connect(m_granularityGroup, &QButtonGroup::idClicked, this, [this](int mode) {
        if (m_updatingWidgets || m_state.decisionGranularity == mode) {
            return;
        }
        m_state.decisionGranularity = mode;
        onIndividualControlChanged();
    });
    spatial.body->addWidget(granBox);

    auto *spatialForm = makeFlushForm();
    m_adaptiveForms.append(spatialForm);
    addSliderSpinRow(
        spatial.card, spatialForm, i18n("Regional radius:"),
        m_regionalRadiusSlider, m_regionalRadiusSpin, QStringLiteral("regionalRadiusSpin"),
        10, 240, 0.1, 1.0, 24.0, 1.0, 1, i18n(" px"), m_state.regionalRadius);
    addSliderSpinRow(
        spatial.card, spatialForm, i18n("Decision hysteresis:"),
        m_hysteresisSlider, m_hysteresisSpin, QStringLiteral("hysteresisSpin"),
        0, 100, 0.001, 0.0, 0.10, 0.005, 3, QString(), m_state.decisionHysteresis);
    spatial.body->addLayout(spatialForm);
    spatial.body->addStretch(1);
    layout->addWidget(spatial.card, 1);

    // Section 2: Contrast & inversion solver
    Section solver = makeSection(QStringLiteral("solverCard"), i18n("Contrast & Inversion Solver"), page, false);
    m_solverStatusPill = addSectionMeta(solver);
    solver.body->addWidget(makeBodyHint(
        i18n("Controls WCAG contrast targets and complement blend strength. Inactive controls dim automatically."),
        solver.card));

    auto *solverForm = makeFlushForm();
    m_adaptiveForms.append(solverForm);
    addSliderSpinRow(
        solver.card, solverForm, i18n("Minimum contrast:"),
        m_minContrastSlider, m_minContrastSpin, QStringLiteral("minContrastSpin"),
        100, 2100, 0.01, 1.0, 21.0, 0.25, 2, i18n(" : 1"), m_state.minimumContrast);
    addSliderSpinRow(
        solver.card, solverForm, i18n("Inversion strength:"),
        m_inversionStrengthSlider, m_inversionStrengthSpin, QStringLiteral("inversionStrengthSpin"),
        0, 100, 0.01, 0.0, 1.0, 0.05, 2, QString(), m_state.inversionStrength);
    addSliderSpinRow(
        solver.card, solverForm, i18n("Transition softness:"),
        m_transitionSoftnessSlider, m_transitionSoftnessSpin, QStringLiteral("transitionSoftnessSpin"),
        0, 100, 0.01, 0.0, 1.0, 0.05, 2, QString(), m_state.transitionSoftness);
    solver.body->addLayout(solverForm);
    solver.body->addStretch(1);
    layout->addWidget(solver.card, 1);

    // Section 3: Thresholds & automatic mode
    Section thresh = makeSection(QStringLiteral("threshCard"), i18n("Thresholds & Automatic Mode"), page, false);
    m_threshStatusPill = addSectionMeta(thresh);
    thresh.body->addWidget(makeBodyHint(
        i18n("Sets the linear-luminance B/W crossover (~0.18 balances contrast) and Auto switching sensitivity."),
        thresh.card));

    auto *threshForm = makeFlushForm();
    m_adaptiveForms.append(threshForm);
    addSliderSpinRow(
        thresh.card, threshForm, i18n("Adaptive threshold:"),
        m_adaptiveThresholdSlider, m_adaptiveThresholdSpin, QStringLiteral("adaptiveThresholdSpin"),
        100, 900, 0.001, 0.10, 0.90, 0.01, 3, QString(), m_state.adaptiveThreshold);
    addSliderSpinRow(
        thresh.card, threshForm, i18n("Adaptive softness:"),
        m_adaptiveSoftnessSlider, m_adaptiveSoftnessSpin, QStringLiteral("adaptiveSoftnessSpin"),
        0, 40, 0.01, 0.0, 0.40, 0.02, 2, QString(), m_state.adaptiveSoftness);
    addSliderSpinRow(
        thresh.card, threshForm, i18n("Auto complexity threshold:"),
        m_autoComplexitySlider, m_autoComplexitySpin, QStringLiteral("autoComplexitySpin"),
        2, 50, 0.01, 0.02, 0.50, 0.01, 2, QString(), m_state.automaticComplexityThreshold);
    thresh.body->addLayout(threshForm);
    thresh.body->addStretch(1);
    layout->addWidget(thresh.card, 1);

    scroll->setWidget(page);
    return scroll;
}

QWidget *SettingsWindow::buildSystemPage()
{
    auto *scroll = new QScrollArea(this);
    m_systemScroll = scroll;
    scroll->setObjectName(QStringLiteral("systemScrollArea"));
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidgetResizable(true);

    auto *page = new QWidget(scroll);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    // Section 1: KWin compositor & session
    Section kwin = makeSection(QStringLiteral("kwinSystemCard"), i18n("Compositor & Session"), page, true);
    m_sysStateBadge = addSectionMeta(kwin, QStringLiteral("sysStateBadge"));
    kwin.body->setContentsMargins(0, 6, 0, 0);

    auto *infoForm = makeFlushForm(QStringLiteral("systemInfoFormLayout"));
    infoForm->setVerticalSpacing(4);
    const auto makeValueLabel = [&]() {
        auto *value = new QLabel(kwin.card);
        value->setWordWrap(true);
        value->setTextFormat(Qt::PlainText);
        value->setContentsMargins(0, 0, TextInset, 0);
        value->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        return value;
    };
    m_sysSupportValue = makeValueLabel();
    m_sysLoadedValue = makeValueLabel();
    const QString configPath = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
        + QStringLiteral("/kwinrc");
    m_sysConfigPathValue = new ElidedLabel(Qt::ElideMiddle, kwin.card);
    m_sysConfigPathValue->setObjectName(QStringLiteral("sysConfigPathValue"));
    m_sysConfigPathValue->setText(configPath);
    m_sysConfigPathValue->setToolTip(configPath);
    m_sysConfigPathValue->setContentsMargins(0, 0, TextInset, 0);
    infoForm->addRow(makeFormLabel(i18n("OpenGL support:"), kwin.card), m_sysSupportValue);
    infoForm->addRow(makeFormLabel(i18n("Effect state:"), kwin.card), m_sysLoadedValue);
    infoForm->addRow(makeFormLabel(i18n("Config file:"), kwin.card), m_sysConfigPathValue);
    kwin.body->addLayout(infoForm);

    // Joined full-bleed action strip; turns vertical in narrow panels.
    auto *sysButtonsBox = makeJoinedGroup(QStringLiteral("systemButtonStrip"), kwin.card);
    m_sysButtonStrip = new QBoxLayout(QBoxLayout::LeftToRight, sysButtonsBox);
    m_sysButtonStrip->setContentsMargins(0, 1, 0, 1);
    m_sysButtonStrip->setSpacing(1);

    m_sysEnableButton = new QPushButton(i18n("Enable Effect in KWin"), sysButtonsBox);
    m_sysEnableButton->setObjectName(QStringLiteral("sysEnableButton"));
    m_sysEnableButton->setProperty("primaryAction", true);
    m_sysEnableButton->setVisible(false);
    connect(m_sysEnableButton, &QPushButton::clicked, this, &SettingsWindow::enableEffectInKwin);

    m_sysReconfigureButton = new QPushButton(i18n("Reconfigure KWin"), sysButtonsBox);
    m_sysReconfigureButton->setObjectName(QStringLiteral("sysReconfigureButton"));
    connect(m_sysReconfigureButton, &QPushButton::clicked, this, &SettingsWindow::triggerKwinReconfigure);

    m_sysReloadButton = new QPushButton(i18n("Reload Config"), sysButtonsBox);
    m_sysReloadButton->setObjectName(QStringLiteral("sysReloadButton"));
    connect(m_sysReloadButton, &QPushButton::clicked, this, [this]() {
        loadFromDisk();
        refreshCompositorStatus();
    });

    m_sysThemeButton = new QPushButton(i18n("KDE Cursors…"), sysButtonsBox);
    m_sysThemeButton->setObjectName(QStringLiteral("sysThemeButton"));
    m_sysThemeButton->setToolTip(i18n("Configure pointer theme (such as optional Bibata Original Ice) and base cursor size in KDE System Settings."));
    connect(m_sysThemeButton, &QPushButton::clicked, this, &SettingsWindow::openCursorThemeSettings);

    for (QPushButton *btn : {m_sysEnableButton, m_sysReconfigureButton, m_sysReloadButton, m_sysThemeButton}) {
        markJoined(btn);
        btn->setCursor(Qt::PointingHandCursor);
        m_sysButtonStrip->addWidget(btn, 1);
    }
    kwin.body->addWidget(sysButtonsBox);

    m_sysThemeStatusLabel = makeBodyHint(QString(), kwin.card);
    m_sysThemeStatusLabel->setVisible(false);
    kwin.body->addWidget(m_sysThemeStatusLabel);
    layout->addWidget(kwin.card);

    // Section 2: Active GPU shader pipeline
    Section pipeline = makeSection(QStringLiteral("pipelineCard"), i18n("Active GPU Shader Pipeline"), page, false);
    m_pipelinePassPill = addSectionMeta(pipeline);
    pipeline.body->setContentsMargins(0, 0, 0, 8);

    auto *stageGridBox = makeJoinedGroup(QStringLiteral("pipelineStageStrip"), pipeline.card);
    m_pipelineStageGrid = makeJoinedGrid(stageGridBox, true);
    m_pipelineStageGrid->setContentsMargins(0, 0, 0, 1);
    const std::array<QString, 4> stageTitles = {{
        i18n("1 · CAPTURE"),
        i18n("2 · ANALYZE"),
        i18n("3 · COLORIZE"),
        i18n("4 · COMPOSITE"),
    }};
    QFont stepTitleFont = font();
    stepTitleFont.setPointSizeF(std::max(7.0, stepTitleFont.pointSizeF() - 2.0));
    stepTitleFont.setBold(true);
    QFont stepValueFont = font();
    stepValueFont.setPointSizeF(std::max(8.0, stepValueFont.pointSizeF() - 1.0));
    stepValueFont.setBold(true);

    for (size_t i = 0; i < 4; ++i) {
        auto *stageBox = new QFrame(stageGridBox);
        stageBox->setObjectName(QStringLiteral("pipelineStage_%1").arg(int(i)));
        stageBox->setProperty("pipelineStage", true);
        stageBox->setProperty("stageActive", true);
        stageBox->setFrameShape(QFrame::NoFrame);
        auto *stageBoxLayout = new QVBoxLayout(stageBox);
        stageBoxLayout->setContentsMargins(TextInset, 5, 6, 6);
        stageBoxLayout->setSpacing(1);

        auto *stepLbl = new QLabel(stageTitles[i], stageBox);
        stepLbl->setProperty("stageStepTitle", true);
        stepLbl->setFont(stepTitleFont);
        auto *valLbl = new ElidedLabel(Qt::ElideRight, stageBox);
        valLbl->setFont(stepValueFont);
        valLbl->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);

        stageBoxLayout->addWidget(stepLbl);
        stageBoxLayout->addWidget(valLbl);
        m_pipelineStageCards[i] = stageBox;
        m_pipelineStageValues[i] = valLbl;
    }
    {
        QVector<QWidget *> stages;
        for (QFrame *stage : m_pipelineStageCards) {
            stages.append(stage);
        }
        reflowGrid(m_pipelineStageGrid, stages, 4);
    }
    pipeline.body->addWidget(stageGridBox);

    m_pipelineFlowLabel = new QLabel(pipeline.card);
    m_pipelineFlowLabel->setObjectName(QStringLiteral("pipelineFlowLabel"));
    m_pipelineFlowLabel->setWordWrap(true);
    m_pipelineFlowLabel->setContentsMargins(TextInset, 0, TextInset, 0);
    m_pipelineFlowLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    QFont monoFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    monoFont.setPointSizeF(std::max(8.0, monoFont.pointSizeF() - 1.0));
    m_pipelineFlowLabel->setFont(monoFont);
    m_pipelineFlowLabel->setProperty("mutedText", true);
    m_pipelineFlowLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    pipeline.body->addWidget(m_pipelineFlowLabel);

    pipeline.body->addWidget(makeBodyHint(
        i18n("SDR/sRGB GPU compositing · Zero CPU readback · Fails closed cleanly."),
        pipeline.card));
    layout->addWidget(pipeline.card);

    // Section 3: Config snippet & CLI shortcut (CLI strip above the snippet)
    Section ini = makeSection(QStringLiteral("iniExportCard"), i18n("Config Snippet & CLI"), page, false);
    ini.barLayout->addStretch(1);
    m_importIniButton = new QPushButton(i18n("Import…"));
    m_importIniButton->setObjectName(QStringLiteral("importIniButton"));
    m_importIniButton->setToolTip(i18n("Paste an [Effect-adaptivecursor] INI snippet to apply its settings."));
    connect(m_importIniButton, &QPushButton::clicked, this, &SettingsWindow::openImportIniDialog);
    m_copyIniButton = new QPushButton(i18n("Copy Snippet"));
    m_copyIniButton->setObjectName(QStringLiteral("copyIniButton"));
    connect(m_copyIniButton, &QPushButton::clicked, this, &SettingsWindow::copyIniSnippet);
    addBarTiles(ini.barLayout, ini.bar, QStringLiteral("iniBarTiles"), {m_importIniButton, m_copyIniButton}, "band");
    ini.body->setContentsMargins(0, 0, 0, 0);
    ini.body->setSpacing(0);

    auto *cliBar = new QFrame(ini.card);
    cliBar->setObjectName(QStringLiteral("cliShortcutBar"));
    cliBar->setFrameShape(QFrame::NoFrame);
    cliBar->setMinimumHeight(32);
    auto *cliBarLayout = new QHBoxLayout(cliBar);
    cliBarLayout->setContentsMargins(TextInset, 0, 0, 0);
    cliBarLayout->setSpacing(8);

    auto *cliCmdLabel = new QLabel(QStringLiteral("adaptivecursor-settings --toggle"), cliBar);
    cliCmdLabel->setFont(monoFont);
    cliCmdLabel->setTextFormat(Qt::PlainText);
    cliCmdLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    cliCmdLabel->setToolTip(cliCmdLabel->text());
    cliCmdLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_cliHintLabel = makeMutedHint(i18n("KDE Global Shortcut"), cliBar);
    m_cliHintLabel->setWordWrap(false);

    m_copyCliButton = new QPushButton(i18n("Copy CLI"));
    m_copyCliButton->setObjectName(QStringLiteral("copyCliButton"));
    m_copyCliButton->setToolTip(i18n("Copy CLI toggle command to clipboard."));
    connect(m_copyCliButton, &QPushButton::clicked, this, [this]() {
        if (QClipboard *cb = QGuiApplication::clipboard()) {
            cb->setText(QStringLiteral("adaptivecursor-settings --toggle"));
        }
        m_copyCliButton->setText(i18n("✓ Copied"));
        QTimer::singleShot(1400, this, [this]() {
            if (m_copyCliButton) {
                m_copyCliButton->setText(i18n("Copy CLI"));
            }
        });
    });

    cliBarLayout->addWidget(cliCmdLabel);
    cliBarLayout->addWidget(m_cliHintLabel);
    cliBarLayout->addStretch(1);
    addBarTiles(cliBarLayout, cliBar, QStringLiteral("cliBarTiles"), {m_copyCliButton}, "base");
    ini.body->addWidget(cliBar);

    m_iniExportEdit = new QPlainTextEdit(ini.card);
    m_iniExportEdit->setObjectName(QStringLiteral("iniExportEdit"));
    m_iniExportEdit->setReadOnly(true);
    m_iniExportEdit->setFont(monoFont);
    m_iniExportEdit->setMinimumHeight(84);
    m_iniExportEdit->setMaximumHeight(104);
    m_iniExportEdit->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    ini.body->addWidget(m_iniExportEdit);
    ini.body->addStretch(1);

    layout->addWidget(ini.card, 1);

    scroll->setWidget(page);
    return scroll;
}

void SettingsWindow::applyPaletteStyling()
{
    // Widgets inherit the application palette; read it from there because a
    // window's own palette may only refresh once the new sheet is polished.
    const QPalette pal = qApp ? qApp->palette() : palette();
    const QColor window = pal.color(QPalette::Window);
    const QColor windowText = pal.color(QPalette::WindowText);
    const bool dark = window.lightness() < 128;

    const QString muted = blendColors(window, windowText, dark ? 0.74 : 0.68).name();
    const QString band = blendColors(window, windowText, dark ? 0.045 : 0.035).name();
    const QString hover = blendColors(pal.color(QPalette::Button), windowText, dark ? 0.09 : 0.07).name();
    const QString accentHover = blendColors(pal.color(QPalette::Highlight), windowText, 0.12).name();
    const QString strongLine = blendColors(window, windowText, 0.38).name();

    // Color roles on neutral black/white surfaces:
    //  - blue (palette Highlight): action buttons (tinted), primary actions and
    //    toggles that are on (solid), sliders, focus, navigation;
    //  - purple: exclusive options (segments, chips, profile cards, combo lists).
    const QColor button = pal.color(QPalette::Button);
    const QColor accent = pal.color(QPalette::Highlight);
    const QColor actionHoverColor = blendColors(button, accent, dark ? 0.36 : 0.20);
    const QString action = blendColors(button, accent, dark ? 0.24 : 0.12).name();
    const QString actionHover = actionHoverColor.name();
    const QString actionPressed = blendColors(button, accent, dark ? 0.48 : 0.30).name();
    const QString actionText =
        readableOn(blendColors(windowText, accent, dark ? 0.18 : 0.72), actionHoverColor, windowText).name();
    const QString actionLine = blendColors(pal.color(QPalette::Mid), accent, 0.5).name();
    const QColor optionColor = dark ? QColor(0x7e, 0x4f, 0xf0) : QColor(0x7c, 0x3a, 0xed);
    const QColor optionTextColor = Qt::white;
    const QString option = optionColor.name();
    const QString optionText = optionTextColor.name();
    const QString optionHover = (dark ? QColor(0x8f, 0x66, 0xf5) : QColor(0x6d, 0x28, 0xd9)).name();
    const QString optionSoft = blendColors(button, optionColor, dark ? 0.22 : 0.10).name();
    const QString optionMuted = blendColors(window, optionColor, dark ? 0.30 : 0.20).name();
    const QString optionLine = (dark ? QColor(0xa7, 0x8b, 0xfa) : optionColor).name();
    // Flat chevrons replace the base style's boxed arrow buttons.
    const QString buttonTone = pal.color(QPalette::Button).lightness() < 128 ? QStringLiteral("light") : QStringLiteral("dark");
    const QString baseTone = pal.color(QPalette::Base).lightness() < 128 ? QStringLiteral("light") : QStringLiteral("dark");

    // Every surface uses sharp 90° corners; hairlines come from palette(mid).
    QString sheet = QStringLiteral(
        "QWidget#studioCentral { background-color: palette(window); color: palette(window-text); }"
        "QScrollArea { background: transparent; border: none; }"
        "QSplitter#studioBodySplitter::handle { background-color: transparent; }"
        "QSplitter#studioBodySplitter::handle:horizontal {"
        "  background: qlineargradient(x1:0, y1:0, x2:1, y2:0,"
        "    stop:0 transparent, stop:0.33 transparent, stop:0.34 palette(mid),"
        "    stop:0.66 palette(mid), stop:0.67 transparent, stop:1 transparent); }"
        "QSplitter#studioBodySplitter::handle:vertical {"
        "  background: qlineargradient(x1:0, y1:0, x2:0, y2:1,"
        "    stop:0 transparent, stop:0.33 transparent, stop:0.34 palette(mid),"
        "    stop:0.66 palette(mid), stop:0.67 transparent, stop:1 transparent); }"
        "QSplitter#studioBodySplitter::handle:hover, QSplitter#studioBodySplitter::handle:pressed {"
        "  background: palette(highlight); }"

        "QLabel { color: palette(window-text); }"
        "QLabel[mutedText=\"true\"] { color: @MUTED@; }"

        // Bands, section bars, cards, joined groups
        "QFrame#studioHeaderBar { background-color: palette(window); border: none;"
        "  border-bottom: 1px solid palette(mid); }"
        "QFrame[bandBar=\"true\"] { background-color: @BAND@; border: none;"
        "  border-bottom: 1px solid palette(mid); }"
        "QFrame[sectionBar=\"true\"] { background-color: @BAND@; border: none;"
        "  border-top: 1px solid palette(mid); border-bottom: 1px solid palette(mid); }"
        "QFrame[sectionBar=\"true\"][firstSection=\"true\"] { border-top: none; }"
        "QFrame[footerRow=\"true\"] { background-color: @BAND@; border: none;"
        "  border-top: 1px solid palette(mid); }"
        "QFrame[studioCard=\"true\"] { background-color: transparent; border: none; }"
        "QFrame[joinedGroup=\"true\"] { background-color: palette(mid); border: none; }"
        "QLabel[cardMetaPill=\"true\"] { color: @MUTED@; background: transparent; border: none;"
        "  font-size: 8.2pt; }"
        "QLabel#headerLogoLabel { background-color: palette(window); border: none;"
        "  border-left: 1px solid palette(mid); }"
        "QLabel#kwinStatusPill { background-color: palette(button); color: palette(button-text);"
        "  border: 1px solid palette(mid); border-radius: 0px; padding: 2px 8px; font-size: 8.4pt; }"
        "QFrame[pipelineStage=\"true\"] { background-color: palette(base); border: none;"
        "  border-top: 2px solid palette(highlight); }"
        "QFrame[pipelineStage=\"true\"][stageActive=\"false\"] { border-top-color: palette(mid); }"
        "QLabel[stageStepTitle=\"true\"] { color: @MUTED@; }"
        "QFrame#cliShortcutBar { background-color: palette(base); border: none;"
        "  border-bottom: 1px solid palette(mid); }"

        // Buttons. Actions: blue-tinted. Options: purple when chosen. Toggles and
        // primary actions: solid blue. Rule order matters for equal specificity.
        "QPushButton { border: 1px solid @ACTIONLINE@; border-radius: 0px;"
        "  background-color: @ACTION@; color: @ACTIONTEXT@;"
        "  padding: 4px 12px; min-height: 18px; }"
        "QPushButton:hover { background-color: @ACTIONHOVER@; }"
        "QPushButton:pressed { background-color: @ACTIONPRESSED@; }"
        "QPushButton:checked { background-color: palette(highlight); color: palette(highlighted-text);"
        "  border-color: palette(highlight); }"
        "QPushButton:disabled { color: @MUTED@; background-color: palette(window); border-color: palette(mid); }"
        "QPushButton[joinedItem=\"true\"] { border: none; padding: 4px 10px; }"
        "QPushButton[tile] { border: none; border-radius: 0px; padding: 0px 14px; min-height: 26px; }"
        "QPushButton[tile]:disabled { background-color: palette(window); color: @MUTED@; }"

        "QPushButton[optionChoice=\"true\"] { background-color: palette(button); color: palette(button-text); }"
        "QPushButton[optionChoice=\"true\"]:hover { background-color: @OPTIONSOFT@; }"
        "QPushButton[optionChoice=\"true\"]:checked { background-color: @OPTION@; color: @OPTIONTEXT@;"
        "  font-weight: 600; }"
        "QPushButton[optionChoice=\"true\"]:checked:hover { background-color: @OPTIONHOVER@; }"
        "QPushButton[optionChoice=\"true\"]:disabled { background-color: palette(window); color: @MUTED@; }"
        "QPushButton[optionChoice=\"true\"]:checked:disabled { background-color: @OPTIONMUTED@; color: @MUTED@; }"

        "QPushButton[toggleButton=\"true\"] { background-color: palette(window); color: palette(window-text); }"
        "QPushButton[toggleButton=\"true\"]:hover { background-color: @HOVER@; }"
        "QPushButton[toggleButton=\"true\"]:checked { background-color: palette(highlight);"
        "  color: palette(highlighted-text); font-weight: 600; }"
        "QPushButton[toggleButton=\"true\"]:checked:hover { background-color: @ACCENTHOVER@; }"

        "QPushButton[segmentedTab=\"true\"] { border: none; border-bottom: 2px solid transparent;"
        "  border-radius: 0px; padding: 0px 10px; background: transparent; color: @MUTED@;"
        "  font-weight: 600; min-height: 26px; }"
        "QPushButton[segmentedTab=\"true\"]:hover { color: palette(window-text); background-color: @HOVER@; }"
        "QPushButton[segmentedTab=\"true\"]:checked { color: palette(window-text); background: transparent;"
        "  border-bottom: 2px solid palette(highlight); }"

        "QPushButton[primaryAction=\"true\"] { background-color: palette(highlight);"
        "  color: palette(highlighted-text); border-color: palette(highlight); font-weight: 600; }"
        "QPushButton[primaryAction=\"true\"]:hover { background-color: @ACCENTHOVER@; }"
        "QPushButton[primaryAction=\"true\"]:disabled { background-color: palette(window); color: @MUTED@;"
        "  border-color: palette(mid); }"

        // Inputs
        "QComboBox { border: 1px solid palette(mid); border-radius: 0px;"
        "  background-color: palette(button); color: palette(button-text);"
        "  padding: 3px 8px; min-height: 20px; }"
        "QComboBox:hover, QComboBox:focus { border-color: @OPTIONLINE@; }"
        "QComboBox:disabled { color: @MUTED@; background-color: palette(window); }"
        "QComboBox::drop-down { subcontrol-origin: padding; subcontrol-position: center right;"
        "  width: 20px; border: none; background: transparent; }"
        "QComboBox::down-arrow { image: url(:/adaptivecursor/ui/chevron-down-@BTNTONE@.svg); width: 10px; height: 6px; }"
        "QComboBox::down-arrow:disabled { image: url(:/adaptivecursor/ui/chevron-down-muted.svg); }"
        "QComboBox[joinedItem=\"true\"] { border: none; }"
        "QComboBox[joinedItem=\"true\"]:hover { background-color: @OPTIONSOFT@; }"
        "QComboBox QAbstractItemView { border: 1px solid palette(mid); border-radius: 0px;"
        "  background-color: palette(base); color: palette(text); outline: none;"
        "  selection-background-color: @OPTION@; selection-color: @OPTIONTEXT@; }"
        "QAbstractSpinBox { border: 1px solid palette(mid); border-radius: 0px;"
        "  background-color: palette(base); color: palette(text); padding: 2px 4px; min-height: 20px; }"
        "QAbstractSpinBox:hover, QAbstractSpinBox:focus { border-color: palette(highlight); }"
        "QAbstractSpinBox:disabled { color: @MUTED@; background-color: palette(window); }"
        "QAbstractSpinBox::up-button, QAbstractSpinBox::down-button { subcontrol-origin: border;"
        "  width: 20px; border: none; border-left: 1px solid palette(mid); background: transparent; }"
        "QAbstractSpinBox::up-button { subcontrol-position: top right; }"
        "QAbstractSpinBox::down-button { subcontrol-position: bottom right; }"
        "QAbstractSpinBox::up-button:hover, QAbstractSpinBox::down-button:hover { background-color: @HOVER@; }"
        "QAbstractSpinBox::up-arrow { image: url(:/adaptivecursor/ui/chevron-up-@BASETONE@.svg); width: 9px; height: 5px; }"
        "QAbstractSpinBox::down-arrow { image: url(:/adaptivecursor/ui/chevron-down-@BASETONE@.svg); width: 9px; height: 5px; }"
        "QAbstractSpinBox::up-arrow:disabled, QAbstractSpinBox::up-arrow:off {"
        "  image: url(:/adaptivecursor/ui/chevron-up-muted.svg); }"
        "QAbstractSpinBox::down-arrow:disabled, QAbstractSpinBox::down-arrow:off {"
        "  image: url(:/adaptivecursor/ui/chevron-down-muted.svg); }"
        "QLineEdit, QPlainTextEdit, QTextEdit { border: 1px solid palette(mid); border-radius: 0px;"
        "  background-color: palette(base); color: palette(text); }"
        "QLineEdit:focus, QPlainTextEdit:focus, QTextEdit:focus { border-color: palette(highlight); }"
        "QPlainTextEdit#iniExportEdit { border: none; border-bottom: 1px solid palette(mid); padding: 2px 4px; }"
        "QSlider { min-height: 22px; background: transparent; }"
        "QSlider::groove:horizontal { height: 4px; margin: 0px; border: none; background: palette(mid); }"
        "QSlider::sub-page:horizontal { background: palette(highlight); }"
        "QSlider::add-page:horizontal { background: palette(mid); }"
        "QSlider::handle:horizontal { width: 8px; margin: -8px 0px; border: none; border-radius: 0px;"
        "  background: palette(window-text); }"
        "QSlider::handle:horizontal:hover, QSlider::handle:horizontal:pressed { background: palette(highlight); }"
        "QSlider::sub-page:horizontal:disabled { background: @STRONGLINE@; }"
        "QSlider::handle:horizontal:disabled { background: @STRONGLINE@; }"

        // Scrollbars, menus
        "QScrollBar:vertical { background: transparent; width: 8px; margin: 0px; border: none; }"
        "QScrollBar:horizontal { background: transparent; height: 8px; margin: 0px; border: none; }"
        "QScrollBar::handle:vertical { background: palette(mid); min-height: 28px; border: none; border-radius: 0px; }"
        "QScrollBar::handle:horizontal { background: palette(mid); min-width: 28px; border: none; border-radius: 0px; }"
        "QScrollBar::handle:hover, QScrollBar::handle:pressed { background: @STRONGLINE@; }"
        "QScrollBar::add-line, QScrollBar::sub-line { width: 0px; height: 0px; border: none; background: none; }"
        "QScrollBar::add-page, QScrollBar::sub-page { background: none; }"
        "QMenu { background-color: palette(base); color: palette(text); border: 1px solid palette(mid);"
        "  border-radius: 0px; padding: 2px 0px; }"
        "QMenu::item { padding: 4px 22px 4px 12px; background: transparent; }"
        "QMenu::item:selected { background-color: palette(highlight); color: palette(highlighted-text); }"
        "QMenu::item:disabled { color: @MUTED@; }"
        "QMenu::separator { height: 1px; margin: 3px 0px; background: palette(mid); }");
    // Longer tokens first so no token is a prefix-match of another.
    sheet.replace(QLatin1String("@ACTIONPRESSED@"), actionPressed)
        .replace(QLatin1String("@ACTIONHOVER@"), actionHover)
        .replace(QLatin1String("@ACTIONTEXT@"), actionText)
        .replace(QLatin1String("@ACTIONLINE@"), actionLine)
        .replace(QLatin1String("@ACTION@"), action)
        .replace(QLatin1String("@OPTIONHOVER@"), optionHover)
        .replace(QLatin1String("@OPTIONSOFT@"), optionSoft)
        .replace(QLatin1String("@OPTIONMUTED@"), optionMuted)
        .replace(QLatin1String("@OPTIONLINE@"), optionLine)
        .replace(QLatin1String("@OPTIONTEXT@"), optionText)
        .replace(QLatin1String("@OPTION@"), option)
        .replace(QLatin1String("@MUTED@"), muted)
        .replace(QLatin1String("@BAND@"), band)
        .replace(QLatin1String("@HOVER@"), hover)
        .replace(QLatin1String("@ACCENTHOVER@"), accentHover)
        .replace(QLatin1String("@STRONGLINE@"), strongLine)
        .replace(QLatin1String("@BTNTONE@"), buttonTone)
        .replace(QLatin1String("@BASETONE@"), baseTone);
    setStyleSheet(sheet);

    // Tooltips are top-level popups that only honour the application sheet.
    if (qApp) {
        const QString tooltipRule = QStringLiteral(
            "QToolTip { border: 1px solid palette(mid); border-radius: 0px;"
            " background-color: palette(tool-tip-base); color: palette(tool-tip-text); padding: 3px 6px; }");
        if (qApp->styleSheet() != tooltipRule) {
            qApp->setStyleSheet(tooltipRule);
        }
    }

    if (style()) {
        style()->unpolish(this);
        style()->polish(this);
    }
    const auto allWidgets = findChildren<QWidget *>();
    for (QWidget *w : allWidgets) {
        if (w->style()) {
            w->style()->unpolish(w);
            w->style()->polish(w);
        }
    }
    // Quick profile cards are custom-painted options: same purple selection.
    for (ProfileCard *card : {m_smartCard, m_compactCard, m_exactCard, m_nativeCard}) {
        if (card) {
            card->setSelectionColors(optionColor, optionTextColor);
        }
    }
    harmonizeFieldMetrics();
}

void SettingsWindow::loadFromDisk()
{
    m_liveApplyTimer->stop();
    m_state = readConfigState();
    m_savedState = m_state;
    m_lastKwinrcBytes = readFileBytes(m_watchedKwinrcPath);
    m_pendingExternalReload = false;
    refreshUserProfilesCombo();
    applyStateToWidgets(m_state);
    updateActionButtons();
}

bool SettingsWindow::saveAndApply()
{
    m_liveApplyTimer->stop();
    if (m_state.renderMode == 0) {
        const CursorSettingsState previousDiskState = readConfigState();
        if (previousDiskState.renderMode != 0) {
            auto appConfig = KSharedConfig::openConfig(QStringLiteral("adaptivecursorrc"));
            appConfig->reparseConfiguration();
            KConfigGroup backupGroup(appConfig, QStringLiteral("ToggleBackup"));
            writeCursorSettingsToGroup(backupGroup, previousDiskState);
            appConfig->sync();
        }
    }
    writeConfigState(m_state);
    m_lastKwinrcBytes = readFileBytes(m_watchedKwinrcPath);
    m_pendingExternalReload = false;
    ensureKwinrcWatched();
    m_savedState = m_state;
    triggerKwinReconfigure();
    updateActionButtons();
    refreshCompositorStatus();
    return true;
}

void SettingsWindow::revertChanges()
{
    m_liveApplyTimer->stop();
    m_state = m_savedState;
    applyStateToWidgets(m_state);
    if (m_liveApply) {
        saveAndApply();
    } else {
        updateActionButtons();
        flushPendingExternalReload();
    }
}

void SettingsWindow::restoreDefaults()
{
    m_state = namedPresetState(AdaptiveRecommendedPresetIndex).value_or(CursorSettingsState{});
    applyStateToWidgets(m_state);
    commitPendingChange();
}

void SettingsWindow::applyNamedPreset(int presetIndex)
{
    if (presetIndex == CustomPresetIndex) {
        m_state.preset = CustomPresetIndex;
        syncDerivedUi();
        return;
    }
    if (const auto preset = namedPresetState(presetIndex)) {
        m_state = *preset;
        applyStateToWidgets(m_state);
    }
}

void SettingsWindow::onIndividualControlChanged()
{
    if (m_state.preset != CustomPresetIndex) {
        m_state.preset = CustomPresetIndex;
    }
    applyStateToWidgets(m_state);
    commitPendingChange();
}

void SettingsWindow::commitPendingChange()
{
    updateActionButtons();
    if (!hasUnsavedChanges()) {
        m_liveApplyTimer->stop();
        flushPendingExternalReload();
        return;
    }
    if (m_liveApply) {
        m_applyButton->setText(i18n("Syncing…"));
        m_liveApplyTimer->start();
    }
}

void SettingsWindow::applyStateToWidgets(const CursorSettingsState &state)
{
    m_updatingWidgets = true;
    const QSignalBlocker bPreset(m_presetCombo);
    const QSignalBlocker bUserProfile(m_userProfileCombo);
    const QSignalBlocker bRender(m_renderModeCombo);
    const QSignalBlocker bOutline(m_outlineStyleCombo);
    const QSignalBlocker bWidthSlider(m_outlineWidthSlider);
    const QSignalBlocker bWidthSpin(m_outlineWidthSpin);
    const QSignalBlocker bRadiusSlider(m_regionalRadiusSlider);
    const QSignalBlocker bRadiusSpin(m_regionalRadiusSpin);
    const QSignalBlocker bHystSlider(m_hysteresisSlider);
    const QSignalBlocker bHyst(m_hysteresisSpin);
    const QSignalBlocker bContrastSlider(m_minContrastSlider);
    const QSignalBlocker bContrastSpin(m_minContrastSpin);
    const QSignalBlocker bInvSlider(m_inversionStrengthSlider);
    const QSignalBlocker bInvSpin(m_inversionStrengthSpin);
    const QSignalBlocker bTransSlider(m_transitionSoftnessSlider);
    const QSignalBlocker bTrans(m_transitionSoftnessSpin);
    const QSignalBlocker bAdaptThreshSlider(m_adaptiveThresholdSlider);
    const QSignalBlocker bAdaptThresh(m_adaptiveThresholdSpin);
    const QSignalBlocker bAdaptSoftSlider(m_adaptiveSoftnessSlider);
    const QSignalBlocker bAdaptSoft(m_adaptiveSoftnessSpin);
    const QSignalBlocker bAutoCompSlider(m_autoComplexitySlider);
    const QSignalBlocker bAutoComp(m_autoComplexitySpin);

    const auto syncDoubleSpinBox = [](QDoubleSpinBox *spin, double target) {
        if (!qFuzzyCompare(spin->value() + 1.0, target + 1.0)) {
            spin->setValue(target);
        }
    };

    m_presetCombo->setCurrentIndex(std::clamp(state.preset, 0, 6));
    if (auto *shapeBtn = m_shapeGroup->button(state.geometryMode == 1 ? 1 : 0)) {
        shapeBtn->setChecked(true);
    }
    m_renderModeCombo->setCurrentIndex(std::clamp(state.renderMode, 0, 4));
    m_outlineStyleCombo->setCurrentIndex(std::clamp(state.outlineStyle, 0, 7));
    m_outlineWidthSlider->setValue(qRound(state.outlineWidth * 4.0));
    syncDoubleSpinBox(m_outlineWidthSpin, state.outlineWidth);
    for (QPushButton *chip : std::as_const(m_thicknessChips)) {
        const QSignalBlocker bChip(chip);
        const double chipVal = chip->property("thicknessValue").toDouble();
        chip->setChecked(std::abs(state.outlineWidth - chipVal) < 0.005);
    }

    if (auto *granBtn = m_granularityGroup->button(std::clamp(state.decisionGranularity, 0, 3))) {
        granBtn->setChecked(true);
    }
    m_regionalRadiusSlider->setValue(qRound(state.regionalRadius * 10.0));
    syncDoubleSpinBox(m_regionalRadiusSpin, state.regionalRadius);
    m_hysteresisSlider->setValue(qRound(state.decisionHysteresis * 1000.0));
    syncDoubleSpinBox(m_hysteresisSpin, state.decisionHysteresis);
    m_minContrastSlider->setValue(qRound(state.minimumContrast * 100.0));
    syncDoubleSpinBox(m_minContrastSpin, state.minimumContrast);
    m_inversionStrengthSlider->setValue(qRound(state.inversionStrength * 100.0));
    syncDoubleSpinBox(m_inversionStrengthSpin, state.inversionStrength);
    m_transitionSoftnessSlider->setValue(qRound(state.transitionSoftness * 100.0));
    syncDoubleSpinBox(m_transitionSoftnessSpin, state.transitionSoftness);
    m_adaptiveThresholdSlider->setValue(qRound(state.adaptiveThreshold * 1000.0));
    syncDoubleSpinBox(m_adaptiveThresholdSpin, state.adaptiveThreshold);
    m_adaptiveSoftnessSlider->setValue(qRound(state.adaptiveSoftness * 100.0));
    syncDoubleSpinBox(m_adaptiveSoftnessSpin, state.adaptiveSoftness);
    m_autoComplexitySlider->setValue(qRound(state.automaticComplexityThreshold * 100.0));
    syncDoubleSpinBox(m_autoComplexitySpin, state.automaticComplexityThreshold);

    m_updatingWidgets = false;
    syncDerivedUi();
}

void SettingsWindow::syncDerivedUi()
{
    m_preview->setConfiguration(
        m_state.geometryMode,
        m_state.renderMode,
        m_state.outlineStyle,
        m_state.outlineWidth,
        m_state.decisionGranularity,
        m_state.minimumContrast,
        m_state.inversionStrength);
    m_preview->setAdvancedConfiguration(
        m_state.regionalRadius,
        m_state.decisionHysteresis,
        m_state.adaptiveThreshold,
        m_state.adaptiveSoftness,
        m_state.transitionSoftness,
        m_state.automaticComplexityThreshold);

    const bool isCompact = isCompactRecommended(m_state);
    const bool isNative = isNativePassthrough(m_state);
    m_smartCard->setChecked(m_state.preset == SmartContrastPresetIndex && !isNative);
    m_compactCard->setChecked(isCompact);
    m_exactCard->setChecked(m_state.preset == ExactInversionPresetIndex && !isNative);
    m_nativeCard->setChecked(isNative);

    m_contrastScope->setState(m_state);
    syncUserProfileSelection();
    updateStageBadge();
    updateContextualEnablement();
    updatePipelineAndIniExport();
}

void SettingsWindow::updateContextualEnablement()
{
    const bool active = m_state.renderMode != 0;
    const bool hasEdge = active && m_state.outlineStyle != 4;
    const bool usesAnalysis = active
        && (m_state.renderMode == 2 || m_state.renderMode == 4
            || m_state.outlineStyle == 5 || m_state.outlineStyle == 7);
    const bool usesRegional = usesAnalysis
        && (m_state.decisionGranularity == 1 || m_state.decisionGranularity == 3);
    const bool usesAuto = usesAnalysis && m_state.decisionGranularity == 3;
    const bool usesSolver = active && (m_state.renderMode == 3 || m_state.renderMode == 4);
    const bool usesInversion = active && m_state.renderMode != 2;
    const bool usesThreshold = usesAnalysis || (hasEdge && m_state.outlineStyle == 0);
    const bool usesAdaptiveSoftness = hasEdge && m_state.outlineStyle == 0;

    m_shapeNativeButton->setEnabled(active);
    m_shapeMinimalButton->setEnabled(active);
    m_outlineStyleCombo->setEnabled(active);
    m_outlineWidthSlider->setEnabled(hasEdge);
    m_outlineWidthSpin->setEnabled(hasEdge);
    for (QPushButton *chip : std::as_const(m_thicknessChips)) {
        chip->setEnabled(hasEdge);
    }

    m_granularityPerPixelBtn->setEnabled(active);
    m_granularityRegionalBtn->setEnabled(active);
    m_granularityWholeBtn->setEnabled(active);
    m_granularityAutoBtn->setEnabled(active);
    m_regionalRadiusSlider->setEnabled(usesRegional);
    m_regionalRadiusSpin->setEnabled(usesRegional);
    m_hysteresisSlider->setEnabled(usesAnalysis);
    m_hysteresisSpin->setEnabled(usesAnalysis);
    m_autoComplexitySlider->setEnabled(usesAuto);
    m_autoComplexitySpin->setEnabled(usesAuto);
    m_minContrastSlider->setEnabled(usesSolver);
    m_minContrastSpin->setEnabled(usesSolver);
    m_transitionSoftnessSlider->setEnabled(m_state.renderMode == 3);
    m_transitionSoftnessSpin->setEnabled(m_state.renderMode == 3);
    m_inversionStrengthSlider->setEnabled(usesInversion);
    m_inversionStrengthSpin->setEnabled(usesInversion);
    m_adaptiveThresholdSlider->setEnabled(usesThreshold);
    m_adaptiveThresholdSpin->setEnabled(usesThreshold);
    m_adaptiveSoftnessSlider->setEnabled(usesAdaptiveSoftness);
    m_adaptiveSoftnessSpin->setEnabled(usesAdaptiveSoftness);
}

void SettingsWindow::setupShortcuts()
{
    const auto bindTab = [&](const QKeySequence &seq, int idx) {
        auto *sc = new QShortcut(seq, this);
        connect(sc, &QShortcut::activated, this, [this, idx]() {
            if (auto *btn = m_tabGroup->button(idx)) {
                btn->click();
            }
        });
    };
    bindTab(QKeySequence(Qt::CTRL | Qt::Key_1), 0);
    bindTab(QKeySequence(Qt::CTRL | Qt::Key_2), 1);
    bindTab(QKeySequence(Qt::CTRL | Qt::Key_3), 2);

    const auto bindClick = [&](const QKeySequence &seq, QAbstractButton *btn) {
        auto *sc = new QShortcut(seq, this);
        connect(sc, &QShortcut::activated, btn, &QAbstractButton::click);
    };
    bindClick(QKeySequence(Qt::ALT | Qt::Key_1), m_smartCard);
    bindClick(QKeySequence(Qt::ALT | Qt::Key_2), m_compactCard);
    bindClick(QKeySequence(Qt::ALT | Qt::Key_3), m_exactCard);
    bindClick(QKeySequence(Qt::ALT | Qt::Key_4), m_nativeCard);
    bindClick(QKeySequence(Qt::ALT | Qt::Key_N), m_nativeCard);
    bindClick(QKeySequence(Qt::CTRL | Qt::Key_S), m_applyButton);
    bindClick(QKeySequence(Qt::CTRL | Qt::Key_Z), m_revertButton);
    bindClick(QKeySequence(Qt::CTRL | Qt::Key_T), m_themeModeButton);
}

void SettingsWindow::updatePipelineAndIniExport()
{
    const bool native = isNativePassthrough(m_state);
    QStringList passes;
    std::array<QString, 4> stageValues;
    std::array<QString, 4> stageTooltips;
    std::array<bool, 4> stageActive = {true, true, true, true};

    if (native) {
        passes << i18n("[0. Hardware/Cursor Plane Passthrough]")
               << i18n("[0 GPU shader passes active]");
        stageValues = {{
            i18n("Bypassed"),
            i18n("Bypassed"),
            i18n("Bypassed"),
            i18n("HW Cursor"),
        }};
        stageTooltips = {{
            i18n("Local background capture FBO is bypassed in Native pass-through."),
            i18n("Background luminance & statistics reduction is bypassed."),
            i18n("Cursor recoloring & perimeter synthesis are bypassed."),
            i18n("Desktop pointer renders directly via the hardware/cursor plane."),
        }};
        stageActive = {false, false, false, true};
        if (m_pipelinePassPill) {
            m_pipelinePassPill->setText(i18n("0 GPU passes · HW Plane"));
        }
    } else {
        passes << i18n("[1. Local BG Capture FBO]");
        stageValues[0] = i18n("Local BG FBO");
        switch (m_state.decisionGranularity) {
        case 1:
            passes << i18n("[2. Regional Stats (r=%1 px, H=%2)]",
                          QString::number(m_state.regionalRadius, 'f', 1),
                          QString::number(m_state.decisionHysteresis, 'f', 3));
            stageValues[1] = i18n("Regional %1 px", QString::number(m_state.regionalRadius, 'f', 1));
            break;
        case 2:
            passes << i18n("[2. Whole-Cursor Reduction]");
            stageValues[1] = i18n("Whole Cursor");
            break;
        case 3:
            passes << i18n("[2. Intelligent Auto (range ≥ %1)]",
                          QString::number(m_state.automaticComplexityThreshold, 'f', 2));
            stageValues[1] = i18n("Auto ≥%1", QString::number(m_state.automaticComplexityThreshold, 'f', 2));
            break;
        default:
            passes << i18n("[2. Per-Pixel Sampling]");
            stageValues[1] = i18n("Per Pixel");
            break;
        }
        const QString geom = m_state.geometryMode == 1
            ? i18n("Minimal Arrow")
            : i18n("Native Shape");
        const QString edge = (m_state.outlineStyle == 4 || m_state.outlineWidth <= 0.0)
            ? i18n("No Edge")
            : i18n("%1 (%2 px)", m_outlineStyleCombo->currentText(), QString::number(m_state.outlineWidth, 'f', 2));
        passes << i18n("[3. %1 + %2]", m_renderModeCombo->currentText(), edge);
        passes << i18n("[4. Premult Composite (%1)]", geom);

        QString shortMode;
        switch (m_state.renderMode) {
        case 1:
            shortMode = i18n("Invert");
            break;
        case 2:
            shortMode = i18n("B/W");
            break;
        case 3:
            shortMode = i18n("Contrast");
            break;
        default:
            shortMode = i18n("Hybrid");
            break;
        }
        const QString shortEdge = (m_state.outlineStyle == 4 || m_state.outlineWidth <= 0.0)
            ? i18n("No edge")
            : i18n("%1 px", QString::number(m_state.outlineWidth, 'f', 2));
        stageValues[2] = QStringLiteral("%1 · %2").arg(shortMode, shortEdge);
        stageValues[3] = geom;
        stageTooltips = {{passes.at(0), passes.at(1), passes.at(2), passes.at(3)}};
        if (m_pipelinePassPill) {
            m_pipelinePassPill->setText(i18n("4 GPU passes · SDR/sRGB"));
        }
    }

    for (size_t i = 0; i < 4; ++i) {
        if (m_pipelineStageValues[i]) {
            m_pipelineStageValues[i]->setText(stageValues[i]);
        }
        if (m_pipelineStageCards[i]) {
            m_pipelineStageCards[i]->setToolTip(stageTooltips[i]);
            if (m_pipelineStageCards[i]->property("stageActive").toBool() != stageActive[i]) {
                m_pipelineStageCards[i]->setProperty("stageActive", stageActive[i]);
                if (m_pipelineStageCards[i]->style()) {
                    m_pipelineStageCards[i]->style()->unpolish(m_pipelineStageCards[i]);
                    m_pipelineStageCards[i]->style()->polish(m_pipelineStageCards[i]);
                }
            }
        }
    }
    m_pipelineFlowLabel->setText(passes.join(QStringLiteral("  →  ")));
    m_iniExportEdit->setPlainText(formatIniSnippet(m_state));
}

void SettingsWindow::refreshUserProfilesCombo()
{
    if (!m_userProfileCombo) {
        return;
    }
    const QString previousSelection = m_userProfileCombo->currentData().toString();
    m_userProfiles = loadUserProfiles();

    const QSignalBlocker blocker(m_userProfileCombo);
    m_userProfileCombo->clear();
    m_userProfileCombo->addItem(i18n("Saved profiles…"));
    for (const NamedUserProfile &profile : std::as_const(m_userProfiles)) {
        m_userProfileCombo->addItem(profile.name, profile.name);
    }

    if (!previousSelection.isEmpty()) {
        for (int i = 1; i < m_userProfileCombo->count(); ++i) {
            if (m_userProfileCombo->itemData(i).toString().compare(previousSelection, Qt::CaseInsensitive) == 0) {
                m_userProfileCombo->setCurrentIndex(i);
                break;
            }
        }
    }
    syncUserProfileSelection();
}

void SettingsWindow::syncUserProfileSelection()
{
    if (!m_userProfileCombo || !m_deleteProfileButton) {
        return;
    }
    const QSignalBlocker blocker(m_userProfileCombo);

    const int currentIdx = m_userProfileCombo->currentIndex();
    if (currentIdx > 0 && currentIdx <= m_userProfiles.size()) {
        const QString currentName = m_userProfileCombo->itemData(currentIdx).toString();
        for (const NamedUserProfile &profile : std::as_const(m_userProfiles)) {
            if (profile.name.compare(currentName, Qt::CaseInsensitive) == 0
                && m_state.equals(profile.state)) {
                m_deleteProfileButton->setEnabled(true);
                return;
            }
        }
    }

    int matchedIdx = 0;
    for (int i = 0; i < m_userProfiles.size(); ++i) {
        if (m_state.equals(m_userProfiles.at(i).state)) {
            matchedIdx = i + 1;
            break;
        }
    }
    m_userProfileCombo->setCurrentIndex(matchedIdx);
    m_deleteProfileButton->setEnabled(matchedIdx > 0);
}

bool SettingsWindow::applyUserProfileByName(const QString &name)
{
    const std::optional<NamedUserProfile> profile = findUserProfile(name);
    if (!profile.has_value()) {
        return false;
    }
    m_state = profile->state;
    applyStateToWidgets(m_state);
    commitPendingChange();
    return true;
}

void SettingsWindow::saveCurrentAsUserProfile()
{
    const CursorSettingsState stateToSave = m_state;
    const QString suggested = (m_userProfileCombo && m_userProfileCombo->currentIndex() > 0)
        ? m_userProfileCombo->currentText()
        : QString();

    m_modalDialogOpen = true;
    bool ok = false;
    const QString rawName = QInputDialog::getText(
        this,
        i18n("Save Custom Profile"),
        i18n("Profile name (usable with --preset <name>):"),
        QLineEdit::Normal,
        suggested,
        &ok);
    if (!ok) {
        m_modalDialogOpen = false;
        flushPendingExternalReload();
        return;
    }

    QString validationError;
    if (!validateUserProfileName(rawName, &validationError)) {
        showPlainMessageBox(this, QMessageBox::Warning, i18n("Cannot Save Profile"), validationError);
        m_modalDialogOpen = false;
        flushPendingExternalReload();
        return;
    }

    if (const std::optional<NamedUserProfile> existing = findUserProfile(rawName)) {
        const int answer = showPlainMessageBox(
            this,
            QMessageBox::Question,
            i18n("Overwrite Profile?"),
            i18n("A profile named '%1' already exists. Overwrite it?", existing->name),
            QMessageBox::Yes | QMessageBox::Cancel,
            QMessageBox::Cancel);
        if (answer != QMessageBox::Yes) {
            m_modalDialogOpen = false;
            flushPendingExternalReload();
            return;
        }
    }

    QString error;
    const bool saved = saveUserProfile(rawName, stateToSave, &error);
    if (!saved) {
        showPlainMessageBox(this, QMessageBox::Warning, i18n("Cannot Save Profile"), error);
        m_modalDialogOpen = false;
        flushPendingExternalReload();
        return;
    }
    m_modalDialogOpen = false;

    refreshUserProfilesCombo();
    const QString trimmed = rawName.trimmed();
    const QSignalBlocker blocker(m_userProfileCombo);
    for (int i = 1; i < m_userProfileCombo->count(); ++i) {
        if (m_userProfileCombo->itemData(i).toString().compare(trimmed, Qt::CaseInsensitive) == 0) {
            m_userProfileCombo->setCurrentIndex(i);
            m_deleteProfileButton->setEnabled(true);
            break;
        }
    }
    updateStageBadge();
    flushPendingExternalReload();
}

void SettingsWindow::deleteSelectedUserProfile()
{
    if (!m_userProfileCombo) {
        return;
    }
    const int idx = m_userProfileCombo->currentIndex();
    if (idx <= 0) {
        return;
    }
    const QString name = m_userProfileCombo->itemData(idx).toString();
    if (name.isEmpty()) {
        return;
    }
    if (!deleteUserProfile(name)) {
        showPlainMessageBox(
            this,
            QMessageBox::Warning,
            i18n("Cannot Delete Profile"),
            i18n("Could not delete profile '%1' from adaptivecursorrc.", name));
        return;
    }
    refreshUserProfilesCombo();
    updateStageBadge();
}

bool SettingsWindow::importIniText(const QString &iniText, QString *error)
{
    CursorSettingsState parsed = kcfgDefaultCursorSettingsState();
    if (!parseIniSnippet(iniText, parsed, error)) {
        return false;
    }
    m_state = parsed;
    applyStateToWidgets(m_state);
    commitPendingChange();
    return true;
}

void SettingsWindow::openImportIniDialog()
{
    m_modalDialogOpen = true;
    QDialog dialog(this);
    dialog.setWindowTitle(i18n("Import kwinrc Snippet"));
    dialog.resize(460, 320);

    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(14, 14, 14, 14);
    layout->setSpacing(10);

    layout->addWidget(makeMutedHint(
        i18n("Paste an [Effect-adaptivecursor] INI snippet exported from Studio or kwinrc:"),
        &dialog));

    auto *edit = new QPlainTextEdit(&dialog);
    edit->setObjectName(QStringLiteral("importIniTextEdit"));
    edit->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    edit->setPlaceholderText(QStringLiteral(
        "[Effect-adaptivecursor]\nPreset=6\nGeometryMode=1\nRenderMode=1\nOutlineStyle=7\nOutlineWidth=1.00"));
    layout->addWidget(edit, 1);

    auto *errLabel = new QLabel(&dialog);
    errLabel->setTextFormat(Qt::PlainText);
    errLabel->setWordWrap(true);
    const bool darkBg = palette().color(QPalette::Window).lightness() < 128;
    errLabel->setStyleSheet(darkBg ? QStringLiteral("color: #f87171;") : QStringLiteral("color: #b91c1c;"));
    errLabel->setVisible(false);
    layout->addWidget(errLabel);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    if (QPushButton *okBtn = buttons->button(QDialogButtonBox::Ok)) {
        okBtn->setText(i18n("Apply"));
    }
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [this, &dialog, edit, errLabel]() {
        QString error;
        if (!importIniText(edit->toPlainText(), &error)) {
            errLabel->setText(error);
            errLabel->setVisible(true);
            return;
        }
        dialog.accept();
    });
    layout->addWidget(buttons);

    dialog.exec();
    m_modalDialogOpen = false;
    flushPendingExternalReload();
}

void SettingsWindow::setupConfigWatcher()
{
    m_watchedConfigDir = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    m_watchedKwinrcPath = m_watchedConfigDir + QStringLiteral("/kwinrc");
    m_lastKwinrcBytes = readFileBytes(m_watchedKwinrcPath);

    m_externalReloadTimer = new QTimer(this);
    m_externalReloadTimer->setSingleShot(true);
    m_externalReloadTimer->setInterval(80);
    connect(m_externalReloadTimer, &QTimer::timeout, this, [this]() {
        ensureKwinrcWatched();
        const QByteArray currentBytes = readFileBytes(m_watchedKwinrcPath);
        if (currentBytes == m_lastKwinrcBytes) {
            return;
        }
        if (m_modalDialogOpen || hasUnsavedChanges() || m_liveApplyTimer->isActive()) {
            m_pendingExternalReload = true;
            return;
        }
        m_lastKwinrcBytes = currentBytes;
        m_pendingExternalReload = false;
        const CursorSettingsState diskState = readConfigState();
        if (!diskState.equals(m_savedState) || !diskState.equals(m_state)) {
            loadFromDisk();
        }
        refreshCompositorStatus();
    });

    m_configWatcher = new QFileSystemWatcher(this);
    if (!m_watchedConfigDir.isEmpty() && QFileInfo::exists(m_watchedConfigDir)) {
        m_configWatcher->addPath(m_watchedConfigDir);
    }
    ensureKwinrcWatched();

    connect(m_configWatcher, &QFileSystemWatcher::directoryChanged,
            this, &SettingsWindow::onExternalConfigSignal);
    connect(m_configWatcher, &QFileSystemWatcher::fileChanged,
            this, &SettingsWindow::onExternalConfigSignal);
}

void SettingsWindow::ensureKwinrcWatched()
{
    if (!m_configWatcher || m_watchedKwinrcPath.isEmpty()) {
        return;
    }
    if (!m_watchedConfigDir.isEmpty()
        && QFileInfo::exists(m_watchedConfigDir)
        && !m_configWatcher->directories().contains(m_watchedConfigDir)) {
        m_configWatcher->addPath(m_watchedConfigDir);
    }
    if (QFileInfo::exists(m_watchedKwinrcPath)
        && !m_configWatcher->files().contains(m_watchedKwinrcPath)) {
        m_configWatcher->addPath(m_watchedKwinrcPath);
    }
}

void SettingsWindow::onExternalConfigSignal()
{
    ensureKwinrcWatched();
    if (m_externalReloadTimer) {
        m_externalReloadTimer->start();
    }
}

void SettingsWindow::flushPendingExternalReload()
{
    if (m_pendingExternalReload && !m_modalDialogOpen && !hasUnsavedChanges() && !m_liveApplyTimer->isActive()) {
        if (m_externalReloadTimer) {
            m_externalReloadTimer->start();
        }
    }
}

void SettingsWindow::copyIniSnippet()
{
    if (QClipboard *cb = QGuiApplication::clipboard()) {
        cb->setText(m_iniExportEdit->toPlainText() + QLatin1Char('\n'));
    }
    m_copyIniButton->setText(i18n("✓ Copied"));
    QTimer::singleShot(1400, this, [this]() {
        m_copyIniButton->setText(i18n("Copy Snippet"));
    });
}

void SettingsWindow::updateStageBadge()
{
    if (isNativePassthrough(m_state)) {
        m_stageModeBadge->setText(i18n("Preset: %1", i18n("Native Pointer")));
    } else if (isCompactRecommended(m_state)) {
        m_stageModeBadge->setText(i18n("Preset: %1", i18n("Compact Bold")));
    } else if (m_state.preset == SmartContrastPresetIndex) {
        m_stageModeBadge->setText(i18n("Preset: %1", i18n("Smart Contrast")));
    } else if (m_userProfileCombo && m_userProfileCombo->currentIndex() > 0) {
        m_stageModeBadge->setText(i18n("Profile: %1", m_userProfileCombo->currentText()));
    } else {
        m_stageModeBadge->setText(i18n("Preset: %1", m_presetCombo->currentText()));
    }

    if (m_styleSummaryPill) {
        if (isNativePassthrough(m_state)) {
            m_styleSummaryPill->setText(i18n("Native pass-through"));
        } else {
            const QString shapeShort = (m_state.geometryMode == 1)
                ? i18n("Minimal")
                : i18n("Native shape");
            QString granShort;
            switch (m_state.decisionGranularity) {
            case 1:
                granShort = i18n("Regional");
                break;
            case 2:
                granShort = i18n("Whole-cursor");
                break;
            case 3:
                granShort = i18n("Auto");
                break;
            default:
                granShort = i18n("Per-pixel");
                break;
            }
            const QString edgePart = (m_state.outlineStyle == 4 || m_state.outlineWidth <= 0.0)
                ? i18n("No edge")
                : i18n("%1 px edge", QString::number(m_state.outlineWidth, 'f', 2));
            m_styleSummaryPill->setText(
                QStringLiteral("%1 · %2 · %3").arg(shapeShort, edgePart, granShort));
        }
    }

    const bool active = m_state.renderMode != 0;
    const bool hasEdge = active && m_state.outlineStyle != 4;
    const bool usesAnalysis = active
        && (m_state.renderMode == 2 || m_state.renderMode == 4
            || m_state.outlineStyle == 5 || m_state.outlineStyle == 7);
    const bool usesThreshold = usesAnalysis || (hasEdge && m_state.outlineStyle == 0);

    if (m_spatialStatusPill) {
        if (!active) {
            m_spatialStatusPill->setText(i18n("Native passthrough"));
        } else {
            switch (m_state.decisionGranularity) {
            case 1:
                m_spatialStatusPill->setText(
                    i18n("Regional · r=%1 px", QString::number(m_state.regionalRadius, 'f', 1)));
                break;
            case 2:
                m_spatialStatusPill->setText(i18n("Whole-cursor"));
                break;
            case 3:
                m_spatialStatusPill->setText(
                    i18n("Auto · ≥%1", QString::number(m_state.automaticComplexityThreshold, 'f', 2)));
                break;
            default:
                m_spatialStatusPill->setText(i18n("Per-pixel"));
                break;
            }
        }
    }
    if (m_solverStatusPill) {
        if (!active) {
            m_solverStatusPill->setText(i18n("Native passthrough"));
        } else if (m_state.renderMode == 2) {
            m_solverStatusPill->setText(i18n("Binary B/W"));
        } else if (m_state.renderMode == 3 || m_state.renderMode == 4) {
            m_solverStatusPill->setText(
                i18n("Min contrast %1:1", QString::number(m_state.minimumContrast, 'f', 1)));
        } else {
            m_solverStatusPill->setText(
                i18n("Inversion %1%", qRound(m_state.inversionStrength * 100.0)));
        }
    }
    if (m_threshStatusPill) {
        if (!active) {
            m_threshStatusPill->setText(i18n("Native passthrough"));
        } else if (!usesThreshold) {
            m_threshStatusPill->setText(i18n("Inactive in current mode"));
        } else {
            m_threshStatusPill->setText(
                i18n("Crossover Y=%1", QString::number(m_state.adaptiveThreshold, 'f', 3)));
        }
    }
}

void SettingsWindow::updateActionButtons()
{
    const bool dirty = hasUnsavedChanges();
    m_revertButton->setEnabled(dirty);
    m_applyButton->setEnabled(dirty || !m_liveApply);
    if (dirty) {
        m_applyButton->setText(m_liveApply ? i18n("Syncing…") : i18n("Apply"));
    } else {
        m_applyButton->setText(m_liveApply ? i18n("✓ Synced") : i18n("Saved"));
    }
}

void SettingsWindow::triggerKwinReconfigure()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        return;
    }
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.kde.KWin"),
        QStringLiteral("/Effects"),
        QStringLiteral("org.kde.kwin.Effects"),
        QStringLiteral("reconfigureEffect"));
    msg << QStringLiteral("adaptivecursor");
    bus.call(msg, QDBus::Block, 300);
}

void SettingsWindow::enableEffectInKwin()
{
    auto kwinConfig = KSharedConfig::openConfig(QStringLiteral("kwinrc"));
    kwinConfig->reparseConfiguration();
    KConfigGroup plugins(kwinConfig, QStringLiteral("Plugins"));
    plugins.writeEntry(QStringLiteral("adaptivecursorEnabled"), true);
    kwinConfig->sync();
    m_lastKwinrcBytes = readFileBytes(m_watchedKwinrcPath);
    m_pendingExternalReload = false;
    ensureKwinrcWatched();

    bool loadFailed = false;
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (bus.isConnected()) {
        QDBusMessage loadMsg = QDBusMessage::createMethodCall(
            QStringLiteral("org.kde.KWin"),
            QStringLiteral("/Effects"),
            QStringLiteral("org.kde.kwin.Effects"),
            QStringLiteral("loadEffect"));
        loadMsg << QStringLiteral("adaptivecursor");
        const QDBusMessage reply = bus.call(loadMsg, QDBus::Block, 500);
        if (reply.type() == QDBusMessage::ReplyMessage
            && !reply.arguments().isEmpty()
            && reply.arguments().constFirst().toBool()) {
            triggerKwinReconfigure();
        } else {
            loadFailed = true;
        }
    }
    refreshCompositorStatus();
    if (loadFailed && m_kwinAvailable && !m_effectLoaded) {
        m_sysLoadedValue->setText(i18n(
            "Enabled in kwinrc, but KWin could not load the plugin dynamically "
            "(a logout/login may be required after installation)."));
    }
}

void SettingsWindow::refreshCompositorStatus()
{
    m_kwinAvailable = false;
    m_effectSupported = true;
    m_effectLoaded = false;

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (bus.isConnected()) {
        const auto callBool = [&](const QString &method, bool &okOut) {
            QDBusMessage msg = QDBusMessage::createMethodCall(
                QStringLiteral("org.kde.KWin"),
                QStringLiteral("/Effects"),
                QStringLiteral("org.kde.kwin.Effects"),
                method);
            msg << QStringLiteral("adaptivecursor");
            const QDBusMessage reply = bus.call(msg, QDBus::Block, 300);
            if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
                okOut = true;
                return reply.arguments().constFirst().toBool();
            }
            okOut = false;
            return false;
        };
        bool supOk = false;
        bool loadOk = false;
        const bool supVal = callBool(QStringLiteral("isEffectSupported"), supOk);
        const bool loadVal = callBool(QStringLiteral("isEffectLoaded"), loadOk);
        m_kwinAvailable = supOk || loadOk;
        if (m_kwinAvailable) {
            m_effectSupported = !supOk || supVal;
            m_effectLoaded = loadOk && loadVal;
        }
    }

    if (!m_kwinAvailable) {
        m_kwinStatusPill->setText(i18n("Preview Mode"));
        if (m_sysStateBadge) {
            m_sysStateBadge->setText(i18n("Preview Mode"));
        }
        m_enableEffectButton->setVisible(false);
        m_sysSupportValue->setText(i18n("KWin D-Bus service unavailable in this session"));
        m_sysLoadedValue->setText(i18n("Unavailable"));
        m_sysEnableButton->setVisible(false);
        m_sysReconfigureButton->setVisible(false);
    } else if (!m_effectSupported) {
        m_kwinStatusPill->setText(i18n("Requires OpenGL"));
        if (m_sysStateBadge) {
            m_sysStateBadge->setText(i18n("OpenGL Off"));
        }
        m_enableEffectButton->setVisible(false);
        m_sysSupportValue->setText(i18n("Unsupported (enable OpenGL compositing in KWin)"));
        m_sysLoadedValue->setText(m_effectLoaded ? i18n("Loaded (inactive)") : i18n("Not loaded"));
        m_sysEnableButton->setVisible(false);
        m_sysReconfigureButton->setVisible(true);
    } else if (m_effectLoaded) {
        m_kwinStatusPill->setText(i18n("● Active in KWin"));
        if (m_sysStateBadge) {
            m_sysStateBadge->setText(i18n("Loaded & Active"));
        }
        m_enableEffectButton->setVisible(false);
        m_sysSupportValue->setText(i18n("Supported (OpenGL / Wayland)"));
        m_sysLoadedValue->setText(i18n("Loaded & active"));
        m_sysEnableButton->setVisible(false);
        m_sysReconfigureButton->setVisible(true);
    } else {
        m_kwinStatusPill->setText(i18n("● Disabled in KWin"));
        if (m_sysStateBadge) {
            m_sysStateBadge->setText(i18n("Disabled in KWin"));
        }
        m_enableEffectButton->setVisible(true);
        m_sysSupportValue->setText(i18n("Supported (OpenGL / Wayland)"));
        m_sysLoadedValue->setText(i18n("Disabled — click Enable Effect to activate"));
        m_sysEnableButton->setVisible(true);
        m_sysReconfigureButton->setVisible(false);
    }

    // The status pill text and the header Enable button change the title row's
    // width; re-decide between the one-row and two-row header right away.
    if (!m_inResponsiveUpdate) {
        updateHeaderLayout(width());
    }
}

void SettingsWindow::openCursorThemeSettings()
{
    m_sysThemeStatusLabel->setVisible(false);

    const QString kcmshell = QStandardPaths::findExecutable(QStringLiteral("kcmshell6"));
    if (!kcmshell.isEmpty()
        && QProcess::startDetached(kcmshell, {QStringLiteral("kcm_cursortheme")})) {
        return;
    }

    const QString systemsettings = QStandardPaths::findExecutable(QStringLiteral("systemsettings"));
    if (!systemsettings.isEmpty()
        && QProcess::startDetached(systemsettings, {QStringLiteral("kcm_cursortheme")})) {
        return;
    }

    m_sysThemeStatusLabel->setText(
        i18n("Could not launch KDE Cursor Theme settings automatically. Open System Settings → Colors & Themes → Cursors."));
    m_sysThemeStatusLabel->setVisible(true);
}

} // namespace AdaptiveCursorApp
