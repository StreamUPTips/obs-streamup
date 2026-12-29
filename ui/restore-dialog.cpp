#include "restore-dialog.hpp"
#include "streamup-kit.hpp"

#include "../core/backup-manager.hpp"
#include "../core/restore-manager.hpp"
#include <streamup/debug-logger.hpp>
#include "backup-ui-common.hpp"
#include <streamup/ui/section-card.hpp>
#include "version.h"

#include <streamup/ui/dialogs.hpp>
#include <streamup/ui/labels.hpp>
#include <streamup/ui/pill-button.hpp>
#include <streamup/ui/segmented-control.hpp>
#include <streamup/ui/switch-button.hpp>
#include <streamup/ui/ui-scrollbar.hpp>
#include <streamup/ui/window-chrome.hpp>

#include <obs-frontend-api.h>
#include <obs-module.h>

#include <QApplication>
#include <QPointer>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QListWidgetItem>
#include <QStackedWidget>
#include <QProgressBar>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>

using namespace StreamUP::UIStyles;
namespace su = StreamUP::UIStyles;

namespace StreamUP {
namespace Restore {

namespace {

QString formatCreated(const QString &iso)
{
	const QDateTime dt = QDateTime::fromString(iso, Qt::ISODate);
	if (!dt.isValid())
		return iso;
	return dt.toLocalTime().toString(QStringLiteral("d MMM yyyy 'at' HH:mm"));
}

} // namespace

void ShowAppliedReportIfAny()
{
	const AppliedReport report = ReadAppliedReport();
	if (!report.present || report.reported)
		return;

	// Mark it seen straight away: this should appear once after the restore,
	// not on every launch from here on.
	MarkReportSeen();

	QWidget *parent = static_cast<QWidget *>(obs_frontend_get_main_window());
	const bool clean = (report.failed == 0);

	su::WindowShell shell = su::makeWindow(clean ? obs_module_text("Restore.Report.TitleOk")
						     : obs_module_text("Restore.Report.TitleProblem"),
					       "v" PROJECT_VERSION, parent, /*brandFooter=*/true, "StreamUP");
	QDialog *dialog = shell.dialog;
	QVBoxLayout *layout = shell.content;
	layout->setContentsMargins(S(20), S(16), S(20), S(16));
	layout->setSpacing(S(12));

	cardText(layout,
		clean ? obs_module_text("Restore.Report.HeadlineOk") : obs_module_text("Restore.Report.HeadlineProblem"),
		clean ? Colors::TEXT_PRIMARY : Colors::COLOR_WARNING, CardText::kTitle, true);

	QVBoxLayout *summary = sectionCard(layout, obs_module_text("Restore.Report.Section.Summary"));
	QGridLayout *grid = cardFacts(summary);
	int row = 0;
	cardFact(grid, row++, obs_module_text("Restore.Report.Fact.Restored"),
		QStringLiteral("%1 / %2").arg(report.applied + report.alreadyInPlace).arg(report.total),
		Colors::TEXT_PRIMARY);
	if (report.alreadyInPlace > 0)
		cardFact(grid, row++, obs_module_text("Restore.Report.Fact.AlreadyCorrect"),
			QString::number(report.alreadyInPlace), Colors::TEXT_SECONDARY);
	cardFact(grid, row++, obs_module_text("Restore.Report.Fact.Failed"), QString::number(report.failed),
		report.failed > 0 ? Colors::COLOR_WARNING : Colors::TEXT_SECONDARY);
	if (!report.sourceArchive.isEmpty())
		cardFact(grid, row++, obs_module_text("Restore.Report.Fact.From"),
			QFileInfo(report.sourceArchive).fileName(), Colors::TEXT_SECONDARY);

	if (!report.failures.isEmpty()) {
		QVBoxLayout *failed = sectionCard(layout, obs_module_text("Restore.Report.Section.Failures"));
		cardText(failed, obs_module_text("Restore.Report.FailureExplain"), Colors::TEXT_SECONDARY, CardText::kBody);
		failed->addWidget(cardList(report.failures, 140));
	}

	// The theme is the visible part of a restore, so a restore that landed
	// correctly but shows the old theme reads as a failure. Say plainly that one
	// more restart finishes it, rather than leaving people to restart until it
	// happens to look right.
	if (report.themeNeedsRestart) {
		QVBoxLayout *theme = sectionCard(layout, obs_module_text("Restore.Report.Section.Theme"));
		cardText(theme, obs_module_text("Restore.Report.ThemeExplain"), Colors::COLOR_WARNING, CardText::kBody);
	}

	if (!report.safetyBackup.isEmpty()) {
		QVBoxLayout *safety = sectionCard(layout, obs_module_text("Restore.Report.Section.Safety"));
		cardText(safety, QString(obs_module_text("Restore.Report.SafetyExplain"))
					.arg(QFileInfo(report.safetyBackup).fileName()),
			Colors::TEXT_SECONDARY, CardText::kBody);
	}

	layout->addStretch();

	auto *okButton = new su::PillButton(obs_module_text("UI.Button.OK"), "primary");
	shell.footerButtons->addWidget(okButton);
	QObject::connect(okButton, &QPushButton::clicked, dialog, &QDialog::close);

	// activate() first: sizeHint() is stale until the layout has run, so
	// measuring before it leaves the window taller than its contents.
	dialog->layout()->activate();
	dialog->resize(S(560) + 2 * S(su::ShadowDialog::kShadowMargin), dialog->sizeHint().height());
	// Shrink to the content's real height once it has been laid out. See
	// fitWindowToContent: no size hint matches what actually gets drawn here.
	QTimer::singleShot(0, dialog, [dialog, layout]() {
		fitWindowToContent(dialog, layout);
		StreamUP::BackupUI::fitWindowToScreen(dialog, layout);
	});

	dialog->show();
}

void ShowRestoreDialog(QWidget *over)
{
	// Opened from Settings: the file picker and this window sit over Settings,
	// so Settings is not pushed behind OBS, and comes back to the front after.
	QWidget *parent = over ? over : static_cast<QWidget *>(obs_frontend_get_main_window());

	// Start where the backups actually are. Automatic backups live in the
	// configured folder, and opening in Documents made them hard to find.
	QString startDir = Backup::ResolveBackupFolder();
	if (startDir.isEmpty() || !QDir(startDir).exists())
		startDir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
	const QString archivePath =
		QFileDialog::getOpenFileName(parent, obs_module_text("Restore.Dialog.PickTitle"), startDir,
					     QStringLiteral("StreamUP backup (*.zip)"));
	if (archivePath.isEmpty())
		return;

	const Inspection info = Inspect(archivePath);
	if (!info.valid) {
		su::info(parent, obs_module_text("Restore.Error.Title"), info.error);
		return;
	}

	su::WindowShell shell = su::makeWindow(obs_module_text("Restore.Dialog.Title"), "v" PROJECT_VERSION, parent,
					       /*brandFooter=*/true, "StreamUP");
	QDialog *dialog = shell.dialog;
	QVBoxLayout *layout = shell.content;
	layout->setContentsMargins(S(20), S(16), S(20), S(16));
	layout->setSpacing(cardColumnSpacing());

	// ── The backup itself ──────────────────────────────────────────────
	cardText(layout, QFileInfo(archivePath).fileName(), Colors::TEXT_PRIMARY, CardText::kTitle, true);

	// Short blocks left, the browsable contents right: the contents list is the
	// tall element, so giving it its own column keeps the window from running
	// down the screen.
	// 5:5 with a floor on the left: at 4:6 the contents list claimed so much
	// width that the facts on the left wrapped mid-value ("OBS 32.2.1," on one
	// line) and the steps were cut off.
	auto columns = cardColumns(layout, 5, 5);
	QVBoxLayout *leftColumn = columns.first;
	QVBoxLayout *rightColumn = columns.second;
	leftColumn->addStrut(S(300));

	QVBoxLayout *aboutCard = sectionCard(leftColumn, obs_module_text("Restore.Section.About"));
	QGridLayout *facts = cardFacts(aboutCard);
	int row = 0;
	cardFact(facts, row++, obs_module_text("Restore.Fact.Taken"), formatCreated(info.created),
		Colors::TEXT_PRIMARY);
	cardFact(facts, row++, obs_module_text("Restore.Fact.From"),
		QStringLiteral("OBS %1, %2")
			.arg(info.obsVersion, info.portable ? obs_module_text("Restore.Info.Portable")
							    : obs_module_text("Restore.Info.Installed")),
		Colors::TEXT_PRIMARY);
	cardFact(facts, row++, obs_module_text("Restore.Fact.StreamKey"),
		info.credentialsIncluded ? obs_module_text("Restore.Fact.StreamKeyYes")
					 : obs_module_text("Restore.Fact.StreamKeyNo"),
		info.credentialsIncluded ? Colors::TEXT_PRIMARY : Colors::COLOR_WARNING);

	// ── What is inside, one page per area ──────────────────────────────
	// SegmentedControl + QStackedWidget rather than a QTabWidget: the
	// segmented control is the house picker (STANDARD.md section 5), and a
	// QTabWidget truncates its own labels once there are five of them, which
	// is exactly what it did here.
	QVBoxLayout *contentsCard = sectionCard(rightColumn, obs_module_text("Restore.Section.Contents"));

	if (QLabel *dot = StreamUP::Kit::HelpDot(obs_module_text("Restore.Section.ContentsHint"))) {
		auto *hintRow = new QHBoxLayout();
		// One line: wrapped, it folded to two short lines beside the tabs.
		QLabel *hint = su::makeLabel(obs_module_text("Restore.Section.ContentsShort"), CardText::kCaption, 500,
					     Colors::TEXT_SECONDARY);
		hint->setWordWrap(false);
		hintRow->addWidget(hint);
		hintRow->addWidget(dot);
		hintRow->addStretch(1);
		contentsCard->addLayout(hintRow);
	}

	// Each area gets a switch, so a restore can be narrowed to just what was
	// lost. Scene collections additionally get a checkable list, because
	// "restore one collection" is the case people actually hit.
	auto *selection = new Selection();
	QStringList pageLabels;
	QList<QWidget *> pageWidgets;

	auto *collectionList = new QListWidget();
	collectionList->setStyleSheet(listStyle());
	collectionList->setSelectionMode(QAbstractItemView::NoSelection);
	collectionList->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
	useScrollBars(collectionList);
	for (const QString &name : info.sceneCollectionNames) {
		auto *item = new QListWidgetItem(name, collectionList);
		item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
		item->setCheckState(Qt::Checked);
	}
	QObject::connect(collectionList, &QListWidget::itemChanged, dialog, [collectionList, selection](QListWidgetItem *) {
		selection->onlyCollections.clear();
		int checked = 0;
		for (int i = 0; i < collectionList->count(); ++i) {
			if (collectionList->item(i)->checkState() == Qt::Checked) {
				checked++;
				selection->onlyCollections << collectionList->item(i)->text();
			}
		}
		// All ticked means "no filter", which keeps the journal honest about
		// whether this was a partial restore.
		if (checked == collectionList->count())
			selection->onlyCollections.clear();
		selection->sceneCollections = (checked > 0);
	});

	// Select all / none. Restoring a single collection out of thirty means
	// unticking twenty-nine by hand otherwise, which is the exact case this
	// feature exists for.
	auto *collectionPage = new QWidget();
	auto *collectionLayout = new QVBoxLayout(collectionPage);
	collectionLayout->setContentsMargins(0, S(6), 0, 0);
	collectionLayout->setSpacing(S(6));

	auto *bulkRow = new QHBoxLayout();
	bulkRow->setContentsMargins(0, 0, 0, 0);
	bulkRow->setSpacing(S(8));
	auto *allButton = new su::PillButton(obs_module_text("Restore.Select.All"), "outline");
	auto *noneButton = new su::PillButton(obs_module_text("Restore.Select.None"), "outline");
	bulkRow->addWidget(allButton);
	bulkRow->addWidget(noneButton);
	bulkRow->addStretch();
	collectionLayout->addLayout(bulkRow);
	collectionLayout->addWidget(collectionList, 1);

	auto setAllChecked = [collectionList](bool checked) {
		for (int i = 0; i < collectionList->count(); ++i)
			collectionList->item(i)->setCheckState(checked ? Qt::Checked : Qt::Unchecked);
	};
	QObject::connect(allButton, &QPushButton::clicked, dialog, [setAllChecked]() { setAllChecked(true); });
	QObject::connect(noneButton, &QPushButton::clicked, dialog, [setAllChecked]() { setAllChecked(false); });

	auto wrapPage = [](QWidget *inner) {
		auto *page = new QWidget();
		auto *layout = new QVBoxLayout(page);
		layout->setContentsMargins(0, S(6), 0, 0);
		layout->addWidget(inner);
		page->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
		return page;
	};

	// The tabs take short names: with Media as a fifth tab, "Scene collections"
	// and "Plugin settings" plus their counts ran the labels into each other.
	pageLabels << QStringLiteral("%1 (%2)").arg(obs_module_text("Restore.Tab.Short.Scenes")).arg(info.sceneCollections);
	collectionPage->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
	pageWidgets << collectionPage;

	auto addSimplePage = [&](const QString &label, const QStringList &items, int count) {
		pageLabels << QStringLiteral("%1 (%2)").arg(label).arg(count);
		pageWidgets << wrapPage(cardList(items.isEmpty()
							 ? QStringList{obs_module_text("Restore.Tab.Empty")}
							 : items,
						 300));
	};

	addSimplePage(obs_module_text("Restore.Tab.Profiles"), info.profileNames, info.profiles);
	addSimplePage(obs_module_text("Restore.Tab.Short.Plugins"), info.pluginConfigNames, info.pluginConfigFiles);
	addSimplePage(obs_module_text("Restore.Tab.Themes"), info.themeNames, info.themeFiles);
	if (info.mediaFiles > 0)
		addSimplePage(obs_module_text("Restore.Tab.Media"), info.mediaNames, info.mediaFiles);

	auto *picker = new su::SegmentedControl(pageLabels);
	contentsCard->addWidget(picker);

	auto *pages = new QStackedWidget();
	for (QWidget *page : pageWidgets)
		pages->addWidget(page);
	pages->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
	contentsCard->addWidget(pages, 1);
	picker->onChanged([pages](int index) { pages->setCurrentIndex(index); });

	// Let this card grow to the height of the column beside it. Cards hug their
	// content by default, which is right for a fact table but wastes the space
	// next to a taller left column when the content is a scrollable list.
	if (QWidget *contentsFrame = contentsCard->parentWidget())
		contentsFrame->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);

