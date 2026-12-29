#include "../ui/streamup-kit.hpp"
#include "file-manager.hpp"
#include "../ui/my-products-window.hpp"
#include "streamup-common.hpp"
#include "plugin-manager.hpp"
#include "plugin-state.hpp"
#include "obs-wrappers.hpp"
#include "error-handler.hpp"
#include "string-utils.hpp"
#include "version-utils.hpp"
#include "path-utils.hpp"
#include "overlay-controls.hpp"
#include "canvas-lookup.hpp"
#include "product-registry.hpp"
#include "product-requirements.hpp"
#include "../ui/overlay-controls-window.hpp"
#include "../ui/ui-helpers.hpp"
#include "../version.h"
#include <streamup/ui/window-chrome.hpp>
#include <streamup/ui/pill-button.hpp>
#include <streamup/ui/labels.hpp>
#include <streamup/ui/dialogs.hpp>
#include <streamup/ui/ui-scrollbar.hpp>
#include <streamup/ui/gallery-style.hpp>
#include <obs-module.h>
#include <obs-frontend-api.h>
#include <QFile>
#include <QFileInfo>
#include <QFileDialog>
#include <QApplication>
#include <QThread>
#include <QString>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QHeaderView>
#include <QDesktopServices>
#include <QUrl>
#include <algorithm>
#include <list>
#include <set>
#include <string>
#include <vector>
#include <unordered_map>
#include <map>

using namespace StreamUP::UIStyles;
namespace su = StreamUP::UIStyles;

