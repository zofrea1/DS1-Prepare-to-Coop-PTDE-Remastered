// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
//
// The first start (src/shared/saveimport.h, importbox.h), with made-up saves in a folder of the test's own and the game's own
// test of a save (savewhole::whole): which files lead to which question, the copy and all the ways it can fail, and the box itself
// by keyboard, touch and controller, in every language and on small and large screens. The box is shown on a desktop of its own that
// nobody sees, so that the test takes no window's focus. Exit code 0 when all pass.
//
//   saveimport_test.exe FOLDER [PICTURES]     PICTURES: each box as a .bmp there
#include "lang.h"
#include "shared/importbox.h"
#include "shared/savewhole.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <wincrypt.h>
#include <xinput.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <algorithm>
#include <functional>
#include <string>
#include <thread>
#include <vector>

// The copy, with Windows' write replaced where a test wants it to fail.
namespace {
enum class Disk { good, full, short_write, flips, taken };
Disk g_disk = Disk::good;
std::wstring g_take;  // Disk::taken: a file that appears under the co-op's name while the copy is being written
BOOL test_write(HANDLE f, LPCVOID data, DWORD size, LPDWORD put, LPOVERLAPPED o) {
    if (g_disk == Disk::full || g_disk == Disk::short_write) {
        WriteFile(f, data, size / 2, put, o);
        SetLastError(ERROR_DISK_FULL);
        return g_disk == Disk::short_write;
    }
    if (g_disk == Disk::flips) {
        std::vector<uint8_t> other(static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + size);
        other[size / 3] ^= 8;
        return WriteFile(f, other.data(), size, put, o);
    }
    if (g_disk == Disk::taken) {
        const HANDLE t = CreateFileW(g_take.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, 0, nullptr);
        DWORD n = 0;
        WriteFile(t, "game", 4, &n, nullptr);
        CloseHandle(t);
    }
    return WriteFile(f, data, size, put, o);
}
}  // namespace
#define WriteFile test_write
#include "shared/saveimport.cpp"
#undef WriteFile

void log_write(const char*, const char*, ...) {}
extern const LangBlob kCoopLang[];

std::atomic<WORD> g_pad{0};
RECT g_screen{};
WORD importbox_test_pad() { return g_pad; }
void importbox_test_screen(RECT* work) {
    if (g_screen.right) *work = g_screen;
}

namespace {

using importbox::Answer;
using saveimport::Kind;
using saveimport::Save;
using Bytes = std::vector<uint8_t>;

int g_failed = 0, g_done = 0;
std::wstring g_dir;
saveimport::Place g_place;

void check(bool ok, const std::string& what) {
    ++g_done;
    g_failed += !ok;
    if (!ok) std::printf("FAILED  %s\n", what.c_str());
}

// A save as the game writes it: "BND4", its entries' headers, and each entry behind its MD5.
Bytes make_save(uint8_t seed) {
    constexpr uint32_t kEntries = 11, kPart = 0x4010;
    Bytes f(0x40 + kEntries * 0x20 + kEntries * kPart);
    const auto put = [&f](size_t at, auto v) { std::memcpy(&f[at], &v, sizeof(v)); };
    std::memcpy(&f[0], "BND4", 4);
    put(0x0C, kEntries);
    put(0x20, uint64_t{0x20});
    HCRYPTPROV p = 0;
    CryptAcquireContextW(&p, nullptr, nullptr, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT | CRYPT_SILENT);
    for (uint32_t i = 0; i < kEntries; ++i) {
        const uint32_t at = 0x40 + kEntries * 0x20 + i * kPart;
        put(0x40 + i * 0x20 + 8, uint64_t{kPart});
        put(0x40 + i * 0x20 + 0x10, at);
        for (uint32_t k = 16; k < kPart; ++k) f[at + k] = static_cast<uint8_t>(seed + i * 7 + k * 31);
        HCRYPTHASH h = 0;
        DWORD n = 16;
        CryptCreateHash(p, CALG_MD5, 0, 0, &h);
        CryptHashData(h, &f[at + 16], kPart - 16, 0);
        CryptGetHashParam(h, HP_HASHVAL, &f[at], &n, 0);
        CryptDestroyHash(h);
    }
    CryptReleaseContext(p, 0);
    return f;
}

std::wstring path(const wchar_t* ending) { return g_dir + L"\\DRAKS0005." + ending; }
void put(const wchar_t* ending, const Bytes& b, DWORD marks = FILE_ATTRIBUTE_NORMAL) {
    const HANDLE f = CreateFileW(path(ending).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD n = 0;
    WriteFile(f, b.data(), static_cast<DWORD>(b.size()), &n, nullptr);
    CloseHandle(f);
    SetFileAttributesW(path(ending).c_str(), marks);
}
Bytes get(const wchar_t* ending) {
    Bytes b;
    DWORD error = 0;
    return saveimport::read(path(ending), &b, &error) ? b : Bytes{};
}
bool is(const wchar_t* ending) { return GetFileAttributesW(path(ending).c_str()) != INVALID_FILE_ATTRIBUTES; }
int files() {
    WIN32_FIND_DATAW f{};
    const HANDLE h = FindFirstFileW((g_dir + L"\\*").c_str(), &f);
    int n = 0;
    do n += !(f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY);
    while (FindNextFileW(h, &f));
    FindClose(h);
    return n;
}
void clear() {
    WIN32_FIND_DATAW f{};
    const HANDLE h = FindFirstFileW((g_dir + L"\\DRAKS0005.*").c_str(), &f);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        const std::wstring p = g_dir + L"\\" + f.cFileName;
        SetFileAttributesW(p.c_str(), FILE_ATTRIBUTE_NORMAL);
        if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) RemoveDirectoryW(p.c_str()); else DeleteFileW(p.c_str());
    } while (FindNextFileW(h, &f));
    FindClose(h);
}

