#pragma once
#include "core/settings.h"
#include "game/image.h"

struct PhoneHost {
  bool hasLimitSign;
  Settings (*settings)();
  void (*change)(const Settings&);  // the player changed them; called on the game's UI thread
};

// Adds the app to the in-game phone. Waits for VISE if that is loaded, so call it from a thread
// of its own. False, and nothing changed, if the game's code is not as expected. The speedometer
// does not depend on it.
bool phoneStart(const ImageInfo& image, const PhoneHost& host);
