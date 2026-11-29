#include "font-backend.hpp"

#include "../core/google-fonts.hpp"
#include "overlay-ui-common.hpp"

namespace gf = StreamUP::GoogleFonts;
using StreamUP::OverlayUI::T;

namespace StreamUP {
namespace FontBackend {

FontPicker::Backend For(const QStringList &sourceKinds)
{
	const bool installNeeded = sourceKinds.isEmpty() || sourceKinds.contains("text_gdiplus") ||
				   sourceKinds.contains("text_ft2_source");
	FontPicker::Backend b;
	b.catalog = []() {
		std::vector<FontPicker::GoogleFont> out;
		for (const gf::Entry &e : gf::Catalog())
			out.push_back(FontPicker::GoogleFont{e.family, e.category});
		return out;
	};
	b.cachedFace = [](const QString &family) {
		const QString file = gf::CachedFile(family);
		return file.isEmpty() ? QString() : gf::LoadForPreview(file);
	};
	b.previewFile = [](const QString &family) { return gf::Download(family, nullptr, 10); };
	b.loadPreview = [](const QString &, const QString &file) { return gf::LoadForPreview(file); };
	b.ready = [installNeeded](const QString &family) {
		return installNeeded ? gf::IsInstalled(family) : !gf::CachedFile(family).isEmpty();
	};
	b.prepare = [installNeeded](const QString &family, QString *error) {
		const QString file = gf::Download(family, error, 30);
		if (file.isEmpty())
			return QString();
		if (!installNeeded)
			return family; // ProText reads the cache by family name

		const gf::InstallResult r = gf::InstallForUser(family, file);
		if (!r.ok) {
			if (error)
				*error = r.error;
			return QString();
		}
		return r.family.isEmpty() ? family : r.family;
	};
	b.hide = [](const QString &family) { return gf::IsPreviewOnly(family); };
	return b;
}

QString Note(const QStringList &sourceKinds)
{
	// What a newly installed font needs before OBS's own text shows it:
	// FreeType 2 only reads fonts installed for all users, GDI+ only fonts
	// that were there when OBS started. ProText uses it straight away.
	if (sourceKinds.contains("text_ft2_source"))
		return T("FontPicker.Ft2Note");
	if (sourceKinds.contains("text_gdiplus"))
		return T("FontPicker.GdiNote");
	return QString();
}

} // namespace FontBackend
} // namespace StreamUP
