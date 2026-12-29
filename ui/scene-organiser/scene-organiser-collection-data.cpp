#include "scene-organiser-collection-data.hpp"
#include <streamup/debug-logger.hpp>
#include <obs-module.h>
#include <obs-frontend-api.h>
#include <obs.hpp>
#include <algorithm>
#include <iterator>
#include <QDir>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QString>

namespace StreamUP {
namespace SceneOrganiser {
namespace CollectionData {

namespace {

// The key under the collection file's "modules" object.
constexpr const char *kModuleKey = "streamup_scene_organiser";
constexpr int kFormatVersion = 1;

// Each canvas has its own dock and its own files. These names must match the
// ones SceneOrganiserDock and SceneTreeModel read and write.
struct Canvas {
    const char *blobKey;
    const char *treeFile;
    const char *configKey;
};

constexpr Canvas kCanvases[] = {
    {"normal", "scene_tree_normal.json", "scene_organiser_normal"},
    {"vertical", "scene_tree_vertical.json", "scene_organiser_vertical"},
};

// The per-collection files, saved as <configKey>_<collection>_<suffix>.
// quick_tabs.txt is the older tab format, still read when the JSON is missing.
constexpr const char *kFileSuffixes[] = {
    "lock_state.txt",
    "hidden_scenes.txt",
    "quick_tabs.json",
    "quick_tabs.txt",
    "expansion_state.txt",
};

QString ConfigDir()
{
    char *path = obs_module_get_config_path(obs_current_module(), "scene_organiser_configs");
    if (!path)
        return QString();
    QString dir = QString::fromUtf8(path);
    bfree(path);
    return dir;
}

QString CurrentCollection()
{
    char *name = obs_frontend_get_current_scene_collection();
    if (!name)
        return QString();
    QString collection = QString::fromUtf8(name);
    bfree(name);
    return collection;
}

bool IsReservedInFileNames(QChar c)
{
    return c.unicode() < 0x20 || QStringLiteral("<>:\"/\\|?*").contains(c);
}

// Escapes what a file name cannot hold as %XX. A name that already looks
// escaped is escaped again, so two collections never share a file.
QString FileNameForCollection(const QString &collection)
{
    static const QRegularExpression escaped(QStringLiteral("%[0-9A-F]{2}"));
    if (std::none_of(collection.begin(), collection.end(), IsReservedInFileNames) &&
        !collection.contains(escaped))
        return collection;

    QString out;
    for (const QChar c : collection) {
        if (c == QLatin1Char('%') || IsReservedInFileNames(c)) {
            out += QLatin1Char('%');
            out += QString::number(c.unicode(), 16).toUpper().rightJustified(2, QLatin1Char('0'));
        } else {
            out += c;
        }
    }
    return out;
}

QString CanvasReadPath(const QString &dir, const Canvas &canvas, const QString &collection, const char *suffix)
{
    return ExistingSettingsFilePath(dir, QString::fromLatin1(canvas.configKey), collection,
                                    QString::fromLatin1(suffix));
}

// Copies this collection's saved layout for one canvas into a fresh object.
// Returns nullptr when there is nothing saved for it.
obs_data_t *GatherCanvas(const QString &dir, const Canvas &canvas, const QString &collection)
{
    obs_data_t *out = obs_data_create();
    bool any = false;

    const QByteArray collectionUtf8 = collection.toUtf8();
    const QString treePath = dir + "/" + canvas.treeFile;

    obs_data_t *treeRoot = obs_data_create_from_json_file(treePath.toUtf8().constData());
    if (treeRoot) {
        obs_data_array_t *tree = obs_data_get_array(treeRoot, collectionUtf8.constData());
        if (tree) {
            obs_data_set_array(out, "tree", tree);
            obs_data_array_release(tree);
            any = true;
        }
        obs_data_release(treeRoot);
    }

    obs_data_t *files = obs_data_create();
    for (const char *suffix : kFileSuffixes) {
        QFile file(CanvasReadPath(dir, canvas, collection, suffix));
        if (!file.open(QIODevice::ReadOnly))
            continue;
        obs_data_set_string(files, suffix, file.readAll().constData());
        any = true;
    }
    obs_data_set_obj(out, "files", files);
    obs_data_release(files);

    if (!any) {
        obs_data_release(out);
        return nullptr;
    }
    return out;
}

// OBS saves the collection after almost every change, and these files rarely
// change in between, so they are only read again when one of them has.
struct GatheredCanvas {
    QString fingerprint;
    OBSDataAutoRelease data;
};
GatheredCanvas s_gathered[std::size(kCanvases)];

QString Fingerprint(const QString &dir, const Canvas &canvas, const QString &collection)
{
    QString out = collection;
    auto add = [&out](const QString &path) {
        const QFileInfo info(path);
        out += QStringLiteral("|%1:%2").arg(info.size()).arg(info.lastModified().toMSecsSinceEpoch());
    };
    add(dir + "/" + canvas.treeFile);
    for (const char *suffix : kFileSuffixes)
        add(CanvasReadPath(dir, canvas, collection, suffix));
    return out;
}

// True when anything at all is saved locally for this canvas and collection.
// A canvas that has local data is left alone, so the copy in the collection
// file can never overwrite something newer.
bool HasLocalData(const QString &dir, const Canvas &canvas, const QString &collection)
{
    for (const char *suffix : kFileSuffixes) {
        if (QFile::exists(CanvasReadPath(dir, canvas, collection, suffix)))
            return true;
    }

    const QString treePath = dir + "/" + canvas.treeFile;
    obs_data_t *treeRoot = obs_data_create_from_json_file(treePath.toUtf8().constData());
    if (!treeRoot)
        return false;
    const bool hasTree = obs_data_has_user_value(treeRoot, collection.toUtf8().constData());
    obs_data_release(treeRoot);
    return hasTree;
}

void RestoreCanvas(const QString &dir, const Canvas &canvas, const QString &collection, obs_data_t *saved)
{
    int restoredFiles = 0;
    int treeItems = -1;

    obs_data_array_t *tree = obs_data_get_array(saved, "tree");
    if (tree) {
        const QString treePath = dir + "/" + canvas.treeFile;
        obs_data_t *treeRoot = obs_data_create_from_json_file(treePath.toUtf8().constData());
        if (!treeRoot)
            treeRoot = obs_data_create();

        obs_data_set_array(treeRoot, collection.toUtf8().constData(), tree);
        obs_data_save_json_safe(treeRoot, treePath.toUtf8().constData(), "tmp", "bak");
        treeItems = static_cast<int>(obs_data_array_count(tree));

        obs_data_release(treeRoot);
        obs_data_array_release(tree);
    }

    obs_data_t *files = obs_data_get_obj(saved, "files");
    if (files) {
        for (const char *suffix : kFileSuffixes) {
            if (!obs_data_has_user_value(files, suffix))
                continue;
            QSaveFile file(SettingsFilePath(dir, QString::fromLatin1(canvas.configKey), collection,
                                            QString::fromLatin1(suffix)));
            if (!file.open(QIODevice::WriteOnly))
                continue;
            file.write(obs_data_get_string(files, suffix));
            if (file.commit())
                restoredFiles++;
        }
        obs_data_release(files);
    }

    blog(LOG_INFO,
         "[StreamUP] [SceneOrganiser] Restored the %s layout for collection '%s' from the collection file "
         "(%d top level items, %d settings files)",
         canvas.blobKey, collection.toUtf8().constData(), treeItems < 0 ? 0 : treeItems, restoredFiles);
}

void SaveToCollection(obs_data_t *moduleData)
{
    const QString collection = CurrentCollection();
    const QString dir = ConfigDir();
    if (collection.isEmpty() || dir.isEmpty())
        return;

    obs_data_t *blob = obs_data_create();
    bool any = false;

    for (size_t i = 0; i < std::size(kCanvases); ++i) {
        const Canvas &canvas = kCanvases[i];
        GatheredCanvas &gathered = s_gathered[i];
        const QString fingerprint = Fingerprint(dir, canvas, collection);
        if (gathered.fingerprint != fingerprint) {
            gathered.data = GatherCanvas(dir, canvas, collection);
            gathered.fingerprint = fingerprint;
        }
        if (!gathered.data)
            continue;
        obs_data_set_obj(blob, canvas.blobKey, gathered.data);
        any = true;
    }

    // Nothing saved locally for this collection: leave whatever copy the
    // collection file already carries rather than wiping it.
    if (any) {
        obs_data_set_int(blob, "version", kFormatVersion);
        obs_data_set_obj(moduleData, kModuleKey, blob);
    }
    obs_data_release(blob);
}

void LoadFromCollection(obs_data_t *moduleData)
{
    obs_data_t *blob = obs_data_get_obj(moduleData, kModuleKey);
    if (!blob)
        return;

    // OBS points the current collection at the new one before loading it, so
    // this is the name the dock is about to read its files under.
    const QString collection = CurrentCollection();
    const QString dir = ConfigDir();

    if (!collection.isEmpty() && !dir.isEmpty() && QDir().mkpath(dir)) {
        for (const Canvas &canvas : kCanvases) {
            obs_data_t *saved = obs_data_get_obj(blob, canvas.blobKey);
            if (!saved)
                continue;

            if (HasLocalData(dir, canvas, collection)) {
                StreamUP::DebugLogger::LogDebug("SceneOrganiser", "CollectionData",
                    QString("Local %1 layout for '%2' found, the collection file copy is not needed")
                        .arg(canvas.blobKey, collection)
                        .toUtf8()
                        .constData());
            } else {
                RestoreCanvas(dir, canvas, collection, saved);
            }
            obs_data_release(saved);
        }
    }

    obs_data_release(blob);
}

void OnSaveLoad(obs_data_t *moduleData, bool saving, void *)
{
    if (!moduleData)
        return;

    if (saving)
        SaveToCollection(moduleData);
    else
        LoadFromCollection(moduleData);
}

} // namespace

QString SettingsFilePath(const QString &dir, const QString &configKey, const QString &collection,
                         const QString &suffix)
{
    return dir + "/" + configKey + "_" + FileNameForCollection(collection) + "_" + suffix;
}

QString ExistingSettingsFilePath(const QString &dir, const QString &configKey, const QString &collection,
                                 const QString &suffix)
{
    const QString path = SettingsFilePath(dir, configKey, collection, suffix);
    const QString oldPath = dir + "/" + configKey + "_" + collection + "_" + suffix;
    return (!QFile::exists(path) && QFile::exists(oldPath)) ? oldPath : path;
}

void Register()
{
    obs_frontend_add_save_callback(OnSaveLoad, nullptr);
}

void Unregister()
{
    obs_frontend_remove_save_callback(OnSaveLoad, nullptr);
    for (GatheredCanvas &gathered : s_gathered)
        gathered = {};
}

} // namespace CollectionData
} // namespace SceneOrganiser
} // namespace StreamUP
