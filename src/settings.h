#pragma once
#include "device_settings.h"

Settings load_settings();
bool save_settings(const Settings &settings);
void apply_settings(const Settings &settings);