namespace StreamUP {
namespace FileManager {

namespace {
// Case-insensitive check if font already exists in vector (by face name)
bool FontExistsInVector(const std::vector<FontInfo>& fonts, const std::string& font_name) {
    QString target = QString::fromStdString(font_name);
    for (const auto& existing : fonts) {
        if (QString::compare(target, QString::fromStdString(existing.face), Qt::CaseInsensitive) == 0) {
            return true;
        }
    }
    return false;
}

// Build a branded QTableWidget on the SoT (replaces the legacy CreateStyledTable):
// header labels, last column stretches, tableStyle() QSS + capsule scrollbars.
QTableWidget* MakeStyledTable(const QStringList& headers, QWidget* parent = nullptr) {
    QTableWidget* table = new QTableWidget(parent);
    table->setStyleSheet(su::tableStyle());
    su::useScrollBars(table);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->verticalHeader()->setVisible(false);
    if (!headers.isEmpty()) {
        table->setColumnCount(headers.count());
        table->setHorizontalHeaderLabels(headers);
        table->horizontalHeader()->setSectionResizeMode(headers.count() - 1, QHeaderView::Stretch);
    }
    return table;
}

} // anonymous namespace

//-------------------FONT EXTRACTION FUNCTIONS-------------------
std::vector<FontInfo> ExtractFontsFromStreamupData(obs_data_t *data)
{
	std::vector<FontInfo> fonts;

	if (!data) {
		StreamUP::ErrorHandler::LogWarning("Null data passed to ExtractFontsFromStreamupData",
			StreamUP::ErrorHandler::Category::FileSystem);
		return fonts;
	}

	// Get sources array
	obs_data_array_t *sources = obs_data_get_array(data, "sources");
	if (!sources) {
		return fonts;
	}

	const size_t count = obs_data_array_count(sources);
	for (size_t i = 0; i < count; i++) {
		obs_data_t *source_data = obs_data_array_item(sources, i);
		if (!source_data) {
			continue;
		}

		// Check if this is a text source
		const char *source_id = obs_data_get_string(source_data, "id");
		bool is_text_source = (source_id &&
			(strcmp(source_id, "text_gdiplus") == 0 || strcmp(source_id, "text_ft2_source") == 0));

		if (is_text_source) {
			// Get settings object
			obs_data_t *settings = obs_data_get_obj(source_data, "settings");
			if (settings) {
				// Get font object
				obs_data_t *font_obj = obs_data_get_obj(settings, "font");
				if (font_obj) {
					// Get face string
					const char *face = obs_data_get_string(font_obj, "face");
					if (face && strlen(face) > 0) {
						// Add if not already present (case-insensitive)
						if (!FontExistsInVector(fonts, face)) {
							FontInfo info;
							info.face = face;
							// Get optional url field
							const char *url = obs_data_get_string(font_obj, "url");
							if (url && strlen(url) > 0) {
								info.url = url;
							}
							fonts.push_back(info);
						}
					}
					obs_data_release(font_obj);
				}
				obs_data_release(settings);
			}
		}

		obs_data_release(source_data);
	}

	obs_data_array_release(sources);

	// The product's own font list: "fonts": [{"name": "...", "url": "..."}] in
	// its manifest (or its "product" block). It names fonts the scenes need
	// that are not in an OBS text source (ProText, for one) and gives each a
	// download link, which the Missing Fonts window shows as a Get button.
	auto readList = [&fonts](obs_data_t *owner) {
		obs_data_array_t *list = owner ? obs_data_get_array(owner, "fonts") : nullptr;
		if (!list)
			return;
		const size_t n = obs_data_array_count(list);
		for (size_t i = 0; i < n; i++) {
			obs_data_t *item = obs_data_array_item(list, i);
			const char *name = obs_data_get_string(item, "name");
			const char *url = obs_data_get_string(item, "url");
			if (name && *name) {
				bool merged = false;
				for (FontInfo &f : fonts) {
					if (QString::fromStdString(f.face).compare(QString::fromUtf8(name), Qt::CaseInsensitive) == 0) {
						if (f.url.empty() && url && *url)
							f.url = url;
						merged = true;
						break;
					}
				}
				if (!merged) {
					FontInfo info;
					info.face = name;
					if (url && *url)
						info.url = url;
					fonts.push_back(info);
				}
			}
			obs_data_release(item);
		}
		obs_data_array_release(list);
	};
	obs_data_t *manifest = obs_data_get_obj(data, "streamup_overlay");
	if (manifest) {
		readList(manifest);
		obs_data_t *product = obs_data_get_obj(manifest, "product");
		readList(product);
		obs_data_release(product);
		obs_data_release(manifest);
	}
	readList(data);

	// These links came with the file: only web pages may be opened from it.
	for (FontInfo &f : fonts)
		if (!StreamUP::StringUtils::IsWebUrl(QString::fromStdString(f.url)))
			f.url.clear();
	return fonts;
}

std::vector<FontInfo> ExtractFontsFromStreamupFile(const QString &file_path)
{
	// Validate file exists
	if (!StreamUP::ErrorHandler::ValidateFile(file_path)) {
		return {};
	}

	// Load the .streamup file
	auto data = OBSWrappers::MakeOBSDataFromJsonFile(QT_TO_UTF8(file_path));
	if (!data) {
		StreamUP::ErrorHandler::LogWarning(
			"Failed to parse StreamUP file for font extraction: " + file_path.toStdString(),
			StreamUP::ErrorHandler::Category::FileSystem);
		return {};
	}

	return ExtractFontsFromStreamupData(data.get());
}

std::vector<FontInfo> CheckFontAvailability(const std::vector<FontInfo>& fonts)
{
	std::vector<FontInfo> missingFonts;

	// Get all installed fonts from system (Qt 6 static API)
	QStringList installedFonts = QFontDatabase::families();

	for (const FontInfo& fontInfo : fonts) {
		// Skip empty font names
		if (fontInfo.face.empty()) {
			continue;
		}

		QString qFontName = QString::fromStdString(fontInfo.face);
		bool found = false;

		// Case-insensitive comparison against installed fonts
		for (const QString& installed : installedFonts) {
			if (QString::compare(qFontName, installed, Qt::CaseInsensitive) == 0) {
				found = true;
				break;
			}
		}

		if (!found) {
			// Return full FontInfo to preserve url for Phase 04
			missingFonts.push_back(fontInfo);
		}
	}

	return missingFonts;
}

void ShowMissingFontsDialog(const std::vector<FontInfo>& missingFonts,
                            std::function<void()> continueCallback)
{
    StreamUP::UIHelpers::ShowDialogOnUIThread([missingFonts, continueCallback]() {
        QString titleText = obs_module_text("Font.Status.MissingFonts");
        su::WindowShell shell = su::makeWindow(titleText, "v" PROJECT_VERSION,
            static_cast<QWidget *>(obs_frontend_get_main_window()), /*brandFooter=*/true, "StreamUP");
        QDialog *dialog = shell.dialog;
        namespace kit = StreamUP::Kit;

        // The same layout as the plugin window: a pill and one line, then one
        // row per font with a Get button when the product says where it is.
        QVBoxLayout *body = kit::ScrollingBody(shell.content);
        auto *pills = new QHBoxLayout();
        pills->addWidget(kit::StatusPill(kit::Status::Bad,
            QString(obs_module_text("Font.Count.Missing")).arg(missingFonts.size())));
        pills->addStretch(1);
        auto *header = new QVBoxLayout();
        header->setSpacing(S(kit::Space::Gap));
        header->addLayout(pills);
        QLabel *subtitleLabel = su::makeLabel(obs_module_text("Font.Message.RequiredNotInstalled"),
            su::Sizes::FONT_SIZE_NORMAL, 500, su::Colors::TEXT_SECONDARY);
        subtitleLabel->setWordWrap(true);
        header->addWidget(subtitleLabel);
        body->addLayout(header);

        auto *section = new QVBoxLayout();
        section->setSpacing(S(kit::Space::Gap));
        QLabel *title = su::sectionHeader(obs_module_text("Font.Dialog.MissingGroup"));
        title->setContentsMargins(0, 0, 0, 0);
        section->addWidget(title);
        auto *list = new kit::RowList();
        for (const FontInfo &f : missingFonts) {
            const QString name = QString::fromStdString(f.face);
            const QString url = QString::fromStdString(f.url);
            QList<QWidget *> trailing;
            trailing << kit::StatusPill(kit::Status::Bad, obs_module_text("Plugin.Pill.Missing"));
            if (!url.isEmpty()) {
                auto *get = new su::PillButton(obs_module_text("Plugin.Button.Get"), "primary");
                get->setToolTip(url);
                get->setAccessibleName(QString(obs_module_text("Plugin.Button.GetAccessible")).arg(name));
                QObject::connect(get, &QPushButton::clicked, [url]() { QDesktopServices::openUrl(QUrl(url)); });
                trailing << get;
            }
            list->addRow(name, url.isEmpty() ? QString(obs_module_text("Font.Message.NoDownloadAvailable"))
                                             : QUrl(url).host(), trailing);
        }
        section->addWidget(list);
        body->addLayout(section);
        body->addWidget(kit::Note(kit::Status::Warn, obs_module_text("Font.Dialog.WarningContinue")));
        body->addStretch(1);

        // The same pair as the plugin window: install anyway, or stop here.
        su::PillButton *continueButton = new su::PillButton(
            obs_module_text("Plugin.Button.InstallAnyway"), "outline");
        QObject::connect(continueButton, &QPushButton::clicked, [dialog, continueCallback]() {
            dialog->close();
            continueCallback();
        });
        su::PillButton *cancelButton = new su::PillButton(
            obs_module_text("UI.Button.Cancel"), "primary");
        QObject::connect(cancelButton, &QPushButton::clicked, dialog, &QDialog::close);
        shell.footerButtons->addWidget(continueButton);
        shell.footerButtons->addWidget(cancelButton);

        kit::FitToContent(dialog, 560);
        StreamUP::UIHelpers::PlaceOverMainWindow(dialog);
        dialog->show();
    });
}

//-------------------FONT URL MANAGER FUNCTIONS-------------------
std::vector<TextSourceFontInfo> ScanCurrentSceneForTextSources()
{
	std::vector<TextSourceFontInfo> results;

	obs_source_t *current_scene = obs_frontend_get_current_scene();
	if (!current_scene) {
		return results;
	}

	obs_scene_t *scene = obs_scene_from_source(current_scene);
	if (!scene) {
		obs_source_release(current_scene);
		return results;
	}

	obs_scene_enum_items(scene, [](obs_scene_t*, obs_sceneitem_t *item, void *data) {
		auto *results = static_cast<std::vector<TextSourceFontInfo>*>(data);
		obs_source_t *source = obs_sceneitem_get_source(item);
		const char *id = obs_source_get_unversioned_id(source);

		// Check for text source types (Windows and Linux/macOS)
		// Use unversioned ID to handle text_gdiplus_v3, etc.
		if (id && (strcmp(id, "text_gdiplus") == 0 || strcmp(id, "text_ft2_source") == 0)) {
			TextSourceFontInfo info;
			info.source = source;
			obs_source_get_ref(source);  // addref so pointer stays valid beyond enumeration
			info.sourceName = obs_source_get_name(source);

			obs_data_t *settings = obs_source_get_settings(source);
			if (settings) {
				obs_data_t *font = obs_data_get_obj(settings, "font");
				if (font) {
					const char *face = obs_data_get_string(font, "face");
					const char *url = obs_data_get_string(font, "url");
					info.fontFace = face ? face : "";
					info.currentUrl = url ? url : "";
					obs_data_release(font);
				}
				obs_data_release(settings);
			}

			results->push_back(info);
		}
		return true; // continue enumeration
	}, &results);

	obs_source_release(current_scene);
	return results;
}

void SetFontUrlOnSource(obs_source_t *source, const std::string &url)
{
	if (!source) {
		StreamUP::ErrorHandler::LogWarning("Null source passed to SetFontUrlOnSource",
			StreamUP::ErrorHandler::Category::Source);
		return;
	}

	obs_data_t *settings = obs_source_get_settings(source);
	if (!settings) {
		StreamUP::ErrorHandler::LogWarning("Failed to get settings for source in SetFontUrlOnSource",
			StreamUP::ErrorHandler::Category::Source);
		return;
	}

	obs_data_t *font = obs_data_get_obj(settings, "font");
	if (font) {
		obs_data_set_string(font, "url", url.c_str());
		obs_data_release(font);
	} else {
		// Font object doesn't exist - create one with just the URL
		// This shouldn't happen for text sources, but handle gracefully
		obs_data_t *new_font = obs_data_create();
		obs_data_set_string(new_font, "url", url.c_str());
		obs_data_set_obj(settings, "font", new_font);
		obs_data_release(new_font);
	}

	// Apply the updated settings to the source
	obs_source_update(source, settings);
	obs_data_release(settings);
}

void ShowFontUrlManagerDialog()
{
	StreamUP::UIHelpers::ShowDialogOnUIThread([]() {
		QString titleText = obs_module_text("FontUrlManager.Title");
		su::WindowShell shell = su::makeWindow(titleText, "v" PROJECT_VERSION, nullptr,
			/*brandFooter=*/false, "StreamUP");
		QDialog *dialog = shell.dialog;

		QVBoxLayout *dialogLayout = shell.content;
		dialogLayout->setContentsMargins(S(20), S(16), S(20), S(16));

		// Header section
		QLabel* subtitleLabel = su::makeLabel(obs_module_text("FontUrlManager.Description"),
			13, 500, su::Colors::TEXT_SECONDARY);
		subtitleLabel->setWordWrap(true);
		dialogLayout->addWidget(subtitleLabel);

		// Content area
		QVBoxLayout *contentLayout = new QVBoxLayout();
		contentLayout->setContentsMargins(0, S(12), 0, S(12));
		contentLayout->setSpacing(S(8));

		dialogLayout->addLayout(contentLayout);

		// Scan current scene for text sources
		std::vector<TextSourceFontInfo> textSources = ScanCurrentSceneForTextSources();

		// Release addref'd source pointers when dialog is destroyed
		auto *textSourcesCopy = new std::vector<TextSourceFontInfo>(textSources);
		QObject::connect(dialog, &QDialog::destroyed, [textSourcesCopy]() {
			for (auto &info : *textSourcesCopy) {
				if (info.source) {
					obs_source_release(info.source);
					info.source = nullptr;
				}
			}
			delete textSourcesCopy;
		});

		if (textSources.empty()) {
			// No text sources found - show message
			QLabel *emptyLabel = new QLabel(obs_module_text("FontUrlManager.Status.NoTextSources"));
			emptyLabel->setAlignment(Qt::AlignCenter);
			emptyLabel->setStyleSheet(su::scale_qss(QString("color: %1; padding: 20px;")
				.arg(su::Colors::TEXT_MUTED)));
			contentLayout->addWidget(emptyLabel);
		} else {
			// Create table with text sources
			QStringList headers = {
				obs_module_text("FontUrlManager.Label.SourceName"),
				obs_module_text("FontUrlManager.Label.FontName"),
				obs_module_text("FontUrlManager.Label.Url")
			};

			QTableWidget* table = MakeStyledTable(headers);
			table->setRowCount(static_cast<int>(textSources.size()));

			// Enable editing for URL column (double-click or select and click)
			table->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::SelectedClicked);

			int row = 0;
			for (const auto& info : textSources) {
				// Source Name (read-only) - also store source pointer in UserRole
				QTableWidgetItem* sourceItem = new QTableWidgetItem(
					QString::fromStdString(info.sourceName));
				sourceItem->setFlags(sourceItem->flags() & ~Qt::ItemIsEditable);
				sourceItem->setData(Qt::UserRole, QVariant::fromValue(static_cast<void*>(info.source)));
				table->setItem(row, 0, sourceItem);

				// Font Name (read-only)
				QTableWidgetItem* fontItem = new QTableWidgetItem(
					QString::fromStdString(info.fontFace));
				fontItem->setFlags(fontItem->flags() & ~Qt::ItemIsEditable);
				table->setItem(row, 1, fontItem);

				// URL (editable)
				QTableWidgetItem* urlItem = new QTableWidgetItem(
					QString::fromStdString(info.currentUrl));
				// Keep default flags (editable)
				table->setItem(row, 2, urlItem);

				row++;
			}

			table->setMinimumHeight(S(200));
			table->resizeColumnsToContents();

			su::RoundedContainer *tableCard = new su::RoundedContainer(18);
			QVBoxLayout *tableCardLay = new QVBoxLayout(tableCard);
			tableCardLay->setContentsMargins(S(8), S(8), S(8), S(8));
			tableCardLay->setSpacing(0);
			tableCardLay->addWidget(table);
			contentLayout->addWidget(tableCard);

			// Store table for button handlers (sources stored in row data)
			dialog->setProperty("table", QVariant::fromValue(static_cast<void*>(table)));
		}

		// Buttons in footer
		QHBoxLayout *buttonLayout = shell.footerButtons;

		if (!textSources.empty()) {
			// Save button
			su::PillButton *saveButton = new su::PillButton(
				obs_module_text("FontUrlManager.Button.Save"), "success");
			QObject::connect(saveButton, &QPushButton::clicked, [dialog]() {
				QTableWidget *table = static_cast<QTableWidget*>(
					dialog->property("table").value<void*>());

				if (table) {
					for (int row = 0; row < table->rowCount(); row++) {
						QTableWidgetItem *sourceItem = table->item(row, 0);
						QTableWidgetItem *urlItem = table->item(row, 2);
						if (sourceItem && urlItem) {
							obs_source_t* source = static_cast<obs_source_t*>(
								sourceItem->data(Qt::UserRole).value<void*>());
							if (source) {
								QString url = urlItem->text().trimmed();
								SetFontUrlOnSource(source, url.toStdString());
							}
						}
					}
				}
				dialog->close();
			});
			buttonLayout->addWidget(saveButton);
		}

		// Cancel/Close button
		QString closeText = textSources.empty()
			? obs_module_text("UI.Button.Close")
			: obs_module_text("FontUrlManager.Button.Cancel");
		su::PillButton *cancelButton = new su::PillButton(closeText, "outline");
		QObject::connect(cancelButton, &QPushButton::clicked, dialog, &QDialog::close);
		buttonLayout->addWidget(cancelButton);

		// Reasonable fixed size (replaces ApplyAutoSizing 550..850 x 200..500)
		dialog->resize(S(620) + 2 * S(su::ShadowDialog::kShadowMargin),
			       S(480) + 2 * S(su::ShadowDialog::kShadowMargin));
		dialog->show();
	});
}

//-------------------RESIZE AND SCALING FUNCTIONS-------------------
void ResizeAdvancedMaskFilter(obs_source_t *filter, float factor)
{
	if (!StreamUP::ErrorHandler::ValidateSource(filter, "ResizeAdvancedMaskFilter")) {
		return;
	}

	auto settings = OBSWrappers::OBSDataPtr(obs_source_get_settings(filter));
	if (!settings) {
		StreamUP::ErrorHandler::LogError("Failed to get settings for advanced mask filter", StreamUP::ErrorHandler::Category::Source);
		return;
	}

	for (size_t i = 0; i < ADVANCED_MASKS_SETTINGS_SIZE; i++) {
		if (obs_data_has_user_value(settings.get(), advanced_mask_settings[i]))
			obs_data_set_double(settings.get(), advanced_mask_settings[i],
					    obs_data_get_double(settings.get(), advanced_mask_settings[i]) * factor);
	}
	obs_source_update(filter, settings.get());
}

void ResizeMoveSetting(obs_data_t *obs_data, float factor)
{
	if (!obs_data) return;
	
	double x = obs_data_get_double(obs_data, "x");
	obs_data_set_double(obs_data, "x", x * factor);
	double y = obs_data_get_double(obs_data, "y");
	obs_data_set_double(obs_data, "y", y * factor);
	// Note: obs_data passed in is managed externally, don't release here
}

void ResizeMoveValueFilter(obs_source_t *filter, float factor)
{
	if (!StreamUP::ErrorHandler::ValidateSource(filter, "ResizeMoveValueFilter")) {
		return;
	}

	auto settings = OBSWrappers::OBSDataPtr(obs_source_get_settings(filter));
	if (!settings) {
		StreamUP::ErrorHandler::LogError("Failed to get settings for move value filter", StreamUP::ErrorHandler::Category::Source);
		return;
	}
	if (obs_data_get_int(settings.get(), "move_value_type") == 1) {
		for (size_t i = 0; i < ADVANCED_MASKS_SETTINGS_SIZE; i++) {
			if (obs_data_has_user_value(settings.get(), advanced_mask_settings[i]))
				obs_data_set_double(settings.get(), advanced_mask_settings[i],
						    obs_data_get_double(settings.get(), advanced_mask_settings[i]) * factor);
		}
	} else {
		const char *setting_name = obs_data_get_string(settings.get(), "setting_name");
		for (size_t i = 0; i < ADVANCED_MASKS_SETTINGS_SIZE; i++) {
			if (strcmp(setting_name, advanced_mask_settings[i]) == 0) {
				if (obs_data_has_user_value(settings.get(), "setting_float"))
					obs_data_set_double(settings.get(), "setting_float",
							    obs_data_get_double(settings.get(), "setting_float") * factor);
				if (obs_data_has_user_value(settings.get(), "setting_float_min"))
					obs_data_set_double(settings.get(), "setting_float_min",
							    obs_data_get_double(settings.get(), "setting_float_min") * factor);
				if (obs_data_has_user_value(settings.get(), "setting_float_max"))
					obs_data_set_double(settings.get(), "setting_float_max",
							    obs_data_get_double(settings.get(), "setting_float_max") * factor);
			}
		}
	}

	obs_source_update(filter, settings.get());
}

bool IsCloningSceneOrGroup(obs_source_t *source)
{
	if (!source)
		return false;

	const char *input_kind = obs_source_get_id(source);
	if (strcmp(input_kind, "source-clone") != 0)
		return false; // Not a source-clone, no need to check further.

	obs_data_t *source_settings = obs_source_get_settings(source);
	if (!source_settings)
		return false;

	if (obs_data_get_int(source_settings, "clone_type")) {
		obs_data_release(source_settings);
		return true;
	}

	const char *cloned_source_name = obs_data_get_string(source_settings, "clone");
	obs_source_t *cloned_source = obs_get_source_by_name(cloned_source_name);
	if (!cloned_source) {
		obs_data_release(source_settings);
		return false;
	}

	const char *cloned_source_kind = obs_source_get_unversioned_id(cloned_source);
	bool is_scene_or_group = (strcmp(cloned_source_kind, "scene") == 0 || strcmp(cloned_source_kind, "group") == 0);

	obs_source_release(cloned_source);
	obs_data_release(source_settings);

	return is_scene_or_group;
}

void ResizeMoveFilters(obs_source_t *parent, obs_source_t *child, void *param)
{
	UNUSED_PARAMETER(parent);
	float factor = *((float *)param);

	const char *filter_id = obs_source_get_unversioned_id(child);

	if (strcmp(filter_id, "move_source_filter") == 0) {
		obs_data_t *settings = obs_source_get_settings(child);
		obs_data_t *pos = obs_data_get_obj(settings, "pos");
		ResizeMoveSetting(pos, factor);
		obs_data_release(pos);
		obs_data_t *bounds = obs_data_get_obj(settings, "bounds");
		ResizeMoveSetting(bounds, factor);
		obs_data_release(bounds);
		const char *source_name = obs_data_get_string(settings, "source");
		obs_source_t *source = (source_name && strlen(source_name)) ? obs_get_source_by_name(source_name) : nullptr;
		// Skip resize if cloning a Scene or Group
		if (!obs_scene_from_source(source) && !obs_group_from_source(source) && !IsCloningSceneOrGroup(source)) {
			obs_data_t *scale = obs_data_get_obj(settings, "scale");
			ResizeMoveSetting(scale, factor);
			obs_data_release(scale);
		}
		obs_source_release(source);
		obs_data_set_string(settings, "transform_text", "");
		obs_data_release(settings);
	} else if (strcmp(filter_id, "advanced_masks_filter") == 0) {
		ResizeAdvancedMaskFilter(child, factor);
	} else if (strcmp(filter_id, "move_value_filter") == 0) {
		ResizeMoveValueFilter(child, factor);
	}
}

void ResizeSceneItems(obs_data_t *settings, float factor)
{
	obs_data_array_t *items = obs_data_get_array(settings, "items");
	size_t count = obs_data_array_count(items);

	if (obs_data_get_bool(settings, "custom_size")) {
		obs_data_set_int(settings, "cx", obs_data_get_int(settings, "cx") * factor);
		obs_data_set_int(settings, "cy", obs_data_get_int(settings, "cy") * factor);
	}

	for (size_t i = 0; i < count; i++) {
		obs_data_t *item_data = obs_data_array_item(items, i);
		const char *name = obs_data_get_string(item_data, "name");
		// A vertical scene's nested scenes are only found by asking every canvas.
		obs_source_t *item_source = StreamUP::CanvasLookup::GetSourceByName(name);

		vec2 vec2;
		obs_data_get_vec2(item_data, "pos", &vec2);
		vec2.x *= factor;
		vec2.y *= factor;
		obs_data_set_vec2(item_data, "pos", &vec2);
		obs_data_get_vec2(item_data, "bounds", &vec2);
		vec2.x *= factor;
		vec2.y *= factor;
		obs_data_set_vec2(item_data, "bounds", &vec2);

		// Skip resizing if it's a source-clone and cloning a Scene or Group
		if (item_source && (obs_scene_from_source(item_source) || obs_group_from_source(item_source) ||
				    IsCloningSceneOrGroup(item_source))) {
			obs_data_get_vec2(item_data, "scale_ref", &vec2);
			vec2.x *= factor;
			vec2.y *= factor;
			obs_data_set_vec2(item_data, "scale_ref", &vec2);
		} else {
			obs_data_get_vec2(item_data, "scale", &vec2);
			vec2.x *= factor;
			vec2.y *= factor;
			obs_data_set_vec2(item_data, "scale", &vec2);
		}

		obs_source_release(item_source);
		obs_data_release(item_data);
	}

	obs_data_array_release(items);
}

//-------------------PATH CONVERSION FUNCTIONS-------------------
void ConvertSettingPath(obs_data_t *settings, const char *setting_name, const QString &path, const char *sub_folder)
{
	const char *file = obs_data_get_string(settings, setting_name);
	if (!file || !strlen(file))
		return;
	if (QFile::exists(file))
		return;
	const QString file_name = QFileInfo(QT_UTF8(file)).fileName();
	QString filePath = path + "/Resources/" + sub_folder + "/" + file_name;
	if (QFile::exists(filePath)) {
		obs_data_set_string(settings, setting_name, QT_TO_UTF8(filePath));
		return;
	}
	filePath = path + "/" + sub_folder + "/" + file_name;
	if (QFile::exists(filePath)) {
		obs_data_set_string(settings, setting_name, QT_TO_UTF8(filePath));
	}
}

void ConvertFilterPaths(obs_data_t *filter_data, const QString &path)
{
	const char *id = obs_data_get_string(filter_data, "id");
	if (strcmp(id, "shader_filter") == 0) {
		obs_data_t *settings = obs_data_get_obj(filter_data, "settings");
		ConvertSettingPath(settings, "shader_file_name", path, "Shader Filters");
		obs_data_release(settings);
	} else if (strcmp(id, "mask_filter") == 0) {
		obs_data_t *settings = obs_data_get_obj(filter_data, "settings");
		ConvertSettingPath(settings, "image_path", path, "Image Masks");
		obs_data_release(settings);
	}
}

void ConvertSourcePaths(obs_data_t *source_data, const QString &path)
{
	const char *id = obs_data_get_string(source_data, "id");
	if (strcmp(id, "image_source") == 0) {
		obs_data_t *settings = obs_data_get_obj(source_data, "settings");
		ConvertSettingPath(settings, "file", path, "Image Sources");
		obs_data_release(settings);
	} else if (strcmp(id, "ffmpeg_source") == 0) {
		obs_data_t *settings = obs_data_get_obj(source_data, "settings");
		ConvertSettingPath(settings, "local_file", path, "Media Sources");
		obs_data_release(settings);
	}
	obs_data_array_t *filters = obs_data_get_array(source_data, "filters");
	if (!filters)
		return;
	const size_t count = obs_data_array_count(filters);

	for (size_t i = 0; i < count; i++) {
		obs_data_t *filter_data = obs_data_array_item(filters, i);
		ConvertFilterPaths(filter_data, path);
		obs_data_release(filter_data);
	}
	obs_data_array_release(filters);
}

//-------------------SCENE LOADING FUNCTIONS-------------------
void MergeScenes(obs_source_t *s, obs_data_t *scene_settings)
{
	obs_source_save(s);
	obs_data_array_t *items = obs_data_get_array(scene_settings, "items");
	if (!items)
		return;
	const size_t item_count = obs_data_array_count(items);
	obs_data_t *scene_settings_orig = obs_source_get_settings(s);
	if (!scene_settings_orig) {
		obs_data_array_release(items);
		return;
	}
	obs_data_array_t *items_orig = obs_data_get_array(scene_settings_orig, "items");
	if (!items_orig) {
		obs_data_release(scene_settings_orig);
		obs_data_array_release(items);
		return;
	}
	const size_t item_count_orig = obs_data_array_count(items_orig);

	// What the file brings: names to match the scene's own items against, and
	// the item ids it takes. Items inside a group are listed again with
	// "group_item_backup"; OBS does not load those, so their ids do not count.
	struct FileItem {
		std::string name;
		int64_t id;
		bool matched;
	};
	std::vector<FileItem> file_items;
	std::set<int64_t> used_ids;
	int64_t last_id = std::max(obs_data_get_int(scene_settings, "id_counter"),
				   obs_data_get_int(scene_settings_orig, "id_counter"));
	for (size_t k = 0; k < item_count; k++) {
		obs_data_t *item_data = obs_data_array_item(items, k);
		const int64_t id = obs_data_get_bool(item_data, "group_item_backup") ? 0 : obs_data_get_int(item_data, "id");
		file_items.push_back({obs_data_get_string(item_data, "name"), id, false});
		if (id)
			used_ids.insert(id);
		last_id = std::max(last_id, id);
		obs_data_release(item_data);
	}

	// Each item in the file stands in for one item in the scene, the one with
	// the same id where there is one. A second copy the user made stays.
	std::vector<bool> replaced(item_count_orig, false);
	for (const bool same_id : {true, false}) {
		for (size_t j = 0; j < item_count_orig; j++) {
			obs_data_t *item_data_orig = obs_data_array_item(items_orig, j);
			const std::string name_orig = obs_data_get_string(item_data_orig, "name");
			const int64_t id_orig = obs_data_get_int(item_data_orig, "id");
			if (obs_data_get_bool(item_data_orig, "group_item_backup"))
				replaced[j] = true;
			last_id = std::max(last_id, id_orig);
			for (FileItem &item : file_items) {
				if (replaced[j])
					break;
				if (item.matched || item.name != name_orig || (same_id && item.id != id_orig))
					continue;
				item.matched = true;
				replaced[j] = true;
			}
			obs_data_release(item_data_orig);
		}
	}

	for (size_t j = 0; j < item_count_orig; j++) {
		if (replaced[j])
			continue;
		obs_data_t *item_data_orig = obs_data_array_item(items_orig, j);
		// OBS keeps the ids it is given, so two items could end up sharing one.
		int64_t id = obs_data_get_int(item_data_orig, "id");
		if (id && !used_ids.insert(id).second) {
			id = ++last_id;
			used_ids.insert(id);
			obs_data_set_int(item_data_orig, "id", id);
		}
		obs_data_array_push_back(items, item_data_orig);
		obs_data_release(item_data_orig);
	}
	obs_data_set_int(scene_settings, "id_counter", last_id);
	obs_data_array_release(items_orig);
	obs_data_release(scene_settings_orig);
	obs_data_array_release(items);
}

void MergeFilters(obs_source_t *s, obs_data_array_t *filters)
{
	size_t count = obs_data_array_count(filters);
	for (size_t i = 0; i < count; i++) {
		obs_data_t *filter_data = obs_data_array_item(filters, i);
		const char *filter_name = obs_data_get_string(filter_data, "name");
		obs_source_t *filter = obs_source_get_filter_by_name(s, filter_name);
		if (filter) {
			obs_data_release(filter_data);
			obs_source_release(filter);
			continue;
		}
		filter = obs_load_private_source(filter_data);
		if (filter) {
			obs_source_filter_add(s, filter);
			obs_source_release(filter);
		}
		obs_data_release(filter_data);
	}

	// Note: caller owns the filters array lifecycle - do not release here
}

// A .StreamUP entry marked "canvas": "vertical" is a scene for Aitum's
// Vertical canvas. Everything else (inputs, main scenes) installs as before.
bool IsVerticalEntry(obs_data_t *sourceData)
{
	const char *canvas = obs_data_get_string(sourceData, "canvas");
	return canvas && strcmp(canvas, "vertical") == 0;
}

// The source this entry would merge into, looked up on the canvas it belongs
// to: obs_get_source_by_name never sees vertical scenes. NEW reference.
obs_source_t *FindExisting(obs_data_t *sourceData, obs_canvas_t *vertical)
{
	const char *name = obs_data_get_string(sourceData, "name");
	if (IsVerticalEntry(sourceData))
		return vertical ? obs_canvas_get_source_by_name(vertical, name) : nullptr;
	return obs_get_source_by_name(name);
}

// Scene items are found by source UUID first and by name only after that,
// and a name only finds main-canvas scenes and inputs. When an entry merges
// into a source that already exists, that source keeps its own UUID, so the
// file's UUID is pointed at it or a vertical scene nested in another vertical
// scene would not be found.
void RemapItemUuids(obs_data_t *sourceData, const std::unordered_map<std::string, std::string> &remap)
{
	if (remap.empty())
		return;
	obs_data_t *settings = obs_data_get_obj(sourceData, "settings");
	obs_data_array_t *items = settings ? obs_data_get_array(settings, "items") : nullptr;
	const size_t n = obs_data_array_count(items);
	for (size_t i = 0; i < n; i++) {
		obs_data_t *item = obs_data_array_item(items, i);
		const auto it = remap.find(obs_data_get_string(item, "source_uuid"));
		if (it != remap.end())
			obs_data_set_string(item, "source_uuid", it->second.c_str());
		obs_data_release(item);
	}
	obs_data_array_release(items);
	obs_data_release(settings);
}

void LoadSources(obs_data_array_t *data, const QString &path, int *verticalSkipped)
{
	const size_t count = obs_data_array_count(data);
	std::list<obs_source_t *> ref_sources;
	std::list<obs_source_t *> load_sources;
	obs_source_t *cs = obs_frontend_get_current_scene();
	uint32_t w = obs_source_get_width(cs);
	float factor = (float)w / 1920.0f;
	obs_source_release(cs);

	// Vertical scenes are authored on a 1080-wide canvas and scale to the
	// one this machine has, the same way main scenes scale from 1920.
	bool anyVertical = false;
	for (size_t i = 0; i < count && !anyVertical; i++) {
		obs_data_t *sourceData = obs_data_array_item(data, i);
		anyVertical = IsVerticalEntry(sourceData);
		obs_data_release(sourceData);
	}
	obs_canvas_t *vertical = anyVertical ? StreamUP::CanvasLookup::AcquireVertical() : nullptr;
	std::string verticalUuid;
	uint32_t vw = 1080;
	if (vertical) {
		verticalUuid = obs_canvas_get_uuid(vertical);
		struct obs_video_info ovi = {};
		if (obs_canvas_get_video_info(vertical, &ovi) && ovi.base_width)
			vw = ovi.base_width;
	}
	float vfactor = (float)vw / 1080.0f;

	std::unordered_map<std::string, std::string> remap;
	for (size_t i = 0; i < count; i++) {
		obs_data_t *sourceData = obs_data_array_item(data, i);
		if (obs_source_t *existing = FindExisting(sourceData, vertical)) {
			const char *fileUuid = obs_data_get_string(sourceData, "uuid");
			const char *liveUuid = obs_source_get_uuid(existing);
			if (fileUuid && *fileUuid && liveUuid && strcmp(fileUuid, liveUuid) != 0)
				remap[fileUuid] = liveUuid;
			obs_source_release(existing);
		}
		obs_data_release(sourceData);
	}

	for (size_t i = 0; i < count; i++) {
		obs_data_t *sourceData = obs_data_array_item(data, i);
		const bool isVertical = IsVerticalEntry(sourceData);
		if (isVertical && !vertical) {
			if (verticalSkipped)
				++*verticalSkipped;
			obs_data_release(sourceData);
			continue;
		}
		if (isVertical)
			obs_data_set_string(sourceData, "canvas_uuid", verticalUuid.c_str());
		RemapItemUuids(sourceData, remap);
		const uint32_t cw = isVertical ? vw : w;
		const uint32_t designWidth = isVertical ? 1080 : 1920;
		float *scaleBy = isVertical ? &vfactor : &factor;

		bool new_source = true;
		obs_source_t *s = FindExisting(sourceData, vertical);
		if (!s) {
			ConvertSourcePaths(sourceData, path);
			s = obs_load_source(sourceData);
			load_sources.push_back(s);
		} else {
			new_source = false;
			obs_data_array_t *filters = obs_data_get_array(sourceData, "filters");
			if (filters) {
				MergeFilters(s, filters);
				obs_data_array_release(filters);
			}
		}
		if (s)
			ref_sources.push_back(s);
		obs_scene_t *scene = obs_scene_from_source(s);
		if (!scene)
			scene = obs_group_from_source(s);
		if (scene) {
			obs_data_t *scene_settings = obs_data_get_obj(sourceData, "settings");
			if (cw != designWidth) {
				ResizeSceneItems(scene_settings, *scaleBy);
				if (new_source)
					obs_source_enum_filters(s, ResizeMoveFilters, scaleBy);
			}
			if (!new_source) {
				obs_scene_enum_items(
					scene,
					[](obs_scene_t *, obs_sceneitem_t *item, void *d) {
						std::list<obs_source_t *> *sources = (std::list<obs_source_t *> *)d;
						obs_source_t *si = obs_sceneitem_get_source(item);
						si = obs_source_get_ref(si);
						if (si)
							sources->push_back(si);
						return true;
					},
					&ref_sources);
				MergeScenes(s, scene_settings);
			}
			obs_source_update(s, scene_settings);
			obs_data_release(scene_settings);
			if (!new_source) {
				// Only push existing scenes; new sources were already added above
				load_sources.push_back(s);
			}
		}
		obs_data_release(sourceData);
	}

	for (obs_source_t *source : load_sources)
		obs_source_load(source);

	for (obs_source_t *source : ref_sources)
		obs_source_release(source);
	obs_canvas_release(vertical);
}

void LoadScene(obs_data_t *data, const QString &path, int *verticalSkipped)
{
	if (!data)
		return;
	obs_data_array_t *sourcesData = obs_data_get_array(data, "sources");
	if (!sourcesData)
		return;
	LoadSources(sourcesData, path, verticalSkipped);
	obs_data_array_release(sourcesData);
}

//-------------------MAIN LOADING FUNCTIONS-------------------
// A product file holds at least one source, and every source has a type and a
// name. Anything else is some other file or a damaged one.
static bool IsProductData(obs_data_t *data)
{
	obs_data_array_t *sources = data ? obs_data_get_array(data, "sources") : nullptr;
	const size_t count = obs_data_array_count(sources);
	bool ok = count > 0;
	for (size_t i = 0; i < count && ok; i++) {
		obs_data_t *source = obs_data_array_item(sources, i);
		ok = *obs_data_get_string(source, "id") && *obs_data_get_string(source, "name");
		obs_data_release(source);
	}
	obs_data_array_release(sources);
	return ok;
}

bool LoadStreamupFileFromPath(const QString &file_path, bool forceLoad)
{
	// Validate file path first
	if (!StreamUP::ErrorHandler::ValidateFile(file_path)) {
		return false;
	}

	// Load the .streamup file from the file path
	auto data = OBSWrappers::MakeOBSDataFromJsonFile(QT_TO_UTF8(file_path));
	if (!IsProductData(data.get())) {
		StreamUP::ErrorHandler::LogError("Not a usable StreamUP file: " + file_path.toStdString(), StreamUP::ErrorHandler::Category::FileSystem);
		StreamUP::ErrorHandler::ShowErrorDialog(
			obs_module_text("Install.Error.Title"),
			QString::fromUtf8(obs_module_text("Install.Error.NotAProduct")).arg(QFileInfo(file_path).fileName().toHtmlEscaped()).toStdString());
		return false;
	}

	// Only what this file uses has to be there. Anything missing or too old
	// gets the issues window, whose Continue Anyway installs it regardless.
	if (!forceLoad) {
		const StreamUP::ProductRequirements::Result needs = StreamUP::ProductRequirements::Check(file_path);
		if (needs.readable && !needs.ok()) {
			StreamUP::ProductRequirements::ShowIssues(needs, [file_path]() { LoadStreamupFileFromPath(file_path, true); });
			return false;
		}
	}

	StreamUP::ErrorHandler::LogInfo("Successfully loaded StreamUP file: " + file_path.toStdString(), StreamUP::ErrorHandler::Category::FileSystem);
	int verticalSkipped = 0;
	LoadScene(data.get(), QFileInfo(file_path).absolutePath(), &verticalSkipped);
	if (verticalSkipped > 0) {
		const std::string note = std::to_string(verticalSkipped) +
					 " vertical scene(s) in this file were skipped: the Aitum Vertical plugin is not installed.";
		StreamUP::ErrorHandler::LogWarning(note, StreamUP::ErrorHandler::Category::FileSystem);
		if (QThread::currentThread() == qApp->thread())
			StreamUP::ErrorHandler::ShowWarningDialog("Vertical scenes skipped", note);
	}

	// Say which product these scenes came from, so My Products can
	// find them again whatever happens to the controls.
	const StreamUP::OverlayControls::ProductStamp stamp = StreamUP::Products::StampFromFile(file_path);

	// A file that describes its own controls is an overlay: register them
	// against the sources that just loaded and offer the panel.
	QString overlayId;
	QString overlayError;
	if (!StreamUP::OverlayControls::RegisterFromStreamupData(data.get(), file_path, &overlayId, &overlayError) &&
	    !overlayError.isEmpty())
		StreamUP::ErrorHandler::LogWarning("Overlay controls not registered: " + overlayError.toStdString(),
						   StreamUP::ErrorHandler::Category::FileSystem);

	// Every install ends on the same card: what went in and the next step.
	StreamUP::MyProductsWindow::ShowInstalled(stamp.id, stamp.name, overlayId);
	return true;
}

// Missing fonts get their own warning before the install goes ahead.
static void InstallAfterFontCheck(const QString &fileName)
{
	std::vector<FontInfo> fonts = ExtractFontsFromStreamupFile(fileName);
	std::vector<FontInfo> missingFonts = CheckFontAvailability(fonts);
	if (missingFonts.empty()) {
		LoadStreamupFileFromPath(fileName, true);
		return;
	}
	ShowMissingFontsDialog(missingFonts, [fileName]() { LoadStreamupFileFromPath(fileName, true); });
}

// The file is chosen first and then checked, so the plugins asked for are the
// ones this product uses, not every plugin any StreamUP product might need.
static void InstallChosenFile(const QString &fileName)
{
	StreamUP::ProductRequirements::CheckThen(fileName, [fileName]() { InstallAfterFontCheck(fileName); });
}

void LoadStreamupFile(bool forceLoad)
{
	QString fileName =
		QFileDialog::getOpenFileName(nullptr, QT_UTF8(obs_module_text("UI.Button.Load")), QString(), "StreamUP File (*.streamup *.StreamUP *.STREAMUP)");
	if (fileName.isEmpty())
		return;
	// Shift: no checks at all.
	if (forceLoad)
		LoadStreamupFileFromPath(fileName, true);
	else
		InstallChosenFile(fileName);
}

void LoadStreamupFileWithWarning()
{
	LoadStreamupFile(false);
}

} // namespace FileManager
} // namespace StreamUP
