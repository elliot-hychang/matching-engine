// Confirms the GoogleTest toolchain works. Delete it once real tests exist.
#include <gtest/gtest.h>

TEST(Smoke, ToolchainWorks) { EXPECT_EQ(1 + 1, 2); }
