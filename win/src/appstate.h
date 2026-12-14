#pragma once
#include "modes.h"
#include <string>
#include <vector>

// thin bridge between the UI and the running instance
namespace app {

ModeKind GetMode();
void SetMode(ModeKind m);
bool LdbPresent();
bool Away();
bool Running();
std::wstring ConfigPath();
std::vector<std::wstring> AllowList();
bool AnyAllowed();
void SetAnyAllowed(bool on);
bool TightEnabled();
void SetTight(bool on);
bool PayloadLoaded();
bool InjectNow();
bool SaveAllow(const std::vector<std::wstring>& list);
void RequestStop();

}  // namespace app
