#pragma once

#include <QFrame>
#include <QPushButton>
#include <QVBoxLayout>
#include <QMenu>
#include <obs.h>
#include <obs-frontend-api.h>
#include <atomic>

QT_BEGIN_NAMESPACE
namespace Ui {
class StreamUPDock;
}
QT_END_NAMESPACE

class FlowLayout;
class VideoCapturePopup;

class StreamUPDock : public QFrame {
	Q_OBJECT

public:
	explicit StreamUPDock(QWidget *parent = nullptr);
	~StreamUPDock();
	
	static void NotifyAllDocksSettingsChanged();
	
	// Button actions - made public for toolbar access
	void ButtonToggleLockAllSources();
	void ButtonToggleLockSourcesInCurrentScene();
	void ButtonRefreshAudioMonitoring();
	void ButtonRefreshBrowserSources();
	void ButtonShowVideoCapturePopup();
	void ButtonActivateAllVideoCaptureDevices();
	void ButtonDeactivateAllVideoCaptureDevices();
	void ButtonRefreshAllVideoCaptureDevices();
	void ButtonGroupSelectedSources();
	void ButtonToggleVisibilitySelectedSources();

	// Helper methods for toolbar access
	bool AreAllSourcesLockedInAllScenes();
	bool AreAllSourcesLockedInCurrentScene();

private:
	Ui::StreamUPDock *ui;
	QPushButton *lockAllSourcesButton;
	QPushButton *lockCurrentSourcesButton;
	QPushButton *refreshBrowserButton;
	QPushButton *refreshAudioButton;
	QPushButton *videoCaptureButton;
	QPushButton *groupSelectedSourcesButton;
	QPushButton *toggleVisibilityButton;
	FlowLayout *mainDockLayout;
	VideoCapturePopup *videoCapturePopup;
	std::atomic<bool> isProcessing;
	std::atomic<bool> m_sceneCollectionChanging{false};
	std::atomic<bool> m_iconsQueued{false};
	std::atomic<bool> m_visibilityQueued{false};
	obs_source_t *m_connectedScene = nullptr;
	obs_source_t *m_selectionScene = nullptr; // the preview scene, when it is not the one above

	void applyFileIconToButton(QPushButton *button, const QString &filePath);
	Q_INVOKABLE void updateButtonIcons();
	Q_INVOKABLE void updateVisibilityButtonIcon();
	void queueButtonIcons();
	void queueVisibilityIcon();

	void setupObsSignals();
	void connectSceneSignals();
	void disconnectSceneSignals();
	void hookScene(obs_source_t *scene, bool connect);
	void updateToolVisibility();
	void showContextMenu(const QPoint& position);

public slots:
	void onSettingsChanged();

	static void onFrontendEvent(enum obs_frontend_event event, void *private_data);
	static void onSceneItemAdded(void *param, calldata_t *data);
	static void onSceneItemRemoved(void *param, calldata_t *data);
	static void onItemLockChanged(void *param, calldata_t *data);
	static void onItemSelectionChanged(void *param, calldata_t *data);
	static void onItemVisibilityChanged(void *param, calldata_t *data);

protected:
	void contextMenuEvent(QContextMenuEvent* event) override;
	void showEvent(QShowEvent* event) override;
	void resizeEvent(QResizeEvent* event) override;
};