const Bytes kNormalSave = make_save(1), kSeamlessSave = make_save(90);
Bytes torn(Bytes b) { return b.resize(b.size() * 2 / 3), b; }
Bytes flipped(Bytes b) { return b[b.size() - 100] ^= 1, b; }

saveimport::Found look() { return saveimport::look(g_place, &savewhole::whole); }
bool copy(Kind k, std::string* why = nullptr) {
    std::string unused;
    return saveimport::copy(g_place, k, &savewhole::whole, why ? why : &unused);
}

void which_question() {
    struct Case {
        const char* what;
        const Bytes *normal, *seamless;
        Save want_normal, want_seamless;
        bool ask;
    };
    const Bytes empty, cut = torn(kNormalSave), bad = flipped(kSeamlessSave), text(5000, 'x');
    const Case cases[] = {
        {"nothing there", nullptr, nullptr, Save::none, Save::none, false},
        {"the normal save alone", &kNormalSave, nullptr, Save::whole, Save::none, true},
        {"Seamless Co-op's alone", nullptr, &kSeamlessSave, Save::none, Save::whole, true},
        {"both", &kNormalSave, &kSeamlessSave, Save::whole, Save::whole, true},
        {"a torn normal save", &cut, nullptr, Save::unusable, Save::none, false},
        {"a torn normal save beside Seamless Co-op's", &cut, &kSeamlessSave, Save::unusable, Save::whole, true},
        {"a wrong checksum in Seamless Co-op's", &kNormalSave, &bad, Save::whole, Save::unusable, true},
        {"both damaged", &cut, &bad, Save::unusable, Save::unusable, false},
        {"empty files", &empty, &empty, Save::unusable, Save::unusable, false},
        {"no save files at all", &text, &text, Save::unusable, Save::unusable, false},
    };
    for (const Case& c : cases) {
        clear();
        if (c.normal) put(L"sl2", *c.normal);
        if (c.seamless) put(L"co2", *c.seamless);
        const saveimport::Found f = look();
        check(!f.own && f.normal == c.want_normal && f.seamless == c.want_seamless && f.ask() == c.ask, c.what);
        check(f.normal_why.empty() == (f.normal != Save::unusable) && f.seamless_why.empty() == (f.seamless != Save::unusable),
              std::string(c.what) + ": why a save cannot be used");
    }
    // Any save of the co-op's: no question, whatever state it is in, and no copy over it.
    for (const wchar_t* own : {L"ptc", L"ptc.bak", L"ptc.copy1", L"ptc.copy3", L"ptc.copy12"}) {
        clear();
        put(L"sl2", kNormalSave);
        put(L"co2", kSeamlessSave);
        put(own, empty);
        const saveimport::Found f = look();
        check(f.own && !f.ask(), "a save of the co-op's is there: no question");
        check(!copy(Kind::normal) && get(own).empty() && files() == 3, "... and nothing is written");
    }
    // What is no save of the co-op's: another slot's, a copy cut short by a power cut, another mod's.
    for (const wchar_t* other : {L"ptc.import", L"ptc.copy.new", L"ptc.copyright", L"pt", L"sl2.bak", L"co2.bak"}) {
        clear();
        put(L"sl2", kNormalSave);
        put(other, empty);
        check(look().ask(), "another file of a like name does not stand in the way");
        check(copy(Kind::normal) && get(L"ptc") == kNormalSave, "... nor of the copy");
    }
    clear();
    CreateDirectoryW(path(L"ptc").c_str(), nullptr);
    put(L"sl2", kNormalSave);
    check(look().own && !copy(Kind::normal), "something else under the co-op's name: left alone");
    clear();
    saveimport::Place gone = g_place;
    gone.folder += L"\\not there";
    check(!saveimport::look(gone, &savewhole::whole).ask(), "no folder: no question");
    // Held by another program: it is there, and cannot be used.
    put(L"sl2", kNormalSave);
    const HANDLE held = CreateFileW(path(L"sl2").c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    check(look().normal == Save::unusable && !copy(Kind::normal) && files() == 1, "a save another program holds");
    CloseHandle(held);
}

void the_copy() {
    for (const Kind k : {Kind::normal, Kind::seamless}) {
        clear();
        put(L"sl2", kNormalSave, FILE_ATTRIBUTE_READONLY);
        put(L"co2", kSeamlessSave, FILE_ATTRIBUTE_READONLY);
        check(copy(k) && get(L"ptc") == (k == Kind::normal ? kNormalSave : kSeamlessSave), "the copy is the save that was asked for");
        check(get(L"sl2") == kNormalSave && get(L"co2") == kSeamlessSave && files() == 3, "both of the player's saves are as they were");
        check((GetFileAttributesW(path(L"ptc").c_str()) & FILE_ATTRIBUTE_READONLY) == 0, "a read-only save's copy can be written");
        check((GetFileAttributesW(path(L"sl2").c_str()) & FILE_ATTRIBUTE_READONLY) != 0, "... and the save keeps its mark");
        check(!look().ask(), "the question does not come again");
    }
    const auto fails = [](Disk d, const char* what) {
        clear();
        put(L"sl2", kNormalSave);
        g_disk = d;
        g_take = path(L"ptc");
        std::string why;
        const bool made = copy(Kind::normal, &why);
        g_disk = Disk::good;
        check(!made && !why.empty() && get(L"sl2") == kNormalSave, what);
        check(why.find(':') == std::string::npos && why.find('\\') == std::string::npos, "... the reason names no path: " + why);
    };
    fails(Disk::full, "a full disk");
    check(files() == 1 && look().ask(), "... nothing is left behind, and the question stands");
    fails(Disk::short_write, "a write cut short");
    check(files() == 1, "... nothing is left behind");
    fails(Disk::flips, "a disk that keeps something else");
    check(files() == 1, "... nothing is left behind");
    fails(Disk::taken, "the game has made its save in the meantime");
    check(files() == 2 && get(L"ptc").size() == 4, "... and it is not written over");
    clear();
    put(L"sl2", torn(kNormalSave));
    check(!copy(Kind::normal) && files() == 1, "a torn save is not copied");
    check(!copy(Kind::seamless) && files() == 1, "nor one that is not there");
    clear();
    put(L"sl2", kNormalSave);
    for (const wchar_t* e : {L"", L"sl2", L"SL2", L"co2"}) {
        saveimport::Place p = g_place;
        p.own = e;
        std::string why;
        check(!saveimport::look(p, &savewhole::whole).ask(), "a co-op that plays in one of them: no question");
        check(!saveimport::copy(p, Kind::seamless, &savewhole::whole, &why) && !saveimport::copy(p, Kind::normal, &savewhole::whole, &why) &&
              get(L"sl2") == kNormalSave && files() == 1, "never towards the player's own saves");
    }
    CreateDirectoryW(path(L"ptc.import").c_str(), nullptr);
    check(!copy(Kind::normal) && !is(L"ptc"), "no place for the copy to be written");
    clear();
}

// ---------------------------------------------------------------- the box
HWND focus_of(HWND box) {
    GUITHREADINFO g{};
    g.cbSize = sizeof(g);
    GetGUIThreadInfo(GetWindowThreadProcessId(box, nullptr), &g);
    return g.hwndFocus;
}
// Waits for `done`, or `ms`: what passes a test is seen at once, so a long limit costs nothing on a PC that is not busy.
template <class F>
bool wait_for(ULONGLONG ms, F done) {
    const ULONGLONG end = GetTickCount64() + ms;
    while (!done()) {
        if (GetTickCount64() >= end) return false;
        Sleep(10);
    }
    return true;
}
// This process's box alone: another copy of the test, or a game, can have one of the same name.
HWND find_box() {
    HWND box = nullptr;
    wait_for(30000, [&box] {
        EnumWindows([](HWND w, LPARAM out) -> BOOL {
            DWORD pid = 0;
            wchar_t name[8] = L"", title[32] = L"";
            GetWindowThreadProcessId(w, &pid);
            if (pid != GetCurrentProcessId() || !IsWindowVisible(w)) return TRUE;
            GetClassNameW(w, name, 8);
            GetWindowTextW(w, title, 32);
            if (std::wcscmp(name, L"#32770") != 0 || std::wcscmp(title, L"Prepare to Co-op") != 0) return TRUE;
            if (!focus_of(w) || focus_of(w) == w) return TRUE;  // (its first button gets the focus)
            *reinterpret_cast<HWND*>(out) = w;
            return FALSE;
        }, reinterpret_cast<LPARAM>(&box));
        return box != nullptr;
    });
    return box;
}
int focus_id(HWND box) { return GetDlgCtrlID(focus_of(box)); }
void key(HWND box, WPARAM vk) {
    const HWND at = focus_of(box);
    PostMessageW(at, WM_KEYDOWN, vk, 1);
    PostMessageW(at, WM_KEYUP, vk, static_cast<LPARAM>(0xC0000001));
    wait_for(3000, [&] { return !IsWindow(box) || focus_of(box) != at; });
}
void pad(HWND box, WORD buttons) {
    const HWND at = focus_of(box);
    g_pad = buttons;
    wait_for(1500, [&] { return !IsWindow(box) || focus_of(box) != at; });
    g_pad = 0;
    Sleep(500);
}

// Shows the box, lets `act` handle it, and gives the answer. The box is closed after half a minute if `act` did not.
Answer show(Save normal, Save seamless, const std::function<void(HWND)>& act, bool failed = false) {
    importbox::Question q;
    q.normal = normal;
    q.seamless = seamless;
    q.file = L"DRAKS0005.ptc";
    q.failed = failed;
    std::thread hand([&act] {
        const HWND box = find_box();
        check(box != nullptr, "the box is shown");
        if (!box) return;
        act(box);
        wait_for(30000, [box] { return !IsWindow(box); });
        if (IsWindow(box)) check(false, "the box went with the answer"), PostMessageW(box, WM_CLOSE, 0, 0);
    });
    const Answer a = importbox::ask(q);
    hand.join();
    return a;
}

void the_box() {
    const auto enabled = [](HWND box, int id) { return IsWindowEnabled(GetDlgItem(box, id)) != 0; };
    const Save w = Save::whole, n = Save::none, u = Save::unusable;
    check(show(w, w, [&](HWND b) {
              check(enabled(b, 101) && enabled(b, 102) && enabled(b, 103) && focus_id(b) == 101, "both there: three choices, the first is chosen (" + std::to_string(focus_id(b)) + ")");
              key(b, VK_RETURN);
          }) == Answer::normal, "Enter: the normal characters");
    check(show(w, w, [&](HWND b) { key(b, VK_DOWN), key(b, VK_RETURN); }) == Answer::seamless, "down, Enter: Seamless Co-op's");
    check(show(w, w, [&](HWND b) { key(b, VK_DOWN), key(b, VK_DOWN), key(b, VK_SPACE); }) == Answer::fresh, "down twice, Space: a fresh start");
    check(show(w, w, [&](HWND b) { key(b, VK_TAB), check(focus_id(b) == 102, "Tab (" + std::to_string(focus_id(b)) + ")"), key(b, VK_RETURN); }) == Answer::seamless, "Tab, Enter");
    check(show(w, w, [&](HWND b) { key(b, VK_DOWN), key(b, VK_UP), key(b, VK_RETURN); }) == Answer::normal, "down, up, Enter");
    check(show(w, w, [&](HWND b) { key(b, VK_ESCAPE); }) == Answer::fresh, "Esc: a fresh start");
    check(show(w, w, [&](HWND b) { PostMessageW(b, WM_CLOSE, 0, 0); }) == Answer::fresh, "the window closed: a fresh start");
    check(show(w, w, [&](HWND b) { PostMessageW(b, WM_SYSCOMMAND, SC_CLOSE, 0); }) == Answer::fresh, "Alt+F4: a fresh start");
    check(show(w, w, [&](HWND b) {
              const HWND t = GetDlgItem(b, 102);
              PostMessageW(t, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(20, 20));
              PostMessageW(t, WM_LBUTTONUP, 0, MAKELPARAM(20, 20));
          }) == Answer::seamless, "a tap on the second");
    check(show(n, w, [&](HWND b) {
              check(!enabled(b, 101) && enabled(b, 102) && focus_id(b) == 102, "no normal save: its choice is off, Seamless Co-op's is chosen");
              std::string way;
              for (WPARAM k : {VK_UP, VK_UP, VK_DOWN, VK_DOWN}) key(b, k), way += std::to_string(focus_id(b)) + " ";
              check(way.find("101") == std::string::npos && way.find("103") != std::string::npos, "the arrows walk past what is off (" + way + ")");
              SendMessageW(b, WM_COMMAND, IDCANCEL, 0);
          }) == Answer::fresh, "... and it can be left");
    check(show(w, n, [&](HWND b) {
              check(enabled(b, 101) && !enabled(b, 102), "no Seamless Co-op save: its choice is off");
              key(b, VK_DOWN);
              check(focus_id(b) == 103, "the arrow passes over it (" + std::to_string(focus_id(b)) + ")");
              key(b, VK_RETURN);
          }) == Answer::fresh, "... to the fresh start");
    check(show(u, w, [&](HWND b) { check(!enabled(b, 101), "a damaged save's choice is off"), key(b, VK_RETURN); }) == Answer::seamless, "... the other can be taken");
    // A controller: what is held as the box comes up does nothing until it is let go.
    g_pad = XINPUT_GAMEPAD_A;
    check(show(w, w, [&](HWND b) {
              Sleep(300);
              check(IsWindow(b) != 0, "A held since the start chooses nothing");
              g_pad = 0;
              Sleep(500);
              pad(b, XINPUT_GAMEPAD_DPAD_DOWN);
              check(focus_id(b) == 102, "D-pad down (" + std::to_string(focus_id(b)) + ")");
              pad(b, XINPUT_GAMEPAD_B);
              check(IsWindow(b) != 0, "B does nothing");
              pad(b, XINPUT_GAMEPAD_A);
          }) == Answer::seamless, "A chooses");
    check(show(w, n, [&](HWND b) {
              Sleep(500);  // (what is held as the box comes up does not count)
              pad(b, XINPUT_GAMEPAD_DPAD_DOWN);
              check(focus_id(b) == 103, "the controller passes over what is off (" + std::to_string(focus_id(b)) + ")");
              pad(b, XINPUT_GAMEPAD_A);
          }) == Answer::fresh, "... and A there starts fresh");
}

bool picture(HWND box, const std::wstring& file) {
    RECT r{};
    GetWindowRect(box, &r);
    const int w = r.right - r.left, h = r.bottom - r.top;
    const HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen);
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void* bits = nullptr;
    const HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    const HGDIOBJ old = SelectObject(dc, bmp);
    const bool ok = PrintWindow(box, dc, 0) != 0;
    GdiFlush();
    const DWORD size = static_cast<DWORD>(w * h * 4);
    BITMAPFILEHEADER head{0x4D42, 54 + size, 0, 0, 54};
    const HANDLE f = CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    DWORD n = 0;
    WriteFile(f, &head, 14, &n, nullptr);
    WriteFile(f, &bi.bmiHeader, 40, &n, nullptr);
    WriteFile(f, bits, size, &n, nullptr);
    CloseHandle(f);
    SelectObject(dc, old);
    DeleteObject(bmp);
    DeleteDC(dc);
    ReleaseDC(nullptr, screen);
    return ok;
}

