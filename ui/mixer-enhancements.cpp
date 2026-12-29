#include <QSlider>
#include "mixer-enhancements.hpp"
#include "theme-enhancements.hpp"
#include <streamup/ui/gallery-style.hpp>

#include <obs.h>
#include <obs-frontend-api.h>
#include <util/config-file.h>

#include <QMainWindow>
#include <QDockWidget>
#include <QFrame>
#include <QLabel>
#include <QAbstractButton>
#include <QBoxLayout>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QScrollArea>
#include <QTimer>
#include <QApplication>
#include <QPointer>
#include <QToolTip>
#include <QSizePolicy>
#include <QToolBar>
#include <QPushButton>
#include <QPainter>
#include <QPixmap>
#include <QIcon>

#include <utility>

#include "moc_mixer-enhancements.cpp"

namespace StreamUP {
namespace MixerEnhancements {

// StreamUP theme prefix
static const char* STREAMUP_THEME_PREFIX = "com.streamup.";

// Global filter instance
static MixerEventFilter* g_mixerFilter = nullptr;

// Cached theme check
static bool g_isStreamUPTheme = false;
static bool g_themeChecked = false;

// Track if we've set up the mixer dock watcher
static bool g_mixerWatcherInstalled = false;

// Minimum OBS version required for mixer enhancements (32.1.0)
// Version format: (major << 24) | (minor << 16) | patch
static constexpr uint32_t MIN_OBS_VERSION_FOR_MIXER = (32 << 24) | (1 << 16) | 0;

/**
 * @brief Check if OBS version is 32.1 or newer
 * Mixer enhancements require OBS 32.1+ due to mixer layout changes
 */
bool IsOBS32_1OrNewer()
{
    static bool checked = false;
    static bool result = false;

    if (!checked) {
        uint32_t obs_ver = obs_get_version();
        result = obs_ver >= MIN_OBS_VERSION_FOR_MIXER;
        checked = true;
    }

    return result;
}

/**
 * @brief Check if the current OBS theme is a StreamUP theme
 */
bool IsUsingStreamUPTheme()
{
    if (g_themeChecked) {
        return g_isStreamUPTheme;
    }

    config_t* config = obs_frontend_get_user_config();
    if (!config) {
        return g_isStreamUPTheme;
    }

    const char* themeId = config_get_string(config, "Appearance", "Theme");
    if (!themeId || !*themeId) {
        return false;
    }

    QString theme = QString::fromUtf8(themeId);
    g_isStreamUPTheme = theme.startsWith(STREAMUP_THEME_PREFIX);
    g_themeChecked = true;

    return g_isStreamUPTheme;
}

// ============================================================================
// MixerEventFilter Implementation
// ============================================================================

MixerEventFilter::MixerEventFilter(QObject* parent)
    : QObject(parent)
{
}

bool MixerEventFilter::eventFilter(QObject* watched, QEvent* event)
{
    // Watch for layout changes and child additions in the mixer
    if (event->type() == QEvent::LayoutRequest ||
        event->type() == QEvent::ChildAdded ||
        event->type() == QEvent::Show) {

        // Delay the refresh slightly to let OBS finish its layout. One
        // refresh covers a burst of events, not one each.
        static bool pending = false;
        if (!pending) {
            pending = true;
            QTimer::singleShot(50, []() {
                pending = false;
                RefreshMixerEnhancements();
            });
        }
    }

    return QObject::eventFilter(watched, event);
}

// ============================================================================
// Helper Functions
// ============================================================================

/**
 * @brief Find the mixer dock widget
 */
static QWidget* FindMixerDock()
{
    QMainWindow* mainWindow = static_cast<QMainWindow*>(obs_frontend_get_main_window());
    if (!mainWindow) {
        return nullptr;
    }

    QDockWidget* mixerDock = mainWindow->findChild<QDockWidget*>("mixerDock");
    if (!mixerDock) {
        return nullptr;
    }

    return mixerDock->widget();
}

/**
 * @brief Find all VolumeControl widgets in the mixer
 */
static QList<QWidget*> FindVolumeControls(QWidget* mixerWidget)
{
    QList<QWidget*> controls;
    if (!mixerWidget) {
        return controls;
    }

    // VolumeControl widgets are QFrames that contain a child with objectName "volLabel"
    QList<QFrame*> frames = mixerWidget->findChildren<QFrame*>();
    for (QFrame* frame : frames) {
        QLabel* volLabel = frame->findChild<QLabel*>("volLabel");
        if (volLabel) {
            controls.append(frame);
        }
    }

    return controls;
}

/**
 * @brief Center the dB label in a VolumeControl
 */
static void CenterVolumeLabel(QWidget* volumeControl)
{
    QLabel* volLabel = volumeControl->findChild<QLabel*>("volLabel");
    if (!volLabel) {
        return;
    }

    // Skip if already processed
    if (volLabel->property("streamup_centered").toBool()) {
        return;
    }

    // Set center alignment on the label itself
    volLabel->setAlignment(Qt::AlignHCenter | Qt::AlignVCenter);

    // Force the label to expand horizontally to fill its container
    // This is key - without expanding, the label stays at its minimum size
    QSizePolicy policy = volLabel->sizePolicy();
    policy.setHorizontalPolicy(QSizePolicy::Expanding);
    policy.setHorizontalStretch(1);
    volLabel->setSizePolicy(policy);

    // Remove any maximum width constraint
    volLabel->setMaximumWidth(QWIDGETSIZE_MAX);

    volLabel->setProperty("streamup_centered", true);
}

/**
 * @brief Center all content within a VolumeControl horizontally
 */
static void CenterVolumeControlContent(QWidget* volumeControl)
{
    if (!volumeControl) return;

    // Skip if already processed
    if (volumeControl->property("streamup_content_centered").toBool()) {
        return;
    }

    // Get the main layout of the VolumeControl
    QLayout* mainLayout = volumeControl->layout();
    if (!mainLayout) return;

    QBoxLayout* boxLayout = qobject_cast<QBoxLayout*>(mainLayout);
    if (boxLayout) {
        // Center all items in the layout
        boxLayout->setAlignment(Qt::AlignHCenter);

        // Iterate through layout items and center each one
        for (int i = 0; i < boxLayout->count(); ++i) {
            QLayoutItem* item = boxLayout->itemAt(i);
            if (item && item->widget()) {
                boxLayout->setAlignment(item->widget(), Qt::AlignHCenter);

                // If the widget has its own layout, center that too
                QLayout* childLayout = item->widget()->layout();
                if (childLayout) {
                    QBoxLayout* childBox = qobject_cast<QBoxLayout*>(childLayout);
                    if (childBox) {
                        childBox->setAlignment(Qt::AlignHCenter);
                    }
                }
            }
        }
    }

    // Find and center the volMeterFrame specifically
    QFrame* meterFrame = volumeControl->findChild<QFrame*>("volMeterFrame");
    if (meterFrame) {
        QLayout* meterLayout = meterFrame->layout();
        if (meterLayout) {
            // Add left margin to shift meter+slider to the right (center them)
            QMargins margins = meterLayout->contentsMargins();
            meterLayout->setContentsMargins(StreamUP::UIStyles::S(14), margins.top(), margins.right(), margins.bottom());

            QBoxLayout* meterBox = qobject_cast<QBoxLayout*>(meterLayout);
            if (meterBox) {
                meterBox->setAlignment(Qt::AlignHCenter);
            }
        }
    }

    volumeControl->setProperty("streamup_content_centered", true);
}

// Forward declaration
static QString GetFullSourceName(const QString& elidedText);
static QString FullNameOf(const QAbstractButton* button, const QString& shown);

/**
 * @brief Event filter for VolumeName buttons to maintain full text and word wrap
 *
 * OBS's VolumeName::updateLabelText() re-applies eliding on resize.
 * This filter watches for those events and restores the full source name.
 * Caches the name to avoid expensive source enumeration on every event.
 */
class VolumeNameFilter : public QObject {
public:
    explicit VolumeNameFilter(QLabel* label, const QString& initialName, QObject* parent = nullptr)
        : QObject(parent), m_label(label), m_cachedName(initialName), m_pendingUpdate(false) {}

protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        // Only respond to resize events, not every layout request
        if (event->type() == QEvent::Resize) {

            if (m_label && !m_pendingUpdate) {
                m_pendingUpdate = true;
                // Schedule restoration after OBS finishes its updates
                QTimer::singleShot(50, this, [this]() {
                    m_pendingUpdate = false;
                    if (m_label) {
                        QString currentText = m_label->text();

                        // The button knows its own name, renames included
                        const QString buttonName = FullNameOf(qobject_cast<QAbstractButton*>(parent()), currentText);
                        if (!buttonName.isEmpty()) {
                            m_cachedName = buttonName;
                        }

                        // Only re-lookup if text changed significantly (possible rename)
                        // If it's just elided version of our cached name, use cache
                        bool needsLookup = false;
                        if (buttonName.isEmpty() && !m_cachedName.isEmpty() && !currentText.startsWith(m_cachedName.left(5))) {
                            // Text prefix changed - might be a rename
                            needsLookup = true;
                        }

                        QString fullName = m_cachedName;
                        if (needsLookup || m_cachedName.isEmpty()) {
                            fullName = GetFullSourceName(currentText);
                            // Only cache a resolved name; a failed or ambiguous
                            // lookup returns the elided text unchanged, and
                            // caching that would pin a wrong label forever
                            if (!fullName.isEmpty() && fullName != currentText) {
                                m_cachedName = fullName;
                            }
                        }

                        m_label->setWordWrap(true);
                        m_label->setAlignment(Qt::AlignCenter);
                        m_label->setMaximumWidth(QWIDGETSIZE_MAX);

                        if (!fullName.isEmpty() && fullName != currentText) {
                            m_label->setText(fullName);
                        }
                    }
                });
            }
        }
        return QObject::eventFilter(watched, event);
    }

private:
    QPointer<QLabel> m_label;
    QString m_cachedName;
    bool m_pendingUpdate;
};

/**
 * @brief Get the full source name from OBS by matching elided text
 *
 * OBS's VolumeName widget elides the text, so we need to find the actual
 * source name by enumerating all sources and finding a match.
 */
static QString GetFullSourceName(const QString& elidedText)
{
    // Remove the elide character (…) and get the prefix/suffix
    QString searchText = elidedText;
    int elidePos = searchText.indexOf(QChar(0x2026)); // Unicode ellipsis
    if (elidePos < 0) {
        elidePos = searchText.indexOf("...");
    }

    QString prefix, suffix;
    if (elidePos >= 0) {
        prefix = searchText.left(elidePos);
        suffix = searchText.mid(elidePos + 1); // Skip the ellipsis
        if (suffix.startsWith("..")) {
            suffix = suffix.mid(2);
        }
    } else {
        // No eliding, return as-is
        return elidedText;
    }

    // Enumerate all sources, matching on both prefix and suffix and counting
    // matches. Sources like "[AUD] AG08 Ch. 1/2" often share an elided prefix,
    // so a prefix-only first match would relabel every strip to the same name.
    struct MatchData {
        QString prefix;
        QString suffix;
        QString match;
        int count = 0;
    };

    auto enumSources = [](void* param, obs_source_t* source) -> bool {
        if (!source) return true;

        auto* data = static_cast<MatchData*>(param);

        const char* name = obs_source_get_name(source);
        if (!name) return true;

        QString sourceName = QString::fromUtf8(name);

        if (sourceName.startsWith(data->prefix) && sourceName.endsWith(data->suffix)) {
            data->match = sourceName;
            data->count++;
        }

        return true;
    };

    MatchData data{prefix, suffix, QString(), 0};
    obs_enum_sources(enumSources, &data);

    // Scene sources can also appear in the mixer
    obs_enum_scenes(enumSources, &data);

    // Only trust an unambiguous match; otherwise leave OBS's eliding alone
    if (data.count != 1) {
        return elidedText;
    }

    return data.match;
}

/**
 * @brief The full name a VolumeName button holds, or empty when it holds none
 *
 * OBS keeps the whole name as the button's own text and shortens only the label
 * inside it. Checked against what is shown, in case an OBS version does not.
 */
static QString FullNameOf(const QAbstractButton* button, const QString& shown)
{
    const QString name = button ? button->text() : QString();
    if (name.isEmpty() || name == shown) {
        return name;
    }
    const qsizetype cut = shown.indexOf(QChar(0x2026));
    if (cut < 0 || !name.startsWith(shown.left(cut)) || !name.endsWith(shown.mid(cut + 1))) {
        return QString();
    }
    return name;
}

/**
 * @brief Re-tint a mixer button's icon to match its palette text colour
 *
 * OBS core's VolumeControl::updateButtons() sets raw black resource SVGs on
 * both the mute and monitor buttons on every state refresh, but idian only
 * re-tints the button whose state class actually changed. Clicking one button
 * therefore leaves the other button's freshly-set icon black until a hover
 * re-tints it. This recolours the icon ourselves (same composition approach
 * as idian's recolorPixmap, reimplemented locally so we don't depend on
 * idian headers).
 */
static void TintButtonIcon(QAbstractButton* button)
{
    if (!button) {
        return;
    }

    QIcon icon = button->icon();
    if (icon.isNull()) {
        return;
    }

    // No work if this icon is already the one we tinted. Checked-state icon
    // swaps below still participate in this guard: the swapped icon is set
    // via setIcon(), so its post-tint cacheKey is what gets stored, and core
    // replacing the icon on the next state refresh produces a fresh key.
    qint64 key = icon.cacheKey();
    if (key == button->property("streamup_tint_key").toLongLong()) {
        return;
    }

    // Core uses the same audio.svg glyph for muted and unmuted; show a proper
    // muted-speaker glyph when the mute button is checked. Leave mute-warning
    // alone (core already sets the warning glyph) and never swap the monitor
    // button (its headphone icons already differ per state).
    QStringList classes = button->property("class").toString().split(' ');
    if (classes.contains("btn-mute") && !classes.contains("mute-warning") && button->isChecked()) {
        QIcon muteIcon(":/res/images/mute.svg");
        if (!muteIcon.isNull()) {
            icon = muteIcon;
        }
    }

    QPixmap pixmap = icon.pixmap(button->iconSize(), button->devicePixelRatioF());
    if (pixmap.isNull()) {
        // Nothing to tint; remember the key so we don't retry every paint
        button->setProperty("streamup_tint_key", key);
        return;
    }

    QColor color = button->palette().color(QPalette::ButtonText);

    QPainter painter(&pixmap);
    painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
    painter.fillRect(pixmap.rect(), color);
    painter.end();

    button->setIcon(QIcon(pixmap));

    // setIcon() creates a new icon with a new cacheKey; store the post-tint
    // key so the next paint sees a match and does no work
    button->setProperty("streamup_tint_key", button->icon().cacheKey());
}

/**
 * @brief Event filter that re-tints mute/monitor icons whenever OBS replaces them
 */
class IconTintFilter : public QObject {
public:
    explicit IconTintFilter(QObject* parent = nullptr) : QObject(parent) {}

protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (event->type() == QEvent::Paint) {
            QAbstractButton* button = qobject_cast<QAbstractButton*>(watched);
            if (button && !button->icon().isNull() &&
                button->icon().cacheKey() != button->property("streamup_tint_key").toLongLong()) {
                // Defer the re-tint out of the paint event; TintButtonIcon's
                // key comparison guards against re-entry
                QPointer<QAbstractButton> guard(button);
                QTimer::singleShot(0, this, [guard]() {
                    TintButtonIcon(guard);
                });
            }
        }
        return QObject::eventFilter(watched, event);
    }
};