	// ── What to put back ─────────────────────────────────────────────
	QVBoxLayout *whatCard = sectionCard(leftColumn, obs_module_text("Restore.Section.WhatToRestore"));
	auto areaToggle = [&](const QString &label, bool *flag, bool enabled) {
		auto *row = new QWidget();
		auto *rowLayout = new QHBoxLayout(row);
		rowLayout->setContentsMargins(0, 0, 0, 0);
		auto *text = new QLabel(label);
		text->setStyleSheet(scale_qss(QString("QLabel{color:%1;font-size:%2px; font-weight: 400;background:transparent;}")
						      .arg(QString(enabled ? Colors::TEXT_PRIMARY : Colors::TEXT_MUTED))
						      .arg(CardText::kBody)));
		rowLayout->addWidget(text, 1);
		auto *toggle = su::CreateStyledSwitch("", enabled);
		toggle->setEnabled(enabled);
		QObject::connect(toggle, &su::SwitchButton::toggled, dialog, [flag](bool on) { *flag = on; });
		rowLayout->addWidget(toggle, 0, Qt::AlignVCenter);
		whatCard->addWidget(row);
	};

	areaToggle(obs_module_text("Restore.Tab.Scenes"), &selection->sceneCollections, info.sceneCollections > 0);
	areaToggle(obs_module_text("Restore.Tab.Profiles"), &selection->profiles, info.profiles > 0);
	areaToggle(obs_module_text("Restore.Tab.Plugins"), &selection->pluginSettings, info.pluginConfigFiles > 0);
	areaToggle(obs_module_text("Restore.Tab.Themes"), &selection->themes, info.themeFiles > 0);
	areaToggle(obs_module_text("Restore.Area.ObsSettings"), &selection->obsSettings, true);
	if (info.mediaFiles > 0)
		areaToggle(obs_module_text("Restore.Tab.Media"), &selection->media, true);

