#pragma once
#include "ParasiteDefinitions.h"

// The settings screen on the bottom screen (see settingsEditor.h).

/// @brief Draws the settings on the background of the bottom screen.
void settingsView_draw(const parasite_mailbox_t* box);

/// @brief Returns the name of a setting with a row on the screen.
const char* settingsView_getName(u32 setting);

/// @brief Returns the name of a value of a setting.
const char* settingsView_getValueName(u32 setting, u32 value);
