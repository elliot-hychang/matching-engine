#include <gtest/gtest.h>

#include <optional>
#include <string>

#include "me/line_buffer.hpp"

using namespace me;

TEST(LineBuffer, HalfLineIsKeptUntilTheRestArrives) {
    LineBuffer lines;
    lines.append("BUY 1 1");
    EXPECT_EQ(lines.nextLine(), std::nullopt);
    lines.append("00 5\n");
    EXPECT_EQ(lines.nextLine(), "BUY 1 100 5");
    EXPECT_EQ(lines.nextLine(), std::nullopt);
}

TEST(LineBuffer, SplitsSeveralLinesReceivedTogether) {
    LineBuffer lines;
    lines.append("BUY 1 100 5\nSELL 2 100 5\nCAN");
    EXPECT_EQ(lines.nextLine(), "BUY 1 100 5");
    EXPECT_EQ(lines.nextLine(), "SELL 2 100 5");
    EXPECT_EQ(lines.nextLine(), std::nullopt);
    lines.append("CEL 1\n");
    EXPECT_EQ(lines.nextLine(), "CANCEL 1");
}

TEST(LineBuffer, WorksOneByteAtATime) {
    LineBuffer lines;
    for (const char c : std::string("CANCEL 1")) {
        lines.append(std::string(1, c));
        EXPECT_EQ(lines.nextLine(), std::nullopt);
    }
    lines.append("\n");
    EXPECT_EQ(lines.nextLine(), "CANCEL 1");
}

TEST(LineBuffer, EmptyLinesAreReturned) {
    LineBuffer lines;
    lines.append("\nA\n");
    EXPECT_EQ(lines.nextLine(), "");
    EXPECT_EQ(lines.nextLine(), "A");
    EXPECT_EQ(lines.nextLine(), std::nullopt);
}

TEST(LineBuffer, LimitAppliesToOneLine) {
    LineBuffer atLimit;
    atLimit.append(std::string(256, 'A'));
    EXPECT_FALSE(atLimit.tooLong());
    atLimit.append("\n");
    EXPECT_FALSE(atLimit.tooLong());

    LineBuffer overLimit;
    overLimit.append(std::string(257, 'A'));
    EXPECT_TRUE(overLimit.tooLong());
    overLimit.append("\n");
    EXPECT_TRUE(overLimit.tooLong());
}

TEST(LineBuffer, ManyShortLinesAreNotTooLong) {
    LineBuffer lines;
    for (int i = 0; i < 100; ++i) {
        lines.append("CANCEL 1\n");
    }
    EXPECT_FALSE(lines.tooLong());
}
