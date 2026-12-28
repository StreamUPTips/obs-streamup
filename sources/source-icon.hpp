#pragma once

#include <obs-module.h>

namespace StreamUP {
namespace SourceIcon {

// OBS 32.2 added a source's own icon. StreamUP is built with older headers so
// that it also loads on older versions, so the two new fields are added here
// and only handed over when the OBS that is running knows them.
#if LIBOBS_API_VER >= MAKE_SEMANTIC_VERSION(32, 2, 0)
using Info = obs_source_info;
#else
struct Info : obs_source_info {
	const char *(*get_dark_icon)(void *);
	const char *(*get_light_icon)(void *);
};
#endif

// The caller bfree()s what the two callbacks return, so they can hand back
// obs_module_file's string as it is. fallback is the icon before OBS 32.2.
inline void Register(Info &info, const char *(*dark)(void *), const char *(*light)(void *), obs_icon_type fallback)
{
	const bool ownIcon = obs_get_version() >= MAKE_SEMANTIC_VERSION(32, 2, 0);
	info.icon_type = ownIcon ? OBS_ICON_TYPE_CUSTOM : fallback;
	info.get_dark_icon = dark;
	info.get_light_icon = light;
	obs_register_source_s(&info, ownIcon ? sizeof(Info) : sizeof(obs_source_info));
}

} // namespace SourceIcon
} // namespace StreamUP
