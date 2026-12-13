#include "launchonstartup.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QString>
#include <QTextStream>

// ─────────────────────────────────────────────────────────────
//  WINDOWS — HKCU Run key
// ─────────────────────────────────────────────────────────────
#if defined(Q_OS_WIN)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace {
const wchar_t* kRunKey      = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
// Where Task Manager / Settings record that the user disabled a Run entry.
const wchar_t* kApprovedKey =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run";
const wchar_t* kValueName   = L"TrackType";

// Delete the TrackType value under HKCU\<subKey>, if there is one.
void deleteValue(const wchar_t* subKey)
{
    HKEY key;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, subKey, 0, KEY_SET_VALUE, &key) == ERROR_SUCCESS) {
        RegDeleteValueW(key, kValueName);
        RegCloseKey(key);
    }
}
} // namespace

void LaunchOnStartup::set(bool enable)
{
    if (enable) {
        // Write the quoted exe path as REG_SZ under the Run key.
        const std::wstring exe = QString("\"%1\"")
            .arg(QDir::toNativeSeparators(QCoreApplication::applicationFilePath()))
            .toStdWString();
        HKEY key;
        if (RegCreateKeyExW(HKEY_CURRENT_USER, kRunKey, 0, nullptr,
                            REG_OPTION_NON_VOLATILE, KEY_SET_VALUE,
                            nullptr, &key, nullptr) == ERROR_SUCCESS) {
            RegSetValueExW(key, kValueName, 0, REG_SZ,
                           reinterpret_cast<const BYTE*>(exe.c_str()),
                           static_cast<DWORD>((exe.size() + 1) * sizeof(wchar_t)));
            RegCloseKey(key);
        }
    } else {
        deleteValue(kRunKey);
    }
    // Either way, drop any stale "disabled" mark: absent means enabled, so an
    // entry the user turns on here actually runs.
    deleteValue(kApprovedKey);
}

// ─────────────────────────────────────────────────────────────
//  macOS — LaunchAgent
// ─────────────────────────────────────────────────────────────
#elif defined(Q_OS_MACOS)

void LaunchOnStartup::set(bool enable)
{
    const QString plist =
        QDir::homePath() + "/Library/LaunchAgents/com.optitrack.tracktype.plist";
    if (!enable) {
        QFile::remove(plist);
        return;
    }
    QDir().mkpath(QFileInfo(plist).absolutePath());
    QFile f(plist);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text))
        return;
    QTextStream out(&f);
    out << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
           "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\""
           " \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
           "<plist version=\"1.0\">\n"
           "<dict>\n"
           "    <key>Label</key>\n"
           "    <string>com.optitrack.tracktype</string>\n"
           "    <key>ProgramArguments</key>\n"
           "    <array>\n"
           "        <string>" << QCoreApplication::applicationFilePath() << "</string>\n"
           "    </array>\n"
           "    <key>RunAtLoad</key>\n"
           "    <true/>\n"
           "</dict>\n"
           "</plist>\n";
}

// ─────────────────────────────────────────────────────────────
//  Linux — XDG autostart
// ─────────────────────────────────────────────────────────────
#elif defined(Q_OS_LINUX)

void LaunchOnStartup::set(bool enable)
{
    const QString dir =
        QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + "/autostart";
    const QString path = dir + "/tracktype.desktop";
    if (!enable) {
        QFile::remove(path);
        return;
    }
    QDir().mkpath(dir);
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text))
        return;
    QTextStream out(&f);
    out << "[Desktop Entry]\n"
           "Type=Application\n"
           "Name=TrackType\n"
           "Exec=" << QCoreApplication::applicationFilePath() << "\n"
           "Hidden=false\n"
           "X-GNOME-Autostart-enabled=true\n";
}

// ─────────────────────────────────────────────────────────────
//  Fallback (unsupported platform)
// ─────────────────────────────────────────────────────────────
#else

void LaunchOnStartup::set(bool) {}

#endif
