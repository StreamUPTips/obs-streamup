#include "dock_drop_in.hpp"
#include "inner_dock_host.hpp"
#include "multidock_dock.hpp"
#include "multidock_manager.hpp"
#include "multidock_utils.hpp"
#include <streamup/ui/gallery-style.hpp>
#include <obs-module.h>
#include <QChildEvent>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QWidget>
#ifdef _WIN32
#include <windows.h>
#endif

namespace StreamUP {
namespace MultiDock {

using StreamUP::UIStyles::S;

// The two boxes, on a dark layer over the whole MultiDock so what is in it doesn't
// show through behind them. A window of its own, because docks like the Vertical
// Canvas draw natively and cover any widget laid over them.
class DropBoxes : public QWidget {
public:
	enum Box { None, Inside, Tab };

	explicit DropBoxes(QWidget *parent)
		: QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint |
					  Qt::WindowTransparentForInput | Qt::WindowDoesNotAcceptFocus |
					  Qt::NoDropShadowWindowHint)
	{
		setObjectName("MultiDockDropBoxes");
		setAttribute(Qt::WA_TranslucentBackground);
		setAttribute(Qt::WA_ShowWithoutActivating);
		setAttribute(Qt::WA_TransparentForMouseEvents);
	}

	void ShowOver(const QRect &area, const QString &name, bool canTab)
	{
		m_canTab = canTab;
		m_inside = QString::fromUtf8(obs_module_text("MultiDock.Drop.Inside")).arg(name);
		m_tab = QString::fromUtf8(obs_module_text("MultiDock.Drop.Tab")).arg(name);
		const int w = qMin(S(260), area.width() * 8 / 10);
		const int h = qMin(canTab ? S(128) : S(60), area.height() * 7 / 10);
		m_boxes = QRect(0, 0, w, h);
		m_boxes.moveCenter(QRect(QPoint(0, 0), area.size()).center());
		if (area != geometry())
			setGeometry(area);
		if (!isVisible())
			show();
		update();
	}

	Box At(const QPoint &global) const
	{
		if (!isVisible())
			return None;
		const QPoint p = global - geometry().topLeft();
		if (BoxRect(Inside).contains(p))
			return Inside;
		return m_canTab && BoxRect(Tab).contains(p) ? Tab : None;
	}

	void SetOver(Box box)
	{
		if (m_over == box)
			return;
		m_over = box;
		update();
	}
	Box Over() const { return m_over; }

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.fillRect(rect(), QColor(0, 0, 0, 190));
		p.setRenderHint(QPainter::Antialiasing);
		Paint(p, Inside, m_inside);
		if (m_canTab)
			Paint(p, Tab, m_tab);
	}

private:
	QRect BoxRect(Box box) const
	{
		if (!m_canTab)
			return m_boxes;
		const int gap = S(8), h = (m_boxes.height() - gap) / 2;
		return QRect(m_boxes.x(), m_boxes.y() + (box == Inside ? 0 : h + gap), m_boxes.width(), h);
	}

	void Paint(QPainter &p, Box box, const QString &text)
	{
		const bool over = m_over == box;
		const QColor accent = palette().color(QPalette::Highlight);
		const QColor fill = over ? accent : palette().color(QPalette::Window);
		p.setPen(QPen(accent, S(2)));
		p.setBrush(fill);
		const QRectF r = QRectF(BoxRect(box)).adjusted(1.5, 1.5, -1.5, -1.5);
		p.drawRoundedRect(r, S(10), S(10));
		p.setPen(fill.lightnessF() > 0.6 ? QColor(20, 20, 20) : QColor(255, 255, 255));
		QFont f = font();
		f.setBold(true);
		p.setFont(f);
		const int room = int(r.width()) - S(20);
		p.drawText(r, Qt::AlignCenter, QFontMetrics(f).elidedText(text, Qt::ElideRight, room));
	}

	QRect m_boxes; // both boxes together, inside the dark layer
	QString m_inside, m_tab;
	bool m_canTab = true;
	Box m_over = None;
};

static bool LeftButtonDown()
{
#ifdef _WIN32
	// Windows runs its own loop while a window is dragged by its frame, and Qt
	// does not see the button in there.
	const int key = GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON;
	return (GetAsyncKeyState(key) & 0x8000) != 0;
#else
	return QGuiApplication::mouseButtons() & Qt::LeftButton;
#endif
}

