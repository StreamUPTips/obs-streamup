#pragma once

#include <QIcon>
#include <QString>

#include <functional>
#include <vector>

class QDialog;
class QWidget;

namespace StreamUP {
namespace SourcePicker {

// A searchable window for choosing a scene or source that is already in OBS.

struct Item {
	QString name;
	QString type;    // what it is, in OBS's own words: "Browser", "Image"
	QIcon icon;
	bool scene = false;
	QString blocked; // why it can't be chosen; empty when it can
};

struct Options {
	QString title;
	QString current; // chosen when it opens
	std::vector<Item> items;
};

// Opens over parent and deletes itself when closed. onPicked gets the name.
QDialog *Open(QWidget *parent, const Options &options, std::function<void(const QString &)> onPicked);

// The icon OBS gives a kind of source, in the window's own colours.
// UI thread only.
QIcon IconFor(const char *id, bool scene, bool group);

} // namespace SourcePicker
} // namespace StreamUP