	// ── Media: where it goes, and what points at it ────────────────────
	// Only worth showing when the backup actually carries media. Without it
	// there is nothing to place and nothing to re-point.
	if (info.mediaFiles > 0) {
		QVBoxLayout *mediaCard = sectionCard(leftColumn, obs_module_text("Restore.Section.Media"));
		cardText(mediaCard, obs_module_text("Restore.Media.Hint"), Colors::TEXT_SECONDARY, CardText::kCaption);

		auto *modePicker = new su::SegmentedControl(QStringList{obs_module_text("Restore.Media.Mode.Smart"),
									obs_module_text("Restore.Media.Mode.All"),
									obs_module_text("Restore.Media.Mode.Keep")});
		mediaCard->addWidget(modePicker);

		QLabel *modeHelp = cardText(mediaCard, obs_module_text("Restore.Media.ModeDesc.Smart"),
					    Colors::TEXT_SECONDARY, CardText::kCaption);

		// "Only what is missing" is the default rather than "all": most restores
		// happen on the machine the backup came from, where re-pointing every
		// source at a fresh copy would quietly orphan the library the user
		// actually works in.
		selection->mediaPaths = MediaPaths::RepointMissingOnly;

		// Where the media lands. Shown for every mode, since the files are
		// unpacked either way and knowing where they went is the point.
		const QString defaultFolder = DefaultMediaFolder();
		auto *folderLabel = cardText(mediaCard, defaultFolder, Colors::TEXT_PRIMARY, CardText::kCaption);
		folderLabel->setWordWrap(true);

		auto *folderRow = new QHBoxLayout();
		folderRow->setContentsMargins(0, S(4), 0, 0);
		folderRow->setSpacing(S(8));
		auto *chooseButton = new su::PillButton(obs_module_text("Restore.Media.Choose"), "outline");
		auto *defaultButton = new su::PillButton(obs_module_text("Restore.Media.UseDefault"), "outline");
		folderRow->addWidget(chooseButton);
		folderRow->addWidget(defaultButton);
		folderRow->addStretch();
		mediaCard->addLayout(folderRow);

		modePicker->onChanged([selection, modeHelp](int index) {
			switch (index) {
			case 1:
				selection->mediaPaths = MediaPaths::RepointAll;
				modeHelp->setText(obs_module_text("Restore.Media.ModeDesc.All"));
				break;
			case 2:
				selection->mediaPaths = MediaPaths::KeepOriginal;
				modeHelp->setText(obs_module_text("Restore.Media.ModeDesc.Keep"));
				break;
			default:
				selection->mediaPaths = MediaPaths::RepointMissingOnly;
				modeHelp->setText(obs_module_text("Restore.Media.ModeDesc.Smart"));
				break;
			}
		});

		QObject::connect(chooseButton, &QPushButton::clicked, dialog, [=]() {
			const QString start = selection->mediaFolder.isEmpty() ? defaultFolder : selection->mediaFolder;
			const QString chosen = QFileDialog::getExistingDirectory(
				dialog, obs_module_text("Restore.Media.ChooseTitle"), start);
			if (chosen.isEmpty())
				return;
			selection->mediaFolder = QDir::cleanPath(chosen);
			folderLabel->setText(selection->mediaFolder);
		});
		QObject::connect(defaultButton, &QPushButton::clicked, dialog, [=]() {
			selection->mediaFolder.clear();
			folderLabel->setText(defaultFolder);
		});
	}

