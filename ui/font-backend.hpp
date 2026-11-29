#pragma once

// StreamUP's side of the shared font picker (obs-streamup-ui font-picker.hpp):
// the Google Fonts catalogue and cache from core/google-fonts, and what a
// chosen Google font needs before the text sources a control drives can use it.

#include <streamup/ui/font-picker.hpp>

#include <QStringList>

namespace StreamUP {
namespace FontBackend {

// sourceKinds: the text source types the control drives
// (OverlayControls::BoundSourceKinds). OBS's own text sources need a Google
// font installed in Windows; ProText reads the shared cache, so a download is
// enough.
FontPicker::Backend For(const QStringList &sourceKinds);

// The warning a picker shows for those sources, or empty.
QString Note(const QStringList &sourceKinds);

} // namespace FontBackend
} // namespace StreamUP
