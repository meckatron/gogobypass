#include "license.h"
#include "license_pub.inc"
#include "log.h"
#include "util.h"
#include <bcrypt.h>
#include <fstream>
#include <cstring>

#pragma comment(lib, "bcrypt.lib")

namespace lic {
namespace {

constexpr wchar_t kEpoch[] = L"2024-01-01";

bool Sha256(const void* data, size_t len, unsigned char out[32]) {
    BCRYPT_ALG_HANDLE alg = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) return false;
    DWORD objLen = 0;
    BCryptGetProperty(alg, BCRYPT_OBJECT_LENGTH, reinterpret_cast<PUCHAR>(&objLen), sizeof objLen, &objLen, 0);
    unsigned char obj[512];
    BCRYPT_HASH_HANDLE h = nullptr;
    bool ok = BCryptCreateHash(alg, &h, obj, sizeof obj, nullptr, 0, 0) == 0 &&
              BCryptHashData(h, const_cast<PUCHAR>(static_cast<const UCHAR*>(data)), static_cast<ULONG>(len), 0) == 0 &&
              BCryptFinishHash(h, out, 32, 0) == 0;
    if (h) BCryptDestroyHash(h);
    BCryptCloseAlgorithmProvider(alg, 0);
    return ok;
}

int B64Val(wchar_t c) {
    if (c >= L'A' && c <= L'Z') return c - L'A';
    if (c >= L'a' && c <= L'z') return c - L'a' + 26;
    if (c >= L'0' && c <= L'9') return c - L'0' + 52;
    if (c == L'-') return 62;
    if (c == L'_') return 63;
    return -1;
}

bool UnB64(const std::wstring& in, std::string& out) {
    out.clear();
    int buf = 0, bits = 0;
    for (wchar_t c : in) {
        const int v = B64Val(c);
        if (v < 0) return false;
        buf = (buf << 6) | v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<char>((buf >> bits) & 0xff));
        }
    }
    return true;
}

bool VerifySig(const std::string& payload, const std::string& sig) {
    if (sig.size() != 64) return false;
    BCRYPT_ALG_HANDLE alg = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_ECDSA_P256_ALGORITHM, nullptr, 0) != 0) return false;
    // BCRYPT_ECCKEY_BLOB: magic, cbKey, X[32], Y[32]
    struct Blob {
        BCRYPT_ECCKEY_BLOB hdr;
        unsigned char xy[64];
    } blob{};
    blob.hdr.dwMagic = BCRYPT_ECDSA_PUBLIC_P256_MAGIC;
    blob.hdr.cbKey = 32;
    for (int i = 0; i < 64; ++i) blob.xy[i] = kPub[i];
    BCRYPT_KEY_HANDLE key = nullptr;
    bool ok = false;
    const NTSTATUS imp = BCryptImportKeyPair(alg, nullptr, BCRYPT_ECCPUBLIC_BLOB, &key,
                                             reinterpret_cast<PUCHAR>(&blob), sizeof blob, 0);
    if (imp == 0) {
        unsigned char hash[32];
        std::string signedBuf = "GGB1" + payload;
        if (Sha256(signedBuf.data(), signedBuf.size(), hash)) {
            const NTSTATUS v = BCryptVerifySignature(key, nullptr, hash, 32,
                                                     reinterpret_cast<PUCHAR>(const_cast<char*>(sig.data())),
                                                     static_cast<ULONG>(sig.size()), 0);
            ok = v == 0;
            if (!ok) logx::Fmt(L"licence: verify status=0x%lx", static_cast<unsigned long>(v));
        } else {
            logx::Line(L"licence: hash failed");
        }
        BCryptDestroyKey(key);
    } else {
        logx::Fmt(L"licence: import status=0x%lx", static_cast<unsigned long>(imp));
    }
    BCryptCloseAlgorithmProvider(alg, 0);
    return ok;
}

std::wstring KeyFile() { return u::JoinPath(u::DataDir(), L"license.txt"); }

int DaysFromYmd(int y, int m, int d) {
    SYSTEMTIME st{};
    st.wYear = static_cast<WORD>(y);
    st.wMonth = static_cast<WORD>(m);
    st.wDay = static_cast<WORD>(d);
    FILETIME ft{};
    ::SystemTimeToFileTime(&st, &ft);
    ULARGE_INTEGER li{};
    li.LowPart = ft.dwLowDateTime;
    li.HighPart = ft.dwHighDateTime;
    return static_cast<int>(li.QuadPart / 864000000000LL) - 154497;
}

