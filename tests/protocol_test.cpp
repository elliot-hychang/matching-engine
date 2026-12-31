#include <gtest/gtest.h>

#include <string>
#include <string_view>

#include "me/protocol.hpp"

using namespace me;

namespace {

void expectRejected(std::string_view line, const std::string& reason) {
    const ParseResult result = parseCommand(line);
    EXPECT_FALSE(result.command.has_value()) << "line: " << line;
    EXPECT_EQ(result.error, reason) << "line: " << line;
}

}  // namespace

// ---- Accepted commands ------------------------------------------------------

TEST(Protocol, ParsesBuy) {
    const ParseResult result = parseCommand("BUY 1 100 5");
    ASSERT_TRUE(result.command.has_value());
    EXPECT_EQ(result.command->type, CommandType::Buy);
    EXPECT_EQ(result.command->id, 1);
    EXPECT_EQ(result.command->price, 100);
    EXPECT_EQ(result.command->quantity, 5);
}

TEST(Protocol, ParsesSell) {
    const ParseResult result = parseCommand("SELL 2 101 7");
    ASSERT_TRUE(result.command.has_value());
    EXPECT_EQ(result.command->type, CommandType::Sell);
    EXPECT_EQ(result.command->id, 2);
    EXPECT_EQ(result.command->price, 101);
    EXPECT_EQ(result.command->quantity, 7);
}

TEST(Protocol, ParsesCancel) {
    const ParseResult result = parseCommand("CANCEL 3");
    ASSERT_TRUE(result.command.has_value());
    EXPECT_EQ(result.command->type, CommandType::Cancel);
    EXPECT_EQ(result.command->id, 3);
}

TEST(Protocol, IgnoresExtraSpaces) {
    const ParseResult result = parseCommand("  BUY  1   100 5 ");
    ASSERT_TRUE(result.command.has_value());
    EXPECT_EQ(result.command->quantity, 5);
}

TEST(Protocol, AcceptsLargestNumber) {
    const ParseResult result = parseCommand("BUY 9223372036854775807 100 5");
    ASSERT_TRUE(result.command.has_value());
    EXPECT_EQ(result.command->id, 9223372036854775807);
}

// ---- Rejected commands ------------------------------------------------------

TEST(Protocol, RejectsEmptyLine) {
    expectRejected("", "empty command");
    expectRejected("   ", "empty command");
}

TEST(Protocol, RejectsUnknownCommand) {
    expectRejected("HELLO 1", "unknown command");
    expectRejected("buy 1 100 5", "unknown command");
}

TEST(Protocol, RejectsWrongNumberOfFields) {
    expectRejected("BUY", "wrong number of fields");
    expectRejected("BUY 1 100", "wrong number of fields");
    expectRejected("SELL 1 100 5 9", "wrong number of fields");
    expectRejected("CANCEL", "wrong number of fields");
    expectRejected("CANCEL 1 2", "wrong number of fields");
}

TEST(Protocol, RejectsNonNumbers) {
    expectRejected("BUY x 100 5", "invalid number");
    expectRejected("BUY 1 1.5 5", "invalid number");
    expectRejected("BUY 1 100 5abc", "invalid number");
    expectRejected("CANCEL x", "invalid number");
}

TEST(Protocol, RejectsOverflow) {
    expectRejected("BUY 9223372036854775808 100 5", "invalid number");
    expectRejected("BUY 1 100 99999999999999999999", "invalid number");
}

TEST(Protocol, RejectsNonPositivePriceAndQuantity) {
    expectRejected("BUY 1 0 5", "price and quantity must be positive");
    expectRejected("BUY 1 -1 5", "price and quantity must be positive");
    expectRejected("SELL 1 100 0", "price and quantity must be positive");
    expectRejected("SELL 1 100 -5", "price and quantity must be positive");
}