/**
 * @brief Install icon tint watchers on the mute/monitor buttons of a VolumeControl
 */
static void InstallIconTintWatchers(QWidget* volumeControl)
{
    QList<QAbstractButton*> buttons = volumeControl->findChildren<QAbstractButton*>();

    for (QAbstractButton* button : buttons) {
        // idian stores style classes as a space-separated "class" property
        QStringList classes = button->property("class").toString().split(' ');
        if (!classes.contains("btn-mute") && !classes.contains("btn-monitor")) {
            continue;
        }

        // Skip if already processed
        if (button->property("streamup_tintwatch").toBool()) {
            continue;
        }

        IconTintFilter* filter = new IconTintFilter(button);
        button->installEventFilter(filter);
        button->setProperty("streamup_tintwatch", true);

        // Tint whatever icon is currently set
        TintButtonIcon(button);
    }
}

/**
 * @brief Style the VolumeName button - ensure label is centered
 * Note: Visual styling (rounded corners, hover) is handled by theme CSS
 */
static void StyleVolumeNameButton(QAbstractButton* button)
{
    // Center the internal label vertically
    QLabel* label = button->findChild<QLabel*>();
    if (label) {
        label->setAlignment(Qt::AlignCenter);
    }
}

/**
 * @brief Enable multi-line source names in a VolumeControl
 */
