#include "app/options.hpp"

#include <cassert>
#include <cstdlib>
#include <iostream>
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

void test_defaults() {
    const app::StartOptions options = parse_args({});
    assert(options.max_frames == 0);
    assert(options.dump_frame_path.empty());

    const app::StartOptions no_args = app::StartOptions::parse(0, nullptr);
    assert(no_args.max_frames == 0);
    assert(no_args.dump_frame_path.empty());
}

void test_frames_option() {
    const app::StartOptions options = parse_args({"--frames", "7"});
    assert(options.max_frames == 7);
    assert(options.dump_frame_path.empty());
}

void test_dump_frame_option() {
    const app::StartOptions options = parse_args({"--dump-frame", "/tmp/frame.ppm"});
    assert(options.max_frames == 0);
    assert(options.dump_frame_path == "/tmp/frame.ppm");
}

void test_both_options() {
    const app::StartOptions options =
        parse_args({"--frames", "3", "--dump-frame", "out.ppm"});
    assert(options.max_frames == 3);
    assert(options.dump_frame_path == "out.ppm");
}

void test_missing_values_are_ignored() {
    const app::StartOptions frames_only = parse_args({"--frames"});
    assert(frames_only.max_frames == 0);
    assert(frames_only.dump_frame_path.empty());

    const app::StartOptions dump_only = parse_args({"--dump-frame"});
    assert(dump_only.max_frames == 0);
    assert(dump_only.dump_frame_path.empty());

    const app::StartOptions mixed = parse_args({"--frames", "4", "--dump-frame"});
    assert(mixed.max_frames == 4);
    assert(mixed.dump_frame_path.empty());
}

void test_unknown_arguments_are_ignored() {
    const app::StartOptions options =
        parse_args({"--unknown", "value", "--frames", "5", "extra", "--dump-frame", "a.ppm"});
    assert(options.max_frames == 5);
    assert(options.dump_frame_path == "a.ppm");
}

void test_frames_parse_like_atoi() {
    const app::StartOptions negative = parse_args({"--frames", "-5"});
    assert(negative.max_frames == std::atoi("-5"));

    const app::StartOptions zero = parse_args({"--frames", "0"});
    assert(zero.max_frames == std::atoi("0"));

    const app::StartOptions non_numeric = parse_args({"--frames", "abc"});
    assert(non_numeric.max_frames == std::atoi("abc"));

    const app::StartOptions numeric_prefix = parse_args({"--frames", "12abc"});
    assert(numeric_prefix.max_frames == std::atoi("12abc"));
}

void test_repeated_options_use_last_value() {
    const app::StartOptions options =
        parse_args({"--frames", "1", "--frames", "2", "--dump-frame", "first.ppm",
                    "--dump-frame", "second.ppm"});
    assert(options.max_frames == 2);
    assert(options.dump_frame_path == "second.ppm");
}

} // namespace

int main() {
    test_defaults();
    test_frames_option();
    test_dump_frame_option();
    test_both_options();
    test_missing_values_are_ignored();
    test_unknown_arguments_are_ignored();
    test_frames_parse_like_atoi();
    test_repeated_options_use_last_value();
    std::cout << "All 2048 start option tests passed.\n";
    return 0;
}
