#pragma once
// Pure-logic recovery state machine for WinRT BluetoothLEAdvertisementWatcher.
// Windows SDK BluetoothLEAdvertisementWatcherStatus values:
//   0 = Created, 1 = Started, 2 = Stopping, 3 = Stopped, 4 = Aborted.
namespace ble_watcher {

enum Status {
    kCreated = 0,
    kStarted = 1,
    kStopping = 2,
    kStopped = 3,
    kAborted = 4,
};

enum class Action {
    KeepRunning,
    Start,
    StopForActiveMode,
    Recreate,
};

inline Action NextAction(bool hasWatcher, int status, bool activeWanted, bool activeSet) {
    if (!hasWatcher || status == kAborted) return Action::Recreate;
    if (activeWanted && !activeSet) {
        if (status == kStarted) return Action::StopForActiveMode;
        if (status == kStopping) return Action::KeepRunning;
        return Action::Start;  // Created(0) or Stopped(3): apply active mode then Start
    }
    if (status == kCreated || status == kStopped) return Action::Start;
    return Action::KeepRunning;
}

}  // namespace ble_watcher
