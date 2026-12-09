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
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSlider>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStyle>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace AdaptiveCursorApp
{

namespace
{

QFrame *makeCardFrame(const QString &objectName, QWidget *parent = nullptr)
{
    auto *card = new QFrame(parent);
    card->setObjectName(objectName);
    card->setProperty("studioCard", true);
    card->setFrameShape(QFrame::NoFrame);
    return card;
}

QLabel *makeSectionHeading(const QString &text, QWidget *parent = nullptr)
{
    auto *label = new QLabel(text, parent);
    label->setProperty("sectionHeading", true);
    QFont f = label->font();
    f.setBold(true);
    f.setPointSizeF(f.pointSizeF() + 0.5);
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

QPalette makeStudioDarkPalette()
{
    QPalette pal;
    pal.setColor(QPalette::Window, QColor("#11151b"));
    pal.setColor(QPalette::WindowText, QColor("#e5ecf4"));
    pal.setColor(QPalette::Base, QColor("#0c1015"));
    pal.setColor(QPalette::AlternateBase, QColor("#181e27"));
    pal.setColor(QPalette::ToolTipBase, QColor("#1e2530"));
    pal.setColor(QPalette::ToolTipText, QColor("#e5ecf4"));
    pal.setColor(QPalette::Text, QColor("#e5ecf4"));
    pal.setColor(QPalette::Button, QColor("#222a36"));
    pal.setColor(QPalette::ButtonText, QColor("#e5ecf4"));
    pal.setColor(QPalette::BrightText, Qt::white);
    pal.setColor(QPalette::Link, QColor("#38bdf8"));
    pal.setColor(QPalette::Highlight, QColor("#38bdf8"));
    pal.setColor(QPalette::HighlightedText, QColor("#09111a"));
    pal.setColor(QPalette::Mid, QColor("#2f3948"));
    pal.setColor(QPalette::Dark, QColor("#0a0d12"));
    pal.setColor(QPalette::Light, QColor("#334155"));
    return pal;
}

QPalette makeDaylightPalette()
{
    QPalette pal;
    pal.setColor(QPalette::Window, QColor("#f3f5f8"));
    pal.setColor(QPalette::WindowText, QColor("#141920"));
    pal.setColor(QPalette::Base, QColor("#ffffff"));
    pal.setColor(QPalette::AlternateBase, QColor("#fcfdfe"));
    pal.setColor(QPalette::ToolTipBase, QColor("#ffffff"));
    pal.setColor(QPalette::ToolTipText, QColor("#141920"));
    pal.setColor(QPalette::Text, QColor("#141920"));
    pal.setColor(QPalette::Button, QColor("#e7ecf2"));
    pal.setColor(QPalette::ButtonText, QColor("#141920"));
    pal.setColor(QPalette::BrightText, Qt::black);
    pal.setColor(QPalette::Link, QColor("#0284c7"));
    pal.setColor(QPalette::Highlight, QColor("#0284c7"));
    pal.setColor(QPalette::HighlightedText, Qt::white);
    pal.setColor(QPalette::Mid, QColor("#cbd5e1"));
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
    setMinimumSize(880, 590);
    QSize initialSize(980, 670);
    if (const QScreen *screen = QGuiApplication::primaryScreen()) {
        const QRect avail = screen->availableGeometry();
        if (avail.width() >= 920 && avail.height() >= 620) {
            initialSize.setWidth(std::min(initialSize.width(), int(avail.width() * 0.90)));
            initialSize.setHeight(std::min(initialSize.height(), int(avail.height() * 0.90)));
        }
    }
    resize(initialSize);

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
    setStyleSheet(QString());
    if (qApp) {
        qApp->setPalette(targetPal);
    }
    setPalette(targetPal);
    const auto allChildren = findChildren<QWidget *>();
    for (QWidget *w : allChildren) {
        w->setPalette(targetPal);
        if (w->style()) {
            w->style()->unpolish(w);
            w->style()->polish(w);
        }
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

void SettingsWindow::buildUi()
{
    auto *central = new QWidget(this);
    central->setObjectName(QStringLiteral("studioCentral"));
    auto *rootLayout = new QVBoxLayout(central);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    rootLayout->addWidget(buildHeaderBar());

    auto *bodyWidget = new QWidget(central);
    auto *bodyLayout = new QHBoxLayout(bodyWidget);
    bodyLayout->setContentsMargins(14, 12, 14, 14);
    bodyLayout->setSpacing(12);

    bodyLayout->addWidget(buildPreviewStageColumn(), 5);
    bodyLayout->addWidget(buildControlsColumn(), 6);

    rootLayout->addWidget(bodyWidget, 1);
    setCentralWidget(central);
}

QWidget *SettingsWindow::buildHeaderBar()
{
    auto *bar = new QFrame(this);
    bar->setObjectName(QStringLiteral("studioHeaderBar"));
    auto *layout = new QHBoxLayout(bar);
    layout->setContentsMargins(16, 10, 16, 10);
    layout->setSpacing(12);

    m_headerLogoLabel = new QLabel(bar);
    m_headerLogoLabel->setObjectName(QStringLiteral("headerLogoLabel"));
    m_headerLogoLabel->setFixedSize(38, 38);
    const QIcon icon(QStringLiteral(":/adaptivecursor/adaptive-cursor-logo.svg"));
    if (!icon.isNull()) {
        m_headerLogoLabel->setPixmap(icon.pixmap(38, 38));
    }
    layout->addWidget(m_headerLogoLabel);

    auto *titleCol = new QVBoxLayout();
    titleCol->setContentsMargins(0, 0, 0, 0);
    titleCol->setSpacing(1);
    auto *titleLabel = new QLabel(i18n("Adaptive Cursor"), bar);
    QFont tf = titleLabel->font();
    tf.setBold(true);
    tf.setPointSizeF(tf.pointSizeF() + 2.5);
    titleLabel->setFont(tf);
    auto *subLabel = makeMutedHint(i18n("Live per-pixel contrast studio"), bar);
    subLabel->setWordWrap(false);
    titleCol->addWidget(titleLabel);
    titleCol->addWidget(subLabel);
    layout->addLayout(titleCol);

    m_kwinStatusPill = new QLabel(bar);
    m_kwinStatusPill->setObjectName(QStringLiteral("kwinStatusPill"));
    m_kwinStatusPill->setAlignment(Qt::AlignCenter);
    layout->addWidget(m_kwinStatusPill);

    m_enableEffectButton = new QPushButton(i18n("Enable Effect"), bar);
    m_enableEffectButton->setObjectName(QStringLiteral("headerEnableEffectButton"));
    m_enableEffectButton->setVisible(false);
    connect(m_enableEffectButton, &QPushButton::clicked, this, &SettingsWindow::enableEffectInKwin);
    layout->addWidget(m_enableEffectButton);

    layout->addStretch(1);

    m_themeModeButton = new QPushButton(i18n("Theme: Auto"), bar);
    m_themeModeButton->setObjectName(QStringLiteral("themeModeButton"));
    m_themeModeButton->setToolTip(i18n("Cycle window theme between System Auto, Studio Dark, and Daylight (Ctrl+T)."));
    connect(m_themeModeButton, &QPushButton::clicked, this, [this]() {
        setThemeMode(ThemeMode((int(m_themeMode) + 1) % 3));
    });
    layout->addWidget(m_themeModeButton);

    m_liveApplyButton = new QPushButton(i18n("Live: On"), bar);
    m_liveApplyButton->setObjectName(QStringLiteral("liveApplyButton"));
    m_liveApplyButton->setCheckable(true);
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
    layout->addWidget(m_liveApplyButton);

    m_revertButton = new QPushButton(i18n("Revert"), bar);
    m_revertButton->setObjectName(QStringLiteral("revertButton"));
    m_revertButton->setToolTip(i18n("Discard unapplied edits and reload saved settings (Ctrl+Z)."));
    connect(m_revertButton, &QPushButton::clicked, this, &SettingsWindow::revertChanges);
    layout->addWidget(m_revertButton);

    m_applyButton = new QPushButton(i18n("✓ Synced"), bar);
    m_applyButton->setObjectName(QStringLiteral("applyButton"));
    m_applyButton->setMinimumWidth(86);
    m_applyButton->setProperty("primaryAction", true);
    m_applyButton->setToolTip(i18n("Save configuration and reconfigure KWin immediately (Ctrl+S)."));
    connect(m_applyButton, &QPushButton::clicked, this, &SettingsWindow::saveAndApply);
    layout->addWidget(m_applyButton);

    return bar;
}

QWidget *SettingsWindow::buildPreviewStageColumn()
{
    auto *col = new QWidget(this);
    col->setMinimumWidth(405);
    auto *colLayout = new QVBoxLayout(col);
    colLayout->setContentsMargins(0, 0, 0, 0);
    colLayout->setSpacing(0);

    auto *stageCard = makeCardFrame(QStringLiteral("stageCard"), col);
    auto *stageLayout = new QVBoxLayout(stageCard);
    stageLayout->setContentsMargins(12, 10, 12, 12);
    stageLayout->setSpacing(8);

    auto *stageTop = new QHBoxLayout();
    stageTop->setSpacing(8);
    stageTop->addWidget(makeSectionHeading(i18n("Live Interactive Stage"), stageCard));
    stageTop->addStretch(1);
    m_stageModeBadge = new QLabel(stageCard);
    m_stageModeBadge->setTextFormat(Qt::PlainText);
    m_stageModeBadge->setObjectName(QStringLiteral("stageModeBadge"));
    stageTop->addWidget(m_stageModeBadge);
    stageLayout->addLayout(stageTop);

    m_preview = new AdaptiveCursorPreview(stageCard);
    m_preview->setObjectName(QStringLiteral("appearancePreview"));
    m_preview->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_preview->setMinimumHeight(215);
    stageLayout->addWidget(m_preview, 1);

    auto *telemetryDock = new QHBoxLayout();
    telemetryDock->setSpacing(8);
    m_pixelLoupe = new PixelLoupeWidget(stageCard);
    m_pixelLoupe->setObjectName(QStringLiteral("pixelLoupeWidget"));
    m_contrastScope = new ContrastScopeWidget(stageCard);
    m_contrastScope->setObjectName(QStringLiteral("contrastScopeWidget"));
    telemetryDock->addWidget(m_pixelLoupe);
    telemetryDock->addWidget(m_contrastScope, 1);
    stageLayout->addLayout(telemetryDock);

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
    auto *colLayout = new QVBoxLayout(col);
    colLayout->setContentsMargins(0, 0, 0, 0);
    colLayout->setSpacing(12);

    // Top segmented capsule bar
    auto *tabRow = new QHBoxLayout();
    tabRow->setContentsMargins(0, 0, 0, 0);

    m_tabContainer = new QFrame(col);
    m_tabContainer->setObjectName(QStringLiteral("segmentedTabBar"));
    auto *tabLayout = new QHBoxLayout(m_tabContainer);
    tabLayout->setContentsMargins(4, 4, 4, 4);
    tabLayout->setSpacing(4);

    m_tabGroup = new QButtonGroup(this);
    m_tabGroup->setExclusive(true);

    const auto makeTab = [&](const QString &name, const QString &text, int id) {
        auto *btn = new QPushButton(text, m_tabContainer);
        btn->setObjectName(name);
        btn->setCheckable(true);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setProperty("segmentedTab", true);
        m_tabGroup->addButton(btn, id);
        tabLayout->addWidget(btn);
        return btn;
    };

    m_tabPresetsButton = makeTab(QStringLiteral("tabPresetsButton"), i18n("Presets && Style"), 0);
    m_tabTuningButton = makeTab(QStringLiteral("tabTuningButton"), i18n("Fine Tuning"), 1);
    m_tabSystemButton = makeTab(QStringLiteral("tabSystemButton"), i18n("System && Pipeline"), 2);
    m_tabPresetsButton->setChecked(true);

    tabRow->addWidget(m_tabContainer);
    tabRow->addStretch(1);
    colLayout->addLayout(tabRow);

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
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidgetResizable(true);

    auto *page = new QWidget(scroll);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 4, 0);
    layout->setSpacing(9);

    // Card 1: Visual Quick Profiles + Named Preset Selector + Reset
    auto *profilesCard = makeCardFrame(QStringLiteral("profilesCard"), page);
    auto *profilesLayout = new QVBoxLayout(profilesCard);
    profilesLayout->setContentsMargins(14, 11, 14, 12);
    profilesLayout->setSpacing(9);

    auto *profilesHeader = new QHBoxLayout();
    profilesHeader->setSpacing(8);
    profilesHeader->addWidget(makeSectionHeading(i18n("Quick Profiles"), profilesCard));
    profilesHeader->addStretch(1);

    m_presetCombo = new QComboBox(profilesCard);
    m_presetCombo->setObjectName(QStringLiteral("presetCombo"));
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
    profilesHeader->addWidget(m_presetCombo);

    m_defaultsButton = new QPushButton(i18n("Reset"), profilesCard);
    m_defaultsButton->setObjectName(QStringLiteral("defaultsButton"));
    m_defaultsButton->setToolTip(i18n("Reset all settings to the factory default preset (Adaptive — Recommended)."));
    connect(m_defaultsButton, &QPushButton::clicked, this, &SettingsWindow::restoreDefaults);
    profilesHeader->addWidget(m_defaultsButton);
    profilesLayout->addLayout(profilesHeader);

    auto *grid = new QGridLayout();
    grid->setHorizontalSpacing(8);
    grid->setVerticalSpacing(8);

    m_smartCard = new ProfileCard(
        ProfileCard::SmartSplitEdge,
        i18n("Smart Contrast"),
        i18n("Minimal arrow · RGB invert · 1 px split edge"),
        i18n("Best"),
        profilesCard);
    m_smartCard->setObjectName(QStringLiteral("smartProfileCard"));

    m_compactCard = new ProfileCard(
        ProfileCard::BoldSplitEdge,
        i18n("Compact Bold"),
        i18n("Minimal arrow · RGB invert · 2 px split edge"),
        i18n("2 px"),
        profilesCard);
    m_compactCard->setObjectName(QStringLiteral("compactProfileCard"));

    m_exactCard = new ProfileCard(
        ProfileCard::ExactComplement,
        i18n("Exact Inversion"),
        i18n("Native shape · Windows RGB complement"),
        i18n("RGB"),
        profilesCard);
    m_exactCard->setObjectName(QStringLiteral("exactProfileCard"));

    m_nativeCard = new ProfileCard(
        ProfileCard::NativeClassic,
        i18n("Native Pointer"),
        i18n("Standard Plasma cursor untouched"),
        i18n("Off"),
        profilesCard);
    m_nativeCard->setObjectName(QStringLiteral("nativeProfileCard"));

    grid->addWidget(m_smartCard, 0, 0);
    grid->addWidget(m_compactCard, 0, 1);
    grid->addWidget(m_exactCard, 1, 0);
    grid->addWidget(m_nativeCard, 1, 1);
    profilesLayout->addLayout(grid);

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

    auto *userProfilesRow = new QHBoxLayout();
    userProfilesRow->setSpacing(6);
    auto *savedLabel = makeMutedHint(i18n("Saved:"), profilesCard);
    savedLabel->setWordWrap(false);

    m_userProfileCombo = new QComboBox(profilesCard);
    m_userProfileCombo->setObjectName(QStringLiteral("userProfileCombo"));
    m_userProfileCombo->setMinimumWidth(140);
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

    m_saveProfileButton = new QPushButton(i18n("Save…"), profilesCard);
    m_saveProfileButton->setObjectName(QStringLiteral("saveProfileButton"));
    m_saveProfileButton->setToolTip(i18n("Save current settings as a named custom profile."));
    connect(m_saveProfileButton, &QPushButton::clicked, this, &SettingsWindow::saveCurrentAsUserProfile);

    m_deleteProfileButton = new QPushButton(i18n("Delete"), profilesCard);
    m_deleteProfileButton->setObjectName(QStringLiteral("deleteProfileButton"));
    m_deleteProfileButton->setToolTip(i18n("Delete the currently selected custom profile."));
    m_deleteProfileButton->setEnabled(false);
    connect(m_deleteProfileButton, &QPushButton::clicked, this, &SettingsWindow::deleteSelectedUserProfile);

    userProfilesRow->addWidget(savedLabel);
    userProfilesRow->addWidget(m_userProfileCombo, 1);
    userProfilesRow->addWidget(m_saveProfileButton);
    userProfilesRow->addWidget(m_deleteProfileButton);
    profilesLayout->addLayout(userProfilesRow);

    layout->addWidget(profilesCard);

    // Card 2: Unified Appearance & Behavior
    auto *styleCard = makeCardFrame(QStringLiteral("styleCard"), page);
    auto *styleBox = new QVBoxLayout(styleCard);
    styleBox->setContentsMargins(14, 11, 14, 12);
    styleBox->setSpacing(9);
    styleBox->addWidget(makeSectionHeading(i18n("Appearance & Behavior"), styleCard));

    auto *styleLayout = new QFormLayout();
    styleLayout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    styleLayout->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    styleLayout->setHorizontalSpacing(14);
    styleLayout->setVerticalSpacing(9);

    auto *shapePillBox = new QFrame(styleCard);
    shapePillBox->setObjectName(QStringLiteral("shapeSegmentedBox"));
    auto *shapePillLayout = new QHBoxLayout(shapePillBox);
    shapePillLayout->setContentsMargins(3, 3, 3, 3);
    shapePillLayout->setSpacing(4);
    m_shapeGroup = new QButtonGroup(this);
    m_shapeGroup->setExclusive(true);

    m_shapeNativeButton = new QPushButton(i18n("Native semantic"), shapePillBox);
    m_shapeNativeButton->setObjectName(QStringLiteral("shapeNativeButton"));
    m_shapeNativeButton->setCheckable(true);
    m_shapeNativeButton->setProperty("segmentedOption", true);
    m_shapeNativeButton->setCursor(Qt::PointingHandCursor);

    m_shapeMinimalButton = new QPushButton(i18n("Minimal arrow"), shapePillBox);
    m_shapeMinimalButton->setObjectName(QStringLiteral("shapeMinimalButton"));
    m_shapeMinimalButton->setCheckable(true);
    m_shapeMinimalButton->setProperty("segmentedOption", true);
    m_shapeMinimalButton->setCursor(Qt::PointingHandCursor);

    m_shapeGroup->addButton(m_shapeNativeButton, 0);
    m_shapeGroup->addButton(m_shapeMinimalButton, 1);
    shapePillLayout->addWidget(m_shapeNativeButton, 1);
    shapePillLayout->addWidget(m_shapeMinimalButton, 1);

    connect(m_shapeGroup, &QButtonGroup::idClicked, this, [this](int mode) {
        if (m_updatingWidgets) {
            return;
        }
        m_state.geometryMode = mode;
        onIndividualControlChanged();
    });

    styleLayout->addRow(i18n("Cursor shape:"), shapePillBox);
    styleLayout->addRow(QString(), makeMutedHint(
        i18n("Minimal only overrides a verified static arrow; I-beams, resize handles, hands, spinners, and Wayland surface cursors remain native."),
        styleCard));

    m_renderModeCombo = new QComboBox(styleCard);
    m_renderModeCombo->setObjectName(QStringLiteral("renderModeCombo"));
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
    styleLayout->addRow(i18n("Interior rendering:"), m_renderModeCombo);

    m_outlineStyleCombo = new QComboBox(styleCard);
    m_outlineStyleCombo->setObjectName(QStringLiteral("outlineStyleCombo"));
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
    styleLayout->addRow(i18n("Perimeter style:"), m_outlineStyleCombo);

    auto *widthRow = new QHBoxLayout();
    widthRow->setSpacing(10);
    m_outlineWidthSlider = new QSlider(Qt::Horizontal, styleCard);
    m_outlineWidthSlider->setObjectName(QStringLiteral("outlineWidthSlider"));
    m_outlineWidthSlider->setRange(0, 32);
    m_outlineWidthSlider->setSingleStep(1);
    m_outlineWidthSlider->setPageStep(4);
    m_outlineWidthSlider->setTickPosition(QSlider::TicksBelow);
    m_outlineWidthSlider->setTickInterval(4);

    m_outlineWidthSpin = new QDoubleSpinBox(styleCard);
    m_outlineWidthSpin->setObjectName(QStringLiteral("outlineWidthSpin"));
    m_outlineWidthSpin->setRange(0.0, 8.0);
    m_outlineWidthSpin->setSingleStep(0.25);
    m_outlineWidthSpin->setDecimals(2);
    m_outlineWidthSpin->setSuffix(i18n(" px"));
    m_outlineWidthSpin->setMinimumWidth(98);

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
    styleLayout->addRow(i18n("Perimeter thickness:"), widthRow);

    styleBox->addLayout(styleLayout);
    layout->addWidget(styleCard);
    layout->addStretch(1);

    scroll->setWidget(page);
    return scroll;
}

QWidget *SettingsWindow::buildTuningPage()
{
    auto *scroll = new QScrollArea(this);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidgetResizable(true);

    auto *page = new QWidget(scroll);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 4, 0);
    layout->setSpacing(9);

    // Card 1: Spatial Decision Granularity
    auto *spatialCard = makeCardFrame(QStringLiteral("spatialCard"), page);
    auto *spatialLayout = new QVBoxLayout(spatialCard);
    spatialLayout->setContentsMargins(14, 12, 14, 12);
    spatialLayout->setSpacing(10);
    spatialLayout->addWidget(makeSectionHeading(i18n("Spatial Decision Granularity"), spatialCard));

    auto *granBox = new QFrame(spatialCard);
    granBox->setObjectName(QStringLiteral("granularitySegmentedBox"));
    auto *granLayout = new QHBoxLayout(granBox);
    granLayout->setContentsMargins(3, 3, 3, 3);
    granLayout->setSpacing(4);
    m_granularityGroup = new QButtonGroup(this);
    m_granularityGroup->setExclusive(true);

    const auto makeGranBtn = [&](const QString &name, const QString &text, int id) {
        auto *btn = new QPushButton(text, granBox);
        btn->setObjectName(name);
        btn->setCheckable(true);
        btn->setProperty("segmentedOption", true);
        btn->setCursor(Qt::PointingHandCursor);
        m_granularityGroup->addButton(btn, id);
        granLayout->addWidget(btn, 1);
        return btn;
    };
    m_granularityPerPixelBtn = makeGranBtn(QStringLiteral("granPerPixelBtn"), i18n("Per Pixel"), 0);
    m_granularityRegionalBtn = makeGranBtn(QStringLiteral("granRegionalBtn"), i18n("Regional"), 1);
    m_granularityWholeBtn = makeGranBtn(QStringLiteral("granWholeBtn"), i18n("Whole Cursor"), 2);
    m_granularityAutoBtn = makeGranBtn(QStringLiteral("granAutoBtn"), i18n("Auto"), 3);

    connect(m_granularityGroup, &QButtonGroup::idClicked, this, [this](int mode) {
        if (m_updatingWidgets) {
            return;
        }
        m_state.decisionGranularity = mode;
        onIndividualControlChanged();
    });
    spatialLayout->addWidget(granBox);

    auto *spatialForm = new QFormLayout();
    spatialForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    spatialForm->setHorizontalSpacing(14);
    spatialForm->setVerticalSpacing(8);

    auto *radiusRow = new QHBoxLayout();
    radiusRow->setSpacing(10);
    m_regionalRadiusSlider = new QSlider(Qt::Horizontal, spatialCard);
    m_regionalRadiusSlider->setRange(10, 240);
    m_regionalRadiusSpin = new QDoubleSpinBox(spatialCard);
    m_regionalRadiusSpin->setObjectName(QStringLiteral("regionalRadiusSpin"));
    m_regionalRadiusSpin->setRange(1.0, 24.0);
    m_regionalRadiusSpin->setSingleStep(1.0);
    m_regionalRadiusSpin->setDecimals(1);
    m_regionalRadiusSpin->setSuffix(i18n(" px"));
    m_regionalRadiusSpin->setMinimumWidth(98);
    connect(m_regionalRadiusSlider, &QSlider::valueChanged, this, [this](int tenths) {
        if (m_updatingWidgets) {
            return;
        }
        m_state.regionalRadius = tenths * 0.1;
        onIndividualControlChanged();
    });
    connect(m_regionalRadiusSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this](double val) {
                if (m_updatingWidgets) {
                    return;
                }
                m_state.regionalRadius = val;
                onIndividualControlChanged();
            });
    radiusRow->addWidget(m_regionalRadiusSlider, 1);
    radiusRow->addWidget(m_regionalRadiusSpin);
    spatialForm->addRow(i18n("Regional radius:"), radiusRow);

    m_hysteresisSpin = new QDoubleSpinBox(spatialCard);
    m_hysteresisSpin->setObjectName(QStringLiteral("hysteresisSpin"));
    m_hysteresisSpin->setRange(0.0, 0.10);
    m_hysteresisSpin->setSingleStep(0.005);
    m_hysteresisSpin->setDecimals(3);
    connect(m_hysteresisSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this](double val) {
                if (m_updatingWidgets) {
                    return;
                }
                m_state.decisionHysteresis = val;
                onIndividualControlChanged();
            });
    spatialForm->addRow(i18n("Decision hysteresis:"), m_hysteresisSpin);
    spatialLayout->addLayout(spatialForm);
    layout->addWidget(spatialCard);

    // Card 2: Contrast & Inversion Solver
    auto *solverCard = makeCardFrame(QStringLiteral("solverCard"), page);
    auto *solverLayout = new QVBoxLayout(solverCard);
    solverLayout->setContentsMargins(14, 12, 14, 12);
    solverLayout->setSpacing(10);
    solverLayout->addWidget(makeSectionHeading(i18n("Contrast & Inversion Solver"), solverCard));

    auto *solverForm = new QFormLayout();
    solverForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    solverForm->setHorizontalSpacing(14);
    solverForm->setVerticalSpacing(8);

    auto *contrastRow = new QHBoxLayout();
    contrastRow->setSpacing(10);
    m_minContrastSlider = new QSlider(Qt::Horizontal, solverCard);
    m_minContrastSlider->setRange(100, 2100);
    m_minContrastSpin = new QDoubleSpinBox(solverCard);
    m_minContrastSpin->setObjectName(QStringLiteral("minContrastSpin"));
    m_minContrastSpin->setRange(1.0, 21.0);
    m_minContrastSpin->setSingleStep(0.25);
    m_minContrastSpin->setDecimals(2);
    m_minContrastSpin->setSuffix(i18n(" : 1"));
    m_minContrastSpin->setMinimumWidth(98);
    connect(m_minContrastSlider, &QSlider::valueChanged, this, [this](int hundredths) {
        if (m_updatingWidgets) {
            return;
        }
        m_state.minimumContrast = hundredths * 0.01;
        onIndividualControlChanged();
    });
    connect(m_minContrastSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this](double val) {
                if (m_updatingWidgets) {
                    return;
                }
                m_state.minimumContrast = val;
                onIndividualControlChanged();
            });
    contrastRow->addWidget(m_minContrastSlider, 1);
    contrastRow->addWidget(m_minContrastSpin);
    solverForm->addRow(i18n("Minimum contrast:"), contrastRow);

    auto *invRow = new QHBoxLayout();
    invRow->setSpacing(10);
    m_inversionStrengthSlider = new QSlider(Qt::Horizontal, solverCard);
    m_inversionStrengthSlider->setRange(0, 100);
    m_inversionStrengthSpin = new QDoubleSpinBox(solverCard);
    m_inversionStrengthSpin->setObjectName(QStringLiteral("inversionStrengthSpin"));
    m_inversionStrengthSpin->setRange(0.0, 1.0);
    m_inversionStrengthSpin->setSingleStep(0.05);
    m_inversionStrengthSpin->setDecimals(2);
    m_inversionStrengthSpin->setMinimumWidth(98);
    connect(m_inversionStrengthSlider, &QSlider::valueChanged, this, [this](int pct) {
        if (m_updatingWidgets) {
            return;
        }
        m_state.inversionStrength = pct * 0.01;
        onIndividualControlChanged();
    });
    connect(m_inversionStrengthSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this](double val) {
                if (m_updatingWidgets) {
                    return;
                }
                m_state.inversionStrength = val;
                onIndividualControlChanged();
            });
    invRow->addWidget(m_inversionStrengthSlider, 1);
    invRow->addWidget(m_inversionStrengthSpin);
    solverForm->addRow(i18n("Inversion strength:"), invRow);

    m_transitionSoftnessSpin = new QDoubleSpinBox(solverCard);
    m_transitionSoftnessSpin->setObjectName(QStringLiteral("transitionSoftnessSpin"));
    m_transitionSoftnessSpin->setRange(0.0, 1.0);
    m_transitionSoftnessSpin->setSingleStep(0.05);
    m_transitionSoftnessSpin->setDecimals(2);
    connect(m_transitionSoftnessSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this](double val) {
                if (m_updatingWidgets) {
                    return;
                }
                m_state.transitionSoftness = val;
                onIndividualControlChanged();
            });
    solverForm->addRow(i18n("Transition softness:"), m_transitionSoftnessSpin);

    solverLayout->addLayout(solverForm);
    layout->addWidget(solverCard);

    // Card 3: Thresholds & Auto Mode
    auto *threshCard = makeCardFrame(QStringLiteral("threshCard"), page);
    auto *threshLayout = new QVBoxLayout(threshCard);
    threshLayout->setContentsMargins(14, 12, 14, 12);
    threshLayout->setSpacing(10);
    threshLayout->addWidget(makeSectionHeading(i18n("Thresholds & Automatic Mode"), threshCard));

    auto *threshForm = new QFormLayout();
    threshForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    threshForm->setHorizontalSpacing(14);
    threshForm->setVerticalSpacing(8);

    m_adaptiveThresholdSpin = new QDoubleSpinBox(threshCard);
    m_adaptiveThresholdSpin->setObjectName(QStringLiteral("adaptiveThresholdSpin"));
    m_adaptiveThresholdSpin->setRange(0.10, 0.90);
    m_adaptiveThresholdSpin->setSingleStep(0.01);
    m_adaptiveThresholdSpin->setDecimals(3);
    connect(m_adaptiveThresholdSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this](double val) {
                if (m_updatingWidgets) {
                    return;
                }
                m_state.adaptiveThreshold = val;
                onIndividualControlChanged();
            });
    threshForm->addRow(i18n("Adaptive threshold:"), m_adaptiveThresholdSpin);

    m_adaptiveSoftnessSpin = new QDoubleSpinBox(threshCard);
    m_adaptiveSoftnessSpin->setObjectName(QStringLiteral("adaptiveSoftnessSpin"));
    m_adaptiveSoftnessSpin->setRange(0.0, 0.40);
    m_adaptiveSoftnessSpin->setSingleStep(0.02);
    m_adaptiveSoftnessSpin->setDecimals(2);
    connect(m_adaptiveSoftnessSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this](double val) {
                if (m_updatingWidgets) {
                    return;
                }
                m_state.adaptiveSoftness = val;
                onIndividualControlChanged();
            });
    threshForm->addRow(i18n("Adaptive softness:"), m_adaptiveSoftnessSpin);

    m_autoComplexitySpin = new QDoubleSpinBox(threshCard);
    m_autoComplexitySpin->setObjectName(QStringLiteral("autoComplexitySpin"));
    m_autoComplexitySpin->setRange(0.02, 0.50);
    m_autoComplexitySpin->setSingleStep(0.01);
    m_autoComplexitySpin->setDecimals(2);
    connect(m_autoComplexitySpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this](double val) {
                if (m_updatingWidgets) {
                    return;
                }
                m_state.automaticComplexityThreshold = val;
                onIndividualControlChanged();
            });
    threshForm->addRow(i18n("Auto complexity threshold:"), m_autoComplexitySpin);

    threshLayout->addLayout(threshForm);
    layout->addWidget(threshCard);
    layout->addStretch(1);

    scroll->setWidget(page);
    return scroll;
}

