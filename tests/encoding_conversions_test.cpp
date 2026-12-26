// SPDX-License-Identifier: MIT
#include <catch2/catch_test_macros.hpp>
#include <encoding_conversions.h>
#include <string>

TEST_CASE("Latin-1 conversion preserves ASCII and encodes high bytes", "[encoding]") {
    CHECK(parser::iso_8859_1_to_utf8("").empty());
    CHECK(parser::iso_8859_1_to_utf8("ASCII text\n") == "ASCII text\n");

    const std::string input{"\x00\x7f\x80\xbf\xc0\xff", 6};
    const std::string expected{"\x00\x7f\xc2\x80\xc2\xbf\xc3\x80\xc3\xbf", 10};
    CHECK(parser::iso_8859_1_to_utf8(input) == expected);
}