// Every language on a Steam Deck's screen, a common one and a large one, with the most text the box can have.
void languages(const std::wstring& pictures) {
    lang_register(kCoopLang);
    const struct { const wchar_t* name; int w, h; } screens[] = {{L"deck", 1280, 800}, {L"small", 1024, 600}, {L"uhd", 3840, 2160}};
    for (const char* code : {"en", "fr", "de", "it", "es", "es-419", "pt-BR", "pl", "ru", "ja", "ko", "zh-TW", "zh-CN"}) {
        lang_set(code, L"");
        for (const auto& s : screens) {
            g_screen = {0, 0, s.w, s.h};
            const std::string what = std::string(code) + " on " + std::to_string(s.w) + " x " + std::to_string(s.h);
            show(Save::unusable, Save::whole, [&](HWND b) {
                RECT r{};
                GetWindowRect(b, &r);
                check(r.right - r.left <= s.w && r.bottom - r.top <= s.h, what + ": the box fits");
                GetClientRect(b, &r);
                const RECT all = r;
                int last = 0;
                std::vector<RECT> parts;
                for (HWND c = GetWindow(b, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT)) {
                    RECT p{};
                    GetWindowRect(c, &p);
                    MapWindowPoints(nullptr, b, reinterpret_cast<POINT*>(&p), 2);
                    parts.push_back(p);
                }
                std::sort(parts.begin(), parts.end(), [](const RECT& x, const RECT& y) { return x.top < y.top; });
                for (const RECT& p : parts) {
                    check(p.top >= last && p.bottom <= all.bottom && p.right <= all.right, what + ": the parts stand below each other");
                    last = p.bottom;
                }
                RECT t{};
                GetWindowRect(GetDlgItem(b, 103), &t);
                check(t.bottom - t.top >= 32, what + ": a button is large enough for a finger");
                Sleep(200);  // (painted once)
                if (!pictures.empty()) picture(b, pictures + L"\\" + std::wstring(code, code + std::strlen(code)) + L"-" + s.name + L".bmp");
                PostMessageW(b, WM_CLOSE, 0, 0);
            }, true);
        }
    }
    g_screen = {};
    lang_set("en", L"");
    if (pictures.empty()) return;
    show(Save::whole, Save::none, [&](HWND b) { picture(b, pictures + L"\\first.bmp"), PostMessageW(b, WM_CLOSE, 0, 0); });
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) return 2;
    // Again, on a desktop of its own.
    if (GetEnvironmentVariableW(L"SAVEIMPORT_TEST_CHILD", nullptr, 0) == 0) {
        SetEnvironmentVariableW(L"SAVEIMPORT_TEST_CHILD", L"1");
        wchar_t desktop[48];
        swprintf_s(desktop, L"ptc-saveimport-test-%lu", GetCurrentProcessId());
        const HDESK d = CreateDesktopW(desktop, nullptr, nullptr, 0, GENERIC_ALL, nullptr);
        if (!d) return std::printf("no desktop for the box (error %lu)\n", GetLastError()), 1;
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        si.lpDesktop = desktop;
        PROCESS_INFORMATION pi{};
        std::wstring line = GetCommandLineW();
        if (!CreateProcessW(nullptr, &line[0], nullptr, nullptr, TRUE, 0, nullptr, nullptr, &si, &pi)) return 1;
        WaitForSingleObject(pi.hProcess, INFINITE);
        DWORD code = 1;
        GetExitCodeProcess(pi.hProcess, &code);
        CloseDesktop(d);
        return static_cast<int>(code);
    }
    g_dir = argv[1];
    CreateDirectoryW(g_dir.c_str(), nullptr);
    g_place = {g_dir, L"DRAKS0005", L"ptc"};
    which_question();
    the_copy();
    the_box();
    if (argc > 2) languages(argv[2]);
    std::printf("%s: %d checks, %d failed\n", g_failed ? "FAILED" : "PASSED", g_done, g_failed);
    return g_failed ? 1 : 0;
}
