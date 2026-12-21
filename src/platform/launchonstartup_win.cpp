// LaunchOnStartup on Windows: a value under the HKCU Run key.
// CMake compiles the one launchonstartup_<os> file for the target platform.
#include "launchonstartup.h"

#include <QCoreApplication>
#include <QDir>
#include <QString>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string>

namespace {
const wchar_t* kRunKey      = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
// Where Task Manager / Settings record that the user disabled a Run entry.
const wchar_t* kApprovedKey =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run";
const wchar_t* kValueName   = L"TrackType";

// Delete the TrackType value under HKCU\<subKey>, if there is one.  Like the
// registry calls, returns ERROR_SUCCESS or why not.
LSTATUS deleteValue(const wchar_t* subKey)
{
    HKEY key;
    LSTATUS status = RegOpenKeyExW(HKEY_CURRENT_USER, subKey, 0, KEY_SET_VALUE, &key);
    if (status == ERROR_SUCCESS) {
        status = RegDeleteValueW(key, kValueName);
        RegCloseKey(key);
    }
    return status == ERROR_FILE_NOT_FOUND ? ERROR_SUCCESS : status;
}

// Set it to the REG_SZ `text`, creating the key if needed.
LSTATUS writeValue(const wchar_t* subKey, const std::wstring& text)
{
    HKEY key;
    LSTATUS status = RegCreateKeyExW(HKEY_CURRENT_USER, subKey, 0, nullptr,
                                     REG_OPTION_NON_VOLATILE, KEY_SET_VALUE,
                                     nullptr, &key, nullptr);
    if (status == ERROR_SUCCESS) {
        status = RegSetValueExW(key, kValueName, 0, REG_SZ,
                                reinterpret_cast<const BYTE*>(text.c_str()),
                                static_cast<DWORD>((text.size() + 1) * sizeof(wchar_t)));
        RegCloseKey(key);
    }
    return status;
}
} // namespace

QString LaunchOnStartup::set(bool enable)
{
    LSTATUS status;
    if (enable) {
        // A command line: the exe path, quoted.
        const std::wstring exe = QString("\"%1\"")
            .arg(QDir::toNativeSeparators(QCoreApplication::applicationFilePath()))
            .toStdWString();
        status = writeValue(kRunKey, exe);
    } else {
        status = deleteValue(kRunKey);
    }
    // Either way, drop any stale "disabled" mark: absent means enabled, so an
    // entry the user turns on here actually runs.
    const LSTATUS approved = deleteValue(kApprovedKey);
    if (enable && status == ERROR_SUCCESS)
        status = approved;
    return status == ERROR_SUCCESS ? QString() : qt_error_string(int(status));
}
