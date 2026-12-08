// SPDX-License-Identifier: GPL-3.0-or-later
// joinproof.h: SHA-256 against the standard's test vectors, and the proof's properties.
// Build and run: tests\build_joinproof_test.bat
#include <cstdio>
#include <string>

#include "../src/shared/joinproof.h"

using namespace coop;

static std::string hex(const uint8_t* b, size_t n) {
    static const char* d = "0123456789abcdef";
    std::string s;
    for (size_t i = 0; i < n; ++i) {
        s += d[b[i] >> 4];
        s += d[b[i] & 15];
    }
    return s;
}

static int failed = 0;
static void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failed;
}

int main() {
    uint8_t out[32];
    joinproof::sha256("", 0, out);
    check(hex(out, 32) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", "sha256 of nothing");
    joinproof::sha256("abc", 3, out);
    check(hex(out, 32) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "sha256 of abc");
    const char* two = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    joinproof::sha256(two, std::strlen(two), out);
    check(hex(out, 32) == "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1", "sha256 of two blocks");
    const std::string million(1000000, 'a');
    joinproof::sha256(million.data(), million.size(), out);
    check(hex(out, 32) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0", "sha256 of a million a");

    uint8_t a[32], b[32];
    joinproof::make("secret", 111, 222, a);
    joinproof::make("secret", 111, 222, b);
    check(joinproof::same(a, b), "the same inputs give the same proof");
    joinproof::make("secreT", 111, 222, b);
    check(!joinproof::same(a, b), "another password gives another proof");
    joinproof::make("secret", 112, 222, b);
    check(!joinproof::same(a, b), "another host gives another proof");
    joinproof::make("secret", 111, 223, b);
    check(!joinproof::same(a, b), "another joiner gives another proof");
    joinproof::make("secret", 222, 111, b);
    check(!joinproof::same(a, b), "host and joiner swapped give another proof");
    joinproof::make("", 111, 222, a);
    joinproof::make("", 111, 222, b);
    check(joinproof::same(a, b), "no password: the same proof on both sides");
    std::printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed ? 1 : 0;
}