static void EnableMultiLineName(QWidget* volumeControl)
{
    // Find the VolumeName button (it's a QAbstractButton with class "VolumeName")
    QList<QAbstractButton*> buttons = volumeControl->findChildren<QAbstractButton*>();

    for (QAbstractButton* button : buttons) {
        QString className = QString::fromUtf8(button->metaObject()->className());

        if (className == "VolumeName") {
            // Skip if already processed
            if (button->property("streamup_multiline").toBool()) {
                return;
            }

            // Apply styling (rounded corners, no border on hover, margin)
            StyleVolumeNameButton(button);

            // Find the internal QLabel
            QLabel* nameLabel = button->findChild<QLabel*>();
            if (nameLabel) {
                QString currentText = nameLabel->text();

                // Get the full source name by looking it up from OBS
                QString fullName = FullNameOf(button, currentText);
                if (fullName.isEmpty()) {
                    fullName = GetFullSourceName(currentText);
                }

                // Enable word wrap
                nameLabel->setWordWrap(true);
                nameLabel->setAlignment(Qt::AlignCenter);

                // Set the full text (not elided)
                if (!fullName.isEmpty() && fullName != currentText) {
                    nameLabel->setText(fullName);
                }

                // Remove maximum width constraint to allow wrapping
                // The default is 140px which forces eliding
                button->setMaximumWidth(QWIDGETSIZE_MAX);
                nameLabel->setMaximumWidth(QWIDGETSIZE_MAX);

                // Set a reasonable minimum height for multi-line
                button->setMinimumHeight(StreamUP::UIStyles::S(32));

                // Install event filter to maintain our changes after OBS re-elides
                // Filter caches the name to avoid expensive lookups; seed the
                // cache only when the lookup actually resolved a full name
                QString cacheSeed = (fullName != currentText) ? fullName : QString();
                VolumeNameFilter* filter = new VolumeNameFilter(nameLabel, cacheSeed, button);
                button->installEventFilter(filter);

                button->setProperty("streamup_multiline", true);
            }
            break;
        }
    }
}

