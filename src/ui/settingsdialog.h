#pragma once

#include <QDialog>
#include <QList>
#include <QUrl>
#include <functional>
#include <vector>

#include "appsettings.h"
#include "pcmsource.h"   // AudioInputDevice

QT_BEGIN_NAMESPACE
class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QFormLayout;
class QLabel;
class QPushButton;
class QTabWidget;
QT_END_NAMESPACE

class UiLanguage;

// ─────────────────────────────────────────────────────────────────────────────
//  SettingsDialog — every preference, on three tabs (Window, Dictation, Voice
//  commands) under the UI language picker.
//
//  Each preference is defined in one place, where its control is built
//  (buildUi() and the pages): addCheck() or bind() ties the control to its
//  AppSettings member, which is how loadFrom() shows it and readUi() reads it
//  back, and addText() and its helpers write its text, again whenever the UI
//  language changes.  Shown in the order they are built, so a control whose
//  value another one overrides is built after it.  AppSettings' rules decide
//  which controls are enabled (updateEnabled()) and normalized() what is
//  returned.
// ─────────────────────────────────────────────────────────────────────────────
class SettingsDialog : public QDialog
{
    Q_OBJECT
public:
    // `inputDevices` are the microphones to offer (AppController::inputDevices),
    // after "System default".  `models` are the speech models to offer; it is
    // borrowed, like `language`.  `typingProblem` says why nothing can be typed
    // into other apps, or empty (AppController::typingProblem); it is asked
    // again whenever the dialog is returned to, as the user may have gone to
    // the system's settings to fix it.  `typingPermissionPage` is where there
    // (UiPlatform), opened by a button shown with the problem; empty: no button.
    // `language` is previewed as the user picks one, and back to the language in
    // use on Cancel; on OK the caller commits settings().language to it.
    SettingsDialog(const AppSettings& current, const QList<AudioInputDevice>& inputDevices,
                   const ModelCatalog* models, std::function<QString()> typingProblem,
                   const QUrl& typingPermissionPage, UiLanguage* language,
                   QWidget* parent = nullptr);

    // What the user accepted (normalized); the settings it opened with until then.
    AppSettings settings() const { return m_settings; }

protected:
    void changeEvent(QEvent* e) override;
    void done(int result) override;

private:
    void buildUi(const QList<AudioInputDevice>& inputDevices);
    QWidget* buildWindowPage();      // the "Window" tab
    QWidget* buildDictationPage(const QList<AudioInputDevice>& inputDevices);   // "Dictation"
    QWidget* buildCommandsPage();    // "Voice commands"
    void loadFrom(const AppSettings& s);
    AppSettings readUi() const;
    void retranslateUi();
    // Enable only the controls whose value AppSettings' rules would keep.
    void updateEnabled();
    // Show why nothing can be typed, and the way to fix it, or neither.
    void updateTypingProblem();

    // Tie a control to a preference: `show` puts it on screen, `read` takes it
    // from there.
    void bind(std::function<void(const AppSettings&)> show, std::function<void(AppSettings&)> read);
    template <typename T> void bind(QComboBox* combo, T AppSettings::*preference);

    // `write` sets a text with tr(); called for each language shown.  The
    // helpers below do so for `text`, marked with QT_TR_NOOP.
    void       addText(std::function<void()> write);
    QLabel*    makeLabel(const char* text);
    void       addChoice(QComboBox* combo, const QVariant& data, const char* text);
    void       addTab(QWidget* page, const char* text);
    // A row with a check box for `preference`: all that one takes.
    QCheckBox* addCheck(QFormLayout* form, const char* text, bool AppSettings::*preference);

    struct Binding
    {
        std::function<void(const AppSettings&)> show;
        std::function<void(AppSettings&)>       read;
    };
    std::vector<Binding>               m_bindings;
    std::vector<std::function<void()>> m_texts;

    AppSettings  m_settings;
    const ModelCatalog*      m_models;   // borrowed from the caller
    std::function<QString()> m_typingProblem;
    QUrl         m_typingPermissionPage;
    UiLanguage*  m_language;   // borrowed from the caller

    // The controls something besides their binding needs.
    QTabWidget*  m_tabs              = nullptr;
    QComboBox*   m_cmbLanguage       = nullptr;
    QComboBox*   m_cmbEdgeLock       = nullptr;
    QCheckBox*   m_chkEdgeHide       = nullptr;
    QComboBox*   m_cmbSttModel       = nullptr;
    QComboBox*   m_cmbSttLanguage    = nullptr;
    QComboBox*   m_cmbInjectMode     = nullptr;
    QCheckBox*   m_chkInjectPartials = nullptr;
    QCheckBox*   m_chkAutoFormat     = nullptr;
    QCheckBox*   m_chkInlineCommands = nullptr;
    QLabel*      m_lblTypingProblem  = nullptr;   // hidden while there is none
    QLabel*      m_lblPermissions    = nullptr;   // these two: only with a page to open
    QPushButton* m_btnAccessibility  = nullptr;

    QDialogButtonBox* m_buttons  = nullptr;
    QPushButton*      m_resetBtn = nullptr;
};
