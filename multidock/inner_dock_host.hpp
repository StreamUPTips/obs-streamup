#ifndef STREAMUP_MULTIDOCK_INNER_DOCK_HOST_HPP
#define STREAMUP_MULTIDOCK_INNER_DOCK_HOST_HPP

#include "multidock_utils.hpp"
#include <QMainWindow>
#include <QHash>
#include <QMap>
#include <QSize>
#include <QTimer>

namespace StreamUP {
namespace MultiDock {

/**
 * @brief QMainWindow subclass that hosts captured docks inside a MultiDock
 * 
 * This class provides the inner docking area where captured docks are placed.
 * It supports native Qt docking behavior (tabs, splits, etc.) and persists
 * the layout automatically.
 */
class InnerDockHost : public QMainWindow
{
    Q_OBJECT

public:
    explicit InnerDockHost(const QString& multiDockId, QWidget* parent = nullptr);

    // The Q_INVOKABLE members below are how other plugins
    // move docks in and out of a MultiDock and save or restore its arrangement:
    // by name through QMetaObject::invokeMethod, with no link to this plugin.
    ~InnerDockHost();

    /**
     * @brief Add a dock widget to this host
     * @param dock The dock widget to add
     * @param area The preferred docking area
     */
    Q_INVOKABLE void AddDock(QDockWidget* dock, Qt::DockWidgetArea area = Qt::RightDockWidgetArea);

    /**
     * @brief Remove a dock widget from this host
     * @param dock The dock widget to remove
     */
    Q_INVOKABLE void RemoveDock(QDockWidget* dock);


    /**
     * @brief Get all captured docks
     * @return List of all captured dock widgets
     */
    QList<QDockWidget*> GetAllDocks() const;

    /**
     * @brief Make the Docks menu tick each dock only when it can be seen: a
     *        dock inside a closed MultiDock is not open.
     */
    void SyncDockTicks();

    /**
     * @brief Hand every captured dock back to the main window it came from
     *
     * A captured dock is reparented into this host, but OBS still owns it: it
     * keeps a shared_ptr to every dock a plugin registered, and deletes them
     * all from ~OBSBasic. If a dock is still a child of this host when the
     * host dies, Qt deletes it as a child and OBS then deletes it a second
     * time - a pure virtual call on a freed QObject, which aborts the process
     * on the way out. Releasing them first is what keeps the two owners from
     * colliding.
     */
    void ReleaseAllDocks();

    /**
     * @brief Dock every captured dock back where it came from
     *
     * For switching Multi-Dock off while OBS runs. ReleaseAllDocks leaves the
     * docks hidden and out of the layout, which only suits closing OBS.
     */
    void ReturnAllDocks();

    /**
     * @brief IDs of captured docks that OBS has since deleted, and may make again
     */
    QStringList GetMissingDockIds() const;
    void ForgetMissingDock(const DockId& id);

    /**
     * @brief Restore the layout from saved state
     * @param layout The layout data to restore
     */
    Q_INVOKABLE void RestoreLayout(const QByteArray& layout);

    /**
     * @brief Get the current layout state
     * @return Current layout as QByteArray
     */
    Q_INVOKABLE QByteArray SaveLayout() const;

    /**
     * @brief Get the list of captured dock IDs
     * @return List of dock IDs currently captured
     */
    Q_INVOKABLE QStringList GetCapturedDockIds() const;

    /**
     * @brief Keep putting the restored layout back while OBS is starting
     *
     * Qt shares a layout out over the size the window has at that moment and
     * squeezes whatever does not fit, for good. While OBS starts, a MultiDock
     * is still far from its real size, so the layout is put back each time the
     * size changes. Ends on EndHoldAfter(), or as soon as somebody arranges the
     * docks themselves.
     */
    void HoldLayout();

    /**
     * @brief Stop holding after a while, or once the MultiDock has been seen
     */
    void EndHoldAfter(int ms);

    /**
     * @brief The layout being held, or empty. What is on screen may be squeezed,
     * so this is the one to save.
     */
    QByteArray GetHeldLayout() const { return m_holding ? m_heldLayout : QByteArray(); }


    /**
     * @brief Turn a captured dock back into a normal one, floating on its own
     * @param place Where to leave it, or empty for just off the MultiDock's corner
     */
    void TakeOutDock(QDockWidget* dock, QRect place = QRect());

    /**
     * @brief Capture a dock that was dragged in: below the others when there is
     *        more height than width, beside them otherwise
     */
    void TakeInDock(QDockWidget* dock);

    bool DocksLocked() const { return m_docksLocked; }

public slots:
    /**
     * @brief Show the Add Dock dialog
     */
    void ShowAddDockDialog();


    /**
     * @brief Update the toolbar state (make public for restoration)
     */
    void UpdateToolBarState();
    
    /**
     * @brief Reapply dock features to all captured docks
     */
    void ReapplyDockFeatures();
    
    /**
     * @brief Set whether docks are locked (prevents moving/resizing)
     * @param locked True to lock docks, false to unlock
     */
    void SetDocksLocked(bool locked);

    // No signals needed - we save on OBS shutdown

protected:
    bool eventFilter(QObject* obj, QEvent* event) override;
    bool event(QEvent* event) override;

private slots:

private:
    void SetupDockOptions();

        /**
     * @brief Lift the layout size constraint on a captured dock's content
     *
     * A dock cannot be dragged below the minimum its content's layout imposes.
     * Lifting it lets the layout squeeze rather than the dock refuse, so a wide
     * dock (the Vertical Canvas) stops setting the floor for the whole
     * MultiDock. Records what was there so it can be put back exactly.
     * @param captured The capture record to relax (modified in place)
     */
    void RelaxContentConstraints(CapturedDock& captured);

    /**
     * @brief Undo RelaxContentConstraints before a dock goes back to OBS
     * @param captured The capture record to restore
     */
    void RestoreContentConstraints(const CapturedDock& captured);

    void ConnectDockSignals(QDockWidget* dock);
    void DisconnectDockSignals(QDockWidget* dock);
    void TakeOutWhenDropped(QDockWidget* dock);
    void applyDockFeatures(bool locked);
    void EndHold();

    // The id a dock was filed under, or empty when it is not in here. Goes by
    // the dock itself, as its name can change while it is captured.
    DockId CapturedIdOf(const QDockWidget* dock) const;
    bool IsCaptured(const QDockWidget* dock) const { return !CapturedIdOf(dock).isEmpty(); }
    void RefreshDockId(QDockWidget* dock);
    void RestoreHeldLayout();

    QString m_multiDockId;

    QHash<DockId, CapturedDock> m_capturedDocks;
    QMap<QDockWidget*, QMetaObject::Connection> m_visibilityConnections;
    QMap<QDockWidget*, QMetaObject::Connection> m_toggleConnections;
    QMap<QDockWidget*, QMetaObject::Connection> m_floatConnections;
    bool m_docksLocked;

    bool m_holding = false;
    bool m_endHoldOnceSeen = false;
    QByteArray m_heldLayout; // empty until one is restored, or once it is out of date
    QSize m_heldSize;        // the size it was last put back at
    QTimer m_holdTimer;      // ends the hold
    QTimer m_restoreTimer;   // gathers up a run of size changes
    
    // Removed timers - we save on OBS shutdown instead
};

} // namespace MultiDock
} // namespace StreamUP

#endif // STREAMUP_MULTIDOCK_INNER_DOCK_HOST_HPP
