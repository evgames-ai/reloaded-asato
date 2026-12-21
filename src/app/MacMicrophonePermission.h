#pragma once

#include <functional>

namespace reloaded::app
{
bool hasMacMicrophonePermission();
void requestMacMicrophonePermission (std::function<void (bool)> completion);
}
