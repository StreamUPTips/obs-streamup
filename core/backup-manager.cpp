#include "backup-manager.hpp"

#include "../ui/settings-manager.hpp"
#include <streamup/debug-logger.hpp>
#include "../utilities/path-utils.hpp"
#include "../utilities/zip-writer.hpp"
#include "version.h"

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <obs.h>
#include <util/config-file.h>
#include <util/platform.h>

#include <QCryptographicHash>
#include <QApplication>
#include <QDate>
#include <QDateTime>
#include <QElapsedTimer>
#include <QThread>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QSet>
#include <QSysInfo>

namespace StreamUP {
namespace Backup {

namespace {

// Chromium cache under plugin_config/obs-browser is by far the biggest thing in
// an OBS config tree (333 MB of Cache plus 122 MB of Code Cache on the machine
// this was measured on) and every byte of it regenerates. Backing it up turns a
// 4 MB archive into a 563 MB one for no benefit.
const QStringList kExcludedPluginConfigDirs = {QStringLiteral("obs-browser")};

// Regenerated or historical data. Never worth carrying.
const QStringList kExcludedConfigDirs = {QStringLiteral("logs"), QStringLiteral("crashes"),
					 QStringLiteral("profiler_data"), QStringLiteral("updates")};

// Settings keys in a scene collection that hold a path to an external file.
const QStringList kPathKeys = {QStringLiteral("file"),  QStringLiteral("local_file"),
			       QStringLiteral("path"),  QStringLiteral("shader_file_name"),
			       QStringLiteral("image"), QStringLiteral("font_file"),
			       QStringLiteral("image_path")}; // image masks and LUTs

// Lists of {"value": path}: image slideshows and VLC playlists. An entry can be
// a file or a whole folder.
const QStringList kPathListKeys = {QStringLiteral("files"), QStringLiteral("playlist")};

// Settings that hold a secret, in any plugin. Whole names only, lower case.
const QSet<QString> kSecretKeys = {
	QStringLiteral("server_password"), QStringLiteral("serverpassword"), QStringLiteral("password"),
	QStringLiteral("passphrase"),      QStringLiteral("stream_key"),     QStringLiteral("streamkey"),
	QStringLiteral("token"),           QStringLiteral("access_token"),   QStringLiteral("accesstoken"),
	QStringLiteral("refresh_token"),   QStringLiteral("refreshtoken"),   QStringLiteral("auth_token"),
	QStringLiteral("authtoken"),       QStringLiteral("bearer_token"),   QStringLiteral("bearertoken"),
	QStringLiteral("oauth_token"),     QStringLiteral("oauthtoken"),     QStringLiteral("client_secret"),
	QStringLiteral("clientsecret"),    QStringLiteral("api_key"),        QStringLiteral("apikey"),
	QStringLiteral("secret"),          QStringLiteral("secret_key")};

QString cleanDir(const QString &path)
{
	return QDir::cleanPath(QDir::fromNativeSeparators(path));
}

/**
 * Resolve one of the [Locations] entries to its BASE directory.
 *
 * These are not config paths. OBS appends "obs-studio/..." to whatever is
 * stored here (see OBSApp.cpp: `userProfilesLocation / "obs-studio/basic/
 * profiles"`), so a real installed config holds
 * `Profiles=C:\Users\<you>\AppData\Roaming` and OBS reads
 * `.../Roaming/obs-studio/basic/profiles`. Treating the stored value as the
 * config root lands one directory too high and finds nothing.
 *
 * Portable installs ignore the overrides entirely, which mirrors
 * OBSApp::InitGlobalConfig.
 */
QString resolveLocationBase(config_t *appConfig, const char *key, const QString &fallbackBase, bool portable)
{
	if (portable)
		return fallbackBase;

	const char *configured = config_get_string(appConfig, "Locations", key);
	if (!configured || !*configured)
		return fallbackBase;

	QString candidate = cleanDir(QString::fromUtf8(configured));
	if (QDir::isRelativePath(candidate))
		candidate = cleanDir(fallbackBase + QStringLiteral("/") + candidate);

	return QDir(candidate).exists() ? candidate : fallbackBase;
}

bool stripSecrets(QJsonObject &obj);

bool stripSecrets(QJsonArray &array)
{
	bool touched = false;
	for (qsizetype i = 0; i < array.size(); ++i) {
		const QJsonValue value = array.at(i);
		if (value.isObject()) {
			QJsonObject child = value.toObject();
			if (stripSecrets(child)) {
				array.replace(i, child);
				touched = true;
			}
		} else if (value.isArray()) {
			QJsonArray child = value.toArray();
			if (stripSecrets(child)) {
				array.replace(i, child);
				touched = true;
			}
		}
	}
	return touched;
}

/** Take every secret out of a settings tree. True when something was removed. */
bool stripSecrets(QJsonObject &obj)
{
	bool touched = false;
	const QStringList keys = obj.keys();
	for (const QString &key : keys) {
		const QJsonValue value = obj.value(key);
		if (value.isObject()) {
			QJsonObject child = value.toObject();
			if (stripSecrets(child)) {
				obj[key] = child;
				touched = true;
			}
			continue;
		}
		if (value.isArray()) {
			QJsonArray child = value.toArray();
			if (stripSecrets(child)) {
				obj[key] = child;
				touched = true;
			}
			continue;
		}
		if (!value.isString() || value.toString().isEmpty())
			continue;

		const QString name = key.toLower();
		// "key" alone is usually a hotkey. Beside a server it is a stream key.
		const bool streamKey = name == QStringLiteral("key") &&
				       obj.contains(QStringLiteral("server")) &&
				       !value.toString().startsWith(QStringLiteral("OBS_KEY_"));
		if (!streamKey && !kSecretKeys.contains(name))
			continue;
		obj.remove(key);
		touched = true;
		// obs-websocket only makes a new password on its first load. Without
		// this a restored setup would run with an empty one.
		if (name == QStringLiteral("server_password") && obj.contains(QStringLiteral("first_load")))
			obj[QStringLiteral("first_load")] = true;
	}
	return touched;
}

/** Does a file that will not parse look like it holds a secret? */
bool mentionsSecret(const QByteArray &raw)
{
	const QByteArray lower = raw.toLower();
	for (const QString &key : kSecretKeys)
		if (lower.contains('"' + key.toUtf8() + '"'))
			return true;
	return false;
}

/**
 * Strip the secrets out of a JSON settings file. Sets leaveOut when the file
 * cannot be read as JSON but looks like it holds one.
 */
QByteArray stripJson(const QByteArray &raw, bool *changed, bool *leaveOut)
{
	QJsonParseError err{};
	QJsonDocument doc = QJsonDocument::fromJson(raw, &err);
	if (err.error != QJsonParseError::NoError) {
		*leaveOut = mentionsSecret(raw);
		return raw;
	}
	if (doc.isObject()) {
		QJsonObject root = doc.object();
		*changed = stripSecrets(root);
		doc.setObject(root);
	} else {
		QJsonArray root = doc.array();
		*changed = stripSecrets(root);
		doc.setArray(root);
	}
	return *changed ? doc.toJson(QJsonDocument::Indented) : raw;
}

/** Strip the stream key out of a profile's service.json. */
QByteArray stripServiceJson(const QByteArray &raw, bool *changed, bool *leaveOut)
{
	QJsonParseError err{};
	QJsonDocument doc = QJsonDocument::fromJson(raw, &err);
	if (err.error != QJsonParseError::NoError || !doc.isObject()) {
		// Whatever is in there, it cannot be shown to be free of a key.
		*leaveOut = !raw.trimmed().isEmpty();
		return raw;
	}

	QJsonObject root = doc.object();
	QJsonObject settings = root.value(QStringLiteral("settings")).toObject();
	bool touched = false;
	for (const QString &key : {QStringLiteral("key"), QStringLiteral("password"), QStringLiteral("bearer_token")}) {
		if (settings.contains(key)) {
			settings.remove(key);
			touched = true;
		}
	}
	if (!touched)
		return raw;

	root[QStringLiteral("settings")] = settings;
	if (changed)
		*changed = true;
	return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

/**
 * Strip OAuth tokens out of a profile basic.ini. Done as a line filter rather
 * than by parsing: config_t would reformat the whole file, and we want the
 * restored ini to be byte-identical apart from the removed keys.
 */
QByteArray stripBasicIni(const QByteArray &raw, bool *changed)
{
	static const QStringList secretKeys = {QStringLiteral("Token"),        QStringLiteral("RefreshToken"),
					       QStringLiteral("Key"),          QStringLiteral("Password"),
					       QStringLiteral("BearerToken"),  QStringLiteral("ScopeVer"),
					       QStringLiteral("ServerPassword")};

	QByteArray out;
	out.reserve(raw.size());
	bool inAuthSection = false;
	bool touched = false;

	const QList<QByteArray> lines = raw.split('\n');
	for (const QByteArray &line : lines) {
		const QByteArray trimmed = line.trimmed();
		if (trimmed.startsWith('[')) {
			const QString section = QString::fromUtf8(trimmed).mid(1, trimmed.size() - 2);
			// [Auth] plus any service section that carries a token
			inAuthSection = (section.compare(QStringLiteral("Auth"), Qt::CaseInsensitive) == 0) ||
					(section.compare(QStringLiteral("Twitch"), Qt::CaseInsensitive) == 0) ||
					(section.compare(QStringLiteral("YouTube"), Qt::CaseInsensitive) == 0) ||
					(section.compare(QStringLiteral("Restream"), Qt::CaseInsensitive) == 0) ||
					// where obs-websocket kept its password before it had its own file
					(section.compare(QStringLiteral("OBSWebSocket"), Qt::CaseInsensitive) == 0);
		} else if (inAuthSection) {
			const int eq = trimmed.indexOf('=');
			if (eq > 0) {
				const QString key = QString::fromUtf8(trimmed.left(eq)).trimmed();
				if (secretKeys.contains(key, Qt::CaseInsensitive)) {
					touched = true;
					continue; // drop the line entirely
				}
			}
		}
		out.append(line);
		out.append('\n');
	}

	// split()/join round trip adds a trailing newline; drop it if the original
	// did not have one.
	if (!raw.endsWith('\n') && out.endsWith('\n'))
		out.chop(1);

	if (changed)
		*changed = touched;
	return touched ? out : raw;
}

/**
 * Recursively walk a directory, returning (absolute path, relative path) pairs.
 *
 * maxBytes drops anything larger and records it in skipped, so a 3 GB AI model
 * sitting in a plugin's config folder cannot quietly turn a 4 MB backup into an
 * hour-long compress of something the plugin will just re-download.
 */
// Guard rails for the walk. No real OBS config tree comes near either, so
// hitting one means something on disk is looping and the rest is not worth it.
constexpr int kMaxCollectDepth = 32;
constexpr qsizetype kMaxCollectFiles = 100000;

void collectDirImpl(const QString &rootDir, const QString &relativePrefix, const QStringList &skipDirs,
		    QList<QPair<QString, QString>> &out, qint64 maxBytes, QList<SkippedFile> *skipped,
		    QSet<QString> &visited, int depth)
{
	QDir dir(rootDir);
	if (!dir.exists())
		return;

	// A symlink or alias that points back up the tree turned this walk into
	// an endless themes/X/themes/X/... descent, re-adding the same files on
	// every lap until the machine ran out of memory (issue #53). Keying on the
	// canonical path means a folder is only ever entered once, however many
	// routes lead to it.
	const QString canonical = QFileInfo(rootDir).canonicalFilePath();
	if (canonical.isEmpty() || visited.contains(canonical))
		return;
	visited.insert(canonical);

	if (depth > kMaxCollectDepth) {
		StreamUP::DebugLogger::LogWarningFormat("Backup", "Stopped at %s, folders nested over %d deep",
							rootDir.toUtf8().constData(), kMaxCollectDepth);
		return;
	}

	const QFileInfoList entries =
		dir.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden);
	for (const QFileInfo &info : entries) {
		if (out.size() >= kMaxCollectFiles) {
			StreamUP::DebugLogger::LogWarningFormat("Backup", "Stopped at %s, over %lld files collected",
								rootDir.toUtf8().constData(),
								(long long)kMaxCollectFiles);
			return;
		}

		if (info.isDir()) {
			if (skipDirs.contains(info.fileName(), Qt::CaseInsensitive))
				continue;
			// Linked folders are someone else's data, and the usual way a loop
			// gets in. Leave them out rather than follow them.
			// Windows junctions are neither reported as symlinks nor resolved
			// by canonicalFilePath, so they need their own check.
			if (info.isSymLink() || info.isJunction() || info.isAlias()) {
				StreamUP::DebugLogger::LogInfoFormat("Backup", "Skipping linked folder %s",
								     info.absoluteFilePath().toUtf8().constData());
				continue;
			}
			collectDirImpl(info.absoluteFilePath(), relativePrefix + info.fileName() + QStringLiteral("/"),
				       skipDirs, out, maxBytes, skipped, visited, depth + 1);
			continue;
		}

		// OBS writes .bak beside its own files; the live file is what we want.
		if (info.suffix().compare(QStringLiteral("bak"), Qt::CaseInsensitive) == 0)
			continue;

		// Runtime state, not configuration. Plugins drop lock and sentinel
		// files next to their settings (advanced-scene-switcher leaves a
		// ".running"), and restoring a stale one tells that plugin it is
		// already running, or tells OBS it crashed. Same reasoning as leaving
		// out the config root's own .sentinel and safe_mode.
		static const QStringList runtimeState = {QStringLiteral(".running"), QStringLiteral(".lock"),
							 QStringLiteral(".sentinel"), QStringLiteral("safe_mode")};
		if (runtimeState.contains(info.fileName(), Qt::CaseInsensitive) ||
		    info.suffix().compare(QStringLiteral("lock"), Qt::CaseInsensitive) == 0) {
			StreamUP::DebugLogger::LogDebugFormat("Backup", "Skip",
							      "Runtime state file %s left out",
							      info.fileName().toUtf8().constData());
			continue;
		}

		if (maxBytes > 0 && info.size() > maxBytes) {
			if (skipped)
				skipped->append({info.absoluteFilePath(), info.size()});
			StreamUP::DebugLogger::LogInfoFormat("Backup", "Skipping %s (%.1f MB, over the size limit)",
							     info.absoluteFilePath().toUtf8().constData(),
							     info.size() / (1024.0 * 1024.0));
			continue;
		}

		out.append({info.absoluteFilePath(), relativePrefix + info.fileName()});
	}
}

void collectDir(const QString &rootDir, const QString &relativePrefix, const QStringList &skipDirs,
		QList<QPair<QString, QString>> &out, qint64 maxBytes = 0, QList<SkippedFile> *skipped = nullptr)
{
	QSet<QString> visited;
	collectDirImpl(rootDir, relativePrefix, skipDirs, out, maxBytes, skipped, visited, 0);
}

/**
 * Which folder inside media/ a referenced file belongs in.
 *
 * A collected backup is also how someone moves a setup to another machine, so
 * the media folder is something they will open and work in rather than an
 * opaque blob. Sorting by kind means the images sit with the images and an
 * overlay pack's html and css stay together, instead of ninety hashed folders
 * in one list. The category is part of the archive path and the manifest
 * records the full path per file, so restore keeps working unchanged and older
 * backups (which have no category folder) still restore.
 */
QString mediaCategory(const QString &sourcePath)
{
	const QString suffix = QFileInfo(sourcePath).suffix().toLower();

	static const QStringList images = {"png",  "jpg", "jpeg", "gif", "bmp", "webp",
					   "tga", "tiff", "tif",  "jxr", "psd", "svg"};
	static const QStringList video = {"mp4", "mov", "mkv", "webm", "avi", "flv", "m4v", "mpg", "mpeg", "wmv", "ts"};
	static const QStringList audio = {"wav", "mp3", "ogg", "flac", "aac", "m4a", "opus", "wma", "aiff"};
	static const QStringList fonts = {"ttf", "otf", "ttc", "woff", "woff2"};
	static const QStringList web = {"html", "htm", "css", "js", "json", "wasm"};
	static const QStringList shaders = {"shader", "effect", "hlsl", "glsl", "fx"};
	static const QStringList luts = {"cube", "3dl", "lut"};

	if (images.contains(suffix))
		return QStringLiteral("images");
	if (video.contains(suffix))
		return QStringLiteral("video");
	if (audio.contains(suffix))
		return QStringLiteral("audio");
	if (fonts.contains(suffix))
		return QStringLiteral("fonts");
	if (shaders.contains(suffix))
		return QStringLiteral("shaders");
	if (luts.contains(suffix))
		return QStringLiteral("luts");
	// Checked after shaders and LUTs on purpose: an overlay pack's .json is web
	// content, but a shader's .effect is not, and the specific lists win.
	if (web.contains(suffix))
		return QStringLiteral("web");
	return QStringLiteral("other");
}

/**
 * Where a referenced media file lands inside the archive.
 *
 * Flattening to media/<filename> collides: overlay packs are full of files
 * called index.html, style.css, image.png, and two different sources pointing
 * at two different index.html files would land on one entry. That is silent
 * data loss on backup and an ambiguous restore. Keying on a hash of the full
 * source path keeps every file distinct, and keeping the original file name in
 * the leaf keeps the archive readable. The manifest carries the mapping, so
 * restore never has to guess.
 */
QString mediaArchiveName(const QString &sourcePath)
{
	const QByteArray digest =
		QCryptographicHash::hash(sourcePath.toUtf8(), QCryptographicHash::Sha1).toHex().left(10);
	return QStringLiteral("media/%1/%2/%3")
		.arg(mediaCategory(sourcePath), QString::fromLatin1(digest), QFileInfo(sourcePath).fileName());
}

/**
 * The media directly inside a folder a slideshow or playlist points at, which
 * is all OBS plays from it. Only media, so a list pointed at a downloads folder
 * does not pull everything else into the backup.
 */
QFileInfoList folderMedia(const QString &folder)
{
	QFileInfoList media;
	const QFileInfoList files = QDir(folder).entryInfoList(QDir::Files);
	for (const QFileInfo &info : files) {
		const QString kind = mediaCategory(info.fileName());
		if (kind == QStringLiteral("images") || kind == QStringLiteral("video") ||
		    kind == QStringLiteral("audio"))
			media.append(info);
	}
	return media;
}

void addReference(const QString &path, const QString &key, const QString &collection, QList<MediaReference> &out,
		  QSet<QString> &seen, bool allowFolder)
{
	if (path.isEmpty() || path.startsWith(QStringLiteral("http")))
		return;
	const QFileInfo info(path);
	if (!info.isAbsolute())
		return;
	const QString normalised = cleanDir(path);
	if (seen.contains(normalised))
		return;
	seen.insert(normalised);

	MediaReference ref;
	ref.path = normalised;
	ref.collection = collection;
	ref.key = key;
	ref.archiveName = mediaArchiveName(normalised);
	ref.exists = info.exists();
	ref.size = ref.exists ? info.size() : 0;
	if (allowFolder && info.isDir()) {
		ref.isFolder = true;
		ref.size = 0;
		for (const QFileInfo &file : folderMedia(normalised))
			ref.size += file.size();
		// media/folders/<hash>/<folder name>, with its files underneath.
		const QStringList parts = ref.archiveName.split(QLatin1Char('/'));
		ref.archiveName = QStringLiteral("media/folders/%1/%2").arg(parts.value(2), parts.value(3));
	}
	out.append(ref);
}

/** Pull every path-looking value out of a scene collection JSON tree. */
void walkForPaths(const QJsonValue &value, const QString &collection, QList<MediaReference> &out, QSet<QString> &seen)
{
	if (value.isObject()) {
		const QJsonObject obj = value.toObject();
		for (auto it = obj.begin(); it != obj.end(); ++it) {
			if (it.value().isString() && kPathKeys.contains(it.key())) {
				addReference(it.value().toString(), it.key(), collection, out, seen, false);
			} else {
				if (it.value().isArray() && kPathListKeys.contains(it.key())) {
					const QJsonArray list = it.value().toArray();
					for (const QJsonValue entry : list)
						addReference(entry.toObject().value(QStringLiteral("value")).toString(),
							     it.key(), collection, out, seen, true);
				}
				walkForPaths(it.value(), collection, out, seen);
			}
		}
	} else if (value.isArray()) {
		const QJsonArray arr = value.toArray();
		for (const QJsonValue child : arr)
			walkForPaths(child, collection, out, seen);
	}
}

QJsonArray pluginInventory()
{
	QJsonArray plugins;
	// The plugin manager's own module list is the authoritative record of what
	// is installed and whether it is switched on.
	obs_enum_modules(
		[](void *param, obs_module_t *module) {
			auto *arr = static_cast<QJsonArray *>(param);
			QJsonObject entry;
			entry[QStringLiteral("name")] = QString::fromUtf8(obs_get_module_name(module)
										 ? obs_get_module_name(module)
										 : obs_get_module_file_name(module));
			entry[QStringLiteral("file")] = QString::fromUtf8(obs_get_module_file_name(module));
			arr->append(entry);
		},
		&plugins);
	return plugins;
}

} // namespace

// Resolved once while OBS is alive and kept, because the automatic backup runs
// during obs_shutdown when the frontend API has already been torn down:
// obs_frontend_get_app_config() and obs_frontend_get_current_profile_path()
// both return null by then, so resolving from scratch at that point fails.
static Locations s_cachedLocations;

Locations ResolveLocations()
{
	Locations loc;

	// App config, not user config: [Locations] lives in global.ini.
	config_t *appConfig = obs_frontend_get_app_config();
	if (!appConfig) {
		if (s_cachedLocations.valid()) {
			StreamUP::DebugLogger::LogDebug("Backup", "Locations",
							"Frontend is gone, using the locations resolved earlier");
			return s_cachedLocations;
		}
		StreamUP::DebugLogger::LogWarning("Backup", "Could not get OBS global config");
		return loc;
	}

	// Anchor everything on the known-good path OBS hands us for the current
	// profile, then walk up: <config>/basic/profiles/<name>
	char *profilePath = obs_frontend_get_current_profile_path();
	if (!profilePath) {
		if (s_cachedLocations.valid())
			return s_cachedLocations;
		StreamUP::DebugLogger::LogWarning("Backup", "Could not get current profile path");
		return loc;
	}
	// Absolute immediately: in portable mode OBS hands back a path relative to
	// the working directory (".../../config/obs-studio/basic/profiles/..."),
	// and every path derived from it would inherit that. It resolves today
	// only because OBS runs from bin/64bit, which is not something a backup
	// should depend on.
	const QString profileDir = cleanDir(QFileInfo(QString::fromUtf8(profilePath)).absoluteFilePath());
	bfree(profilePath);

	// Split the profile path into the base directory and the config root.
	// OBS composes it as <base>/obs-studio/basic/profiles/<name>, and the base
	// is what the [Locations] overrides store, so both are needed. Anchoring on
	// the segment rather than walking up a fixed number of levels keeps this
	// working when the profile name is absent.
	QString baseDir;
	QString configRoot;
	const int marker = profileDir.indexOf(QStringLiteral("/obs-studio/basic/profiles"), 0, Qt::CaseInsensitive);
	if (marker > 0) {
		baseDir = profileDir.left(marker);
		configRoot = baseDir + QStringLiteral("/obs-studio");
	} else {
		const int loose = profileDir.indexOf(QStringLiteral("/basic/profiles"), 0, Qt::CaseInsensitive);
		configRoot = (loose > 0) ? profileDir.left(loose) : cleanDir(profileDir + QStringLiteral("/../../.."));
		baseDir = cleanDir(configRoot + QStringLiteral("/.."));
		StreamUP::DebugLogger::LogWarningFormat("Backup", "Unexpected profile path %s, resolved config to %s",
							profileDir.toUtf8().constData(),
							configRoot.toUtf8().constData());
	}

	// Portable detection, most reliable signal first. This matters more than it
	// looks: portable and installed keep themes in completely different places,
	// and getting it wrong means silently backing up the wrong tree (or none).
	//
	// 1. Where the config actually is. OBS puts config under the user's app
	//    config dir on a normal install, and inside the install folder when
	//    portable. This is behavioural, so it holds however portable was
	//    triggered.
	// 2. portable_mode.txt beside the executable.
	// 3. The --portable / -p command line flag, which OBS also honours and
	//    which leaves no file on disk.
	char *userConfigBase = os_get_config_path_ptr("");
	const QString userConfigRoot = userConfigBase ? cleanDir(QString::fromUtf8(userConfigBase)) : QString();
	if (userConfigBase)
		bfree(userConfigBase);

	const bool configOutsideUserDir =
		!userConfigRoot.isEmpty() && !configRoot.startsWith(userConfigRoot, Qt::CaseInsensitive);

	const QString markerTwoUp = cleanDir(configRoot + QStringLiteral("/../../portable_mode.txt"));
	const QString markerOneUp = cleanDir(configRoot + QStringLiteral("/../portable_mode.txt"));
	const bool hasMarker = QFileInfo::exists(markerTwoUp) || QFileInfo::exists(markerOneUp);

	bool cmdlinePortable = false;
	const struct obs_cmdline_args args = obs_get_cmdline_args();
	for (int i = 1; i < args.argc; ++i) {
		const QString arg = QString::fromUtf8(args.argv[i]);
		if (arg == QStringLiteral("--portable") || arg == QStringLiteral("-p")) {
			cmdlinePortable = true;
			break;
		}
	}

	loc.portable = configOutsideUserDir || hasMarker || cmdlinePortable;
	QStringList reasons;
	if (configOutsideUserDir)
		reasons << QStringLiteral("config lives outside the user config directory");
	if (hasMarker)
		reasons << QStringLiteral("portable_mode.txt found");
	if (cmdlinePortable)
		reasons << QStringLiteral("--portable on the command line");
	loc.portableReason = loc.portable ? reasons.join(QStringLiteral(", "))
					  : QStringLiteral("config lives under the user config directory");

	// Only meaningful for a portable layout (<install>/config/obs-studio). On an
	// installed OBS the config lives in the user's app data and has no fixed
	// relationship to where the executable is, so claiming one would be a lie.
	loc.installDir = loc.portable ? cleanDir(configRoot + QStringLiteral("/../.."))
				      : QString();

	loc.configDir =
		resolveLocationBase(appConfig, "Configuration", baseDir, loc.portable) + QStringLiteral("/obs-studio");
	loc.profilesDir = resolveLocationBase(appConfig, "Profiles", baseDir, loc.portable) +
			  QStringLiteral("/obs-studio/basic/profiles");
	loc.scenesDir = resolveLocationBase(appConfig, "SceneCollections", baseDir, loc.portable) +
			QStringLiteral("/obs-studio/basic/scenes");
	loc.pluginManagerDir = resolveLocationBase(appConfig, "PluginManagerSettings", baseDir, loc.portable) +
			       QStringLiteral("/obs-studio/plugin_manager");
	loc.pluginConfigDir = loc.configDir + QStringLiteral("/plugin_config");

	// Themes live in a different place depending on the mode, so branch on it
	// explicitly rather than probing and hoping. A portable install must never
	// pull themes out of %APPDATA%: that is a different OBS instance's data.
	//
	// Portable:  <install>/data/obs-studio/themes
	// Installed: <user config>/obs-studio/themes  (%APPDATA% on Windows)
	//
	// The portable path is derived from our own module's data directory
	// (<install>/data/obs-plugins/streamup) rather than obs_module_file, which
	// returns null for paths that do not exist and cannot reach a sibling tree.
	if (loc.portable) {
		// Derived from the install root rather than the module data path:
		// obs_get_module_data_path can hand back a path relative to the
		// working directory, and a backup must never depend on what the
		// working directory happened to be.
		QStringList candidates = {loc.installDir + QStringLiteral("/data/obs-studio/themes")};
		if (const char *moduleData = obs_get_module_data_path(obs_current_module()))
			candidates << QFileInfo(QString::fromUtf8(moduleData) +
						QStringLiteral("/../../obs-studio/themes"))
					      .absoluteFilePath();

		for (const QString &candidate : candidates) {
			const QString absolute = cleanDir(QFileInfo(candidate).absoluteFilePath());
			if (QDir(absolute).exists()) {
				loc.themesDir = absolute;
				break;
			}
		}

		if (loc.themesDir.isEmpty())
			StreamUP::DebugLogger::LogWarningFormat("Backup",
								"Portable themes directory not found (tried %s)",
								candidates.join(QStringLiteral(", "))
									.toUtf8()
									.constData());
	} else {
		const QString candidate = loc.configDir + QStringLiteral("/themes");
		// Set even when it is not there: a new OBS has no themes folder yet,
		// and a restore has to know where to make it.
		loc.themesDir = candidate;
		if (!QDir(candidate).exists())
			StreamUP::DebugLogger::LogDebugFormat("Backup", "Themes",
							      "No user themes directory at %s (nothing to back up)",
							      candidate.toUtf8().constData());
	}

	// Every resolved path gets logged with whether it exists. A backup that
	// silently misses an area is worse than one that fails, so the log has to
	// make it obvious after the fact which tree each area came from.
	StreamUP::DebugLogger::LogInfoFormat("Backup", "Mode: %s (%s)", loc.portable ? "PORTABLE" : "INSTALLED",
					     loc.portableReason.toUtf8().constData());
	StreamUP::DebugLogger::LogInfoFormat("Backup", "Install dir:    %s", loc.installDir.toUtf8().constData());

	const QList<QPair<const char *, QString>> resolved = {
		{"config", loc.configDir},         {"profiles", loc.profilesDir},
		{"scenes", loc.scenesDir},         {"plugin_config", loc.pluginConfigDir},
		{"plugin_manager", loc.pluginManagerDir}, {"themes", loc.themesDir},
	};
	for (const auto &entry : resolved) {
		const bool present = !entry.second.isEmpty() && QDir(entry.second).exists();
		StreamUP::DebugLogger::LogInfoFormat("Backup", "%-15s %s%s", entry.first,
						     entry.second.isEmpty() ? "(not found)"
									    : entry.second.toUtf8().constData(),
						     present ? "" : "   [MISSING]");
	}

	s_cachedLocations = loc;
	return loc;
}

QList<MediaReference> ScanMediaReferences(const Locations &locations)
{
	QList<MediaReference> refs;
	QSet<QString> seen;

	QDir scenes(locations.scenesDir);
	const QFileInfoList files = scenes.entryInfoList({QStringLiteral("*.json")}, QDir::Files);
	for (const QFileInfo &info : files) {
		QFile f(info.absoluteFilePath());
		if (!f.open(QIODevice::ReadOnly))
			continue;
		const QByteArray raw = f.readAll();
		f.close();

		QJsonParseError err{};
		const QJsonDocument doc = QJsonDocument::fromJson(raw, &err);
		if (err.error != QJsonParseError::NoError)
			continue;

		walkForPaths(doc.object(), info.completeBaseName(), refs, seen);
	}

	return refs;
}

Estimate EstimateBackup(const Options &options)
{
	Estimate estimate;
	const Locations loc = ResolveLocations();
	if (!loc.valid())
		return estimate;

	QList<QPair<QString, QString>> files;
	QList<SkippedFile> skipped;

	for (const QString &name : {QStringLiteral("global.ini"), QStringLiteral("user.ini")}) {
		const QString path = loc.configDir + QStringLiteral("/") + name;
		if (QFileInfo::exists(path))
			files.append({path, name});
	}
	collectDir(loc.profilesDir, QString(), {}, files, options.maxFileSizeBytes, &skipped);
	collectDir(loc.scenesDir, QString(), {}, files, options.maxFileSizeBytes, &skipped);
	collectDir(loc.pluginManagerDir, QString(), {}, files, options.maxFileSizeBytes, &skipped);
	if (options.includePluginConfig)
		collectDir(loc.pluginConfigDir, QString(), kExcludedPluginConfigDirs, files, options.maxFileSizeBytes,
			   &skipped);
	if (options.includeThemes && !loc.themesDir.isEmpty())
		collectDir(loc.themesDir, QString(), {}, files, options.maxFileSizeBytes, &skipped);

	for (const auto &entry : files) {
		estimate.fileCount++;
		estimate.totalBytes += QFileInfo(entry.first).size();
	}

	if (options.collectMedia) {
		for (const MediaReference &ref : ScanMediaReferences(loc)) {
			if (!ref.exists)
				continue;
			if (options.maxFileSizeBytes > 0 && ref.size > options.maxFileSizeBytes) {
				estimate.largeFileCount++;
				estimate.largeFileBytes += ref.size;
				continue;
			}
			estimate.fileCount++;
			estimate.totalBytes += ref.size;
		}
	}

	for (const SkippedFile &s : skipped) {
		estimate.largeFileCount++;
		estimate.largeFileBytes += s.size;
	}

	return estimate;
}

QString SuggestedFileName()
{
	return QStringLiteral("streamup-backup-%1.zip")
		.arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd-HHmm")));
}

QString DefaultBackupFolder()
{
	const Locations loc = ResolveLocations();
	if (!loc.valid())
		return {};
	// Beside the config, so it travels with a portable install and the restore
	// dialog can find it without being told where to look.
	return loc.configDir + QStringLiteral("/streamup-backups");
}

QString ResolveBackupFolder()
{
	const StreamUP::SettingsManager::PluginSettings settings = StreamUP::SettingsManager::GetCurrentSettings();
	const QString configured = QString::fromStdString(settings.backupLocation);
	return configured.isEmpty() ? DefaultBackupFolder() : cleanDir(configured);
}

int PruneBackups(const QString &folder, const QString &pattern, int keep, const QString &protect)
{
	if (keep <= 0 || folder.isEmpty())
		return 0;

	QDir dir(folder);
	if (!dir.exists())
		return 0;

	// Newest first, so everything past `keep` is the old end of the list.
	const QFileInfoList files = dir.entryInfoList({pattern}, QDir::Files, QDir::Time);
	const QFileInfo protectedFile(protect);
	int removed = 0;
	for (int i = keep; i < files.size(); ++i) {
		if (!protect.isEmpty() && files[i] == protectedFile)
			continue;
		if (QFile::remove(files[i].absoluteFilePath())) {
			removed++;
			StreamUP::DebugLogger::LogInfoFormat("Backup", "Pruned old backup %s",
							     files[i].fileName().toUtf8().constData());
		}
	}
	return removed;
}

void RunAutomaticBackupIfDue(const std::function<bool()> &cancelled)
{
	StreamUP::SettingsManager::PluginSettings settings = StreamUP::SettingsManager::GetCurrentSettings();
	if (!settings.modules.backup) {
		StreamUP::DebugLogger::LogDebug("Backup", "Automatic", "Backup module is switched off, skipping");
		return;
	}
	if (!settings.backupAutomatic)
		return;

	// One a day. Starting OBS five times in an evening should not produce five
	// archives, and the day's work is what is worth keeping.
	const QString today = QDate::currentDate().toString(Qt::ISODate);
	if (QString::fromStdString(settings.backupLastAutoDate) == today) {
		StreamUP::DebugLogger::LogInfo("Backup", "Automatic backup already done today, skipping");
		return;
	}

	const QString folder = ResolveBackupFolder();
	if (folder.isEmpty()) {
		StreamUP::DebugLogger::LogWarning("Backup", "No backup folder resolved, skipping automatic backup");
		return;
	}
	if (!QDir().mkpath(folder)) {
		StreamUP::DebugLogger::LogWarningFormat("Backup", "Could not create backup folder %s",
							folder.toUtf8().constData());
		return;
	}

	// Left by a run that was killed part way.
	for (const QFileInfo &left : QDir(folder).entryInfoList({QStringLiteral("streamup-auto-*.zip.part")}, QDir::Files))
		QFile::remove(left.absoluteFilePath());

	const QString path = QDir(folder).filePath(
		QStringLiteral("streamup-auto-%1.zip")
			.arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd-HHmm"))));

	Options options;
	// This copy never leaves the machine, so it is the full-fidelity one: a
	// restore from it should not need the stream key re-entering.
	options.includeCredentials = true;
	options.collectMedia = false;
	// Nobody is watching this run, so skip the media audit and its per-file
	// stat of every path a scene collection references.
	options.auditMedia = false;

	StreamUP::DebugLogger::LogInfoFormat("Backup", "Running automatic backup to %s", path.toUtf8().constData());
	const QElapsedTimer timer = [] {
		QElapsedTimer t;
		t.start();
		return t;
	}();

	const Result result = CreateBackup(
		path, options, [&cancelled](const QString &, int, int) { return !cancelled || !cancelled(); });
	if (!result.success) {
		StreamUP::DebugLogger::LogWarningFormat("Backup", "Automatic backup failed: %s",
							result.error.toUtf8().constData());
		return;
	}

	StreamUP::DebugLogger::LogInfoFormat("Backup", "Automatic backup done in %lld ms (%d files, %lld bytes)",
					     (long long)timer.elapsed(), result.fileCount,
					     (long long)result.archiveBytes);

	PruneBackups(folder, QStringLiteral("streamup-auto-*.zip"), settings.backupKeepCount);

	// Read again: the user may have changed something while the backup ran.
	settings = StreamUP::SettingsManager::GetCurrentSettings();
	settings.backupLastAutoDate = today.toStdString();
	StreamUP::SettingsManager::UpdateSettings(settings);
}

Result CreateBackup(const QString &archivePath, const Options &options, ProgressCallback progress)
{
	Result result;
	result.archivePath = archivePath;
	result.credentialsIncluded = options.includeCredentials;

	const Locations loc = ResolveLocations();
	if (!loc.valid()) {
		result.error = QStringLiteral("Could not work out where OBS keeps its configuration");
		return result;
	}

	// OBS only flushes config on save, so without this the archive holds the
	// last flush rather than what is on screen right now. During shutdown the
	// frontend has already saved and the API is gone, so this is skipped.
	// obs_frontend_save touches the frontend's own state and is only safe on
	// the UI thread; the automatic backup runs on a worker.
	if (obs_frontend_get_app_config() && QApplication::instance() &&
	    QThread::currentThread() == QApplication::instance()->thread())
		obs_frontend_save();

	// Build the file list first so progress can be reported against a total,
	// and so each area's count can be logged and checked before anything is
	// written.
	QList<QPair<QString, QString>> files;
	QList<QPair<QString, int>> areaCounts;

	// Collect one area and record how many files it contributed. An area whose
	// source directory exists but yields nothing is a bug, not a quiet no-op,
	// so it gets logged as a warning.
	auto addArea = [&](const QString &label, const QString &sourceDir, const QString &prefix,
			   const QStringList &skip) {
		const int before = files.size();
		collectDir(sourceDir, prefix, skip, files, options.maxFileSizeBytes, &result.skippedLargeFiles);
		// Files waiting for a restore are not settings, and must not come back.
		files.removeIf([](const QPair<QString, QString> &file) {
			return file.second.startsWith(QStringLiteral("config/plugin_config/streamup/restore/"),
						      Qt::CaseInsensitive);
		});
		const int added = files.size() - before;
		areaCounts.append({label, added});

		if (sourceDir.isEmpty()) {
			StreamUP::DebugLogger::LogInfoFormat("Backup", "%-15s skipped (no path resolved)",
							     label.toUtf8().constData());
		} else if (added == 0 && QDir(sourceDir).exists()) {
			StreamUP::DebugLogger::LogWarningFormat(
				"Backup", "%s: 0 files collected from %s, which exists. This is unexpected.",
				label.toUtf8().constData(), sourceDir.toUtf8().constData());
		} else {
			StreamUP::DebugLogger::LogInfoFormat("Backup", "%-15s %d files from %s",
							     label.toUtf8().constData(), added,
							     sourceDir.toUtf8().constData());
		}
	};

	int rootFiles = 0;
	for (const QString &name : {QStringLiteral("global.ini"), QStringLiteral("user.ini")}) {
		const QString path = loc.configDir + QStringLiteral("/") + name;
		if (QFileInfo::exists(path)) {
			files.append({path, QStringLiteral("config/") + name});
			rootFiles++;
		} else {
			StreamUP::DebugLogger::LogWarningFormat("Backup", "%s not found at %s",
								name.toUtf8().constData(),
								path.toUtf8().constData());
		}
	}
	areaCounts.append({QStringLiteral("config root"), rootFiles});

	addArea(QStringLiteral("profiles"), loc.profilesDir, QStringLiteral("config/basic/profiles/"), {});
	addArea(QStringLiteral("scenes"), loc.scenesDir, QStringLiteral("config/basic/scenes/"), {});
	addArea(QStringLiteral("plugin_manager"), loc.pluginManagerDir, QStringLiteral("config/plugin_manager/"), {});

	if (options.includePluginConfig)
		addArea(QStringLiteral("plugin_config"), loc.pluginConfigDir, QStringLiteral("config/plugin_config/"),
			kExcludedPluginConfigDirs);

	if (options.includeThemes)
		addArea(QStringLiteral("themes"), loc.themesDir, QStringLiteral("themes/"), {});

	const QList<MediaReference> media =
		(options.collectMedia || options.auditMedia) ? ScanMediaReferences(loc) : QList<MediaReference>();
	result.mediaReferenced = media.size();
	for (const MediaReference &ref : media) {
		if (!ref.exists) {
			result.mediaMissing++;
			result.missingMedia.append(ref);
			continue;
		}
		if (!options.collectMedia)
			continue;
		if (ref.isFolder) {
			for (const QFileInfo &file : folderMedia(ref.path))
				files.append({file.absoluteFilePath(),
					      ref.archiveName + QStringLiteral("/") + file.fileName()});
		} else if (!QFileInfo(ref.path).isDir()) {
			files.append({ref.path, ref.archiveName});
		}
	}

	// Written beside the final name and moved into place once it has been
	// checked, so a failed run never costs an older backup of the same name.
	// Declared before the writer, which has to let go of the file first.
	struct PartFile {
		QString path;
		~PartFile() { QFile::remove(path); }
	} part{archivePath + QStringLiteral(".part")};

	Zip::Writer zip;
	if (!zip.open(part.path)) {
		result.error = zip.lastError();
		return result;
	}

	const int total = files.size() + 1; // +1 for the manifest
	int done = 0;
	QJsonArray fileList;
	QSet<QString> written;
	bool cancelled = false;

	for (const QPair<QString, QString> &entry : files) {
		if (progress && !progress(QFileInfo(entry.first).fileName(), done, total)) {
			result.error = QStringLiteral("Cancelled");
			return result;
		}

		const QString name = QFileInfo(entry.first).fileName();
		bool wrote = false;

		// Credential-bearing files get filtered on the way in unless the user
		// asked for a full-fidelity backup.
		// StreamUP's own settings hold no secrets, but do use "token" for tabs.
		bool copyOriginal = true;
		const bool isJson = name.endsWith(QStringLiteral(".json"), Qt::CaseInsensitive);
		const bool isIni = entry.second == QStringLiteral("config/global.ini") ||
				   entry.second == QStringLiteral("config/user.ini") ||
				   (entry.second.startsWith(QStringLiteral("config/basic/profiles/")) &&
				    name.compare(QStringLiteral("basic.ini"), Qt::CaseInsensitive) == 0);
		if (!options.includeCredentials && (isJson || isIni) &&
		    entry.second.startsWith(QStringLiteral("config/")) &&
		    !entry.second.startsWith(QStringLiteral("config/plugin_config/streamup/"))) {
			// Until it has been read and found clean, the original must not
			// be copied in.
			copyOriginal = false;
			QFile in(entry.first);
			if (in.open(QIODevice::ReadOnly)) {
				const QByteArray raw = in.readAll();
				in.close();
				bool stripped = false;
				bool leaveOut = false;
				QByteArray filtered = raw;
				if (isIni)
					filtered = stripBasicIni(raw, &stripped);
				else if (name.compare(QStringLiteral("service.json"), Qt::CaseInsensitive) == 0 &&
					 entry.second.startsWith(QStringLiteral("config/basic/profiles/")))
					filtered = stripServiceJson(raw, &stripped, &leaveOut);
				else
					filtered = stripJson(raw, &stripped, &leaveOut);

				if (leaveOut) {
					StreamUP::DebugLogger::LogWarningFormat(
						"Backup", "Left out %s: it may hold a password and could not be read",
						entry.second.toUtf8().constData());
					done++;
					continue;
				}
				if (stripped) {
					wrote = zip.addData(filtered, entry.second);
					StreamUP::DebugLogger::LogDebugFormat(
						"Backup", "Credentials", "Stripped secrets from %s",
						entry.second.toUtf8().constData());
				} else {
					copyOriginal = true;
				}
			}
		}

		if (!wrote && copyOriginal) {
			// Chunk callback keeps the UI alive inside a single large file.
			// Without it, one big file looks like a hang, which is exactly
			// what a multi-gigabyte model file used to do.
			const qint64 fileSize = QFileInfo(entry.first).size();
			wrote = zip.addFile(entry.first, entry.second,
					    [&](qint64 doneBytes, qint64 totalBytes) {
						    if (!progress || totalBytes < 8 * 1024 * 1024 || cancelled)
							    return !cancelled;
						    const QString label =
							    QStringLiteral("%1 (%2 of %3 MB)")
								    .arg(name)
								    .arg(doneBytes / (1024 * 1024))
								    .arg(totalBytes / (1024 * 1024));
						    cancelled = !progress(label, done, total);
						    return !cancelled;
					    });
			Q_UNUSED(fileSize);
		}

		if (cancelled) {
			result.error = QStringLiteral("Cancelled");
			return result;
		}

		if (!wrote) {
			// A single unreadable file (locked, permissions) should not sink
			// the whole backup; note it and carry on.
			StreamUP::DebugLogger::LogWarning("Backup", QStringLiteral("Skipped %1: %2")
									  .arg(entry.first, zip.lastError())
									  .toUtf8()
									  .constData());
			done++;
			continue;
		}

		if (entry.second.startsWith(QStringLiteral("media/")))
			result.mediaCollected++;

		fileList.append(entry.second);
		written.insert(entry.second);
		if (entry.second.startsWith(QStringLiteral("media/folders/")))
			written.insert(entry.second.section(QLatin1Char('/'), 0, 3));
		result.fileCount++;
		done++;
	}

	// Manifest: what this backup is, what it came from, and what it points at.
	QJsonObject manifest;
	manifest[QStringLiteral("format")] = 1;
	manifest[QStringLiteral("created")] = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
	manifest[QStringLiteral("streamup_version")] = QStringLiteral(PROJECT_VERSION);
	manifest[QStringLiteral("obs_version")] = QString::fromUtf8(obs_get_version_string());
	manifest[QStringLiteral("platform")] = QSysInfo::prettyProductName();
	manifest[QStringLiteral("portable")] = loc.portable;
	manifest[QStringLiteral("portable_detected_by")] = loc.portableReason;
	manifest[QStringLiteral("install_dir")] = loc.installDir;

	// Where every area came from. Restore needs this to put things back in the
	// right tree, and it makes a backup auditable without guessing.
	QJsonObject locations;
	locations[QStringLiteral("config")] = loc.configDir;
	locations[QStringLiteral("profiles")] = loc.profilesDir;
	locations[QStringLiteral("scenes")] = loc.scenesDir;
	locations[QStringLiteral("plugin_config")] = loc.pluginConfigDir;
	locations[QStringLiteral("plugin_manager")] = loc.pluginManagerDir;
	locations[QStringLiteral("themes")] = loc.themesDir;
	manifest[QStringLiteral("locations")] = locations;

	QJsonObject counts;
	for (const auto &area : areaCounts)
		counts[area.first] = area.second;
	manifest[QStringLiteral("area_counts")] = counts;

	manifest[QStringLiteral("credentials_included")] = options.includeCredentials;
	manifest[QStringLiteral("media_collected")] = options.collectMedia;
	manifest[QStringLiteral("plugins")] = pluginInventory();
	manifest[QStringLiteral("files")] = fileList;

	QJsonArray mediaArray;
	for (const MediaReference &ref : media) {
		QJsonObject m;
		m[QStringLiteral("path")] = ref.path;
		m[QStringLiteral("collection")] = ref.collection;
		m[QStringLiteral("key")] = ref.key;
		m[QStringLiteral("exists")] = ref.exists;
		m[QStringLiteral("size")] = ref.size;
		// Only set when the file was actually copied in, so restore can tell
		// "collected" from "referenced but absent".
		if (written.contains(ref.archiveName))
			m[QStringLiteral("archive_path")] = ref.archiveName;
		mediaArray.append(m);
	}
	manifest[QStringLiteral("media")] = mediaArray;

	// Anything left out for being oversized is recorded, so a restore can tell
	// the user exactly what to fetch again rather than leaving them to notice a
	// plugin misbehaving later.
	QJsonArray skippedArray;
	for (const SkippedFile &skipped : result.skippedLargeFiles) {
		QJsonObject s;
		s[QStringLiteral("path")] = skipped.path;
		s[QStringLiteral("size")] = skipped.size;
		skippedArray.append(s);
		result.skippedBytes += skipped.size;
	}
	manifest[QStringLiteral("skipped_large_files")] = skippedArray;
	manifest[QStringLiteral("max_file_size_bytes")] = options.maxFileSizeBytes;

	if (!zip.addData(QJsonDocument(manifest).toJson(QJsonDocument::Indented),
			 QStringLiteral("streamup-backup.json"))) {
		result.error = zip.lastError();
		return result;
	}

	if (progress)
		progress(QStringLiteral("streamup-backup.json"), total, total);

	result.archiveBytes = zip.bytesWritten();
	if (!zip.close()) {
		result.error = zip.lastError();
		return result;
	}

	// Read the archive back before calling it a success. A backup that is
	// quietly truncated is worth less than no backup at all, because it is
	// trusted right up until the moment it is needed.
	QString verifyError;
	if (!Zip::VerifyArchive(part.path, result.fileCount + 1, &verifyError)) {
		result.error = QStringLiteral("Backup could not be verified: %1").arg(verifyError);
		StreamUP::DebugLogger::LogError("Backup", result.error.toUtf8().constData());
		return result;
	}

	if (!PathUtils::MoveIntoPlace(part.path, archivePath)) {
		result.error = QStringLiteral("Could not save the backup as %1").arg(archivePath);
		return result;
	}

	result.success = true;
	result.areaCounts = areaCounts;

	StreamUP::DebugLogger::LogInfoFormat("Backup", "--- Backup complete ---");
	for (const auto &area : areaCounts)
		StreamUP::DebugLogger::LogInfoFormat("Backup", "  %-15s %d", area.first.toUtf8().constData(),
						     area.second);
	StreamUP::DebugLogger::LogInfoFormat("Backup", "  %-15s %d referenced, %d missing, %d collected", "media",
					     result.mediaReferenced, result.mediaMissing, result.mediaCollected);
	StreamUP::DebugLogger::LogInfoFormat("Backup", "  %-15s %s", "credentials",
					     options.includeCredentials ? "INCLUDED" : "stripped");
	if (!result.skippedLargeFiles.isEmpty()) {
		StreamUP::DebugLogger::LogInfoFormat("Backup", "  %-15s %d files, %.1f MB total", "skipped (large)",
						     result.skippedLargeFiles.size(),
						     result.skippedBytes / (1024.0 * 1024.0));
		for (const SkippedFile &skipped : result.skippedLargeFiles)
			StreamUP::DebugLogger::LogInfoFormat("Backup", "      %.1f MB  %s",
							     skipped.size / (1024.0 * 1024.0),
							     skipped.path.toUtf8().constData());
	}
	StreamUP::DebugLogger::LogInfoFormat("Backup", "Verified %d files, %lld bytes -> %s", result.fileCount,
					     (long long)result.archiveBytes, archivePath.toUtf8().constData());
	return result;
}

} // namespace Backup
} // namespace StreamUP