// ============================================================================
// Public API
// ============================================================================

void EnhanceVolumeControl(QWidget* volumeControl)
{
    if (!volumeControl) {
        return;
    }

    // Reduce internal margins to make channel background tighter
    if (!volumeControl->property("streamup_margins_set").toBool()) {
        // Adjust the VolumeControl's own layout margins
        QLayout* layout = volumeControl->layout();
        if (layout) {
            layout->setContentsMargins(StreamUP::UIStyles::S(2), StreamUP::UIStyles::S(4), StreamUP::UIStyles::S(2), StreamUP::UIStyles::S(4));
        }

        // Also adjust any child widget layouts
        QList<QWidget*> children = volumeControl->findChildren<QWidget*>();
        for (QWidget* child : children) {
            QLayout* childLayout = child->layout();
            if (childLayout) {
                QMargins margins = childLayout->contentsMargins();
                // Reduce horizontal margins
                childLayout->setContentsMargins(
                    qMin(margins.left(), 2),
                    margins.top(),
                    qMin(margins.right(), 2),
                    margins.bottom()
                );
            }
        }

        volumeControl->setProperty("streamup_margins_set", true);
    }

    // The centring and the wrapped names are made for upright channels. On a
    // horizontal mixer they spread each row out and make it chunky, so a
    // horizontal channel only gets the tighter margins and the icon tint.
    QSlider* slider = volumeControl->findChild<QSlider*>();
    const bool horizontal = slider && slider->orientation() == Qt::Horizontal;
    if (!horizontal) {
        // Center the dB label
        CenterVolumeLabel(volumeControl);

        // Center all content horizontally
        CenterVolumeControlContent(volumeControl);

        // Enable multi-line source names
        EnableMultiLineName(volumeControl);
    }

    // Keep mute/monitor icons tinted after OBS replaces them
    InstallIconTintWatchers(volumeControl);
}

