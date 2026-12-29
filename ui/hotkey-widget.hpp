#pragma once

#include <QWidget>
#include <QPushButton>
#include <QKeyEvent>
#include <QLabel>
#include <obs.h>

namespace StreamUP {
namespace UI {

/**
 * @brief Custom widget for capturing and displaying hotkey combinations
 * 
 * This widget provides an interface similar to OBS's native hotkey inputs,
 * allowing users to click and record key combinations for StreamUP hotkeys.
 */
class HotkeyWidget : public QWidget
{
    Q_OBJECT

public:
    explicit HotkeyWidget(const QString& hotkeyName, QWidget* parent = nullptr);
    ~HotkeyWidget();

    /**
     * @brief Set the current hotkey combination from OBS data
     * @param hotkeyData OBS hotkey data array
     */
    void SetHotkey(obs_data_array_t* hotkeyData);

    /**
     * @brief Clear the current hotkey assignment
     */
    void ClearHotkey();

signals:
    /**
     * @brief Emitted when the hotkey combination changes
     * @param hotkeyName The name of the hotkey that changed
     * @param hotkeyData The new hotkey data
     */
    void HotkeyChanged(const QString& hotkeyName, obs_data_array_t* hotkeyData);

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;
    bool eventFilter(QObject* obj, QEvent* event) override;

private slots:
    void OnRecordButtonClicked();
    void OnClearButtonClicked();

private:
    void UpdateDisplay();
    void StartRecording();
    void StopRecording();
    // How a binding ({"key": "OBS_KEY_F1", "shift": true, ...}) reads on screen.
    static QString BindingText(obs_data_t* binding);
    // The binding OBS stores for a key. Reference is the caller's.
    static obs_data_t* CreateBinding(obs_key_t key, Qt::KeyboardModifiers modifiers);

    QString m_hotkeyName;
    QPushButton* m_recordButton;
    QPushButton* m_clearButton;
    QLabel* m_displayLabel;
    
    bool m_recording;
    obs_key_t m_recordedKey;
    Qt::KeyboardModifiers m_recordedModifiers;
    obs_data_array_t* m_currentHotkeyData;

    // Tracks which HotkeyWidget is currently in recording mode so that
    // starting a new recording cancels any previous one — only one widget
    // can be capturing keys at a time.
    static HotkeyWidget* s_currentRecorder;
};

} // namespace UI
} // namespace StreamUP
