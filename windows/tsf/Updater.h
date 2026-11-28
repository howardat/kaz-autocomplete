#pragma once

#include <string>

namespace kaz::updater {

enum class Status { Idle, Checking, UpToDate, Failed, Available, Downloading };

struct State {
    Status status = Status::Idle;
    std::wstring version;
};

std::wstring currentVersion();
State state();
void checkIfDue();
void check();
void install();

}
