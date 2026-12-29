// A small Google Test program with every kind of result; the tests of the Test Explorer run it.
#include <gtest/gtest.h>

#include <chrono>
#include <cstdlib>
#include <thread>

TEST(Good, Passes) {}
TEST(Good, AlsoPasses) { std::this_thread::sleep_for(std::chrono::milliseconds(20)); }
TEST(Bad, Fails) { EXPECT_EQ(1 + 1, 3) << "wrong sum"; }
TEST(Bad, Crashes) { std::abort(); }
TEST(Bad, AfterTheCrash) {}
TEST(Other, IsSkipped) { GTEST_SKIP() << "not today"; }
TEST(Other, DISABLED_Off) {}
TEST(Other, PrintsWithoutLineEnd) { std::printf("half a line"); }
class Numbers : public ::testing::TestWithParam<int> {};
TEST_P(Numbers, IsSmall) { EXPECT_LT(GetParam(), 2); }
INSTANTIATE_TEST_SUITE_P(All, Numbers, ::testing::Values(1, 2));
TEST(Slow, TakesLong) { if (std::getenv("SAMPLE_SLOW")) std::this_thread::sleep_for(std::chrono::seconds(30)); }
