#ifndef STREAMUP_PATH_UTILS_HPP
#define STREAMUP_PATH_UTILS_HPP

#include <QString>
#include <string>

namespace StreamUP {
namespace PathUtils {

/**
 * Get the local application data path for the current platform
 * @return QString containing the local app data path
 */
QString GetLocalAppDataPath();

/**
 * Get the most recent file from a directory matching a pattern
 * @param directoryPath Path to search in
 * @param filePattern Pattern to match files against
 * @return QString containing the most recent file path, or empty if none found
 */
QString GetMostRecentFile(const QString &directoryPath, const QString &filePattern = "*");

/**
 * Get the most recent .txt file from a directory (specifically for log files)
 * @param directoryPath Directory to search in
 * @return std::string containing the most recent .txt file path
 */
std::string GetMostRecentTxtFile(const std::string &directoryPath);

/**
 * Get the OBS log file directory path (replaces GetFilePath() function)
 * This handles platform-specific path resolution for OBS logs
 * @return char* containing the log directory path, or nullptr if not found
 *         Caller is responsible for freeing the returned pointer with bfree()
 */
char* GetOBSLogPath();

/**
 * Get OBS module config path for a specific file/directory
 * @param relativePath Relative path from the module config directory
 * @return char* containing the absolute config path
 *         Caller is responsible for freeing the returned pointer with bfree()
 */
char* GetOBSConfigPath(const char* relativePath);

/**
 * Put a finished file in place of another in one step. The old file is only
 * lost once the new one is there; on failure it is kept.
 * @return bool True if "to" is now the new file
 */
bool MoveIntoPlace(const QString &from, const QString &to);

} // namespace PathUtils
} // namespace StreamUP

#endif // STREAMUP_PATH_UTILS_HPP
