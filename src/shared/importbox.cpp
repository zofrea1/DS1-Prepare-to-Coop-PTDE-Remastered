// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#include "importbox.h"

#include "lang.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <xinput.h>

#include <algorithm>
#include <cstdlib>

#ifdef IMPORTBOX_TEST  // tests/ds3/saveimport_test.cpp: its controller, and the size of a screen to try
WORD importbox_test_pad();
void importbox_test_screen(RECT* work);
#endif

#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "user32.lib")

namespace importbox {
namespace {

using saveimport::Save;

constexpr int kNormalId = 101, kSeamlessId = 102, kFreshId = 103;
constexpr COLORREF kBack = RGB(24, 23, 21), kText = RGB(232, 228, 218), kGold = RGB(232, 196, 104), kQuiet = RGB(160, 154, 142);
constexpr COLORREF kButton = RGB(52, 49, 44), kButtonOff = RGB(33, 32, 30), kTextOff = RGB(112, 108, 100), kRed = RGB(236, 128, 104);

// A line of text or a button, from the top of the window down.
struct Part {
    std::wstring text;
    COLORREF color = kText;
    int id = 0;        // a button's
    bool on = true;    // a button that can be chosen
    bool head = false;
    bool close_to_last = false;  // belongs to the part above it
    HWND window = nullptr;
};

struct Box {
    std::vector<Part> parts;
    std::wstring font;
    HFONT text_font = nullptr, head_font = nullptr;
    HBRUSH back = nullptr;
    int px = 16;
    WORD pad_was = 0xFFFF;  // what is held when the box comes up has to be let go first
    int answer = kFreshId;
    bool shown = false;
};

HFONT make_font(const std::wstring& face, int px, int weight) {
    return CreateFontW(-px, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                       DEFAULT_PITCH, face.c_str());
}

int text_height(HDC dc, HFONT font, const std::wstring& text, int width) {
    const HGDIOBJ old = SelectObject(dc, font);
    RECT r{0, 0, width, 0};
    DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &r, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
    SelectObject(dc, old);
    return r.bottom;
}

void make_fonts(Box* b, int px) {
    if (b->text_font) DeleteObject(b->text_font);
    if (b->head_font) DeleteObject(b->head_font);
    b->px = px;
    b->text_font = make_font(b->font, px, FW_NORMAL);
    b->head_font = make_font(b->font, px * 13 / 10, FW_SEMIBOLD);
}

// Every part's place for the font there is; `put`: the windows are moved there. The height it takes.
int lay_out(const Box& b, HDC dc, int width, bool put) {
    const int edge = b.px * 5 / 4, inner = width - 2 * edge, pad = b.px * 3 / 4;
    int y = edge;
    bool first = true;
    for (const Part& p : b.parts) {
        if (!first) y += p.close_to_last ? b.px / 4 : b.px * 3 / 4;
        first = false;
        const int text = text_height(dc, p.head ? b.head_font : b.text_font, p.text, p.id ? inner - 2 * pad : inner);
        const int h = p.id ? std::max(text + 2 * pad, b.px * 11 / 4) : text;  // (a finger's width at least)
        if (put) SetWindowPos(p.window, nullptr, edge, y, inner, h, SWP_NOZORDER | SWP_NOACTIVATE);
        y += h;
    }
    return y + edge;
}

void set_up(HWND window, Box* b) {
    MONITORINFO m{};
    m.cbSize = sizeof(m);
    GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTOPRIMARY), &m);
#ifdef IMPORTBOX_TEST
    importbox_test_screen(&m.rcWork);
#endif
    const int screen_w = m.rcWork.right - m.rcWork.left, screen_h = m.rcWork.bottom - m.rcWork.top;
    const HDC dc = GetDC(window);
    for (Part& p : b->parts) {
        if (p.id) continue;
        p.window = CreateWindowExW(0, L"STATIC", p.text.c_str(), WS_CHILD | WS_VISIBLE | SS_NOPREFIX, 0, 0, 0, 0, window, nullptr, nullptr, nullptr);
    }
    // The buttons after all texts: a text between two of them stops the arrow keys, which walk through one group.
    for (Part& p : b->parts) {
        if (p.id) {
            const DWORD group = p.id == kNormalId ? WS_GROUP : 0;
            p.window = CreateWindowExW(0, L"BUTTON", p.text.c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | group | BS_OWNERDRAW, 0, 0, 0, 0,
                                       window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(p.id)), nullptr, nullptr);
            EnableWindow(p.window, p.on);
        }
    }
    // As large as the screen and Windows' own scale ask for, and small enough to fit.
    const DWORD style = static_cast<DWORD>(GetWindowLongPtrW(window, GWL_STYLE)), ex = static_cast<DWORD>(GetWindowLongPtrW(window, GWL_EXSTYLE));
    RECT r{};
    for (int px = std::max({16, 16 * GetDeviceCaps(dc, LOGPIXELSY) / 96, screen_h / 50});; --px) {
        make_fonts(b, px);
        const int width = std::min(34 * px, screen_w * 9 / 10);
        r = {0, 0, width, lay_out(*b, dc, width, false)};
        AdjustWindowRectEx(&r, style, FALSE, ex);
        if (px <= 11 || r.bottom - r.top <= screen_h * 19 / 20) {
            lay_out(*b, dc, width, true);
            break;
        }
    }
    ReleaseDC(window, dc);
    for (const Part& p : b->parts) SendMessageW(p.window, WM_SETFONT, reinterpret_cast<WPARAM>(p.head ? b->head_font : b->text_font), FALSE);
    const int w = r.right - r.left, h = r.bottom - r.top;
    SetWindowPos(window, HWND_TOPMOST, m.rcWork.left + (screen_w - w) / 2, m.rcWork.top + (screen_h - h) / 2, w, h, SWP_SHOWWINDOW);
    SetForegroundWindow(window);
    for (const Part& p : b->parts) {
        if (p.id && p.on) {
            SetFocus(p.window);
            break;
        }
    }
    SetTimer(window, 1, 40, nullptr);
    b->shown = true;
}