QWidget *SettingsWindow::buildSystemPage()
{
    auto *scroll = new QScrollArea(this);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidgetResizable(true);

    auto *page = new QWidget(scroll);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 2, 0);
    layout->setSpacing(8);

    // Card 1: KWin Compositor & KDE Cursor Theme
    auto *kwinCard = makeCardFrame(QStringLiteral("kwinSystemCard"), page);
    auto *kwinLayout = new QVBoxLayout(kwinCard);
    kwinLayout->setContentsMargins(12, 9, 12, 9);
    kwinLayout->setSpacing(7);
    kwinLayout->addWidget(makeSectionHeading(i18n("KWin Compositor & KDE Cursor Theme"), kwinCard));

    auto *infoForm = new QFormLayout();
    infoForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    infoForm->setHorizontalSpacing(14);
    infoForm->setVerticalSpacing(4);
    m_sysSupportValue = new QLabel(kwinCard);
    m_sysSupportValue->setWordWrap(true);
    m_sysSupportValue->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_sysLoadedValue = new QLabel(kwinCard);
    m_sysLoadedValue->setWordWrap(true);
    m_sysLoadedValue->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    const QString fullConfigPath = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
        + QStringLiteral("/kwinrc");
    m_sysConfigPathValue = new QLabel(
        fontMetrics().elidedText(fullConfigPath, Qt::ElideMiddle, 320),
        kwinCard);
    m_sysConfigPathValue->setToolTip(fullConfigPath);
    m_sysConfigPathValue->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_sysConfigPathValue->setTextInteractionFlags(Qt::TextSelectableByMouse);
    infoForm->addRow(i18n("OpenGL support:"), m_sysSupportValue);
    infoForm->addRow(i18n("Effect state:"), m_sysLoadedValue);
    infoForm->addRow(i18n("Config file:"), m_sysConfigPathValue);
    kwinLayout->addLayout(infoForm);

    auto *kwinBtnRow = new QHBoxLayout();
    kwinBtnRow->setSpacing(8);
    m_sysEnableButton = new QPushButton(i18n("Enable Effect in KWin"), kwinCard);
    m_sysEnableButton->setObjectName(QStringLiteral("sysEnableButton"));
    m_sysEnableButton->setVisible(false);
    connect(m_sysEnableButton, &QPushButton::clicked, this, &SettingsWindow::enableEffectInKwin);

    m_sysReconfigureButton = new QPushButton(i18n("Reconfigure KWin"), kwinCard);
    m_sysReconfigureButton->setObjectName(QStringLiteral("sysReconfigureButton"));
    connect(m_sysReconfigureButton, &QPushButton::clicked, this, &SettingsWindow::triggerKwinReconfigure);

    m_sysReloadButton = new QPushButton(i18n("Reload Config"), kwinCard);
    m_sysReloadButton->setObjectName(QStringLiteral("sysReloadButton"));
    connect(m_sysReloadButton, &QPushButton::clicked, this, [this]() {
        loadFromDisk();
        refreshCompositorStatus();
    });

    kwinBtnRow->addWidget(m_sysEnableButton);
    kwinBtnRow->addWidget(m_sysReconfigureButton);
    kwinBtnRow->addWidget(m_sysReloadButton);
    kwinBtnRow->addStretch(1);
    kwinLayout->addLayout(kwinBtnRow);

    auto *themeRow = new QHBoxLayout();
    themeRow->setSpacing(8);
    m_sysThemeButton = new QPushButton(i18n("KDE Cursor Theme && Size…"), kwinCard);
    m_sysThemeButton->setObjectName(QStringLiteral("sysThemeButton"));
    m_sysThemeButton->setToolTip(i18n("Configure pointer theme (such as optional Bibata Original Ice) and base cursor size in KDE System Settings."));
    connect(m_sysThemeButton, &QPushButton::clicked, this, &SettingsWindow::openCursorThemeSettings);
    themeRow->addWidget(m_sysThemeButton);
    themeRow->addWidget(makeMutedHint(i18n("Native KDE pointer size & theme (e.g. 22 px, Bibata)"), kwinCard), 1);
    kwinLayout->addLayout(themeRow);

    m_sysThemeStatusLabel = makeMutedHint(QString(), kwinCard);
    m_sysThemeStatusLabel->setVisible(false);
    kwinLayout->addWidget(m_sysThemeStatusLabel);
    layout->addWidget(kwinCard);

    // Card 2: Active GPU Render Pipeline
    auto *pipelineCard = makeCardFrame(QStringLiteral("pipelineCard"), page);
    auto *pipelineLayout = new QVBoxLayout(pipelineCard);
    pipelineLayout->setContentsMargins(12, 9, 12, 9);
    pipelineLayout->setSpacing(5);
    pipelineLayout->addWidget(makeSectionHeading(i18n("Active GPU Shader Pipeline"), pipelineCard));

    m_pipelineFlowLabel = new QLabel(pipelineCard);
    m_pipelineFlowLabel->setObjectName(QStringLiteral("pipelineFlowLabel"));
    m_pipelineFlowLabel->setWordWrap(true);
    m_pipelineFlowLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    QFont monoFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    monoFont.setPointSizeF(std::max(8.0, monoFont.pointSizeF() - 0.8));
    m_pipelineFlowLabel->setFont(monoFont);
    m_pipelineFlowLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    pipelineLayout->addWidget(m_pipelineFlowLabel);
    auto *pipelineHint = makeMutedHint(
        i18n("SDR/sRGB GPU compositing · Zero CPU readback · Fails closed cleanly."),
        pipelineCard);
    pipelineHint->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    pipelineLayout->addWidget(pipelineHint);
    layout->addWidget(pipelineCard);

    // Card 3: Live kwinrc INI Export
    auto *iniCard = makeCardFrame(QStringLiteral("iniExportCard"), page);
    auto *iniLayout = new QVBoxLayout(iniCard);
    iniLayout->setContentsMargins(12, 9, 12, 9);
    iniLayout->setSpacing(5);

    auto *iniTop = new QHBoxLayout();
    iniTop->setSpacing(6);
    iniTop->addWidget(makeSectionHeading(i18n("Live kwinrc Snippet"), iniCard));
    iniTop->addStretch(1);
    m_importIniButton = new QPushButton(i18n("Import…"), iniCard);
    m_importIniButton->setObjectName(QStringLiteral("importIniButton"));
    m_importIniButton->setToolTip(i18n("Paste an [Effect-adaptivecursor] INI snippet to apply its settings."));
    connect(m_importIniButton, &QPushButton::clicked, this, &SettingsWindow::openImportIniDialog);
    iniTop->addWidget(m_importIniButton);
    m_copyIniButton = new QPushButton(i18n("Copy Snippet"), iniCard);
    m_copyIniButton->setObjectName(QStringLiteral("copyIniButton"));
    connect(m_copyIniButton, &QPushButton::clicked, this, &SettingsWindow::copyIniSnippet);
    iniTop->addWidget(m_copyIniButton);
    iniLayout->addLayout(iniTop);

    m_iniExportEdit = new QPlainTextEdit(iniCard);
    m_iniExportEdit->setObjectName(QStringLiteral("iniExportEdit"));
    m_iniExportEdit->setReadOnly(true);
    m_iniExportEdit->setFont(monoFont);
    m_iniExportEdit->setMinimumHeight(56);
    m_iniExportEdit->setMaximumHeight(116);
    iniLayout->addWidget(m_iniExportEdit, 1);
    auto *cliTip = makeMutedHint(
        i18n("CLI shortcut: bind \"adaptivecursor-settings --toggle\" to a KDE Global Shortcut to pause or resume instantly."),
        iniCard);
    cliTip->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    iniLayout->addWidget(cliTip);
    layout->addWidget(iniCard, 1);

    scroll->setWidget(page);
    return scroll;
}

