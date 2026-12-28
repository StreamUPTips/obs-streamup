#pragma once

#include <QIcon>
#include <QMouseEvent>
#include <QPainterPath>
#include <QStyleOptionToolButton>
#include <QStylePainter>
#include <QToolButton>
#include <algorithm>
#include <functional>
#include <streamup/ui/gallery-style.hpp>

namespace StreamUP {

// A toolbar button with an arrow on its end that opens a menu. The theme draws
// it as one button, so it looks like the ones beside it.
class ToolbarShortcutButton : public QToolButton {
public:
	explicit ToolbarShortcutButton(bool vertical, QWidget *parent = nullptr) : QToolButton(parent), vertical_(vertical)
	{
		setMouseTracking(true);
	}

	std::function<void()> onArrow;

	void setArrow(bool on)
	{
		if (on == arrow_)
			return;
		const QSize before = arrowExtra();
		arrow_ = on;
		// The toolbar pins its buttons' sizes, so give the arrow its room.
		const QSize more = arrowExtra() - before;
		if (maximumWidth() < QWIDGETSIZE_MAX)
			setMaximumWidth(maximumWidth() + more.width());
		if (maximumHeight() < QWIDGETSIZE_MAX)
			setMaximumHeight(maximumHeight() + more.height());
		if (minimumWidth() > 0)
			setMinimumWidth(minimumWidth() + more.width());
		if (minimumHeight() > 0)
			setMinimumHeight(minimumHeight() + more.height());
		updateGeometry();
		update();
	}

	// The room the arrow takes on top of an ordinary button.
	QSize arrowExtra() const
	{
		return !arrow_ ? QSize(0, 0) : vertical_ ? QSize(0, arrowRoom()) : QSize(arrowRoom(), 0);
	}

	bool labelled() const { return toolButtonStyle() == Qt::ToolButtonTextBesideIcon; }

	// Greyed out, but still there to press: the arrow keeps working, and a press
	// on the rest opens the menu too, which says why.
	void setMainEnabled(bool on)
	{
		if (on == mainEnabled_)
			return;
		mainEnabled_ = on;
		update();
	}

	// The name beside the icon, cut short. Bars down the side show the icon only.
	void setLabel(const QString &label)
	{
		if (vertical_ || label.isEmpty()) {
			setToolButtonStyle(Qt::ToolButtonIconOnly);
			return;
		}
		setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
		const QString shown = fontMetrics()
					      .elidedText(label, Qt::ElideRight, UIStyles::S(110))
					      .replace(QLatin1Char('&'), QLatin1String("&&"));
		if (shown == text())
			return;
		setText(shown);
		// The bar pins each button to the size it had when it was built.
		if (minimumWidth() > 0)
			setMinimumWidth(sizeHint().width());
	}

	QSize sizeHint() const override
	{
		QSize s = QToolButton::sizeHint();
		if (labelled()) {
			// Themes cap a tool button's width for icons, so the name's room is
			// worked out here: the icon with its padding, then the text.
			const QSize text = fontMetrics().size(Qt::TextShowMnemonic, this->text());
			const int side = std::max(s.height(), iconSize().height() + UIStyles::S(8));
			s = QSize(side + text.width() + UIStyles::S(8), side);
		}
		return s + arrowExtra();
	}
	QSize minimumSizeHint() const override { return sizeHint(); }

protected:
	void paintEvent(QPaintEvent *event) override
	{
		if (!arrow_ && !labelled()) {
			QToolButton::paintEvent(event);
			return;
		}
		QStylePainter p(this);
		QStyleOptionToolButton option;
		initStyleOption(&option);
		if (!mainEnabled_)
			option.state &= ~(QStyle::State_Enabled | QStyle::State_MouseOver);
		QStyleOptionToolButton panel = option;
		panel.icon = QIcon();
		panel.text.clear();
		p.drawComplexControl(QStyle::CC_ToolButton, panel);
		const QSize extra = arrowExtra();
		option.rect.adjust(0, 0, -extra.width(), -extra.height());
		if (labelled()) {
			const QRect r = option.rect;
			const int gap = (r.height() - iconSize().height()) / 2;
			const QRect iconRect(r.left() + gap, r.top() + gap, iconSize().width(), iconSize().height());
			icon().paint(&p, iconRect, Qt::AlignCenter,
				     option.state & QStyle::State_Enabled ? QIcon::Normal : QIcon::Disabled);
			option.icon = QIcon();
			option.toolButtonStyle = Qt::ToolButtonTextOnly;
			const int left = iconRect.right() + 1 + UIStyles::S(5);
			option.rect = QRect(left, r.top(), fontMetrics().size(Qt::TextShowMnemonic, text()).width() + UIStyles::S(1),
					    r.height());
		}
		p.drawControl(QStyle::CE_ToolButtonLabel, option);
		if (!arrow_)
			return;

		p.setRenderHint(QPainter::Antialiasing, true);
		QColor colour = option.palette.color(QPalette::ButtonText);
		colour.setAlphaF(!isEnabled() ? 0.35f : overArrow_ ? 1.0f : 0.7f);
		p.setPen(QPen(colour, UIStyles::S(3) / 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
		p.setBrush(Qt::NoBrush);
		const QPointF c = arrowRect().center();
		const qreal w = UIStyles::S(5) / 2.0;
		QPainterPath path(c + QPointF(-w, -w / 2));
		path.lineTo(c + QPointF(0, w / 2));
		path.lineTo(c + QPointF(w, -w / 2));
		p.drawPath(path);
	}

	void mousePressEvent(QMouseEvent *event) override
	{
		if (arrow_ && onArrow && event->button() == Qt::LeftButton &&
		    (!mainEnabled_ || arrowHit(event->pos()))) {
			event->accept();
			onArrow();
			return;
		}
		QToolButton::mousePressEvent(event);
	}

	void mouseMoveEvent(QMouseEvent *event) override
	{
		setOverArrow(arrow_ && arrowHit(event->pos()));
		QToolButton::mouseMoveEvent(event);
	}

	void leaveEvent(QEvent *event) override
	{
		setOverArrow(false);
		QToolButton::leaveEvent(event);
	}

private:
	static int arrowRoom() { return UIStyles::S(9); }

	QRectF arrowRect() const
	{
		const int room = arrowRoom(), edge = UIStyles::S(3);
		return vertical_ ? QRectF(0, height() - room - edge, width(), room)
				 : QRectF(width() - room - edge, 0, room, height());
	}
	// A little wider than it looks, so it is easy to hit.
	bool arrowHit(const QPoint &pos) const
	{
		return vertical_ ? pos.y() >= arrowRect().top() - UIStyles::S(1) : pos.x() >= arrowRect().left() - UIStyles::S(1);
	}
	void setOverArrow(bool on)
	{
		if (on == overArrow_)
			return;
		overArrow_ = on;
		update();
	}

	bool vertical_;
	bool arrow_ = false;
	bool overArrow_ = false;
	bool mainEnabled_ = true;
};

} // namespace StreamUP
