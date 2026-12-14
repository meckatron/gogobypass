#pragma once
#include <string>

namespace lic {

enum class State { Valid, Grace, Expired, Stale, Invalid };

// build date of this binary as days since 2024-01-01 (compile-time constant)
int BuildDays();

// 16 hex chars derived from MachineGuid + system volume serial
std::wstring MachineId();
std::wstring MachineIdShort();   // first 8 chars, for display

// full key check: format, signature, machine binding, expiry (+3 day grace)
State Check(const std::wstring& key, int* daysLeft, std::wstring* why);
bool Validate(const std::wstring& key, std::wstring* why);   // Valid or Grace
bool ExpiryText(const std::wstring& key, std::wstring& out);  // "lifetime" / "expires 2027-03-01"
bool UpdatesText(const std::wstring& key, std::wstring& out);  // "lifetime" / "updates until 2027-03-01"

bool Remembered(std::wstring& key);          // stored + still valid
void Store(const std::wstring& key, bool remember);
void Forget();

constexpr int kGraceDays = 3;

}  // namespace lic
