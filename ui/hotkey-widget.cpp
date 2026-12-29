#include <streamup/ui/svg-icon.hpp>
#include "hotkey-widget.hpp"
#include <streamup/ui/gallery-style.hpp>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QApplication>
#include <obs-module.h>
#include <util/dstr.hpp>

namespace StreamUP {
namespace UI {

HotkeyWidget* HotkeyWidget::s_currentRecorder = nullptr;

HotkeyWidget::HotkeyWidget(const QString& hotkeyName, QWidget* parent)
    : QWidget(parent)
    , m_hotkeyName(hotkeyName)
    , m_recording(false)
    , m_recordedKey(OBS_KEY_NONE)
    , m_recordedModifiers(Qt::NoModifier)
    , m_currentHotkeyData(nullptr)
{
    setFocusPolicy(Qt::StrongFocus);
    
    // Create layout
    QHBoxLayout* layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(StreamUP::UIStyles::S(5));
    
    // Display label showing current hotkey
    m_displayLabel = new QLabel(obs_module_text("Hotkey.Widget.None"));
    m_displayLabel->setStyleSheet(StreamUP::UIStyles::scale_qss(QString(
        "QLabel {"
        "color: %1;"
        "font-size: %2px;"
        "padding: %3px %4px;"
        "background: %5;"
        "border: 1px solid %6;"
        "border-radius: %7px;"
        "min-width: 100px;"
        "}")
        .arg(StreamUP::UIStyles::Colors::TEXT_PRIMARY)
        .arg(StreamUP::UIStyles::Sizes::FONT_SIZE_SMALL)
        .arg(8)
        .arg(12)
        .arg(StreamUP::UIStyles::Colors::BG_SECONDARY)
        .arg(StreamUP::UIStyles::Colors::POPUP_BORDER)
        .arg(6)));
    m_displayLabel->setAlignment(Qt::AlignCenter);
    
    // Icon-only set/clear buttons matching the OBS hotkey settings layout —
    // keeps each row to a single line.
    const QString iconBtnQss = QString(
        "QPushButton {"
        "  background: transparent;"
        "  border: 1px solid %1;"
        "  border-radius: 12px;"
        "  min-width: 22px; max-width: 22px;"
        "  min-height: 22px; max-height: 22px;"
        "  padding: 0;"
        "}"
        "QPushButton:hover { background: %2; border: 1px solid %2; }")
        .arg(StreamUP::UIStyles::Colors::BORDER_SUBTLE)
        .arg(StreamUP::UIStyles::Colors::HOVER_ROW);

    m_recordButton = new QPushButton();
    m_recordButton->setIcon(QIcon(StreamUP::UIStyles::svgIcon("pencil", QColor(StreamUP::UIStyles::Colors::TEXT_PRIMARY), 14, 2.0)));
    m_recordButton->setIconSize(QSize(StreamUP::UIStyles::S(14), StreamUP::UIStyles::S(14)));
    m_recordButton->setCursor(Qt::PointingHandCursor);
    m_recordButton->setToolTip(obs_module_text("Hotkey.Widget.Set"));
    m_recordButton->setStyleSheet(StreamUP::UIStyles::scale_qss(iconBtnQss));
    connect(m_recordButton, &QPushButton::clicked, this, &HotkeyWidget::OnRecordButtonClicked);

    m_clearButton = new QPushButton();
    m_clearButton->setIcon(QIcon(StreamUP::UIStyles::svgIcon("x", QColor(StreamUP::UIStyles::Colors::TEXT_PRIMARY), 14, 2.0)));
    m_clearButton->setIconSize(QSize(StreamUP::UIStyles::S(14), StreamUP::UIStyles::S(14)));
    m_clearButton->setCursor(Qt::PointingHandCursor);
    m_clearButton->setToolTip(obs_module_text("Hotkey.Widget.Clear"));
    m_clearButton->setStyleSheet(StreamUP::UIStyles::scale_qss(iconBtnQss));
    connect(m_clearButton, &QPushButton::clicked, this, &HotkeyWidget::OnClearButtonClicked);
    
    layout->addWidget(m_displayLabel, 1);
    layout->addWidget(m_recordButton);
    layout->addWidget(m_clearButton);
    
    // Install event filter to capture key events when recording
    installEventFilter(this);
    
    UpdateDisplay();
}

HotkeyWidget::~HotkeyWidget()
{
    if (s_currentRecorder == this) s_currentRecorder = nullptr;
    if (m_currentHotkeyData) {
        obs_data_array_release(m_currentHotkeyData);
    }
}

void HotkeyWidget::SetHotkey(obs_data_array_t* hotkeyData)
{
    if (m_currentHotkeyData) {
        obs_data_array_release(m_currentHotkeyData);
        m_currentHotkeyData = nullptr;
    }
    
    if (hotkeyData && obs_data_array_count(hotkeyData) > 0) {
        m_currentHotkeyData = obs_data_array_create();
        // Copy each item from the source array
        size_t count = obs_data_array_count(hotkeyData);
        for (size_t i = 0; i < count; i++) {
            obs_data_t* item = obs_data_array_item(hotkeyData, i);
            obs_data_array_push_back(m_currentHotkeyData, item);
            obs_data_release(item);
        }
    }
    
    UpdateDisplay();
}

void HotkeyWidget::ClearHotkey()
{
    if (m_currentHotkeyData) {
        obs_data_array_release(m_currentHotkeyData);
        m_currentHotkeyData = nullptr;
    }
    
    m_recordedKey = OBS_KEY_NONE;
    m_recordedModifiers = Qt::NoModifier;
    
    UpdateDisplay();
    emit HotkeyChanged(m_hotkeyName, nullptr);
}

void HotkeyWidget::OnRecordButtonClicked()
{
    if (m_recording) {
        StopRecording();
    } else {
        StartRecording();
    }
}

void HotkeyWidget::OnClearButtonClicked()
{
    ClearHotkey();
}

void HotkeyWidget::StartRecording()
{
    // Cancel any other widget that's currently recording — only one capture at a time.
    if (s_currentRecorder && s_currentRecorder != this) {
        s_currentRecorder->StopRecording();
    }
    s_currentRecorder = this;

    m_recording = true;
    m_recordedKey = OBS_KEY_NONE;
    m_recordedModifiers = Qt::NoModifier;

    // Highlight the icon button while recording — solid primary fill, no text.
    m_recordButton->setStyleSheet(StreamUP::UIStyles::scale_qss(QString(
        "QPushButton {"
        "  background: %1;"
        "  border: 1px solid %1;"
        "  border-radius: 12px;"
        "  min-width: 22px; max-width: 22px;"
        "  min-height: 22px; max-height: 22px;"
        "  padding: 0;"
        "}"
        "QPushButton:hover { background: %2; border: 1px solid %2; }")
        .arg(StreamUP::UIStyles::Colors::PRIMARY_COLOR)
        .arg(StreamUP::UIStyles::Colors::PRIMARY_HOVER)));

    m_displayLabel->setText(obs_module_text("Hotkey.Widget.PressKeys"));
    m_displayLabel->setStyleSheet(m_displayLabel->styleSheet() +
        QString("background: %1; border-color: %2;")
        .arg(StreamUP::UIStyles::Colors::COLOR_WARNING)
        .arg(StreamUP::UIStyles::Colors::COLOR_WARNING));

    setFocus();
    grabKeyboard();
}

void HotkeyWidget::StopRecording()
{
    if (!m_recording) return;

    m_recording = false;
    if (s_currentRecorder == this) s_currentRecorder = nullptr;
    releaseKeyboard();

    // Restore neutral icon button styling.
    m_recordButton->setStyleSheet(StreamUP::UIStyles::scale_qss(QString(
        "QPushButton {"
        "  background: transparent;"
        "  border: 1px solid %1;"
        "  border-radius: 12px;"
        "  min-width: 22px; max-width: 22px;"
        "  min-height: 22px; max-height: 22px;"
        "  padding: 0;"
        "}"
        "QPushButton:hover { background: %2; border: 1px solid %2; }")
        .arg(StreamUP::UIStyles::Colors::BORDER_SUBTLE)
        .arg(StreamUP::UIStyles::Colors::HOVER_ROW)));
    
    // Create hotkey data from recorded key combination
    if (m_recordedKey != OBS_KEY_NONE) {
        if (m_currentHotkeyData) {
            obs_data_array_release(m_currentHotkeyData);
        }
        m_currentHotkeyData = obs_data_array_create();
        obs_data_t* binding = CreateBinding(m_recordedKey, m_recordedModifiers);
        obs_data_array_push_back(m_currentHotkeyData, binding);
        obs_data_release(binding);
        emit HotkeyChanged(m_hotkeyName, m_currentHotkeyData);
    }
    
    UpdateDisplay();
}

void HotkeyWidget::UpdateDisplay()
{
    QString displayText = obs_module_text("Hotkey.Widget.None");
    QString normalStyle = QString(
        "QLabel {"
        "color: %1;"
        "font-size: %2px;"
        "padding: %3px %4px;"
        "background: %5;"
        "border: 1px solid %6;"
        "border-radius: %7px;"
        "min-width: 100px;"
        "}")
        .arg(StreamUP::UIStyles::Colors::TEXT_PRIMARY)
        .arg(StreamUP::UIStyles::Sizes::FONT_SIZE_SMALL)
        .arg(8)
        .arg(12)
        .arg(StreamUP::UIStyles::Colors::BG_SECONDARY)
        .arg(StreamUP::UIStyles::Colors::POPUP_BORDER)
        .arg(6);
    
    if (m_currentHotkeyData && obs_data_array_count(m_currentHotkeyData) > 0) {
        obs_data_t* hotkeyBinding = obs_data_array_item(m_currentHotkeyData, 0);
        const QString text = BindingText(hotkeyBinding);
        if (!text.isEmpty())
            displayText = text;
        obs_data_release(hotkeyBinding);
    }
    
    m_displayLabel->setText(displayText);
    m_displayLabel->setStyleSheet(StreamUP::UIStyles::scale_qss(normalStyle));
}

QString HotkeyWidget::BindingText(obs_data_t* binding)
{
    const char* name = obs_data_get_string(binding, "key");
    if (!name || !*name)
        return QString();

    QString text;
    const auto addModifier = [&](const char* flag, const char* label) {
        if (obs_data_get_bool(binding, flag))
            text += QString::fromUtf8(obs_module_text(label)) + "+";
    };
    addModifier("control", "Hotkey.Widget.Ctrl");
    addModifier("alt", "Hotkey.Widget.Alt");
    addModifier("shift", "Hotkey.Widget.Shift");
    addModifier("command", "Hotkey.Widget.Cmd");

    // The name OBS's own hotkey settings show ("Numpad 1", ";"), or the bare
    // key name when OBS has none for it.
    DStr label;
    const obs_key_t key = obs_key_from_name(name);
    if (key != OBS_KEY_NONE)
        obs_key_to_str(key, label);
    QString keyText = QString::fromUtf8(label->array).trimmed();
    if (keyText.isEmpty()) {
        keyText = QString::fromUtf8(name);
        if (keyText.startsWith("OBS_KEY_"))
            keyText = keyText.mid(8);
    }
    return text + keyText;
}

obs_data_t* HotkeyWidget::CreateBinding(obs_key_t key, Qt::KeyboardModifiers modifiers)
{
#ifdef __APPLE__
    // Qt swaps these two on a Mac.
    const bool control = modifiers.testFlag(Qt::MetaModifier);
    const bool command = modifiers.testFlag(Qt::ControlModifier);
#else
    const bool control = modifiers.testFlag(Qt::ControlModifier);
    const bool command = modifiers.testFlag(Qt::MetaModifier);
#endif
    obs_data_t* binding = obs_data_create();
    obs_data_set_string(binding, "key", obs_key_to_name(key));
    obs_data_set_bool(binding, "shift", modifiers.testFlag(Qt::ShiftModifier));
    obs_data_set_bool(binding, "control", control);
    obs_data_set_bool(binding, "alt", modifiers.testFlag(Qt::AltModifier));
    obs_data_set_bool(binding, "command", command);
    return binding;
}

void HotkeyWidget::keyPressEvent(QKeyEvent* event)
{
    if (!m_recording) {
        QWidget::keyPressEvent(event);
        return;
    }
    
    int key = event->key();
    Qt::KeyboardModifiers mods = event->modifiers();
    
    // Ignore modifier-only keys
    if (key == Qt::Key_Control || key == Qt::Key_Alt || 
        key == Qt::Key_Shift || key == Qt::Key_Meta || key == Qt::Key_AltGr) {
        return;
    }
    
    // Escape cancels recording
    if (key == Qt::Key_Escape) {
        StopRecording();
        return;
    }
    
    // The physical key, as OBS's own hotkey settings read it, so numpad keys,
    // F13 to F24, punctuation and shifted numbers all come out right. A key OBS
    // does not know is ignored and the old binding stays: OBS_KEY_NONE must
    // never be stored, as it matches every key press.
    const obs_key_t obsKey = obs_key_from_virtual_key(static_cast<int>(event->nativeVirtualKey()));
    if (obsKey == OBS_KEY_NONE) {
        event->accept();
        return;
    }

    m_recordedKey = obsKey;
    m_recordedModifiers = mods;
    
    // Update display immediately
    obs_data_t* binding = CreateBinding(obsKey, mods);
    m_displayLabel->setText(BindingText(binding));
    obs_data_release(binding);
    
    event->accept();
}

void HotkeyWidget::keyReleaseEvent(QKeyEvent* event)
{
    if (!m_recording) {
        QWidget::keyReleaseEvent(event);
        return;
    }
    
    // Stop recording when key is released (if we have a valid key)
    if (m_recordedKey != OBS_KEY_NONE) {
        StopRecording();
    }
    
    event->accept();
}

bool HotkeyWidget::eventFilter(QObject* obj, QEvent* event)
{
    if (m_recording && event->type() == QEvent::KeyPress) {
        QKeyEvent* keyEvent = static_cast<QKeyEvent*>(event);
        keyPressEvent(keyEvent);
        return true;
    }
    
    return QWidget::eventFilter(obj, event);
}

} // namespace UI
} // namespace StreamUP

#include "hotkey-widget.moc"
