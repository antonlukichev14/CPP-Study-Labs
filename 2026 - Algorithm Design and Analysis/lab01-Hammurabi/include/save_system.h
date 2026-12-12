#pragma once

#include <optional>

#include "round.h"

namespace save_system {
	std::optional<bool> HasSave();
	bool SaveGame(const Round& round);
	std::optional<Round> LoadGame();
	bool RemoveSave();
}
