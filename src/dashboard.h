#pragma once
// Optional Native Win32 Device Dashboard for BatteryHub.
// Provides device cards, detailed analytics, battery intelligence,
// charging history, and device battery consumption comparisons.
#include <windows.h>
#include <string>
#include <vector>

#include "devices.h"
#include "history_model.h"

namespace dashboard {

// Shows or restores the dashboard window.
void Show(HWND owner = nullptr);

// Closes the dashboard window if open.
void Close();

// Returns true if the dashboard window is currently open.
bool IsOpen();

// Updates live device data when new poll results arrive.
void UpdateDevices(const std::vector<DeviceStatus>& devices, const battery_history::Store& store);

// Selects a specific device by key and switches to the Details tab.
void SelectDevice(const std::wstring& key);

} // namespace dashboard

namespace dashboard {
enum class Group { Devices, Display, Battery, Audio, General, Support, Desktop };
enum class Quick { More, Earlier, Later, Alert, Visibility };
struct DeviceOptions { bool smart, hideSleep, keepMouse; };
DeviceOptions Options();
void ToggleOption(bool smart);
struct Setting {
    std::wstring label;
    UINT id;
    bool enabled, popup, toggle, checked;
    std::wstring value;
    DeviceStatus device{};
    bool earlier=false, later=false, pinned=false;
    Quick action=Quick::More;
    std::wstring profileKey;
};
std::vector<Setting> Settings(Group group, HWND owner, int index=-1,
                              const Setting* expected=nullptr, POINT at={});
void Navigate(int page);
void RefreshDesktopLayout();
}
