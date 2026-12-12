#pragma once

#include <optional>

#include "round.h"

namespace console_ui {
	void PrintRound(const Round& round);
	void PrintValidationError(ValidationResult result);
	void PrintGameOver(const Round& round);
	std::optional<UserValues> ReadUserValues();
	bool AskContinueGame();
	std::optional<bool> AskLoadGame();
}