DockDropIn::DockDropIn(QMainWindow *main, QObject *parent) : QObject(parent), m_main(main)
{
	if (!main)
		return;
	main->installEventFilter(this);
	for (QObject *child : main->children())
		Watch(child);

	// So the boxes can never be left on screen if the release goes missing.
	// The MultiDock also moves on its own, as Qt closes the gap it had opened.
	m_lostRelease.setInterval(100);
	connect(&m_lostRelease, &QTimer::timeout, this, [this]() {
		if (!LeftButtonDown() && m_lastMove.elapsed() > 1500)
			Finish(false);
		else if (m_target && m_boxes && m_boxes->isVisible())
			ShowBoxes();
	});
}

DockDropIn::~DockDropIn()
{
	HoldBack(false);
	delete m_boxes;
}

void DockDropIn::Watch(QObject *child)
{
	if (auto *dock = qobject_cast<QDockWidget *>(child)) {
		dock->removeEventFilter(this);
		dock->installEventFilter(this);
	}
}

bool DockDropIn::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == m_main) {
		if (event->type() == QEvent::ChildAdded) {
			// Not a dock yet while it is still being made.
			QPointer<QObject> child(static_cast<QChildEvent *>(event)->child());
			QTimer::singleShot(0, this, [this, child]() {
				if (child && child->parent() == m_main)
					Watch(child);
			});
		}
		return false;
	}

	auto *dock = qobject_cast<QDockWidget *>(watched);
	if (!dock || dock->parent() != m_main)
		return false;

	switch (event->type()) {
	case QEvent::MouseButtonPress:
	case QEvent::NonClientAreaMouseButtonPress: {
		auto *mouse = static_cast<QMouseEvent *>(event);
		const bool byFrame = event->type() == QEvent::NonClientAreaMouseButtonPress;
		const bool onContent = !byFrame && dock->widget() &&
				       dock->widget()->geometry().contains(mouse->position().toPoint());
		if (mouse->button() == Qt::LeftButton && !onContent)
			Begin(dock, byFrame, mouse->globalPosition().toPoint());
		break;
	}
	case QEvent::MouseMove:
		if (dock == m_dock && !m_byFrame && dock->isFloating())
			Track(static_cast<QMouseEvent *>(event)->globalPosition().toPoint());
		break;
	case QEvent::Move:
		if (dock == m_dock && m_byFrame && dock->isFloating())
			Track(dock->pos() + m_grab);
		break;
	case QEvent::Resize: // dragged by an edge, not the title
		if (dock == m_dock && m_byFrame &&
		    (qAbs(dock->width() - m_size.width()) > 2 || qAbs(dock->height() - m_size.height()) > 2))
			Finish(false);
		break;
	case QEvent::MouseButtonRelease:
	case QEvent::NonClientAreaMouseButtonRelease:
		if (dock == m_dock)
			Finish(true);
		break;
	case QEvent::KeyPress: // Escape drops the drag
		if (dock == m_dock && static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape)
			Finish(false);
		break;
	case QEvent::Hide:
		if (dock == m_dock && dock->isFloating())
			Finish(false);
		break;
	default:
		break;
	}
	return false;
}

void DockDropIn::Begin(QDockWidget *dock, bool byFrame, const QPoint &at)
{
	Finish(false);
	// Docks locked in OBS stay put.
	if (!(dock->features() & QDockWidget::DockWidgetMovable) || IsMultiDockContainer(dock))
		return;
	m_dock = dock;
	m_byFrame = byFrame;
	m_grab = at - dock->pos();
	m_size = dock->size();
}