void SettingsWindow::applyPaletteStyling()
{
    const QString mutedColorName = [&]() {
        const QColor fg = palette().color(QPalette::WindowText);
        const QColor bg = palette().color(QPalette::AlternateBase);
        return QColor::fromRgbF(
                   fg.redF() * 0.70f + bg.redF() * 0.30f,
                   fg.greenF() * 0.70f + bg.greenF() * 0.30f,
                   fg.blueF() * 0.70f + bg.blueF() * 0.30f)
            .name();
    }();

    setStyleSheet(QStringLiteral(
        "QWidget#studioCentral {"
        "  background-color: palette(window);"
        "  color: palette(window-text);"
        "}"
        "QLabel {"
        "  color: palette(window-text);"
        "}"
        "QLabel[mutedText=\"true\"] {"
        "  color: %1;"
        "}"
        "QPushButton, QToolButton {"
        "  color: palette(button-text);"
        "}"
        "QPlainTextEdit#iniExportEdit {"
        "  background-color: palette(base);"
        "  color: palette(text);"
        "  border: 1px solid palette(mid);"
        "  border-radius: 6px;"
        "  padding: 6px;"
        "}"
        "QFrame#studioHeaderBar {"
        "  background-color: palette(alternate-base);"
        "  border-bottom: 1px solid palette(mid);"
        "}"
        "QFrame[studioCard=\"true\"] {"
        "  background-color: palette(alternate-base);"
        "  border: 1px solid palette(mid);"
        "  border-radius: 10px;"
        "}"
        "QFrame#segmentedTabBar {"
        "  background-color: palette(alternate-base);"
        "  border: 1px solid palette(mid);"
        "  border-radius: 9px;"
        "}"
        "QPushButton[segmentedTab=\"true\"] {"
        "  border: none;"
        "  border-radius: 6px;"
        "  padding: 6px 14px;"
        "  background: transparent;"
        "  color: palette(window-text);"
        "  font-weight: 600;"
        "}"
        "QPushButton[segmentedTab=\"true\"]:hover {"
        "  background-color: palette(button);"
        "}"
        "QPushButton[segmentedTab=\"true\"]:checked {"
        "  background-color: palette(highlight);"
        "  color: palette(highlighted-text);"
        "}"
        "QFrame#shapeSegmentedBox, QFrame#granularitySegmentedBox {"
        "  background-color: palette(base);"
        "  border: 1px solid palette(mid);"
        "  border-radius: 8px;"
        "}"
        "QPushButton[segmentedOption=\"true\"] {"
        "  border: none;"
        "  border-radius: 5px;"
        "  padding: 5px 10px;"
        "  background: transparent;"
        "  color: palette(window-text);"
        "}"
        "QPushButton[segmentedOption=\"true\"]:hover {"
        "  background-color: palette(button);"
        "}"
        "QPushButton[segmentedOption=\"true\"]:checked {"
        "  background-color: palette(highlight);"
        "  color: palette(highlighted-text);"
        "  font-weight: 600;"
        "}"
        "QLabel#stageModeBadge {"
        "  background-color: palette(highlight);"
        "  color: palette(highlighted-text);"
        "  border-radius: 9px;"
        "  padding: 2px 10px;"
        "  font-weight: 600;"
        "}"
        "QLabel#kwinStatusPill {"
        "  background-color: palette(button);"
        "  color: palette(button-text);"
        "  border: 1px solid palette(mid);"
        "  border-radius: 11px;"
        "  padding: 3px 10px;"
        "}"
        "QPushButton#liveApplyButton {"
        "  border: 1px solid palette(mid);"
        "  border-radius: 11px;"
        "  padding: 4px 10px;"
        "  background-color: palette(button);"
        "  color: palette(button-text);"
        "}"
        "QPushButton#liveApplyButton:checked {"
        "  border-color: palette(highlight);"
        "  font-weight: 600;"
        "}"
        "QPushButton[primaryAction=\"true\"] {"
        "  background-color: palette(highlight);"
        "  color: palette(highlighted-text);"
        "  border: 1px solid palette(highlight);"
        "  border-radius: 6px;"
        "  padding: 5px 14px;"
        "  font-weight: 600;"
        "}"
        "QPushButton[primaryAction=\"true\"]:disabled {"
        "  background-color: palette(button);"
        "  color: palette(button-text);"
        "  border-color: palette(mid);"
        "}").arg(mutedColorName));

    const auto allLabels = findChildren<QLabel *>();
    for (QLabel *lbl : allLabels) {
        if (lbl->property("mutedText").toBool()) {
            lbl->setStyleSheet(QStringLiteral("color: %1;").arg(mutedColorName));
        }
    }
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
    const QSignalBlocker bHyst(m_hysteresisSpin);
    const QSignalBlocker bContrastSlider(m_minContrastSlider);
    const QSignalBlocker bContrastSpin(m_minContrastSpin);
    const QSignalBlocker bInvSlider(m_inversionStrengthSlider);
    const QSignalBlocker bInvSpin(m_inversionStrengthSpin);
    const QSignalBlocker bTrans(m_transitionSoftnessSpin);
    const QSignalBlocker bAdaptThresh(m_adaptiveThresholdSpin);
    const QSignalBlocker bAdaptSoft(m_adaptiveSoftnessSpin);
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

    if (auto *granBtn = m_granularityGroup->button(std::clamp(state.decisionGranularity, 0, 3))) {
        granBtn->setChecked(true);
    }
    m_regionalRadiusSlider->setValue(qRound(state.regionalRadius * 10.0));
    syncDoubleSpinBox(m_regionalRadiusSpin, state.regionalRadius);
    syncDoubleSpinBox(m_hysteresisSpin, state.decisionHysteresis);
    m_minContrastSlider->setValue(qRound(state.minimumContrast * 100.0));
    syncDoubleSpinBox(m_minContrastSpin, state.minimumContrast);
    m_inversionStrengthSlider->setValue(qRound(state.inversionStrength * 100.0));
    syncDoubleSpinBox(m_inversionStrengthSpin, state.inversionStrength);
    syncDoubleSpinBox(m_transitionSoftnessSpin, state.transitionSoftness);
    syncDoubleSpinBox(m_adaptiveThresholdSpin, state.adaptiveThreshold);
    syncDoubleSpinBox(m_adaptiveSoftnessSpin, state.adaptiveSoftness);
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

    m_granularityPerPixelBtn->setEnabled(active);
    m_granularityRegionalBtn->setEnabled(active);
    m_granularityWholeBtn->setEnabled(active);
    m_granularityAutoBtn->setEnabled(active);
    m_regionalRadiusSlider->setEnabled(usesRegional);
    m_regionalRadiusSpin->setEnabled(usesRegional);
    m_hysteresisSpin->setEnabled(usesAnalysis);
    m_autoComplexitySpin->setEnabled(usesAuto);
    m_minContrastSlider->setEnabled(usesSolver);
    m_minContrastSpin->setEnabled(usesSolver);
    m_transitionSoftnessSpin->setEnabled(m_state.renderMode == 3);
    m_inversionStrengthSlider->setEnabled(usesInversion);
    m_inversionStrengthSpin->setEnabled(usesInversion);
    m_adaptiveThresholdSpin->setEnabled(usesThreshold);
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
    QStringList passes;
    if (isNativePassthrough(m_state)) {
        passes << i18n("[0. Hardware/Cursor Plane Passthrough]")
               << i18n("[0 GPU shader passes active]");
    } else {
        passes << i18n("[1. Local BG Capture FBO]");
        switch (m_state.decisionGranularity) {
        case 1:
            passes << i18n("[2. Regional Stats (r=%1 px, H=%2)]")
                          .arg(m_state.regionalRadius, 0, 'f', 1)
                          .arg(m_state.decisionHysteresis, 0, 'f', 3);
            break;
        case 2:
            passes << i18n("[2. Whole-Cursor Reduction]");
            break;
        case 3:
            passes << i18n("[2. Intelligent Auto (range ≥ %1)]")
                          .arg(m_state.automaticComplexityThreshold, 0, 'f', 2);
            break;
        default:
            passes << i18n("[2. Per-Pixel Sampling]");
            break;
        }
        const QString geom = m_state.geometryMode == 1
            ? i18n("Minimal Arrow")
            : i18n("Native Shape");
        const QString edge = (m_state.outlineStyle == 4 || m_state.outlineWidth <= 0.0)
            ? i18n("No Edge")
            : i18n("%1 (%2 px)").arg(m_outlineStyleCombo->currentText()).arg(m_state.outlineWidth, 0, 'f', 2);
        passes << i18n("[3. %1 + %2]").arg(m_renderModeCombo->currentText(), edge);
        passes << i18n("[4. Premult Composite (%1)]").arg(geom);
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
            i18n("A profile named '%1' already exists. Overwrite it?").arg(existing->name),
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
            i18n("Could not delete profile '%1' from adaptivecursorrc.").arg(name));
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
        m_stageModeBadge->setText(i18n("Native"));
    } else if (isCompactRecommended(m_state)) {
        m_stageModeBadge->setText(i18n("Compact Bold"));
    } else if (m_state.preset == SmartContrastPresetIndex) {
        m_stageModeBadge->setText(i18n("Smart Contrast"));
    } else if (m_userProfileCombo && m_userProfileCombo->currentIndex() > 0) {
        m_stageModeBadge->setText(m_userProfileCombo->currentText());
    } else {
        m_stageModeBadge->setText(m_presetCombo->currentText());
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
        m_enableEffectButton->setVisible(false);
        m_sysSupportValue->setText(i18n("KWin D-Bus service unavailable in this session"));
        m_sysLoadedValue->setText(i18n("Unavailable"));
        m_sysEnableButton->setVisible(false);
        m_sysReconfigureButton->setVisible(false);
    } else if (!m_effectSupported) {
        m_kwinStatusPill->setText(i18n("Requires OpenGL"));
        m_enableEffectButton->setVisible(false);
        m_sysSupportValue->setText(i18n("Unsupported (enable OpenGL compositing in KWin)"));
        m_sysLoadedValue->setText(m_effectLoaded ? i18n("Loaded (inactive)") : i18n("Not loaded"));
        m_sysEnableButton->setVisible(false);
        m_sysReconfigureButton->setVisible(true);
    } else if (m_effectLoaded) {
        m_kwinStatusPill->setText(i18n("● Active in KWin"));
        m_enableEffectButton->setVisible(false);
        m_sysSupportValue->setText(i18n("Supported (OpenGL / Wayland)"));
        m_sysLoadedValue->setText(i18n("Loaded & active"));
        m_sysEnableButton->setVisible(false);
        m_sysReconfigureButton->setVisible(true);
    } else {
        m_kwinStatusPill->setText(i18n("● Disabled in KWin"));
        m_enableEffectButton->setVisible(true);
        m_sysSupportValue->setText(i18n("Supported (OpenGL / Wayland)"));
        m_sysLoadedValue->setText(i18n("Disabled — click Enable Effect to activate"));
        m_sysEnableButton->setVisible(true);
        m_sysReconfigureButton->setVisible(false);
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