void RefreshMixerEnhancements()
{
    if (!IsOBS32_1OrNewer() || !ThemeEnhancements::IsTweakActive(ThemeEnhancements::Tweak::Mixer)) {
        return;
    }

    QWidget* mixerWidget = FindMixerDock();
    if (!mixerWidget) {
        return;
    }

    QList<QWidget*> volumeControls = FindVolumeControls(mixerWidget);

    for (QWidget* control : volumeControls) {
        EnhanceVolumeControl(control);
    }
}

/**
 * @brief Adjust the mixer toolbar to add padding on left and right edges
 */
static void AdjustMixerToolbar(QWidget* mixerWidget)
{
    if (!mixerWidget) return;

    // Find the toolbar
    QToolBar* toolbar = mixerWidget->findChild<QToolBar*>();
    if (!toolbar) {
        return;
    }

    // Skip if already processed
    if (toolbar->property("streamup_toolbar_adjusted").toBool()) {
        return;
    }

    // Add margins to toolbar contents
    toolbar->setContentsMargins(StreamUP::UIStyles::S(8), 0, StreamUP::UIStyles::S(8), 0);

    // Find buttons and adjust their margins via stylesheet
    QList<QPushButton*> buttons = toolbar->findChildren<QPushButton*>();
    for (QPushButton* btn : buttons) {
        QString text = btn->text();
        if (text.contains("hidden", Qt::CaseInsensitive)) {
            // Add left margin to the hidden button via stylesheet
            QString currentStyle = btn->styleSheet();
            btn->setStyleSheet(StreamUP::UIStyles::scale_qss(currentStyle + " QPushButton { margin-left: 8px; }"));
        } else if (text.contains("Options", Qt::CaseInsensitive)) {
            // Add left margin to push Options button away from the icons
            QString currentStyle = btn->styleSheet();
            btn->setStyleSheet(StreamUP::UIStyles::scale_qss(currentStyle + " QPushButton { margin-left: 16px; }"));
        }
    }

    toolbar->setProperty("streamup_toolbar_adjusted", true);
}