	// ── Anything worth knowing before committing ───────────────────────
	const bool hasWarnings = !info.pluginGaps.isEmpty() || info.layoutDiffers;
	if (hasWarnings) {
		QVBoxLayout *warnCard = sectionCard(leftColumn, obs_module_text("Restore.Section.CheckFirst"));

		if (!info.pluginGaps.isEmpty()) {
			QStringList names;
			for (const PluginGap &gap : info.pluginGaps)
				names << gap.name;
			auto *pillRow = new QHBoxLayout();
			pillRow->addWidget(StreamUP::Kit::StatusPill(StreamUP::Kit::Status::Warn,
								     QString(obs_module_text("Restore.Warn.PluginsPill")).arg(names.size())));
			if (QLabel *dot = StreamUP::Kit::HelpDot(QString(obs_module_text("Restore.Warn.MissingPluginsShort")).arg(names.size())))
				pillRow->addWidget(dot);
			pillRow->addStretch(1);
			warnCard->addLayout(pillRow);

			warnCard->addWidget(cardList(names, 90));
		}

		if (info.layoutDiffers)
			cardText(warnCard, obs_module_text("Restore.Warn.LayoutDiffers"), Colors::COLOR_WARNING, CardText::kBody);
	}

	// ── What is about to happen ────────────────────────────────────────
	// One line; the three steps are behind "?".
	{
		auto *stepsRow = new QHBoxLayout();
		stepsRow->setContentsMargins(S(4), 0, 0, 0);
		stepsRow->addWidget(StreamUP::Kit::StatusPill(StreamUP::Kit::Status::Ok, obs_module_text("Restore.SafetyCopy")));
		const QString steps = QString("%1\n%2\n%3")
					      .arg(obs_module_text("Restore.Step.Safety"), obs_module_text("Restore.Step.Prepare"),
						   obs_module_text("Restore.Step.Apply"));
		if (QLabel *dot = StreamUP::Kit::HelpDot(steps))
			stepsRow->addWidget(dot);
		stepsRow->addStretch(1);
		leftColumn->addLayout(stepsRow);
	}

