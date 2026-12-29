#include "inner_dock_host.hpp"
#include <QLayout>
#include <QTimer>
#include <QPalette>
#include <QRegion>
#include <QResizeEvent>
#include <QPainterPath>
#include <streamup/debug-logger.hpp>
#include "multidock_dock.hpp"
#include "multidock_utils.hpp"
#include "add_dock_dialog.hpp"
#include "persistence.hpp"
#include <streamup/ui/gallery-style.hpp>
#include <obs-module.h>
#include <QAction>
#include <QApplication>
#include <QWidget>
#include <QLabel>
#include <QSizePolicy>
#include <QEvent>
#include <QMouseEvent>
#include <QPushButton>
#include <QHBoxLayout>
#include <QTabBar>
#include <QToolBar>
#include <QGuiApplication>
#include <QPointer>
#include <QScreen>

namespace StreamUP {
namespace MultiDock {

// Floatable, so dragging a dock out by its title takes it out of the MultiDock.
static constexpr QDockWidget::DockWidgetFeatures kUnlockedFeatures =
    QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetFloatable;

InnerDockHost::InnerDockHost(const QString& multiDockId, QWidget* parent)
    : QMainWindow(parent)
    , m_multiDockId(multiDockId)
    , m_docksLocked(false)
{
    SetupDockOptions();

    m_holdTimer.setSingleShot(true);
    connect(&m_holdTimer, &QTimer::timeout, this, [this]() {
        // Hidden behind another tab, or OBS is in the tray: it has not had its
        // real size yet.
        if (isVisible()) {
            EndHold();
        } else {
            m_endHoldOnceSeen = true;
        }
    });
    m_restoreTimer.setSingleShot(true);
    m_restoreTimer.setInterval(60);
    connect(&m_restoreTimer, &QTimer::timeout, this, &InnerDockHost::RestoreHeldLayout);

    // Toolbar is now created by MultiDockDock instead
    
    // No timers - we save on OBS shutdown and update UI immediately when needed
    
    StreamUP::DebugLogger::LogDebugFormat("MultiDock", "Host Creation", "Created InnerDockHost for '%s'", 
         m_multiDockId.toUtf8().constData());
}

InnerDockHost::~InnerDockHost()
{
    // Last line of defence. The docks should already have gone back at
    // OBS_FRONTEND_EVENT_EXIT, but anything still captured here would be
    // deleted by Qt as a child of this host while OBS still holds its own
    // shared_ptr to it - see ReleaseAllDocks.
    ReleaseAllDocks();

    StreamUP::DebugLogger::LogDebugFormat("MultiDock", "Host Destruction", "Destroying InnerDockHost for '%s'", 
         m_multiDockId.toUtf8().constData());
}

void InnerDockHost::ReleaseAllDocks()
{
    EndHold();

    // GetAllDocks hands back a copy, so removing as we go is safe.
    const QList<QDockWidget*> docks = GetAllDocks();
    if (docks.isEmpty()) {
        return;
    }

    // Ownership is the only thing that matters here, not layout. RemoveDock
    // puts a dock back where it came from and shows it, which is right when
    // somebody takes a dock out of a MultiDock by hand, and wrong on the way
    // out: OBS is closing, so the user gets a last look at their docks being
    // dealt back into the main window one at a time.
    //
    // So the dock is handed to the main window as a plain child and left
    // hidden. That is all Qt needs to stop treating it as ours to delete, and
    // OBS deletes it from ~OBSBasic moments later anyway. The capture list has
    // already been saved, so the MultiDock picks them all up again on the next
    // start.
    for (QDockWidget* dock : docks) {
        if (!dock) {
            continue;
        }

        const DockId dockId = CapturedIdOf(dock);
        const CapturedDock captured = m_capturedDocks.value(dockId);

        DisconnectDockSignals(dock);
        RestoreContentConstraints(captured);
        removeDockWidget(dock);

        dock->setMinimumSize(captured.original.minimumSize);
        dock->setMaximumSize(captured.original.maximumSize);
        dock->setContextMenuPolicy(captured.original.contextMenuPolicy);

        if (captured.original.main) {
            dock->setParent(captured.original.main);
        }
        dock->hide();

        m_capturedDocks.remove(dockId);
    }

    StreamUP::DebugLogger::LogInfoFormat("MultiDock", "Released %d dock(s) from MultiDock '%s' back to OBS",
         (int)docks.size(), m_multiDockId.toUtf8().constData());
}

void InnerDockHost::ReturnAllDocks()
{
    EndHold();

    for (QDockWidget* dock : GetAllDocks()) {
        // Inside a closed MultiDock it was not on screen, so it does not pop
        // up now. Its entry in the Docks menu brings it back.
        const QDockWidget* outer = OuterDockOf(dock);
        const bool shown = outer && !outer->isHidden() && !dock->isHidden();
        RemoveDock(dock);
        dock->setVisible(shown);
    }
}

DockId InnerDockHost::CapturedIdOf(const QDockWidget* dock) const
{
    if (dock) {
        for (auto it = m_capturedDocks.cbegin(); it != m_capturedDocks.cend(); ++it) {
            if (it->widget.data() == dock) {
                return it.key();
            }
        }
    }
    return DockId();
}

QStringList InnerDockHost::GetMissingDockIds() const
{
    QStringList ids;
    for (auto it = m_capturedDocks.cbegin(); it != m_capturedDocks.cend(); ++it) {
        if (!it->widget) {
            ids.append(it.key());
        }
    }
    return ids;
}

void InnerDockHost::ForgetMissingDock(const DockId& id)
{
    const auto it = m_capturedDocks.constFind(id);
    if (it != m_capturedDocks.cend() && !it->widget) {
        m_capturedDocks.remove(id);
    }
}

void InnerDockHost::RefreshDockId(QDockWidget* dock)
{
    const DockId before = CapturedIdOf(dock);
    const DockId now = GenerateDockId(dock);
    if (before.isEmpty() || before == now || m_capturedDocks.value(now).widget) {
        return;
    }
    const CapturedDock captured = m_capturedDocks.take(before);
    m_capturedDocks.insert(now, captured);
}


void InnerDockHost::SetupDockOptions()
{
    setDockOptions(AllowTabbedDocks | AllowNestedDocks | AnimatedDocks);
    setTabPosition(Qt::AllDockWidgetAreas, QTabWidget::South);

    // Don't create a central widget - let docks fill the entire space
    // This allows dock widgets to use all available space

    // Set window flags to prevent overlap with parent title
    setWindowFlags(Qt::Widget);

    // Set auto-fill background to use the palette properly (like QFrame does)
    setAutoFillBackground(true);

    // Set object name for styling
    // Theme hook: QMainWindow#InnerDockHost — the OBS theme owns appearance
    // (background, border, border-radius, etc.). We only ship structural rules.
    setObjectName("InnerDockHost");

    // Whether this paints a background, and in what colour, is decided by the
    // theme through MultiDockDock's multidockBodyColor property. Left alone here
    // so a theme that asks for nothing gets the default appearance.

    // Set object name for styling
    // Theme hook: QMainWindow#InnerDockHost — the OBS theme owns appearance
    // (background, border, border-radius, etc.). We only ship structural rules.
    setObjectName("InnerDockHost");

    // This QMainWindow paints a square background over the rounded container
    // behind it. Not painting at all leaves stale pixels in the corners, since
    // nothing clears them, so instead it paints the SAME colour the container
    // does: the join is then invisible and the rounded corners belong to the
    // container, which is drawn around it.
    //
    // Set through the palette rather than a stylesheet on purpose. A stylesheet
    // on this widget drags the MultiDock's title bar colours into the stylesheet
    // with it and the title comes out inverted.
    QPalette hostPalette = palette();
    hostPalette.setColor(QPalette::Window, QColor(9, 9, 9)); // matches --bg_darkest
    setPalette(hostPalette);
    setAutoFillBackground(true);

    // Set content margins to create gap between docks and edges
    setContentsMargins(0, 0, 0, 0);

}



void InnerDockHost::AddDock(QDockWidget* dock, Qt::DockWidgetArea area)
{
    if (!dock) {
        return;
    }
    
    // A record whose dock is gone does not count. OBS deletes a dock and makes
    // it again under the same name, as it does with Twitch chat when the
    // profile changes, and the new one takes over the record.
    DockId dockId = GenerateDockId(dock);
    if (IsCaptured(dock) || m_capturedDocks.value(dockId).widget) {
        StreamUP::DebugLogger::LogWarningFormat("MultiDock", "Add Dock", "Dock '%s' is already captured",
             dockId.toUtf8().constData());
        return;
    }
    
    // Record original placement and size information
    OriginalPlacement original;
    original.main = qobject_cast<QMainWindow*>(dock->parent());
    if (original.main) {
        original.area = original.main->dockWidgetArea(dock);
        original.wasFloating = dock->isFloating();
    } else {
        original.area = Qt::RightDockWidgetArea;
        original.wasFloating = false;
    }
    
    // Store original size constraints
    original.minimumSize = dock->minimumSize();
    original.maximumSize = dock->maximumSize();
    original.sizeHint = dock->sizeHint();
    
    // Store original context menu policy
    original.contextMenuPolicy = dock->contextMenuPolicy();

    // Store original class property for theme styling
    original.classProperty = dock->property("class");

    // Store captured dock info
    CapturedDock captured;
    captured.widget = dock;
    captured.original = original;
    m_capturedDocks[dockId] = captured;

    // It lives here now, so no other MultiDock waits for it to come back.
    if (QMainWindow* mainWindow = GetObsMainWindow()) {
        for (InnerDockHost* host : mainWindow->findChildren<InnerDockHost*>()) {
            if (host != this) {
                host->ForgetMissingDock(dockId);
            }
        }
    }
    
    // Move dock to this host - let it behave naturally
    addDockWidget(area, dock);
    ConnectDockSignals(dock);

    // Set object name for theme styling
    dock->setProperty("class", "MultiDockContainedDock");

    // The held layout has no place for this dock. Whoever is restoring a
    // layout gives the one that has next.
    m_heldLayout.clear();

    // Keep dock completely original - no custom modifications
    
    // Don't hide toolbars - users expect to see them
    
    // Ensure proper positioning and prevent overlap with parent
    dock->setFloating(false);
    dock->setAllowedAreas(Qt::AllDockWidgetAreas);
    
    // Set dock features based on lock state
    if (m_docksLocked) {
        dock->setFeatures(QDockWidget::NoDockWidgetFeatures);
    } else {
        dock->setFeatures(kUnlockedFeatures);
    }
    
    // Relax the captured dock's own minimum while it lives in the MultiDock.
    // A single wide dock (Twitch chat is the usual culprit) would otherwise set
    // the floor for the whole MultiDock and stop it being dragged narrow. The
    // original constraints are restored in RemoveDock.
    dock->setMinimumSize(StreamUP::UIStyles::S(80), StreamUP::UIStyles::S(80));

    // Make dock fill available space.
    dock->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    if (dock->widget()) {
        dock->widget()->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    }

    RelaxContentConstraints(m_capturedDocks[dockId]);
    
    // Make dock visible
    dock->show();
    dock->raise();
    
    // Update toolbar state
    UpdateToolBarState();
    QTimer::singleShot(0, this, &InnerDockHost::SyncDockTicks);
    
    StreamUP::DebugLogger::LogDebugFormat("MultiDock", "Dock Management", "Added dock '%s' to MultiDock '%s'", 
         dock->windowTitle().toUtf8().constData(), m_multiDockId.toUtf8().constData());
}

void InnerDockHost::RemoveDock(QDockWidget* dock)
{
    if (!dock) {
        return;
    }
    
    const DockId dockId = CapturedIdOf(dock);
    if (dockId.isEmpty()) {
        return;
    }
    
    CapturedDock captured = m_capturedDocks[dockId];
    DisconnectDockSignals(dock);
    RestoreContentConstraints(captured);

    // Restore original size constraints
    dock->setMinimumSize(captured.original.minimumSize);
    dock->setMaximumSize(captured.original.maximumSize);
    
    // Toolbars were not hidden, so no need to restore them
    
    // No custom modifications were made, so nothing to remove
    
    // Remove from this host
    const bool draggedOut = dock->isFloating();
    removeDockWidget(dock);
    if (draggedOut) {
        // Qt keeps the layout from before a drag that ends outside, and places
        // nothing new while it has one. Restoring a layout clears it.
        restoreState(saveState());
    }

    // Restore original settings
    dock->setContextMenuPolicy(captured.original.contextMenuPolicy);

    // Restore original class property for theme styling
    if (captured.original.classProperty.isValid()) {
        dock->setProperty("class", captured.original.classProperty);
    } else {
        // Clear the property if there wasn't one originally
        dock->setProperty("class", QVariant());
    }
    
    // Return to original parent if possible
    QMainWindow* mainWindow = GetObsMainWindow();
    QMainWindow* home = captured.original.main ? captured.original.main.data() : mainWindow;
    if (home) {
        const Qt::DockWidgetArea area = captured.original.area;
        home->addDockWidget(area == Qt::NoDockWidgetArea ? Qt::RightDockWidgetArea : area, dock);
        // Docked first, even when it is about to float: a dock that arrives
        // floating leaves Qt's layout stuck, and later docks are never placed.
        dock->setFloating(false);
        dock->setFloating(captured.original.wasFloating);
    }

    // An ordinary OBS dock again, so it follows OBS's own Lock Docks.
    const QAction* lock = mainWindow ? mainWindow->findChild<QAction*>("lockDocks") : nullptr;
    dock->setFeatures(lock && lock->isChecked() ? QDockWidget::NoDockWidgetFeatures : kUnlockedFeatures);
    
    // Remove from captured list
    m_capturedDocks.remove(dockId);
    m_heldLayout.clear(); // it would leave a gap where this dock was
    
    // Update toolbar state
    UpdateToolBarState();
    
    StreamUP::DebugLogger::LogDebugFormat("MultiDock", "Dock Management", "Removed dock '%s' from MultiDock '%s'", 
         dock->windowTitle().toUtf8().constData(), m_multiDockId.toUtf8().constData());
}


void InnerDockHost::TakeOutDock(QDockWidget* dock, QRect place)
{
    if (!IsCaptured(dock)) {
        return;
    }

    // Left floating just off where it was. Its old place in the main window may
    // be long gone, or behind a tab, and then it looks as if it vanished.
    if (place.isEmpty()) {
        const int step = StreamUP::UIStyles::S(40);
        const QSize size = dock->size().expandedTo(QSize(StreamUP::UIStyles::S(240), StreamUP::UIStyles::S(180)));
        place = QRect(mapToGlobal(QPoint(step, step)), size);
    }
    if (const QScreen* screen = QGuiApplication::screenAt(place.center())) {
        const QRect room = screen->availableGeometry();
        place.setSize(place.size().boundedTo(room.size()));
        place.moveLeft(qBound(room.left(), place.left(), room.right() - place.width() + 1));
        place.moveTop(qBound(room.top(), place.top(), room.bottom() - place.height() + 1));
    }

    EndHold();
    RemoveDock(dock);

    dock->setFloating(true);
    dock->resize(place.size());
    dock->move(place.topLeft());
    dock->show();
    dock->raise();
    dock->activateWindow();
}

void InnerDockHost::TakeInDock(QDockWidget* dock)
{
    if (!dock || IsCaptured(dock)) {
        return;
    }
    EndHold();

    // Below the lowest dock when there is more height than width, beside the
    // furthest one otherwise.
    const bool tall = height() > width();
    QDockWidget* last = nullptr;
    for (QDockWidget* inside : GetAllDocks()) {
        if (inside->isHidden() || inside->isFloating() || dockWidgetArea(inside) == Qt::NoDockWidgetArea) {
            continue;
        }
        const auto end = [tall](const QDockWidget* d) { return tall ? d->geometry().bottom() : d->geometry().right(); };
        if (!last || end(inside) > end(last)) {
            last = inside;
        }
    }
    const Qt::DockWidgetArea area = last ? dockWidgetArea(last) : Qt::RightDockWidgetArea;
    const Qt::Orientation way = tall ? Qt::Vertical : Qt::Horizontal;
    AddDock(dock, area);
    addDockWidget(area, dock, way);

    // A fair share of the room. Qt gives the newcomer most of it.
    QPointer<QDockWidget> added(dock);
    QTimer::singleShot(0, this, [this, added, way]() {
        if (added && added->parent() == this) {
            const int room = way == Qt::Vertical ? height() : width();
            resizeDocks({added}, {room / qMax(1, int(GetAllDocks().size()))}, way);
        }
    });
}

void InnerDockHost::TakeOutWhenDropped(QDockWidget* dock)
{
    // It floats as soon as the drag starts, and may still be dropped back in.
    QPointer<QDockWidget> dragged(dock);
    QTimer::singleShot(50, this, [this, dragged]() {
        if (!dragged || !dragged->isFloating()) {
            return;
        }
        if (QGuiApplication::mouseButtons() & Qt::LeftButton) {
            TakeOutWhenDropped(dragged);
            return;
        }
        TakeOutDock(dragged, QRect(dragged->pos(), dragged->size()));
    });
}

QList<QDockWidget*> InnerDockHost::GetAllDocks() const
{
    QList<QDockWidget*> result;
    for (const CapturedDock& captured : m_capturedDocks) {
        if (captured.widget) {
            result.append(captured.widget);
        }
    }
    return result;
}

void InnerDockHost::RestoreLayout(const QByteArray& layout)
{
    if (!layout.isEmpty()) {
        if (m_holding) {
            m_heldLayout = layout;
            m_heldSize = size();
        }

        // Skip toolbar-related restoration to avoid crashes
        // Only restore dock positions and geometry
        restoreState(layout);
        
        // Clean up any toolbars that might have been restored, but do it safely
        QList<QToolBar*> toolBars = findChildren<QToolBar*>();
        for (QToolBar* tb : toolBars) {
            if (tb && (tb->objectName() == "MultiDockToolBar" || tb->parent() == this)) {
                // Safely remove toolbar without immediate deletion
                tb->hide();
                tb->setVisible(false);
                removeToolBar(tb);
                // Safely remove and schedule for deletion
                tb->setParent(nullptr);
                tb->deleteLater();
            }
        }
        
        // Fix any dock positioning issues after restoration
        QList<QDockWidget*> docks = GetAllDocks();
        for (QDockWidget* dock : docks) {
            if (dock) {
                // Ensure docks are properly positioned and visible
                dock->show();
                dock->raise();
                // Reset any size constraints that might cause overlap
                dock->setFloating(false);
                
                // Reapply dock features based on current lock state
                if (m_docksLocked) {
                    dock->setFeatures(QDockWidget::NoDockWidgetFeatures);
                } else {
                    dock->setFeatures(kUnlockedFeatures);
                }
                dock->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
                if (dock->widget()) {
                    dock->widget()->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
                }
            }
        }
        
        if (m_holding) {
            // Picking a tab is arranging the docks too. Qt makes the tab bars
            // itself, so they are only here to watch now.
            for (QTabBar* tabs : findChildren<QTabBar*>(Qt::FindDirectChildrenOnly)) {
                tabs->removeEventFilter(this);
                tabs->installEventFilter(this);
            }
        }

        // Update toolbar state after restoration
        UpdateToolBarState();
        
        // Reapply dock features immediately after layout restoration
        ReapplyDockFeatures();
        
        StreamUP::DebugLogger::LogDebugFormat("MultiDock", "Layout Restore", "Restored layout for MultiDock '%s'", 
             m_multiDockId.toUtf8().constData());
    }
}

void InnerDockHost::HoldLayout()
{
    m_holding = true;
    m_endHoldOnceSeen = false;
}

void InnerDockHost::EndHoldAfter(int ms)
{
    if (m_holding) {
        m_holdTimer.start(ms);
    }
}

void InnerDockHost::EndHold()
{
    m_holding = false;
    m_endHoldOnceSeen = false;
    m_heldLayout.clear();
    m_holdTimer.stop();
    m_restoreTimer.stop();
}

void InnerDockHost::RestoreHeldLayout()
{
    if (!m_holding || m_heldLayout.isEmpty() || size() == m_heldSize) {
        return;
    }

    const QByteArray layout = m_heldLayout; // RestoreLayout sets it again
    RestoreLayout(layout);
}

bool InnerDockHost::event(QEvent* event)
{
    if (m_holding) {
        switch (event->type()) {
        case QEvent::Resize:
            m_restoreTimer.start();
            break;
        case QEvent::Show:
            m_restoreTimer.start();
            if (m_endHoldOnceSeen) {
                m_holdTimer.start(2000);
            }
            break;
        case QEvent::MouseButtonPress: // the line between two docks
            EndHold();
            break;
        default:
            break;
        }
    }
    return QMainWindow::event(event);
}

QByteArray InnerDockHost::SaveLayout() const
{
    // Just save the state as is - we'll handle cleanup during restore
    // This avoids the complex const_cast operations that could cause issues
    return saveState();
}

QStringList InnerDockHost::GetCapturedDockIds() const
{
    return m_capturedDocks.keys();
}

void InnerDockHost::ShowAddDockDialog()
{
    AddDockDialog dialog(m_multiDockId, this);
    if (dialog.exec() == QDialog::Accepted) {
        if (QDockWidget* selectedDock = dialog.GetSelectedDock()) {
            EndHold();
            AddDock(selectedDock);
        }
    }
}




void InnerDockHost::RelaxContentConstraints(CapturedDock& captured)
{
    QDockWidget* dock = captured.widget;
    if (!dock) {
        return;
    }

    QWidget* content = dock->widget();
    if (!content) {
        return;
    }

    // Qt's default SetDefaultConstraint makes a layout impose its minimum size
    // on the widget holding it, and a QDockWidget will not go below that. It is
    // why relaxing the dock's own minimum above is not enough on its own: the
    // Vertical Canvas keeps the width its layout asks for and the MultiDock
    // cannot be dragged past it, so the canvas ends up with a slice cut off the
    // edge rather than being made smaller. Lifting the constraint lets the
    // layout squeeze its children instead.
    //
    // Deliberately NOT done by reparenting the content. A scroll area between
    // the dock and its content breaks every theme rule written against a dock's
    // direct child, which is how the rounded corners on the Scene Organiser and
    // the Aitum keyer were lost.
    captured.contentWidget = content;
    captured.contentMinimumSize = content->minimumSize();
    content->setMinimumSize(0, 0);

    if (QLayout* layout = content->layout()) {
        captured.contentSizeConstraint = static_cast<int>(layout->sizeConstraint());
        layout->setSizeConstraint(QLayout::SetNoConstraint);
    }

    StreamUP::DebugLogger::LogDebugFormat("MultiDock", "Dock Management",
         "Relaxed layout constraints on dock '%s'",
         dock->windowTitle().toUtf8().constData());
}

void InnerDockHost::RestoreContentConstraints(const CapturedDock& captured)
{
    QWidget* content = captured.contentWidget;
    if (!content) {
        return; // never relaxed, or the content is already gone
    }

    content->setMinimumSize(captured.contentMinimumSize);

    if (QLayout* layout = content->layout()) {
        if (captured.contentSizeConstraint >= 0) {
            layout->setSizeConstraint(
                static_cast<QLayout::SizeConstraint>(captured.contentSizeConstraint));
        }
    }
}

bool InnerDockHost::eventFilter(QObject* obj, QEvent* event)
{
    // A press on a dock's title or a tab: the arrangement is theirs from here.
    // One that the dock's content had no use for ends up here as well.
    if (m_holding && event->type() == QEvent::MouseButtonPress) {
        const QDockWidget* dock = qobject_cast<QDockWidget*>(obj);
        const QPoint at = static_cast<QMouseEvent*>(event)->position().toPoint();
        if (dock ? !dock->widget() || !dock->widget()->geometry().contains(at)
                 : qobject_cast<QTabBar*>(obj) != nullptr) {
            EndHold();
        }
    }

    // Handle close events for dock widgets to return them instead of just hiding
    if (event->type() == QEvent::Close) {
        QDockWidget* dock = qobject_cast<QDockWidget*>(obj);
        if (IsCaptured(dock)) {
            // Remove the dock from this MultiDock and return it to main window
            EndHold();
            RemoveDock(dock);
            return true; // Event handled, don't let the dock close normally
        }
    }
    
    // Block resize-related events when docks are locked
    if (m_docksLocked) {
        if (event->type() == QEvent::MouseMove ||
            event->type() == QEvent::MouseButtonPress ||
            event->type() == QEvent::MouseButtonRelease) {
            
            // Check if this is on a splitter or separator
            QWidget* widget = qobject_cast<QWidget*>(obj);
            if (widget) {
                QString className = widget->metaObject()->className();
                if (className.contains("Splitter") || className.contains("Separator")) {
                    return true; // Block the event
                }
            }
        }
        
        // Block cursor change events that show resize cursor
        if (event->type() == QEvent::Enter || event->type() == QEvent::Leave) {
            QWidget* widget = qobject_cast<QWidget*>(obj);
            if (widget) {
                QString className = widget->metaObject()->className();
                if (className.contains("Splitter") || className.contains("Separator")) {
                    widget->setCursor(Qt::ArrowCursor);
                    return true;
                }
            }
        }
    }
    
    
    return QMainWindow::eventFilter(obj, event);
}

void InnerDockHost::ConnectDockSignals(QDockWidget* dock)
{
    if (!dock) {
        return;
    }
    
    // Connect to dock widget's visibility changes to update toolbar
    m_visibilityConnections[dock] = connect(dock, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        (void)visible;
        UpdateToolBarState(); // Update toolbar when visibility changes
    });

