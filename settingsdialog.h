#pragma once
#include <QComboBox>
#include <QDialog>
#include <QCheckBox>
#include <QKeySequenceEdit>
#include <QMap>

QT_BEGIN_NAMESPACE
class QTableWidget;
class QTabWidget;
QT_END_NAMESPACE
#include <QDialogButtonBox>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QTranslator>

#include "appsettings.h"

class SettingsDialog : public QDialog
{
    Q_OBJECT
public:
    // appTranslator — the translator currently installed by MainWindow (may be
    // nullptr for English).  The dialog removes it from qApp for its lifetime
    // so that preview translators have sole control, then restores it on close.
    explicit SettingsDialog(const AppSettings& current,
                            QTranslator* appTranslator = nullptr,
                            QWidget* parent = nullptr);
    AppSettings settings() const { return m_settings; }

protected:
    void changeEvent(QEvent* e) override;
    void done(int result) override;

private:
    void buildUi();
    void loadFrom(const AppSettings& s);
    AppSettings readUi() const;
    void retranslateUi();
    void applyLanguagePreview(const QString& lang);
    void cleanupPreviewTranslator();
#ifdef Q_OS_LINUX
    // When no on-screen keyboard is installed, offer to install one through the
    // system package manager (with a graphical pkexec password prompt) rather
    // than just reporting that none was found.
    void promptInstallOnScreenKeyboard();
#endif

    AppSettings  m_settings;
    QTranslator* m_previewTranslator = nullptr;
    QTranslator* m_appTranslator     = nullptr; // borrowed from MainWindow

    // ── Settings tabs (tab labels need retranslation) ─────────
    QTabWidget* m_tabs = nullptr;

    // Voice-commands editor.
    QTableWidget* m_cmdTable     = nullptr;
    QPushButton*  m_btnAddCmd    = nullptr;
    QPushButton*  m_btnRemoveCmd = nullptr;

    // ── Form-row labels (need retranslation) ──────────────────
    QLabel* m_lblOpacity  = nullptr;
    QLabel* m_lblLanguage = nullptr;
#ifdef Q_OS_MACOS
    QLabel*      m_lblPermissions   = nullptr;
    QPushButton* m_btnAccessibility = nullptr;
#endif

    // Window
    QSlider*     m_opacitySlider;
    QLabel*      m_opacityLabel;
    QCheckBox*   m_chkAlwaysOnTop;
    QCheckBox*   m_chkStartMinimized;
    QCheckBox*   m_chkXMinimizesApp;
    QCheckBox*   m_chkLaunchOnStartup;
    QCheckBox*   m_chkAudio;
    QLabel*      m_lblInputDevice = nullptr;
    QComboBox*   m_cmbInputDevice = nullptr;
    QLabel*      m_lblSttModel    = nullptr;
    QComboBox*   m_cmbSttModel    = nullptr;
    QLabel*      m_lblSttLanguage = nullptr;
    QComboBox*   m_cmbSttLanguage = nullptr;
    QLabel*      m_lblInjectMode  = nullptr;
    QComboBox*   m_cmbInjectMode  = nullptr;
    QCheckBox*   m_chkInjectPartials = nullptr;
    QCheckBox*   m_chkAutoFormat     = nullptr;
    QLabel*           m_lblHotkey      = nullptr;
    QKeySequenceEdit* m_hotkeyEdit     = nullptr;
    QCheckBox*        m_chkPushToTalk  = nullptr;
    QComboBox*   m_cmbLanguage;

    // Edge lock
    QLabel*    m_lblEdgeLock = nullptr;
    QComboBox* m_cmbEdgeLock = nullptr;
    QCheckBox* m_chkEdgeHide = nullptr;

    QDialogButtonBox* m_buttons;
    QPushButton*      m_resetBtn       = nullptr;
    QPushButton*      m_btnOnScreenKbd = nullptr;
};
