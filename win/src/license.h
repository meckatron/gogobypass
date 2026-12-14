#pragma once
#include <string>

namespace lic {

// 16 hex chars derived from MachineGuid + system volume serial
std::wstring MachineId();
std::wstring MachineIdShort();   // first 8 chars, for display

// full key check: format, signature, machine binding, expiry
bool Validate(const std::wstring& key, std::wstring* why);
bool ExpiryText(const std::wstring& key, std::wstring& out);  // "lifetime" / "expires 2027-03-01"

bool Remembered(std::wstring& key);          // stored + still valid
void Store(const std::wstring& key, bool remember);
void Forget();

}  // namespace lic
