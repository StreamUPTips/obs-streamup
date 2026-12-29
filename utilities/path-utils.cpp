#include "path-utils.hpp"
#include <streamup/debug-logger.hpp>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <cstring>
#include <obs-module.h>
#include <util/platform.h>

#ifdef _WIN32
#include <windows.h>
#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif
#endif

namespace StreamUP {
namespace PathUtils {

QString GetLocalAppDataPath()
{
#ifdef _WIN32
	return qEnvironmentVariable("LOCALAPPDATA");
#else
	return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
#endif
}

QString GetMostRecentFile(const QString &directoryPath, const QString &filePattern)
{
	QDir dir(directoryPath);
	if (!dir.exists()) {
		return QString();
	}

	QStringList nameFilters;
	if (filePattern.isEmpty()) {
		nameFilters << "*.txt"; // Default to .txt files like original implementation
	} else {
		nameFilters << filePattern;
	}

	QFileInfoList fileList = dir.entryInfoList(nameFilters, QDir::Files, QDir::Time);
	
	if (!fileList.isEmpty()) {
		return fileList.first().absoluteFilePath();
	}
	
	return QString();
}

std::string GetMostRecentTxtFile(const std::string &directoryPath)
{
	return GetMostRecentFile(QString::fromStdString(directoryPath), QStringLiteral("*.txt")).toStdString();
}

char* GetOBSLogPath()
{
	char *path = nullptr;
	char *path_abs = nullptr;

#ifdef _WIN32
	constexpr const char* STREAMUP_PLATFORM_NAME = "windows";
#else
	constexpr const char* STREAMUP_PLATFORM_NAME = "other";
#endif

	if (strcmp(STREAMUP_PLATFORM_NAME, "windows") == 0) {
		path = obs_module_config_path("../../logs/");
		path_abs = os_get_abs_path_ptr(path);

		if (path_abs && (path_abs[strlen(path_abs) - 1] != '/' && path_abs[strlen(path_abs) - 1] != '\\')) {
			// Create a new string with appended "/"
			size_t new_path_abs_size = strlen(path_abs) + 2;
			char *newPathAbs = (char *)bmalloc(new_path_abs_size);
			strcpy(newPathAbs, path_abs);
			strcat(newPathAbs, "/");

			// Free the old path_abs and reassign it
			bfree(path_abs);
			path_abs = newPathAbs;
		}
	} else {
		path = obs_module_config_path("");

		std::string path_str(path);
		std::string to_search = "/plugin_config/streamup/";
		std::string replace_str = "/logs/";

		size_t pos = path_str.find(to_search);

		// If found then replace it
		if (pos != std::string::npos) {
			path_str.replace(pos, to_search.size(), replace_str);
		}

		size_t path_abs_size = path_str.size() + 1;
		path_abs = (char *)bmalloc(path_abs_size);
		std::strcpy(path_abs, path_str.c_str());
	}

	if (path) {
		bfree(path);
	}

	if (path_abs) {
		StreamUP::DebugLogger::LogDebugFormat("PathUtils", "Log Path Discovery", "Path: %s", path_abs);

		// QDir, not std::filesystem: the path is UTF-8, and on Windows
		// std::filesystem reads it in the system code page and throws on
		// names that are not valid there (many Korean and Chinese users).
		const QDir dir(QString::fromUtf8(path_abs));
		if (dir.exists()) {
			if (dir.isEmpty()) {
				// The directory is empty
				StreamUP::DebugLogger::LogDebug("PathUtils", "Log Path Discovery", "OBS doesn't have files in the install directory");
				bfree(path_abs);
				return nullptr;
			} else {
				// The directory contains files
				return path_abs;
			}
		} else {
			// The directory does not exist
			StreamUP::DebugLogger::LogDebug("PathUtils", "Log Path Discovery", "OBS log file folder does not exist in the install directory");
			bfree(path_abs);
			return nullptr;
		}
	}

	return nullptr;
}

char* GetOBSConfigPath(const char* relativePath)
{
	return obs_module_config_path(relativePath);
}

bool MoveIntoPlace(const QString &from, const QString &to)
{
	if (os_safe_replace(to.toUtf8().constData(), from.toUtf8().constData(), nullptr) == 0)
		return true;

	// Some drives and very long paths need the long way round: set the old
	// file aside, and put it back if the new one will not go in.
	const QString aside = to + QStringLiteral(".streamup-old");
	const bool hadOld = QFile::exists(to);
	if (hadOld) {
		QFile::remove(aside);
		if (!QFile::rename(to, aside))
			return false;
	}
	if (QFile::rename(from, to)) {
		if (hadOld)
			QFile::remove(aside);
		return true;
	}
	if (hadOld)
		QFile::rename(aside, to);
	return false;
}

} // namespace PathUtils
} // namespace StreamUP