void SplitDate(const char* s, int& y, int& m, int& d) {
    // __DATE__ is "Mmm dd yyyy" with a space-padded day
    static const char* const kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                          "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    m = 1;
    for (int i = 0; i < 12; ++i) {
        if (s[0] == kMonths[i][0] && s[1] == kMonths[i][1] && s[2] == kMonths[i][2]) {
            m = i + 1;
            break;
        }
    }
    d = (s[4] == ' ' ? 0 : (s[4] - '0') * 10) + (s[5] - '0');
    y = (s[7] - '0') * 1000 + (s[8] - '0') * 100 + (s[9] - '0') * 10 + (s[10] - '0');
}

}  // namespace

std::wstring MachineId() {
    wchar_t guid[128]{};
    DWORD cb = sizeof guid;
    ::RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Cryptography", L"MachineGuid",
                   RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY, nullptr, guid, &cb);
    DWORD serial = 0;
    ::GetVolumeInformationW(L"C:\\", nullptr, 0, &serial, nullptr, nullptr, nullptr, 0);
    std::string buf = u::Narrow(guid);
    buf += ':';
    for (int i = 0; i < 4; ++i) buf.push_back(static_cast<char>((serial >> (i * 8)) & 0xff));
    unsigned char h[32];
    if (!Sha256(buf.data(), buf.size(), h)) return L"";
    wchar_t out[17]{};
    for (int i = 0; i < 8; ++i) swprintf_s(out + i * 2, 3, L"%02x", h[i]);
    return out;
}

std::wstring MachineIdShort() {
    const std::wstring id = MachineId();
    return id.size() >= 8 ? id.substr(0, 8) : id;
}

lic::State Check(const std::wstring& key, int* daysLeft, std::wstring* why) {
    auto bad = [&](const wchar_t* r) {
        if (why) *why = r;
        return lic::State::Invalid;
    };
    const size_t a = key.find(L'.');
    const size_t b = key.find(L'.', a + 1);
    if (a == std::wstring::npos || b == std::wstring::npos) return bad(L"not a licence key");
    if (key.substr(0, a) != L"GGB1") return bad(L"unknown key version");

    std::string payload, sig;
    if (!UnB64(key.substr(a + 1, b - a - 1), payload)) return bad(L"payload not base64");
    if (!UnB64(key.substr(b + 1), sig)) return bad(L"signature not base64");
    if (payload.size() < 18) return bad(L"payload too short");
    if (!VerifySig(payload, sig)) return bad(L"signature does not match");

    const std::wstring me = MachineId();
    std::string mine;
    for (size_t i = 0; i + 1 < me.size(); i += 2) {
        mine.push_back(static_cast<char>(std::stoi(me.substr(i, 2), nullptr, 16)));
    }
    if (mine.size() != 8 || std::memcmp(mine.data(), payload.data() + 1, 8) != 0)
        return bad(L"key belongs to another machine");

    const auto expiry = static_cast<unsigned>(static_cast<unsigned char>(payload[9])) |
                        static_cast<unsigned>(static_cast<unsigned char>(payload[10])) << 8 |
                        static_cast<unsigned>(static_cast<unsigned char>(payload[11])) << 16 |
                        static_cast<unsigned>(static_cast<unsigned char>(payload[12])) << 24;
    const auto updates = static_cast<unsigned>(static_cast<unsigned char>(payload[14])) |
                         static_cast<unsigned>(static_cast<unsigned char>(payload[15])) << 8 |
                         static_cast<unsigned>(static_cast<unsigned char>(payload[16])) << 16 |
                         static_cast<unsigned>(static_cast<unsigned char>(payload[17])) << 24;
    if (why) why->clear();
    if (updates != 0xffffffffu && BuildDays() > static_cast<int>(updates)) {
        if (why) *why = L"this build is newer than the licence covers - renew to update";
        if (daysLeft) *daysLeft = 0;
        return lic::State::Stale;
    }
    if (expiry == 0xffffffffu) {
        if (daysLeft) *daysLeft = -1;  // lifetime
        return lic::State::Valid;
    }

    SYSTEMTIME st{};
    ::GetSystemTime(&st);
    FILETIME ft{};
    ::SystemTimeToFileTime(&st, &ft);
    ULARGE_INTEGER li{};
    li.LowPart = ft.dwLowDateTime;
    li.HighPart = ft.dwHighDateTime;
    const long long days = static_cast<long long>(li.QuadPart / 864000000000LL) - 154497;
    const long long left = static_cast<long long>(expiry) - days;
    if (daysLeft) *daysLeft = static_cast<int>(left);
    if (left >= 0) return lic::State::Valid;
    if (left >= -kGraceDays) {
        if (why) *why = L"licence expired, grace period";
        return lic::State::Grace;
    }
    if (why) *why = L"licence expired";
    return lic::State::Expired;
}

