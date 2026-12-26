#pragma once

// What SpfBridge.cpp (the items) and SpfUiCommands.cpp (the windows, the HUD, the settings) share.

#include "Game/InventoryModel.h"

namespace Elerium::API::SpfBridge
{
	using json = nlohmann::json;

	struct Error
	{
		std::string code;
		std::string text;
	};
	[[noreturn]] void Fail(std::string a_code, std::string a_text);

	struct Command
	{
		const char* name;
		const char* doc;
		const char* signature;
		json (*run)(const json& a_args, std::size_t a_room);
	};
	std::span<const Command> UiCommands();

	bool        OnMainThread();
	json        OnMain(std::function<json()> a_fn);
	std::string Dump(const json& a_json);
	double      Num(float a_v);  // inf / nan is not JSON

	std::int64_t        Integer(const json& a_args, const char* a_name, std::int64_t a_default, std::int64_t a_min, std::int64_t a_max);
	std::optional<bool> Flag(const json& a_args, const char* a_name);

	// main thread
	void         NeedGame();
	void         NeedUncovered();
	std::int32_t CountIn(RE::TESObjectREFR* a_ref, RE::FormID a_id);
	const char*  PageName();
	const char*  CategoryKey(Game::InvCategory a_cat);

	bool WaitOpen(bool a_open);  // of the inventory; not on the main thread
}
