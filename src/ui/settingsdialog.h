#pragma once

#include <QDialog>
#include <QList>
#include <functional>

#include "appsettings.h"
#include "pcmsource.h"   // AudioInputDevice

QT_BEGIN_NAMESPACE
class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QKeySequenceEdit;
class QLabel;
class QPushButton;
class QSlider;
class QTabWidget;
QT_END_NAMESPACE

class CommandsEditor;
class UiLanguage;

// ─────────────────────────────────────────────────────────────────────────────
//  SettingsDialog — every preference, on three tabs (Window, Dictation, Voice
//  commands) under the UI language picker.
//
//  Each setting has a control, and goes through the dialog in three places:
//  loadFrom() shows it, readUi() reads it back, retranslateUi() writes its
//  text (the controls are built without any, so the text is in one place and
//  follows a language preview).  AppSettings' rules decide which controls are
//  enabled (updateEnabled()) and normalized() what is returned.
// ─────────────────────────────────────────────────────────────────────────────
class SettingsDialog : public QDialog
{
    Q_OBJECT
public:
    // `inputDevices` are the microphones to offer (AppController::inputDevices),
    // after "System default".  `typingProblem` says why nothing can be typed
    // into other apps, or empty (AppController::typingProblem); it is asked
    // again whenever the dialog is returned to, as the user may have gone to
    // the system's settings to fix it.  `language` is previewed as the user picks one,
    // and back to the language in use on Cancel; on OK the caller commits
    // settings().language to it.
    SettingsDialog(const AppSettings& current, const QList<AudioInputDevice>& inputDevices,
                   std::function<QString()> typingProblem,
                   UiLanguage* language, QWidget* parent = nullptr);

    // What the user accepted (normalized); the settings it opened with until then.
    AppSettings settings() const { return m_settings; }

protected:
    void changeEvent(QEvent* e) override;
    void done(int result) override;

private:
    void buildUi(const QList<AudioInputDevice>& inputDevices);
    QWidget* buildWindowPage();      // the "Window" tab
    QWidget* buildDictationPage(const QList<AudioInputDevice>& inputDevices);   // "Dictation"
    void loadFrom(const AppSettings& s);
    AppSettings readUi() const;
    void retranslateUi();
    // Enable only the controls whose value AppSettings' rules would keep.
    void updateEnabled();
    // Show why nothing can be typed, and the way to fix it, or neither.
    void updateTypingProblem();

    AppSettings  m_settings;
    std::function<QString()> m_typingProblem;
    UiLanguage*  m_language;   // borrowed from the caller

    QLabel*         m_lblLanguage = nullptr;
    QComboBox*      m_cmbLanguage = nullptr;
    QTabWidget*     m_tabs        = nullptr;
    CommandsEditor* m_commands    = nullptr;   // the "Voice commands" tab

    // Window
    QLabel*      m_lblOpacity         = nullptr;
    QSlider*     m_opacitySlider      = nullptr;
    QLabel*      m_opacityLabel       = nullptr;
    QLabel*      m_lblEdgeLock        = nullptr;
    QComboBox*   m_cmbEdgeLock        = nullptr;
    QCheckBox*   m_chkEdgeHide        = nullptr;
    QCheckBox*   m_chkAlwaysOnTop     = nullptr;
    QCheckBox*   m_chkStartMinimized  = nullptr;
    QCheckBox*   m_chkXMinimizesApp   = nullptr;
    QCheckBox*   m_chkLaunchOnStartup = nullptr;
    QCheckBox*   m_chkAudio           = nullptr;

    // Dictation
    QLabel*           m_lblInputDevice    = nullptr;
    QComboBox*        m_cmbInputDevice    = nullptr;
    QLabel*           m_lblSttModel       = nullptr;
    QComboBox*        m_cmbSttModel       = nullptr;
    QLabel*           m_lblSttLanguage    = nullptr;
    QComboBox*        m_cmbSttLanguage    = nullptr;
    QLabel*           m_lblInjectMode     = nullptr;
    QComboBox*        m_cmbInjectMode     = nullptr;
    QCheckBox*        m_chkInjectPartials = nullptr;
    QCheckBox*        m_chkAutoFormat     = nullptr;
    QLabel*           m_lblHotkey         = nullptr;
    QKeySequenceEdit* m_hotkeyEdit        = nullptr;
    QCheckBox*        m_chkPushToTalk     = nullptr;
    QLabel*           m_lblTypingProblem  = nullptr;   // hidden while there is none
#ifdef Q_OS_MACOS
    QLabel*           m_lblPermissions    = nullptr;
    QPushButton*      m_btnAccessibility  = nullptr;
#endif

    QDialogButtonBox* m_buttons  = nullptr;
    QPushButton*      m_resetBtn = nullptr;
};
