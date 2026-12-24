#pragma once

#include <QDialog>
#include <QUrl>

QT_BEGIN_NAMESPACE
class QCheckBox;
class QComboBox;
class QKeySequenceEdit;
class QLabel;
class QPlainTextEdit;
class QPushButton;
QT_END_NAMESPACE

class AppController;
struct AppSettings;

// ─────────────────────────────────────────────────────────────────────────────
//  SetupDialog — what a new user needs before the first dictation, on one page:
//  the microphone, the permission to type, a hotkey, and a field to try it in.
//
//  Each choice is applied as it is made, so that the try-out uses it.  Closing
//  the dialog, however that is done, ends the setup (AppController::finishSetup).
//  `app` is borrowed; `typingPermissionPage` is as for SettingsDialog.
// ─────────────────────────────────────────────────────────────────────────────
class SetupDialog : public QDialog
{
    Q_OBJECT
public:
    SetupDialog(AppController* app, const QUrl& typingPermissionPage, QWidget* parent = nullptr);

protected:
    void changeEvent(QEvent* e) override;
    void done(int result) override;

private:
    void showSettings();
    void showState();
    void showTypingProblem();
    void retranslateUi();
    template <typename Change> void apply(Change&& change);

    AppController*    m_app;
    QUrl              m_permissionPage;
    QLabel*           m_intro;
    QLabel*           m_lblMicrophone;
    QComboBox*        m_microphone;
    QLabel*           m_lblHotkey;
    QKeySequenceEdit* m_hotkey;
    QCheckBox*        m_pushToTalk;
    QCheckBox*        m_updates;
    QLabel*           m_problem;
    QPushButton*      m_openPermission;
    QLabel*           m_lblTry;
    QPlainTextEdit*   m_try;
    QPushButton*      m_dictate;
    QPushButton*      m_done;
};
