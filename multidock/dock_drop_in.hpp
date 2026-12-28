#ifndef STREAMUP_MULTIDOCK_DOCK_DROP_IN_HPP
#define STREAMUP_MULTIDOCK_DOCK_DROP_IN_HPP

#include <QDockWidget>
#include <QElapsedTimer>
#include <QMainWindow>
#include <QObject>
#include <QPointer>
#include <QTimer>

namespace StreamUP {
namespace MultiDock {

class MultiDockDock;
class DropBoxes;

/**
 * @brief Lets a dock be dragged into a MultiDock
 *
 * Qt only drops a dock into the window it belongs to, so a dock held over a
 * MultiDock could only ever go beside it or into a tab with it. While one is
 * held there, two boxes offer both choices by name: inside, or a tab. Its outer
 * edge, or holding Ctrl, works as OBS always has.
 */
class DockDropIn : public QObject {
	Q_OBJECT

public:
	DockDropIn(QMainWindow *main, QObject *parent);
	~DockDropIn() override;

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	void Watch(QObject *child);
	void Begin(QDockWidget *dock, bool byFrame, const QPoint &at);
	void Track(const QPoint &at);
	void ShowBoxes();
	void Finish(bool drop);
	void HoldBack(bool hold);
	MultiDockDock *MultiDockAt(const QPoint &at) const;

	QPointer<QMainWindow> m_main;
	QPointer<QDockWidget> m_dock; // the one being dragged
	QPointer<MultiDockDock> m_target;
	QPointer<DropBoxes> m_boxes;
	bool m_byFrame = false; // a floating dock, moved by its window frame
	QPoint m_grab;
	QSize m_size;
	bool m_heldBack = false;
	Qt::DockWidgetAreas m_areas = Qt::AllDockWidgetAreas;
	QTimer m_lostRelease;
	QElapsedTimer m_lastMove;
};

} // namespace MultiDock
} // namespace StreamUP

#endif // STREAMUP_MULTIDOCK_DOCK_DROP_IN_HPP
