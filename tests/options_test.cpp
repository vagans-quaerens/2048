#include "app/options.hpp"

#include <gtest/gtest.h>

#include <cstdlib>
#include <string>
#include <vector>

namespace {

app::StartOptions parse_args(std::vector<std::string> args) {
    std::string program = "game2048";
    std::vector<char*> argv;
    argv.push_back(program.data());
    for (auto& arg : args) {
        argv.push_back(arg.data());
    }
    return app::StartOptions::parse(static_cast<int>(argv.size()), argv.data());
}

TEST(StartOptionsTest, Defaults) {
    const app::StartOptions options = parse_args({});
    EXPECT_EQ(options.max_frames, 0);
    EXPECT_TRUE(options.dump_frame_path.empty());

    const app::StartOptions no_args = app::StartOptions::parse(0, nullptr);
    EXPECT_EQ(no_args.max_frames, 0);
    EXPECT_TRUE(no_args.dump_frame_path.empty());
}

TEST(StartOptionsTest, FramesOption) {
    const app::StartOptions options = parse_args({"--frames", "7"});
    EXPECT_EQ(options.max_frames, 7);
    EXPECT_TRUE(options.dump_frame_path.empty());
}

TEST(StartOptionsTest, DumpFrameOption) {
    const app::StartOptions options = parse_args({"--dump-frame", "/tmp/frame.ppm"});
    EXPECT_EQ(options.max_frames, 0);
    EXPECT_EQ(options.dump_frame_path, "/tmp/frame.ppm");
}

TEST(StartOptionsTest, BothOptions) {
    const app::StartOptions options =
        parse_args({"--frames", "3", "--dump-frame", "out.ppm"});
    EXPECT_EQ(options.max_frames, 3);
    EXPECT_EQ(options.dump_frame_path, "out.ppm");
}

TEST(StartOptionsTest, MissingValuesAreIgnored) {
    const app::StartOptions frames_only = parse_args({"--frames"});
    EXPECT_EQ(frames_only.max_frames, 0);
    EXPECT_TRUE(frames_only.dump_frame_path.empty());

    const app::StartOptions dump_only = parse_args({"--dump-frame"});
    EXPECT_EQ(dump_only.max_frames, 0);
    EXPECT_TRUE(dump_only.dump_frame_path.empty());

    const app::StartOptions mixed = parse_args({"--frames", "4", "--dump-frame"});
    EXPECT_EQ(mixed.max_frames, 4);
    EXPECT_TRUE(mixed.dump_frame_path.empty());
}

TEST(StartOptionsTest, UnknownArgumentsAreIgnored) {
    const app::StartOptions options =
        parse_args({"--unknown", "value", "--frames", "5", "extra", "--dump-frame", "a.ppm"});
    EXPECT_EQ(options.max_frames, 5);
    EXPECT_EQ(options.dump_frame_path, "a.ppm");
}

TEST(StartOptionsTest, FramesParseLikeAtoi) {
    const app::StartOptions negative = parse_args({"--frames", "-5"});
    EXPECT_EQ(negative.max_frames, std::atoi("-5"));

    const app::StartOptions zero = parse_args({"--frames", "0"});
    EXPECT_EQ(zero.max_frames, std::atoi("0"));

    const app::StartOptions non_numeric = parse_args({"--frames", "abc"});
    EXPECT_EQ(non_numeric.max_frames, std::atoi("abc"));

    const app::StartOptions numeric_prefix = parse_args({"--frames", "12abc"});
    EXPECT_EQ(numeric_prefix.max_frames, std::atoi("12abc"));
}

TEST(StartOptionsTest, RepeatedOptionsUseLastValue) {
    const app::StartOptions options =
        parse_args({"--frames", "1", "--frames", "2", "--dump-frame", "first.ppm",
                    "--dump-frame", "second.ppm"});
    EXPECT_EQ(options.max_frames, 2);
    EXPECT_EQ(options.dump_frame_path, "second.ppm");
}

} // namespace
