// LaunchOnStartup on Windows: a value under the HKCU Run key.
// CMake compiles the one launchonstartup_<os> file for the target platform.
#include "launchonstartup.h"

#include <QCoreApplication>
#include <QDir>
#include <QString>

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
