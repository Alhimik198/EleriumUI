#include "Game/Barter.h"
#include "Utils/FormUtils.h"

// The price formula and the vendor-list test follow Grid Inventory (GPL-3, docs/THIRD_PARTY.md);
// the perk call passes the merchant as the entry point's second condition subject (checked against Skyrim.esm).

namespace Elerium::Game::Barter
{
	namespace
	{
		float Setting(const char* a_name, float a_default)
		{
			if (auto* gs = RE::GameSettingCollection::GetSingleton()) {
				if (auto* s = gs->GetSetting(a_name)) return s->GetFloat();
			}
			return a_default;
		}

		// What a perk entry point's conditions run on, past the perk owner.
		enum class Arg : std::uint8_t
		{
			Merchant,
			Item
		};

		struct Layout
		{
			bool             ok{ false };  // false: never call the entry point
			std::vector<Arg> args;
		};

		// The engine passes an entry point exactly as many condition subjects as it has condition
		// tabs, the perk owner first (then the result pointer). For the price entry points Skyrim.esm
		// has two tabs - perk owner and the merchant (Allure: GetIsSex on tab 1, the Arch-Mage and
		// Enthir vendor perks: GetIsID on tab 1). Passing fewer makes the game read the result
		// pointer as a form (crash in 0.5.0 build 31), so only that known layout is used.
		Layout ReadLayout(RE::BGSEntryPoint::ENTRY_POINT a_entry)
		{
			Layout      out;
			const auto* ep = RE::BGSEntryPoint::GetEntryPoint(a_entry);
			if (!ep) return out;
			const std::uint32_t count = ep->parameters.count;
			if (count == 2) {
				out.ok = true;
				out.args = { Arg::Merchant };
			}
			logger::info("[Barter] perk entry point {} '{}': {} condition subject(s) -> {}", static_cast<int>(a_entry), ep->name ? ep->name : "?", count,
				out.ok ? "owner + merchant" : "unknown layout, perks ignored for prices");
			return out;
		}

		const Layout& LayoutFor(bool a_buy)
		{
			static const Layout buy = ReadLayout(RE::BGSEntryPoint::ENTRY_POINT::kModBuyPrices);
			static const Layout sell = ReadLayout(RE::BGSEntryPoint::ENTRY_POINT::kModSellPrices);
			return a_buy ? buy : sell;
		}
	}

	float Factor()
	{
		const float bMax = Setting("fBarterMax", 3.3f);
		const float bMin = Setting("fBarterMin", 2.0f);
		float       skill = 15.0f;
		if (auto* p = RE::PlayerCharacter::GetSingleton()) skill = p->AsActorValueOwner()->GetActorValue(RE::ActorValue::kSpeech);
		skill = std::clamp(skill, 0.0f, 100.0f);
		return std::max(0.01f, bMax - (bMax - bMin) * (skill / 100.0f));
	}

	float PerkMod(RE::Actor* a_merchant, RE::TESBoundObject* a_item, bool a_buy)
	{
		auto* p = RE::PlayerCharacter::GetSingleton();
		if (!p || !a_item) return 1.0f;
		const auto& lay = LayoutFor(a_buy);
		if (!lay.ok) return 1.0f;
		const auto entry = a_buy ? RE::BGSEntryPoint::ENTRY_POINT::kModBuyPrices : RE::BGSEntryPoint::ENTRY_POINT::kModSellPrices;
		RE::TESForm* a[2]{};
		for (std::size_t i = 0; i < lay.args.size(); ++i) {
			a[i] = lay.args[i] == Arg::Item ? static_cast<RE::TESForm*>(a_item) : static_cast<RE::TESForm*>(a_merchant);
			if (!a[i]) return 1.0f;  // a condition on a missing form: leave the price alone
		}
		float mod = 1.0f;
		switch (lay.args.size()) {
		case 0:
			RE::BGSEntryPoint::HandleEntryPoint(entry, p, &mod);
			break;
		case 1:
			RE::BGSEntryPoint::HandleEntryPoint(entry, p, a[0], &mod);
			break;
		default:
			RE::BGSEntryPoint::HandleEntryPoint(entry, p, a[0], a[1], &mod);
			break;
		}
		return std::isfinite(mod) && mod > 0.0f ? mod : 1.0f;
	}

	std::int32_t Total(std::int32_t a_unitValue, std::int32_t a_count, float a_perkMod, bool a_buy)
	{
		if (a_unitValue <= 0 || a_count <= 0) return 0;
		const double base = static_cast<double>(a_unitValue) * a_count * a_perkMod;
		const double v = a_buy ? base * Factor() : base / Factor();
		// a modded item worth millions, times a stack: std::lround is 32-bit on MSVC and wrapped to a
		// negative, which the max() below turned into a price of 1. Capped well below int32 instead.
		constexpr double kCap = 1.0e9;
		const double     c = std::isfinite(v) ? std::clamp(v, 0.0, kCap) : kCap;
		return std::max(a_count, static_cast<std::int32_t>(std::llround(c)));
	}

	bool Deals(RE::TESFaction* a_vendor, RE::TESBoundObject* a_item)
	{
		if (!a_vendor || !a_item) return false;
		auto* list = a_vendor->vendorData.vendorSellBuyList;
		if (!list) return true;
		const bool in = FormUtils::FormListMatches(list, a_item);  // the item, its keywords, nested lists
		return a_vendor->vendorData.vendorValues.notBuySell ? !in : in;
	}

	// VENV: byte 8 = buys stolen items (the Thieves Guild fences), byte 9 = the list is a blacklist,
	// byte A = only buys stolen items. CommonLib names byte A "buysNonStolen", but it is 0 for every
	// ordinary vendor in Skyrim.esm (fences included), so it is read as "only stolen".
	bool TakesStolen(RE::TESFaction* a_vendor) { return a_vendor && a_vendor->vendorData.vendorValues.buysStolen; }
	bool TakesClean(RE::TESFaction* a_vendor) { return !a_vendor || !a_vendor->vendorData.vendorValues.buysNonStolen; }

	// AddSkillExperience takes a skill "use" (here the gold value traded); the engine itself turns it
	// into XP with the skill's useMult / offset (measured in Grid Inventory), so it is not scaled here.
	float SpeechXP(std::int32_t a_baseValue) { return a_baseValue > 0 ? static_cast<float>(a_baseValue) : 0.0f; }
}