void draw_button(const Box& b, const DRAWITEMSTRUCT& d) {
    const Part* part = nullptr;
    for (const Part& p : b.parts) {
        if (p.id == static_cast<int>(d.CtlID)) part = &p;
    }
    if (!part) return;
    const bool chosen = part->on && (d.itemState & ODS_FOCUS);
    RECT r = d.rcItem;
    const auto fill = [&](COLORREF c) {
        SetDCBrushColor(d.hDC, c);
        FillRect(d.hDC, &r, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    };
    fill(chosen ? kGold : part->on ? kQuiet : kButtonOff);
    const int line = chosen ? std::max(2, b.px / 7) : 1;
    InflateRect(&r, -line, -line);
    fill(part->on ? kButton : kButtonOff);
    r = d.rcItem;
    InflateRect(&r, -b.px * 3 / 4, 0);
    const HGDIOBJ old = SelectObject(d.hDC, b.text_font);
    SetBkMode(d.hDC, TRANSPARENT);
    SetTextColor(d.hDC, part->on ? kText : kTextOff);
    const int h = text_height(d.hDC, b.text_font, part->text, r.right - r.left);
    r.top += (r.bottom - r.top - h) / 2;
    if (d.itemState & ODS_SELECTED) OffsetRect(&r, 1, 1);
    DrawTextW(d.hDC, part->text.c_str(), static_cast<int>(part->text.size()), &r, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
    SelectObject(d.hDC, old);
}

// The buttons of every controller together, the left stick as up and down.
WORD pads() {
#ifdef IMPORTBOX_TEST
    return importbox_test_pad();
#else
    using GetStateFn = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
    static const GetStateFn get = [] {
        HMODULE dll = nullptr;
        for (const wchar_t* name : {L"xinput1_3.dll", L"xinput1_4.dll", L"xinput9_1_0.dll"}) {
            if (!dll) dll = GetModuleHandleW(name);
        }
        if (!dll) dll = LoadLibraryExW(L"xinput1_4.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        return dll ? reinterpret_cast<GetStateFn>(GetProcAddress(dll, "XInputGetState")) : nullptr;
    }();
    WORD all = 0;
    for (DWORD i = 0; get && i < 4; ++i) {
        XINPUT_STATE s{};
        if (get(i, &s) != ERROR_SUCCESS) continue;
        all |= s.Gamepad.wButtons;
        if (s.Gamepad.sThumbLY > 16000) all |= XINPUT_GAMEPAD_DPAD_UP;
        if (s.Gamepad.sThumbLY < -16000) all |= XINPUT_GAMEPAD_DPAD_DOWN;
    }
    return all;
#endif
}

// (A press goes the way of the key it stands for.)
void follow_pads(HWND window, Box* b) {
    const WORD now = pads(), pressed = now & static_cast<WORD>(~b->pad_was);
    b->pad_was = now;
    if (!pressed) return;
#ifndef IMPORTBOX_TEST
    if (GetForegroundWindow() != window) return;
#endif
    if (pressed & XINPUT_GAMEPAD_A) {
        SendMessageW(window, WM_COMMAND, IDOK, 0);
    } else if (pressed & (XINPUT_GAMEPAD_DPAD_UP | XINPUT_GAMEPAD_DPAD_DOWN)) {
        SendMessageW(window, WM_NEXTDLGCTL, (pressed & XINPUT_GAMEPAD_DPAD_UP) != 0, FALSE);
    }
}

INT_PTR CALLBACK proc(HWND window, UINT message, WPARAM w, LPARAM l) {
    Box* const b = reinterpret_cast<Box*>(GetWindowLongPtrW(window, DWLP_USER));
    switch (message) {
        case WM_INITDIALOG:
            SetWindowLongPtrW(window, DWLP_USER, l);
            set_up(window, reinterpret_cast<Box*>(l));
            return FALSE;  // the focus is set
        case WM_COMMAND: {
            int id = LOWORD(w);
            if (id == IDOK) id = GetFocus() ? GetDlgCtrlID(GetFocus()) : 0;  // Enter: the button that is chosen
            if (id == IDCANCEL) id = kFreshId;  // Esc, or the window closed
            if (id < kNormalId || id > kFreshId || HIWORD(w) != BN_CLICKED) return FALSE;
            b->answer = id;
            EndDialog(window, 1);
            return TRUE;
        }
        case WM_TIMER:
            follow_pads(window, b);
            return TRUE;
        case WM_DRAWITEM:
            draw_button(*b, *reinterpret_cast<const DRAWITEMSTRUCT*>(l));
            return TRUE;
        case WM_CTLCOLORDLG:
            return reinterpret_cast<INT_PTR>(b ? b->back : GetStockObject(BLACK_BRUSH));
        case WM_CTLCOLORSTATIC:
            for (const Part& p : b->parts) {
                if (p.window == reinterpret_cast<HWND>(l)) SetTextColor(reinterpret_cast<HDC>(w), p.color);
            }
            SetBkColor(reinterpret_cast<HDC>(w), kBack);
            return reinterpret_cast<INT_PTR>(b->back);
        default:
            return FALSE;
    }
}

DWORD WINAPI run(void* given) {
    Box* const b = static_cast<Box*>(given);
    // A dialog with nothing in it: set_up makes its parts. (No menu, Windows' own class; the title is in the template.)
    struct alignas(4) {
        DLGTEMPLATE d;
        WORD menu, window_class;
        wchar_t title[17];
    } t = {};
    t.d.style = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME;
    t.d.dwExtendedStyle = WS_EX_APPWINDOW | WS_EX_TOPMOST;
    wcscpy_s(t.title, L"Prepare to Co-op");
    b->back = CreateSolidBrush(kBack);
    if (DialogBoxIndirectParamW(GetModuleHandleW(nullptr), &t.d, nullptr, &proc, reinterpret_cast<LPARAM>(b)) != 1) b->shown = false;
    DeleteObject(b->text_font);
    DeleteObject(b->head_font);
    DeleteObject(b->back);
    return 0;
}

}  // namespace

Answer ask(const Question& q) {
    Box b;
    {
        const LangPage own_text;
        b.font = lang_font(L"Segoe UI");
        const auto part = [&b](std::wstring text, COLORREF color) -> Part& {
            Part p;
            p.text = std::move(text);
            p.color = color;
            b.parts.push_back(std::move(p));
            return b.parts.back();
        };
        const auto choice = [&](int id, const wchar_t* text, Save save, const wchar_t* none, const wchar_t* unusable) {
            Part& p = part(tr(text), kText);
            p.id = id;
            p.on = save == Save::whole;
            if (!p.on) part(tr(save == Save::none ? none : unusable), kQuiet).close_to_last = true;
        };
        part(tr(L"Bring your characters along?"), kGold).head = true;
        part(tr(L"Characters you play co-op with are kept in a save of their own, and there is none yet. It can begin as a copy of one of "
                L"your saves, with every character in it. The save that is copied stays as it is."), kText);
        if (q.failed) part(tr(L"The copy could not be made, and nothing was changed. The log says why."), kRed);
        choice(kNormalId, TR(L"Copy my normal characters"), q.normal, TR(L"No normal save was found."),
               TR(L"The normal save cannot be used: it is damaged, or another program holds it."));
        choice(kSeamlessId, TR(L"Copy my Seamless Co-op characters"), q.seamless, TR(L"No Seamless Co-op save was found."),
               TR(L"The Seamless Co-op save cannot be used: it is damaged, or another program holds it."));
        part(tr(L"Start fresh"), kText).id = kFreshId;
        // (tr_line fills the {} of the translation; it knows the line by its English words)
        std::wstring last = L"This question comes back only when there is no Prepare to Co-op save (" + q.file + L").";
        (void)TR(L"This question comes back only when there is no Prepare to Co-op save ({}).");
        part(tr_line(last), kQuiet);
    }
    const HANDLE thread = CreateThread(nullptr, 0, &run, &b, 0, nullptr);
    if (!thread) return Answer::no_box;
    WaitForSingleObject(thread, INFINITE);
    CloseHandle(thread);
    if (!b.shown) return Answer::no_box;
    return b.answer == kNormalId ? Answer::normal : b.answer == kSeamlessId ? Answer::seamless : Answer::fresh;
}

}  // namespace importbox
