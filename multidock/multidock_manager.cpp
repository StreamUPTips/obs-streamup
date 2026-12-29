#include "multidock_manager.hpp"
#include <streamup/debug-logger.hpp>
#include "multidock_dock.hpp"
#include "dock_drop_in.hpp"
#include "inner_dock_host.hpp"
#include "multidock_utils.hpp"
#include "persistence.hpp"
#include <obs-frontend-api.h>
#include <obs-module.h>
#include <QUuid>
#include <QDockWidget>
#include <QTimer>
#include <QMap>
#include <QMainWindow>

namespace StreamUP {
namespace MultiDock {

MultiDockManager* MultiDockManager::s_instance = nullptr;

MultiDockManager::MultiDockManager(QObject* parent)
    : QObject(parent)
    , m_retryAttempts(0)
{
    // Register for OBS frontend events to save state more reliably
    obs_frontend_add_event_callback(OnFrontendEvent, this);
    
}

MultiDockManager::~MultiDockManager()
{
    // Remove event callback
    obs_frontend_remove_event_callback(OnFrontendEvent, this);
    
}

MultiDockManager* MultiDockManager::Instance()
{
    return s_instance;
}

void MultiDockManager::Initialize()
{
    if (s_instance) {
        StreamUP::DebugLogger::LogWarning("MultiDock", "MultiDockManager already initialized");
        return;
    }
    
    s_instance = new MultiDockManager();
    s_instance->LoadAllMultiDocks();
    new DockDropIn(GetObsMainWindow(), s_instance);
    
}

void MultiDockManager::OnFrontendEvent(enum obs_frontend_event event, void *private_data)
{
    MultiDockManager* manager = static_cast<MultiDockManager*>(private_data);
    if (!manager) {
        return;
    }
    
    switch (event) {
    case OBS_FRONTEND_EVENT_EXIT:
        manager->SaveAllMultiDocks();
        // Then give every captured dock back to the main window, while that
        // window is still alive. A captured dock is reparented into a
        // MultiDock, but OBS never gave up ownership: it holds a shared_ptr to
        // every dock a plugin registered and deletes the lot from
        // ~OBSBasic. Leave them captured and Qt deletes them first, as children
        // of the MultiDock, and OBS' delete then lands on a freed QObject -
        // a pure virtual call that aborts OBS on every single shutdown.
        //
        // The capture list has just been saved, so the docks are picked back up
        // on the next launch exactly as they were.
        manager->ReleaseAllCapturedDocks();
        break;
    case OBS_FRONTEND_EVENT_PROFILE_CHANGING:
    case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGING:
        manager->SaveAllMultiDocks();
        break;
    case OBS_FRONTEND_EVENT_PROFILE_CHANGED:
        // OBS has deleted the old profile's chat docks and made the new one's.
        // Some arrive a little later, once the first has loaded its page.
        QTimer::singleShot(0, manager, &MultiDockManager::RestoreRemadeDocks);
        QTimer::singleShot(3000, manager, &MultiDockManager::RestoreRemadeDocks);
        break;
    case OBS_FRONTEND_EVENT_FINISHED_LOADING:
        manager->EndLayoutHolds();
        // Retry failed restorations after all plugins have loaded. Docks that
        // spin up late (e.g. the OBS Twitch/browser CEF docks) may not exist
        // at the first pass, so RetryFailedRestorations reschedules itself
        // until everything is restored or the attempt budget is exhausted.
        if (!manager->m_pendingRetryIds.isEmpty()) {
            QTimer::singleShot(2000, manager, &MultiDockManager::RetryFailedRestorations);
        }
        break;
    default:
        // Ignore other events
        break;
    }
}

void MultiDockManager::RestoreRemadeDocks()
{
    QMainWindow* mainWindow = GetObsMainWindow();
    if (!mainWindow) {
        return;
    }

    for (MultiDockDock* multiDock : GetAllMultiDocks()) {
        InnerDockHost* host = multiDock ? multiDock->GetInnerHost() : nullptr;
        if (!host) {
            continue;
        }
        // Also the ones that were not there at startup, such as the chat of a
        // profile OBS did not start with.
        const QStringList missing = host->GetMissingDockIds() + multiDock->GetUnresolvedDockIds();
        if (missing.isEmpty()) {
            continue;
        }

        QStringList addedNames;
        for (QDockWidget* dock : FindAllObsDocks(mainWindow)) {
            // Only loose ones: a dock in another MultiDock was put there.
            const DockId dockId = GenerateDockId(dock);
            if (dock->parent() == mainWindow && !IsMultiDockContainer(dock) && missing.contains(dockId)) {
                host->AddDock(dock);
                multiDock->MarkDockResolved(dockId);
                addedNames.append(dock->objectName());
            }
        }
        if (addedNames.isEmpty() || !host->GetMissingDockIds().isEmpty()) {
            continue;
        }

        // Everything is back. The layout was saved just before the change.
        QStringList capturedDockIds;
        QByteArray layout;
        bool locked = false;
        if (!LoadMultiDockState(multiDock->GetId(), capturedDockIds, layout, locked)) {
            continue;
        }
        const QStringList known = ExtractDockNamesFromLayout(layout);
        bool all = true;
        for (const QString& name : addedNames) {
            all = all && known.contains(name);
        }
        if (all) {
            host->RestoreLayout(layout);
        }
    }
}

void MultiDockManager::EndLayoutHolds()
{
    // Long enough for the last retry pass and for OBS to reach its real size.
    static const int kHoldMs = 20000;
    for (MultiDockDock* multiDock : GetAllMultiDocks()) {
        if (multiDock && multiDock->GetInnerHost()) {
            multiDock->GetInnerHost()->EndHoldAfter(kHoldMs);
        }
    }
}

void MultiDockManager::Shutdown()
{
    if (!s_instance) {
        return;
    }

    // Don't save during shutdown - the widgets may already be destroyed
    // We've already saved when needed via the event callback

    // Clean up remaining MultiDocks if any still exist
    QList<MultiDockDock*> multiDocks = s_instance->GetAllMultiDocks();
    for (MultiDockDock* multiDock : multiDocks) {
        if (multiDock) {
            s_instance->UnregisterFromObs(multiDock);
            // Don't deleteLater - obs_frontend_remove_dock handles widget cleanup
        }
    }

    delete s_instance;
    s_instance = nullptr;

}

void MultiDockManager::ReleaseAllCapturedDocks()
{
    const QList<MultiDockDock*> multiDocks = GetAllMultiDocks();
    for (MultiDockDock* multiDock : multiDocks) {
        if (!multiDock) {
            continue;
        }
        if (InnerDockHost* host = multiDock->GetInnerHost()) {
            host->ReleaseAllDocks();
        }
    }
}

namespace {

// Where each Multi-Dock's outer dock was when Multi-Dock was switched off, so
// switching it back on in the same session puts it back: floating with its
// size and position, or docked on the same side (and tabbed with the same
// dock), shown or hidden as it was. Across a restart OBS's own saved window
// state does this.
struct OuterState {
    bool visible = false;
    bool floating = false;
    QRect geometry;
    Qt::DockWidgetArea area = Qt::RightDockWidgetArea;
    QString tabbedWith;
};
QMap<QString, OuterState> g_outerState;

void RememberOuterDocks(MultiDockManager* manager)
{
    QMainWindow* main = GetObsMainWindow();
    if (!manager || !main)
        return;
    g_outerState.clear();
    for (MultiDockDock* md : manager->GetAllMultiDocks()) {
        if (!md)
            continue;
        QDockWidget* dock = main->findChild<QDockWidget*>(md->GetId());
        if (!dock)
            continue;
        OuterState st;
        st.visible = dock->isVisible();
        st.floating = dock->isFloating();
        st.geometry = dock->geometry();
        st.area = main->dockWidgetArea(dock);
        for (QDockWidget* other : main->tabifiedDockWidgets(dock)) {
            if (other && other->isVisible()) {
                st.tabbedWith = other->objectName();
                break;
            }
        }
        g_outerState.insert(md->GetId(), st);
    }
}

void RestoreOuterDocks(MultiDockManager* manager)
{
    QMainWindow* main = GetObsMainWindow();
    if (!manager || !main)
        return;
    for (MultiDockDock* md : manager->GetAllMultiDocks()) {
        if (!md || !g_outerState.contains(md->GetId()))
            continue;
        QDockWidget* dock = main->findChild<QDockWidget*>(md->GetId());
        if (!dock)
            continue;
        const OuterState st = g_outerState.value(md->GetId());
        if (st.floating) {
            dock->setFloating(true);
            dock->setGeometry(st.geometry);
        } else {
            main->addDockWidget(st.area, dock);
            QDockWidget* other = st.tabbedWith.isEmpty() ? nullptr : main->findChild<QDockWidget*>(st.tabbedWith);
            if (other && other != dock && !other->isFloating() && main->dockWidgetArea(other) == st.area)
                main->tabifyDockWidget(other, dock);
            else
                main->resizeDocks({dock}, {st.area == Qt::LeftDockWidgetArea || st.area == Qt::RightDockWidgetArea
                                               ? st.geometry.width() : st.geometry.height()},
                                  st.area == Qt::LeftDockWidgetArea || st.area == Qt::RightDockWidgetArea
                                      ? Qt::Horizontal : Qt::Vertical);
        }
        dock->setVisible(st.visible);
        if (st.visible)
            dock->raise();
    }
    g_outerState.clear();
}

} // namespace

void MultiDockManager::SetGlobalEnabled(bool enabled)
{
    if (enabled) {
        if (!s_instance) {
            Initialize();
            // The docks are registered now; place them once Qt has laid them out.
            QTimer::singleShot(0, s_instance, []() { RestoreOuterDocks(s_instance); });
        }
    } else {
        if (s_instance) {
            // Persist current dock layouts before tearing down so re-enabling
            // restores the user's existing multi-docks.
            s_instance->SaveAllMultiDocks();
            RememberOuterDocks(s_instance);
            // Dock captured OBS docks back in the main window first: removing
            // a Multi-Dock deletes its children, and OBS still owns those
            // docks. They are captured again when it comes back on.
            for (MultiDockDock* multiDock : s_instance->GetAllMultiDocks()) {
                if (multiDock && multiDock->GetInnerHost()) {
                    multiDock->GetInnerHost()->ReturnAllDocks();
                }
            }
            Shutdown();
        }
    }
}

QString MultiDockManager::CreateMultiDock(const QString& name)
{
    if (name.trimmed().isEmpty()) {
        StreamUP::DebugLogger::LogWarning("MultiDock", "Cannot create MultiDock with empty name");
        return QString();
    }
    
    QString id = GenerateUniqueId();
    QString trimmedName = name.trimmed();
    
    QMainWindow* mainWindow = GetObsMainWindow();
    if (!mainWindow) {
        StreamUP::DebugLogger::LogError("MultiDock", "Cannot create MultiDock: main window not found");
        return QString();
    }
    
    MultiDockDock* multiDock = new MultiDockDock(id, trimmedName, nullptr);
    m_multiDocks[id] = multiDock;
    
    // Store persistent info
    MultiDockInfo info;
    info.id = id;
    info.name = trimmedName;
    m_persistentInfo[id] = info;
    
    // Connect destroyed signal to handle cleanup
    connect(multiDock, &QObject::destroyed, this, &MultiDockManager::OnMultiDockDestroyed);
    
    RegisterWithObs(multiDock);
    
    // Open the new Multi-Dock floating and centred over OBS's main window.
    // Left to OBS it docked wherever the last dock went, which could be on
    // another monitor and too small to grab and move.
    QDockWidget* obsDocWidget = mainWindow->findChild<QDockWidget*>(id);
    if (obsDocWidget) {
        obsDocWidget->setFloating(true);
        const QSize size(qMin(520, mainWindow->width() / 2), qMin(420, mainWindow->height() / 2));
        obsDocWidget->resize(size);
        const QRect over = mainWindow->frameGeometry();
        obsDocWidget->move(over.center() - QPoint(size.width() / 2, size.height() / 2));
        obsDocWidget->show();
        obsDocWidget->raise();
        obsDocWidget->activateWindow();
    }
    
    // Save the updated list
    SaveAllMultiDocks();
    
    return id;
}

bool MultiDockManager::RemoveMultiDock(const QString& id)
{
    if (!m_multiDocks.contains(id)) {
        return false;
    }
    
    MultiDockDock* multiDock = m_multiDocks.value(id).data();
    
    // If we have the widget, return all captured docks first
    if (multiDock && multiDock->GetInnerHost()) {
        
        // Get all captured docks and return them to main window
        QList<QDockWidget*> allDocks = multiDock->GetInnerHost()->GetAllDocks();
        for (QDockWidget* dock : allDocks) {
            if (dock) {
                multiDock->GetInnerHost()->RemoveDock(dock);
            }
        }
        
    }
    
    // Remove from our tracking
    m_multiDocks.remove(id);
    m_persistentInfo.remove(id);
    
    // Remove from persistent storage
    RemoveMultiDockState(id);
    SaveAllMultiDocks();
    
    // Now unregister the empty MultiDock from OBS
    obs_frontend_remove_dock(id.toUtf8().constData());
    
    return true;
}

bool MultiDockManager::RenameMultiDock(const QString& id, const QString& newName)
{
    if (!m_multiDocks.contains(id) || newName.trimmed().isEmpty()) {
        return false;
    }
    
    MultiDockDock* multiDock = m_multiDocks[id];
    if (!multiDock) {
        return false;
    }
    
    QString trimmedName = newName.trimmed();
    QString oldName = multiDock->GetName();
    
    multiDock->SetName(trimmedName);
    
    // Update persistent info
    m_persistentInfo[id].name = trimmedName;
    
    SaveAllMultiDocks();
    
    StreamUP::DebugLogger::LogDebugFormat("MultiDock", "Management", "Renamed MultiDock '%s' to '%s'",
         oldName.toUtf8().constData(), trimmedName.toUtf8().constData());
    
    return true;
}

MultiDockDock* MultiDockManager::GetMultiDock(const QString& id) const
{
    return m_multiDocks.value(id).data();
}

QList<MultiDockDock*> MultiDockManager::GetAllMultiDocks() const
{
    QList<MultiDockDock*> result;
    for (MultiDockDock* multiDock : m_multiDocks) {
        if (multiDock) {
            result.append(multiDock);
        }
    }
    return result;
}

QList<MultiDockInfo> MultiDockManager::GetMultiDockInfoList() const
{
    // Return persistent info instead of relying on widget existence
    QList<MultiDockInfo> result;
    for (auto it = m_persistentInfo.begin(); it != m_persistentInfo.end(); ++it) {
        result.append(it.value());
    }
    return result;
}

bool MultiDockManager::IsMultiDockVisible(const QString& id) const
{
    QMainWindow* mainWindow = GetObsMainWindow();
    if (!mainWindow) {
        return false;
    }
    
    // Find the QDockWidget by ID
    QDockWidget* dockWidget = mainWindow->findChild<QDockWidget*>(id);
    if (!dockWidget) {
        return false;
    }
    
    return dockWidget->isVisible();
}

bool MultiDockManager::SetMultiDockVisible(const QString& id, bool visible)
{
    QMainWindow* mainWindow = GetObsMainWindow();
    if (!mainWindow) {
        return false;
    }
    
    // Find the QDockWidget by ID
    QDockWidget* dockWidget = mainWindow->findChild<QDockWidget*>(id);
    if (!dockWidget) {
        return false;
    }
    
    if (visible) {
        RevealDock(dockWidget);
    } else {
        dockWidget->hide();
    }
    
    return true;
}

void MultiDockManager::LoadAllMultiDocks()
{
    QList<MultiDockInfo> multiDockList = LoadMultiDockList();
    
    QMainWindow* mainWindow = GetObsMainWindow();
    if (!mainWindow) {
        StreamUP::DebugLogger::LogError("MultiDock", "Cannot load MultiDocks: main window not found");
        return;
    }
    
    for (const MultiDockInfo& info : multiDockList) {
        if (m_multiDocks.contains(info.id)) {
            continue; // Already loaded
        }
        
        MultiDockDock* multiDock = new MultiDockDock(info.id, info.name, nullptr);
        m_multiDocks[info.id] = multiDock;
        
        // Store persistent info
        m_persistentInfo[info.id] = info;
        
        connect(multiDock, &QObject::destroyed, this, &MultiDockManager::OnMultiDockDestroyed);
        
        RegisterWithObs(multiDock);
        
        // Load the saved state and check if retry is needed
        multiDock->LoadState();
        
        // Only add to retry list if there are missing docks to restore
        QStringList capturedDockIds;
        QByteArray layout;
        bool locked;
        if (LoadMultiDockState(info.id, capturedDockIds, layout, locked) && !capturedDockIds.isEmpty()) {
            int currentDockCount = multiDock->GetInnerHost()->GetAllDocks().size();
            if (currentDockCount < capturedDockIds.size()) {
                m_pendingRetryIds.append(info.id);
                StreamUP::DebugLogger::LogDebugFormat("MultiDock", "Loading", "Added '%s' to retry list: has %d/%d docks",
                     info.name.toUtf8().constData(), currentDockCount, capturedDockIds.size());
            } else {
                StreamUP::DebugLogger::LogDebugFormat("MultiDock", "Loading", "Skipping retry for '%s': already has all %d docks",
                     info.name.toUtf8().constData(), capturedDockIds.size());
            }
        }
    }
    
    // Switched on while OBS is running: there is no loading to wait for.
    QMainWindow* window = GetObsMainWindow();
    if (window && window->isVisible()) {
        EndLayoutHolds();
    }

    StreamUP::DebugLogger::LogDebugFormat("MultiDock", "Loading", "Loaded %d MultiDocks from persistent storage",
         multiDockList.size());
}

void MultiDockManager::SaveAllMultiDocks()
{
    QList<MultiDockInfo> multiDockList = GetMultiDockInfoList();
    SaveMultiDockList(multiDockList);
    
    // Save individual states
    for (const MultiDockInfo& info : multiDockList) {
        MultiDockDock* multiDock = GetMultiDock(info.id);
        if (multiDock) {
            multiDock->SaveState();
        }
    }
    
    StreamUP::DebugLogger::LogDebugFormat("MultiDock", "Saving", "Saved %d MultiDocks to persistent storage",
         multiDockList.size());
}

void MultiDockManager::RetryFailedRestorations()
{
    // Bound how many delayed passes we make so a dock that never loads doesn't
    // schedule timers forever. Late-loading CEF docks (Twitch info/chat) are
    // typically up within a few seconds, so a handful of spaced retries covers
    // them without permanently dropping the dock from config in the meantime.
    static const int kMaxRetryAttempts = 8;
    static const int kRetryIntervalMs = 2000;

    m_retryAttempts++;

    StreamUP::DebugLogger::LogDebugFormat("MultiDock", "Restoration", "Retry restoration pass %d for %d MultiDocks",
         m_retryAttempts, m_pendingRetryIds.size());
    
    QMainWindow* mainWindow = GetObsMainWindow();
    if (!mainWindow) {
        StreamUP::DebugLogger::LogError("MultiDock", "Cannot retry restoration: main window not found");
        return;
    }
    
    // Get fresh list of all available docks (now including late-loading plugin docks)
    QList<QDockWidget*> allDocks = FindAllObsDocks(mainWindow);
    
    // Pre-generate dock ID mappings to avoid redundant GenerateDockId() calls
    QHash<QString, QDockWidget*> availableDockMap;
    for (QDockWidget* dock : allDocks) {
        if (!IsMultiDockContainer(dock)) {
            QString dockId = GenerateDockId(dock);
            availableDockMap[dockId] = dock;
        }
    }
    
    StreamUP::DebugLogger::LogDebugFormat("MultiDock", "Restoration", "Pre-generated %d dock ID mappings for efficient retry restoration",
         availableDockMap.size());
    
    int totalRetryAttempts = 0;
    int totalSuccessfulRetries = 0;

    for (const QString& multiDockId : m_pendingRetryIds) {
        int successfulRetries = 0; // Reset per multidock
        MultiDockDock* multiDock = GetMultiDock(multiDockId);
        if (!multiDock || !multiDock->GetInnerHost()) {
            continue;
        }
        
        // Check how many docks are currently in this MultiDock
        int currentDockCount = multiDock->GetInnerHost()->GetAllDocks().size();
        
        // Load saved state to see how many docks should be restored
        QStringList capturedDockIds;
        QByteArray layout;
        bool locked;
        if (!LoadMultiDockState(multiDockId, capturedDockIds, layout, locked)) {
            continue; // No saved state
        }
        
        // If we already have all expected docks, skip
        if (currentDockCount >= capturedDockIds.size()) {
            StreamUP::DebugLogger::LogDebugFormat("MultiDock", "Restoration", "MultiDock '%s' already has %d/%d docks, skipping retry",
                 multiDockId.toUtf8().constData(), currentDockCount, capturedDockIds.size());
            continue;
        }
        
        StreamUP::DebugLogger::LogDebugFormat("MultiDock", "Restoration", "Retrying restoration for MultiDock '%s': has %d/%d docks",
             multiDockId.toUtf8().constData(), currentDockCount, capturedDockIds.size());
        
        // Pre-generate existing dock IDs to avoid redundant GenerateDockId() calls
        QSet<QString> existingDockIds;
        for (QDockWidget* existingDock : multiDock->GetInnerHost()->GetAllDocks()) {
            existingDockIds.insert(GenerateDockId(existingDock));
        }
        
        // Try to find and add missing docks using pre-generated mapping
        for (const QString& dockId : capturedDockIds) {
            // Skip if dock is already in the MultiDock
            if (existingDockIds.contains(dockId)) {
                continue;
            }
            
            totalRetryAttempts++;
            
            // Use the pre-generated mapping for O(1) lookup
            if (availableDockMap.contains(dockId)) {
                QDockWidget* dock = availableDockMap[dockId];
                multiDock->GetInnerHost()->AddDock(dock);
                multiDock->MarkDockResolved(dockId);
                successfulRetries++;
                StreamUP::DebugLogger::LogDebugFormat("MultiDock", "Restoration", "Successfully restored dock '%s' during retry",
                     dock->windowTitle().toUtf8().constData());
            } else {
                StreamUP::DebugLogger::LogWarningFormat("MultiDock", "Still could not find dock with ID '%s' during retry", 
                     dockId.toUtf8().constData());
            }
        }
        
        // Restore layout if we added any docks
        if (successfulRetries > 0 && !layout.isEmpty()) {
            multiDock->GetInnerHost()->RestoreLayout(layout);
        }
        totalSuccessfulRetries += successfulRetries;
    }

    StreamUP::DebugLogger::LogDebugFormat("MultiDock", "Restoration", "Retry restoration pass %d completed: %d/%d dock restorations successful",
         m_retryAttempts, totalSuccessfulRetries, totalRetryAttempts);

    // Recompute which MultiDocks still have unresolved docks. Only those with
    // outstanding IDs stay on the retry list.
    QStringList stillPending;
    for (const QString& multiDockId : m_pendingRetryIds) {
        MultiDockDock* multiDock = GetMultiDock(multiDockId);
        if (multiDock && !multiDock->GetUnresolvedDockIds().isEmpty()) {
            stillPending.append(multiDockId);
        }
    }
    m_pendingRetryIds = stillPending;

    // Reschedule another pass if work remains and we still have attempts left;
    // the unresolved IDs are preserved in config regardless, so nothing is lost
    // if a dock simply never loads.
    if (!m_pendingRetryIds.isEmpty() && m_retryAttempts < kMaxRetryAttempts) {
        StreamUP::DebugLogger::LogDebugFormat("MultiDock", "Restoration", "%d MultiDock(s) still awaiting late docks; scheduling retry pass %d",
             m_pendingRetryIds.size(), m_retryAttempts + 1);
        QTimer::singleShot(kRetryIntervalMs, this, &MultiDockManager::RetryFailedRestorations);
    } else if (!m_pendingRetryIds.isEmpty()) {
        StreamUP::DebugLogger::LogDebugFormat("MultiDock", "Restoration", "Retry budget exhausted with %d MultiDock(s) still missing docks; IDs preserved for next launch",
             m_pendingRetryIds.size());
    }
}

void MultiDockManager::OnMultiDockDestroyed(QObject* obj)
{
    if (!obj) {
        return;
    }

    // Find and remove the destroyed MultiDock from tracking maps
    for (auto it = m_multiDocks.begin(); it != m_multiDocks.end(); ++it) {
        if (it.value().data() == static_cast<MultiDockDock*>(obj)) {
            QString id = it.key();
            StreamUP::DebugLogger::LogDebugFormat("MultiDock", "Management", "Widget destroyed for MultiDock ID '%s', removing from tracking maps",
                 id.toUtf8().constData());

            // Remove from multidock map
            m_multiDocks.erase(it);
            // Remove from pending retry list if present
            m_pendingRetryIds.removeAll(id);
            // Persistent info is maintained in m_persistentInfo, so this MultiDock will be restored on next load
            break;
        }
    }
}

QString MultiDockManager::GenerateUniqueId() const
{
    QString id;
    do {
        id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    } while (m_multiDocks.contains(id));
    
    return id;
}

void MultiDockManager::RegisterWithObs(MultiDockDock* multiDock)
{
    if (!multiDock) {
        return;
    }

    QString id = multiDock->GetId();
    QString title = multiDock->GetName();
    QString displayTitle = QString("MultiDock - %1").arg(title);

    // Register directly with OBS (no wrapper) - same pattern as StreamUP Dock and Scene Organiser
    // OBS will handle the QDockWidget wrapping automatically
    obs_frontend_add_dock_by_id(id.toUtf8().constData(), displayTitle.toUtf8().constData(), multiDock);

    StreamUP::DebugLogger::LogDebugFormat("MultiDock", "Registration", "Registered MultiDock '%s' with OBS as '%s' (ID: %s)",
         title.toUtf8().constData(), displayTitle.toUtf8().constData(), id.toUtf8().constData());
}

void MultiDockManager::UnregisterFromObs(MultiDockDock* multiDock)
{
    if (!multiDock) {
        return;
    }
    
    // Unregister the dock from OBS using the dock ID
    QString id = multiDock->GetId();
    QString name = multiDock->GetName();

    obs_frontend_remove_dock(id.toUtf8().constData());
    
    StreamUP::DebugLogger::LogDebugFormat("MultiDock", "Registration", "Unregistered MultiDock '%s' from OBS (ID: %s)",
         name.toUtf8().constData(), id.toUtf8().constData());
}

} // namespace MultiDock
} // namespace StreamUP

#include "multidock_manager.moc"
