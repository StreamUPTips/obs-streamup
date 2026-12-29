#ifndef STREAMUP_MULTIDOCK_MANAGER_HPP
#define STREAMUP_MULTIDOCK_MANAGER_HPP

#include "persistence.hpp"
#include <QObject>
#include <QHash>
#include <QPointer>
#include <obs-frontend-api.h>

namespace StreamUP {
namespace MultiDock {

class MultiDockDock;

/**
 * @brief Central manager for all MultiDock instances
 * 
 * Handles creation, deletion, and lifecycle management of MultiDocks.
 * Integrates with OBS Frontend API to register docks properly.
 */
class MultiDockManager : public QObject
{
    Q_OBJECT

public:
    static MultiDockManager* Instance();
    static void Initialize();
    static void Shutdown();

    /**
     * @brief Hand every captured dock back to the OBS main window
     *
     * Called at OBS_FRONTEND_EVENT_EXIT, while the main window is still
     * alive. OBS owns every dock a plugin registered and deletes them from
     * ~OBSBasic; a dock still captured by a MultiDock at that point has
     * already been deleted by Qt as a child of the MultiDock.
     */
    void ReleaseAllCapturedDocks();

    /**
     * @brief Master enable/disable for the entire Multi-Dock system.
     *        Calls Initialize()/Shutdown() under the hood so the toggle takes
     *        effect immediately at runtime without an OBS restart.
     */
    static void SetGlobalEnabled(bool enabled);

    /**
     * @brief Create a new MultiDock
     * @param name Display name for the MultiDock
     * @return Unique ID of the created MultiDock, or empty string on failure
     */
    QString CreateMultiDock(const QString& name);

    /**
     * @brief Remove a MultiDock
     * @param id ID of the MultiDock to remove
     * @return True if removed successfully
     */
    bool RemoveMultiDock(const QString& id);

    /**
     * @brief Rename a MultiDock
     * @param id ID of the MultiDock to rename
     * @param newName New name for the MultiDock
     * @return True if renamed successfully
     */
    bool RenameMultiDock(const QString& id, const QString& newName);

    /**
     * @brief Get a MultiDock by ID
     * @param id ID of the MultiDock
     * @return Pointer to MultiDock, or nullptr if not found
     */
    MultiDockDock* GetMultiDock(const QString& id) const;

    /**
     * @brief Get all MultiDocks
     * @return List of all MultiDock instances
     */
    QList<MultiDockDock*> GetAllMultiDocks() const;

    /**
     * @brief Get MultiDock information list
     * @return List of MultiDock info (ID and name)
     */
    QList<MultiDockInfo> GetMultiDockInfoList() const;

    /**
     * @brief Check if a MultiDock is currently visible
     * @param id ID of the MultiDock to check
     * @return True if visible, false if hidden or not found
     */
    bool IsMultiDockVisible(const QString& id) const;

    /**
     * @brief Show or hide a MultiDock
     * @param id ID of the MultiDock to show/hide
     * @param visible True to show, false to hide
     * @return True if operation succeeded
     */
    bool SetMultiDockVisible(const QString& id, bool visible);

    /**
     * @brief Load all MultiDocks from persistent storage
     */
    void LoadAllMultiDocks();

    /**
     * @brief Save all MultiDocks to persistent storage
     */
    void SaveAllMultiDocks();

    /**
     * @brief Retry restoration for any MultiDocks that failed to fully restore
     * Called after all plugins have finished loading
     */
    void RetryFailedRestorations();

    // Takes back captured docks that OBS deleted and made again.
    void RestoreRemadeDocks();

    // Lets the MultiDocks settle, then stops holding their layouts.
    void EndLayoutHolds();

private slots:
    void OnMultiDockDestroyed(QObject* obj);

private:
    explicit MultiDockManager(QObject* parent = nullptr);
    ~MultiDockManager();

    QString GenerateUniqueId() const;
    void RegisterWithObs(MultiDockDock* multiDock);
    void UnregisterFromObs(MultiDockDock* multiDock);
    
    // Event callback for OBS frontend events
    static void OnFrontendEvent(enum obs_frontend_event event, void* private_data);

    QHash<QString, QPointer<MultiDockDock>> m_multiDocks;
    QHash<QString, MultiDockInfo> m_persistentInfo; // Maintains info even after widgets are destroyed
    QStringList m_pendingRetryIds; // MultiDocks that need retry restoration
    int m_retryAttempts; // Number of delayed retry passes performed so far
    
    static MultiDockManager* s_instance;
};

} // namespace MultiDock
} // namespace StreamUP

#endif // STREAMUP_MULTIDOCK_MANAGER_HPP