    // Ticking a dock in OBS's Docks menu shows the dock, which does nothing
    // while the MultiDock around it is closed. Open that as well.
    m_toggleConnections[dock] = connect(dock->toggleViewAction(), &QAction::triggered, this, [dock](bool checked) {
        if (checked) {
            RevealDock(dock);
        }
    });
    
    // Dragged or double-clicked out by its title: it becomes a normal dock.
    m_floatConnections[dock] = connect(dock, &QDockWidget::topLevelChanged, this, [this, dock](bool floating) {
        if (floating) {
            TakeOutWhenDropped(dock);
        }
    });

    // OBS renames a custom browser dock while it is in here, which changes its
    // id. Followed as it happens: OBS deletes those docks before the last save.
    connect(dock, &QObject::objectNameChanged, this, [this, dock]() { RefreshDockId(dock); });
    connect(dock, &QWidget::windowTitleChanged, this, [this, dock]() { RefreshDockId(dock); });

    // Override dock's close behavior to return dock to main window instead of just hiding
    // We need to install an event filter to catch close events
    dock->removeEventFilter(this); // Guard against duplicate installation
    dock->installEventFilter(this);
    
    // Disable context menu to prevent show/hide options
    dock->setContextMenuPolicy(Qt::NoContextMenu);
}

void InnerDockHost::SyncDockTicks()
{
    const QDockWidget* outer = nullptr;
    for (QDockWidget* dock : GetAllDocks()) {
        if (!outer) {
            outer = OuterDockOf(dock);
        }
        // setChecked does not emit triggered, so nothing opens or closes.
        dock->toggleViewAction()->setChecked(outer && !outer->isHidden() && !dock->isHidden());
    }
}

void InnerDockHost::DisconnectDockSignals(QDockWidget* dock)
{
    if (!dock) {
        return;
    }

    // Disconnect the stored visibility signal connection
    auto it = m_visibilityConnections.find(dock);
    if (it != m_visibilityConnections.end()) {
        disconnect(it.value());
        m_visibilityConnections.erase(it);
    }
    disconnect(m_toggleConnections.take(dock));
    disconnect(m_floatConnections.take(dock));
    disconnect(dock, &QObject::objectNameChanged, this, nullptr);
    disconnect(dock, &QWidget::windowTitleChanged, this, nullptr);

    // Remove event filter
    dock->removeEventFilter(this);
}

void InnerDockHost::UpdateToolBarState()
{
    // Safety check to prevent crashes during shutdown or destruction
    if (!parent()) {
        return;
    }
    
    // Find the parent MultiDockDock and call its UpdateToolbarState method
    MultiDockDock* parentDock = qobject_cast<MultiDockDock*>(parent());
    if (parentDock) {
        parentDock->UpdateToolbarState();
        return;
    }
    
    // Legacy toolbar no longer used - MultiDockDock handles toolbar now
}


void InnerDockHost::applyDockFeatures(bool locked)
{
    // Functional only: hide both title buttons when locked. Unlocked, the float
    // button takes the dock out. Visual styling is owned by the OBS theme.
    setStyleSheet(locked ? QStringLiteral("QDockWidget::close-button, QDockWidget::float-button { width: 0px; height: 0px; }")
                         : QString());

    // Set dock options based on lock state
    if (locked) {
        setDockOptions(AllowTabbedDocks | ForceTabbedDocks);
        // Guard against duplicate event filter installation
        removeEventFilter(this);
        installEventFilter(this);
    } else {
        setDockOptions(AllowTabbedDocks | AllowNestedDocks | AnimatedDocks);
        removeEventFilter(this);
    }

    // Apply lock state to all current docks
    QList<QDockWidget*> docks = GetAllDocks();
    for (QDockWidget* dock : docks) {
        if (dock) {
            if (locked) {
                dock->setFeatures(QDockWidget::NoDockWidgetFeatures);
            } else {
                dock->setFeatures(kUnlockedFeatures);
            }
            dock->setFloating(false);
            dock->setAllowedAreas(Qt::AllDockWidgetAreas);
            dock->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
            if (dock->widget()) {
                dock->widget()->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
            }

            StreamUP::DebugLogger::LogDebugFormat("MultiDock", "Feature Management", "Applied features to dock '%s' (locked: %s)",
                 dock->windowTitle().toUtf8().constData(), locked ? "yes" : "no");
        }
    }
}

void InnerDockHost::ReapplyDockFeatures()
{
    applyDockFeatures(m_docksLocked);
}

void InnerDockHost::SetDocksLocked(bool locked)
{
    m_docksLocked = locked;
    applyDockFeatures(locked);

    StreamUP::DebugLogger::LogDebugFormat("MultiDock", "Lock Management", "Set docks locked state to: %s",
         m_docksLocked ? "locked" : "unlocked");
}



} // namespace MultiDock
} // namespace StreamUP

#include "inner_dock_host.moc"