	// Only the left column pools its slack: the right column's card expands.
	leftColumn->addStretch();

	// Progress lives in its own container so it takes up no space at all while
	// hidden. The window opens at the height of its content and grows by
	// exactly this container when the restore starts.
	auto *progressArea = new QWidget();
	auto *progressLayout = new QVBoxLayout(progressArea);
	progressLayout->setContentsMargins(0, S(4), 0, 0);
	progressLayout->setSpacing(S(4));

	auto *progress = new QProgressBar();
	progress->setTextVisible(false);
	progressLayout->addWidget(progress);
	QLabel *status = cardText(progressLayout, QString(), Colors::TEXT_SECONDARY, CardText::kCaption);

	progressArea->setVisible(false);
	layout->addWidget(progressArea);

	auto *cancelButton = new su::PillButton(obs_module_text("UI.Button.Cancel"), "outline");
	auto *restoreButton = new su::PillButton(obs_module_text("Restore.Button.Restore"), "danger");
	shell.footerButtons->addWidget(cancelButton);
	shell.footerButtons->addWidget(restoreButton);

	QObject::connect(cancelButton, &QPushButton::clicked, dialog, &QDialog::close);

	QObject::connect(restoreButton, &QPushButton::clicked, [=]() {
		restoreButton->setEnabled(false);
		cancelButton->setEnabled(false);

		// Grow for the progress bar only as far as the screen allows; past that the
		// content scrolls, and the bar is scrolled into view below.
		const int grow = qMin(progressArea->sizeHint().height() + layout->spacing(),
				      StreamUP::BackupUI::roomBelowWindow(dialog));
		progressArea->setVisible(true);
		dialog->resize(dialog->width(), dialog->height() + grow);
		for (QWidget *w = progressArea->parentWidget(); w; w = w->parentWidget()) {
			if (auto *scroller = qobject_cast<QScrollArea *>(w)) {
				scroller->ensureWidgetVisible(progressArea);
				break;
			}
		}
		progress->setRange(0, 0); // indeterminate until the file count is known
		status->setText(obs_module_text("Restore.Status.SafetyBackup"));
		QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);

		QString error;
		QString safetyPath;
		const bool staged = Stage(archivePath, &error, &safetyPath,
					  [=](const QString &stage, int done, int total) {
						  if (total > 0) {
							  progress->setRange(0, total);
							  progress->setValue(done);
						  }
						  status->setText(stage);
						  QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
						  return true;
					  },
					  *selection);

		progressArea->setVisible(false);
		dialog->resize(dialog->width(), qMax(0, dialog->height() - grow));
		restoreButton->setEnabled(true);
		cancelButton->setEnabled(true);

		if (!staged) {
			su::info(parent, obs_module_text("Restore.Error.Title"), error);
			return;
		}

		dialog->close();
		QDialog *ready = su::info(
			parent, obs_module_text("Restore.Staged.Title"),
			QString(obs_module_text("Restore.Staged.Message")).arg(QFileInfo(safetyPath).fileName()));
		// The button says it closes OBS, so it does, the same way File > Exit would.
		QWidget *obsWindow = static_cast<QWidget *>(obs_frontend_get_main_window());
		QObject::connect(ready, &QDialog::finished, obsWindow,
				 [obsWindow]() { QTimer::singleShot(0, obsWindow, [obsWindow]() { obsWindow->close(); }); });
	});

	// Double width: the tabbed lists need room, and the fact table reads far
	// better in two columns than stacked.
	// activate() first: sizeHint() is stale until the layout has run, so
	// measuring before it leaves the window taller than its contents.
	dialog->layout()->activate();
	dialog->resize(S(1000) + 2 * S(su::ShadowDialog::kShadowMargin), dialog->sizeHint().height());
	// Shrink to the content's real height once it has been laid out. See
	// fitWindowToContent: no size hint matches what actually gets drawn here.
	QTimer::singleShot(0, dialog, [dialog, layout]() {
		fitWindowToContent(dialog, layout);
		StreamUP::BackupUI::fitWindowToScreen(dialog, layout);
	});

	if (over) {
		QPointer<QWidget> back(over);
		QObject::connect(dialog, &QObject::destroyed, qApp, [back]() {
			if (back) {
				back->raise();
				back->activateWindow();
			}
		});
	}
	dialog->show();
}

} // namespace Restore
} // namespace StreamUP
