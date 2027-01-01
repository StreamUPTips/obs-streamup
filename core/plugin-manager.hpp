#ifndef STREAMUP_PLUGIN_MANAGER_HPP
#define STREAMUP_PLUGIN_MANAGER_HPP

#include <QString>
#include <string>
#include <vector>
#include <map>
#include <functional>

namespace StreamUP {
namespace PluginManager {

//-------------------ERROR HANDLING FUNCTIONS-------------------
/**
 * Display an error dialog with a given message
 * @param errorMessage The error message to display
 */
void ErrorDialog(const QString &errorMessage);

/**
 * Show dialog indicating plugins are up to date
 * @param manuallyTriggered Whether the check was manually triggered by user
 */
void PluginsUpToDateOutput(bool manuallyTriggered);

/**
 * Show dialog indicating there are plugin issues
 * @param missing_modules Map of missing plugins (name -> required version)
 * @param version_mismatch_modules Map of outdated plugins (name -> installed version)
 * @param failed_to_load_modules Vector of module names that failed to load
 * @param continueCallback Optional callback to execute when "Continue Anyway" is pressed
 * @param isStartupCheck Whether this is being shown during startup check (shows skip checkbox)
 * @param disabled_modules Map of plugins switched off in OBS's own plugin manager (name -> true if blocked by safe mode)
 */
void PluginsHaveIssue(const std::map<std::string, std::string>& missing_modules, const std::map<std::string, std::string>& version_mismatch_modules, const std::vector<std::string>& failed_to_load_modules, std::function<void()> continueCallback = nullptr, bool isStartupCheck = false, const std::map<std::string, bool>& disabled_modules = std::map<std::string, bool>());

// One row of the plugin issues window. Rows carry their own links, so a plugin
// that is not in the StreamUP plugin list (one a product names itself, or a raw
// source type nobody recognises) can still be shown.
struct PluginRow {
	std::string name;
	std::string requiredVersion;  // may be empty
	std::string installedVersion; // outdated rows
	std::string downloadUrl;
	std::string websiteUrl;
	bool linksFitThisObs = false; // the download is a build for this OBS
	int needsObs = 0;             // the listed build needs this OBS major or newer
	std::string loadedFile;       // outdated rows: the copy OBS loaded, if known
};

// A row for a plugin in the StreamUP plugin list, with its links and version.
// Falls back to just the name when the list does not know it.
PluginRow RowForListedPlugin(const std::string &name, const std::string &installedVersion = std::string());

struct PluginIssues {
	std::vector<PluginRow> missing;
	std::vector<PluginRow> outdated;
	std::vector<std::string> failedToLoad;
	std::map<std::string, bool> disabled;
	QString description; // replaces the default line under the title when set
	QString warning;     // replaces the Continue Anyway warning when set
};

// The plugin issues window, built from rows. PluginsHaveIssue is a wrapper.
void ShowPluginIssues(const PluginIssues &issues, std::function<void()> continueCallback = nullptr,
		      bool isStartupCheck = false);

// HTTP functionality moved to StreamUP::HttpClient module

//-------------------PLUGIN INITIALIZATION FUNCTIONS-------------------
/**
 * Initialize required modules list from remote API
 */
void InitialiseRequiredModules();

/**
 * Check if all required OBS plugins are installed and up to date (without showing UI)
 * @param isLoadStreamUpFile Whether this check is for loading a .StreamUP file
 * @param onlyOutdated Optional. Set to true when the check failed and out of date
 *        plugins are the only reason: nothing is missing or switched off
 * @return bool True if all required plugins are present and up to date
 */
bool CheckrequiredOBSPluginsWithoutUI(bool isLoadStreamUpFile = false, bool *onlyOutdated = nullptr);

/**
 * Check if all required OBS plugins are installed and up to date
 * @param isLoadStreamUpFile Whether this check is for loading a .StreamUP file
 * @param onlyOutdated Optional. Set to true when the check failed and out of date
 *        plugins are the only reason: nothing is missing or switched off
 * @return bool True if all required plugins are present and up to date
 */
bool CheckrequiredOBSPlugins(bool isLoadStreamUpFile = false, bool *onlyOutdated = nullptr);

//-------------------UTILITY FUNCTIONS-------------------
/**
 * Read the current OBS log. Read it once per check and pass the text to the
 * functions below, so a check never opens the log more than once.
 * @param log Receives the log text
 * @return bool False if there is no log to read
 */
bool ReadCurrentOBSLog(std::string &log);

/**
 * Find a plugin's version in the log text
 * @param log Text from ReadCurrentOBSLog
 * @param search The plugin's search string
 * @return std::string The version number found, or empty string if not found
 */
std::string FindVersionInLog(const std::string &log, const std::string &search);

/**
 * Search for StreamUP theme version in theme files
 * @param search The search string to look for in theme files
 * @return std::string The version number found, or empty string if not found
 */
std::string SearchThemeFileForVersion(const char *search);

//-------------------UPDATE-CHECK ELIGIBILITY-------------------
/**
 * Whether a plugin's search string opts it out of version checking.
 *
 * True for the explicit "[ignore]" marker, and also for an empty search
 * string. Empty must never reach the log scan: std::string::find("") matches
 * at every byte of the log, so a blank field would report whatever number the
 * version regex hit first rather than finding nothing.
 *
 * @param searchString The plugin's search string from the database
 * @return bool True if the plugin cannot or should not be version checked
 */
bool IsUpdateCheckSkipped(const std::string &searchString);

//-------------------EFFICIENT CACHING FUNCTIONS-------------------
/**
 * Perform plugin check once and cache results for future use
 * This should be called after OBS is fully loaded
 * @param checkAllPlugins If true, check all plugins; if false, only check required plugins
 */
void PerformPluginCheckAndCache(bool checkAllPlugins = true);

/**
 * Show plugin issues dialog using cached results
 * @param continueCallback Optional callback to execute when "Continue Anyway" is pressed
 */
void ShowCachedPluginIssuesDialog(std::function<void()> continueCallback = nullptr);

/**
 * Show plugin updates dialog using cached results (for manual update checks)
 */
void ShowCachedPluginUpdatesDialog();

/**
 * Show plugin updates dialog only if there are updates (silent if up to date)
 * Used for startup checks to avoid showing "everything is fine" notifications
 */
void ShowCachedPluginUpdatesDialogSilent();

/**
 * Find modules that failed to load
 * @param log Text from ReadCurrentOBSLog
 * @return std::vector List of module names (DLL/SO names) that failed to load
 */
std::vector<std::string> FindFailedModules(const std::string &log);

/**
 * Details about why a module failed to load, harvested from the OBS log.
 * The OBS log already records both the module's on-disk path and (usually) the
 * reason it wouldn't load on the line right before "Module '...' not loaded" -
 * this struct just surfaces what would otherwise be discarded.
 */
struct ModuleLoadFailure {
	std::string modulePath;      // path as written in the log (may be relative)
	std::string absoluteFolder;  // resolved folder containing the module (for "Open Folder")
	std::string absoluteModulePath; // resolved absolute path to the module file (for reveal/select)
	std::string reason;          // best-effort human-readable reason (empty if none found)
};

/**
 * Search the OBS log text for modules that failed to load, capturing the
 * module's folder path and the failure reason for each. Keyed by the module's
 * base name (no extension) so it lines up with FindFailedModules.
 * @param log Text from ReadCurrentOBSLog
 * @return std::map moduleName -> ModuleLoadFailure
 */
std::map<std::string, ModuleLoadFailure> GetModuleLoadFailures(const std::string &log);

/**
 * Search the OBS log text for modules OBS refused to load because they
 * are switched off - either toggled off by the user in OBS's own plugin manager
 * or held back by safe mode. Such a module never logs its version line, so
 * without this it would be misreported as "missing".
 * @param log Text from ReadCurrentOBSLog
 * @return std::map moduleName (base name, no extension) -> true if blocked by safe mode
 */
std::map<std::string, bool> FindDisabledModules(const std::string &log);

} // namespace PluginManager
} // namespace StreamUP

#endif // STREAMUP_PLUGIN_MANAGER_HPP