MultiDockDock *DockDropIn::MultiDockAt(const QPoint &at) const
{
	MultiDockManager *manager = MultiDockManager::Instance();
	if (!manager)
		return nullptr;
	MultiDockDock *found = nullptr;
	for (MultiDockDock *multiDock : manager->GetAllMultiDocks()) {
		if (!multiDock || !multiDock->isVisible() || !multiDock->GetInnerHost() || multiDock->GetInnerHost()->DocksLocked())
			continue;
		// One behind another tab is still "visible", parked outside the window.
		const QRect area(multiDock->mapToGlobal(QPoint(0, 0)), multiDock->size());
		const QWidget *window = multiDock->window();
		if (!QRect(window->mapToGlobal(QPoint(0, 0)), window->size()).contains(area.center()))
			continue;
		// The outer edge stays with OBS, for putting a dock beside it.
		const int x = qMin(S(24), area.width() / 8), y = qMin(S(24), area.height() / 8);
		if (!area.adjusted(x, y, -x, -y).contains(at))
			continue;
		// A floating one is in front of one docked in the main window.
		if (!found || multiDock->window() != m_main)
			found = multiDock;
	}
	return found;
}

// While the boxes are up, Qt must not open a gap for the dock as well: that moves
// the MultiDock, and the boxes with it, out from under the mouse.
void DockDropIn::HoldBack(bool hold)
{
	if (hold == m_heldBack)
		return;
	m_heldBack = hold;
	if (!m_dock)
		return;
	if (hold) {
		m_areas = m_dock->allowedAreas();
		m_dock->setAllowedAreas(Qt::NoDockWidgetArea);
	} else {
		m_dock->setAllowedAreas(m_areas);
	}
}

void DockDropIn::ShowBoxes()
{
	if (!m_boxes)
		m_boxes = new DropBoxes(m_main);
	// Only docks in the main window can share tabs.
	m_boxes->ShowOver(QRect(m_target->mapToGlobal(QPoint(0, 0)), m_target->size()), m_target->GetName(),
			  m_target->window() == m_main);
}

void DockDropIn::Track(const QPoint &at)
{
	m_lastMove.start();

	m_target = QGuiApplication::keyboardModifiers() & Qt::ControlModifier ? nullptr : MultiDockAt(at);
	HoldBack(m_target != nullptr);
	if (!m_target) {
		if (m_boxes) {
			m_boxes->hide();
			m_boxes->SetOver(DropBoxes::None);
		}
		return;
	}
	ShowBoxes();
	m_boxes->raise();
	m_boxes->SetOver(m_boxes->At(at));
	m_lostRelease.start();
}

void DockDropIn::Finish(bool drop)
{
	m_lostRelease.stop();
	HoldBack(false);
	const DropBoxes::Box over = m_boxes && m_boxes->isVisible() ? m_boxes->Over() : DropBoxes::None;
	if (m_boxes) {
		m_boxes->hide();
		m_boxes->SetOver(DropBoxes::None);
	}
	QPointer<QDockWidget> dock = m_dock;
	QPointer<MultiDockDock> target = m_target;
	const bool byFrame = m_byFrame;
	m_dock = nullptr;
	m_target = nullptr;
	if (!dock)
		return;

	// Once Qt has finished with the drag itself.
	const bool place = drop && over != DropBoxes::None && target;
	QTimer::singleShot(0, this, [this, dock, target, over, byFrame, place]() {
		// Moved by its window frame, Qt only ends the drag at the next mouse move,
		// and docking it before then does nothing. This ends it now.
		if (byFrame && place && dock)
			dock->setFloating(true);
		// A drag that ends floating leaves Qt holding the layout from before it, and
		// placing nothing new while it does: a tab would vanish, and the MultiDock
		// with it. Restoring a layout clears that. Other frame drags are left alone,
		// as Qt may still be in the middle of one.
		if ((!byFrame || place) && dock && !m_dock && m_main && dock->parent() == m_main &&
		    dock->isFloating() && !(QGuiApplication::mouseButtons() & Qt::LeftButton))
			m_main->restoreState(m_main->saveState());
		if (!place)
			return;
		if (!dock || !target || !target->GetInnerHost() || !m_main || dock->parent() != m_main)
			return;
		if (over == DropBoxes::Inside) {
			target->GetInnerHost()->TakeInDock(dock);
			return;
		}
		QDockWidget *outer = OuterDockOf(target->GetInnerHost());
		if (!outer || outer->isFloating())
			return;
		m_main->addDockWidget(m_main->dockWidgetArea(outer), dock);
		dock->setFloating(false);
		m_main->tabifyDockWidget(outer, dock);
		dock->show();
		dock->raise();
	});
}

} // namespace MultiDock
} // namespace StreamUP