int BuildDays() {
    int y = 0, m = 0, d = 0;
    SplitDate(__DATE__, y, m, d);
    return DaysFromYmd(y, m, d);
}

bool Validate(const std::wstring& key, std::wstring* why) {
    const lic::State s = Check(key, nullptr, why);
    return s == lic::State::Valid || s == lic::State::Grace;
}

bool ExpiryText(const std::wstring& key, std::wstring& out) {
    const size_t a = key.find(L'.');
    const size_t b = key.find(L'.', a + 1);
    if (a == std::wstring::npos || b == std::wstring::npos) return false;
    std::string payload;
    if (!UnB64(key.substr(a + 1, b - a - 1), payload) || payload.size() < 14) return false;
    const auto expiry = static_cast<unsigned>(static_cast<unsigned char>(payload[9])) |
                        static_cast<unsigned>(static_cast<unsigned char>(payload[10])) << 8 |
                        static_cast<unsigned>(static_cast<unsigned char>(payload[11])) << 16 |
                        static_cast<unsigned>(static_cast<unsigned char>(payload[12])) << 24;
    if (expiry == 0xffffffffu) {
        out = L"lifetime";
        return true;
    }
    FILETIME ft{};
    ULARGE_INTEGER li{};
    li.QuadPart = (static_cast<long long>(expiry) + 154497) * 864000000000LL;
    ft.dwLowDateTime = li.LowPart;
    ft.dwHighDateTime = li.HighPart;
    SYSTEMTIME st{};
    if (!::FileTimeToSystemTime(&ft, &st)) return false;
    wchar_t buf[32]{};
    swprintf_s(buf, L"expires %04u-%02u-%02u", st.wYear, st.wMonth, st.wDay);
    out = buf;
    return true;
}

bool UpdatesText(const std::wstring& key, std::wstring& out) {
    const size_t a = key.find(L'.');
    const size_t b = key.find(L'.', a + 1);
    if (a == std::wstring::npos || b == std::wstring::npos) return false;
    std::string payload;
    if (!UnB64(key.substr(a + 1, b - a - 1), payload) || payload.size() < 18) return false;
    const auto updates = static_cast<unsigned>(static_cast<unsigned char>(payload[14])) |
                         static_cast<unsigned>(static_cast<unsigned char>(payload[15])) << 8 |
                         static_cast<unsigned>(static_cast<unsigned char>(payload[16])) << 16 |
                         static_cast<unsigned>(static_cast<unsigned char>(payload[17])) << 24;
    if (updates == 0xffffffffu) {
        out = L"lifetime";
        return true;
    }
    FILETIME ft{};
    ULARGE_INTEGER li{};
    li.QuadPart = (static_cast<long long>(updates) + 154497) * 864000000000LL;
    ft.dwLowDateTime = li.LowPart;
    ft.dwHighDateTime = li.HighPart;
    SYSTEMTIME st{};
    if (!::FileTimeToSystemTime(&ft, &st)) return false;
    wchar_t buf[32]{};
    swprintf_s(buf, L"updates until %04u-%02u-%02u", st.wYear, st.wMonth, st.wDay);
    out = buf;
    return true;
}

bool Remembered(std::wstring& key) {
    std::wifstream f(KeyFile());
    if (!f) return false;
    std::wstring line;
    std::getline(f, line);
    if (!line.empty() && line.back() == L'\r') line.pop_back();
    if (line.empty()) return false;
    std::wstring why;
    if (Check(line, nullptr, &why) == State::Invalid) {
        logx::Fmt(L"licence: stored key rejected (%s)", why.c_str());
        return false;
    }
    key = line;
    return true;
}

void Store(const std::wstring& key, bool remember) {
    if (!remember) {
        ::DeleteFileW(KeyFile().c_str());
        return;
    }
    std::wofstream f(KeyFile(), std::ios::trunc);
    f << key << L"\n";
}

void Forget() { ::DeleteFileW(KeyFile().c_str()); }

}  // namespace lic