// Switched off (or the theme changed): the watchers come off every channel, so
// nothing is left looking at the mixer. The layout itself settles back on the
// next OBS start.
static void RemoveMixerWatchers()
{
    CleanupMixerEnhancements();
    QWidget* mixerWidget = FindMixerDock();
    if (!mixerWidget)
        return;
    for (QAbstractButton* button : mixerWidget->findChildren<QAbstractButton*>()) {
        if (!button->property("streamup_tintwatch").toBool() && !button->property("streamup_multiline").toBool())
            continue;
        for (QObject* child : button->children()) {
            if (dynamic_cast<IconTintFilter*>(child) || dynamic_cast<VolumeNameFilter*>(child))
                child->deleteLater();
        }
        button->setProperty("streamup_tintwatch", false);
        button->setProperty("streamup_multiline", false);
    }
}

void ApplyMixerEnhancements()
{
    // Mixer enhancements require OBS 32.1+ due to mixer layout changes
    if (!IsOBS32_1OrNewer() || !ThemeEnhancements::IsTweakActive(ThemeEnhancements::Tweak::Mixer)) {
        if (g_mixerFilter)
            RemoveMixerWatchers();
        return;
    }

    // Create event filter if needed
    if (!g_mixerFilter) {
        g_mixerFilter = new MixerEventFilter();
    }

    // Find and watch the mixer dock
    QWidget* mixerWidget = FindMixerDock();
    if (mixerWidget && !g_mixerWatcherInstalled) {
        // Install filter on the mixer widget to catch layout changes
        mixerWidget->installEventFilter(g_mixerFilter);

        // Also install on scroll areas inside the mixer
        QList<QScrollArea*> scrollAreas = mixerWidget->findChildren<QScrollArea*>();
        for (QScrollArea* area : scrollAreas) {
            area->installEventFilter(g_mixerFilter);
            if (area->widget()) {
                area->widget()->installEventFilter(g_mixerFilter);
            }
        }

        g_mixerWatcherInstalled = true;
    }

    // Adjust toolbar margins
    if (mixerWidget) {
        AdjustMixerToolbar(mixerWidget);
    }

    // Apply enhancements to existing volume controls
    RefreshMixerEnhancements();

    // Re-apply after a delay to catch late-loaded sources.
    // Guard against the filter being cleaned up before the timer fires (issue #10).
    QTimer::singleShot(500, []() {
        if (g_mixerFilter)
            RefreshMixerEnhancements();
    });

    QTimer::singleShot(2000, []() {
        if (g_mixerFilter)
            RefreshMixerEnhancements();
    });
}

void ResetThemeCache()
{
    g_themeChecked = false;
}

void CleanupMixerEnhancements()
{
    // Remove event filters from mixer widgets BEFORE deleting the filter
    // to avoid use-after-free if Qt dispatches events during shutdown (issue #10).
    if (g_mixerFilter && g_mixerWatcherInstalled) {
        QWidget* mixerWidget = FindMixerDock();
        if (mixerWidget) {
            mixerWidget->removeEventFilter(g_mixerFilter);
            QList<QScrollArea*> scrollAreas = mixerWidget->findChildren<QScrollArea*>();
            for (QScrollArea* area : scrollAreas) {
                area->removeEventFilter(g_mixerFilter);
                if (area->widget()) {
                    area->widget()->removeEventFilter(g_mixerFilter);
                }
            }
        }
    }
    delete g_mixerFilter;
    g_mixerFilter = nullptr;
    g_mixerWatcherInstalled = false;
    g_themeChecked = false;
}

} // namespace MixerEnhancements
} // namespace StreamUP
