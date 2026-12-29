#pragma once

#include <cstdint>

// Where the game keeps what the Script Extender reads: one definition per offset, for every feature. Only
// what a single feature uses for its own hook (sites, functions, vtables) stays in that feature.
// Source: docs/re/symbols (structs.csv, globals.csv, functions.csv).

namespace se::game {

// Globals and functions of the exe (listing VAs)
constexpr uint32_t kStringAssign = 0x00409350;  // std::string::assign, thiscall (const char*, size), RET 8
constexpr uint32_t kCbManagerLoadCall = 0x0063DCD2;  // the plugin's tokens are registered before it
constexpr uint32_t kEventScopeCtor = 0x008A8650;  // thiscall (parent)
constexpr uint32_t kCbOnKeyword = 0x0090A1E0;  // its vanilla method: thiscall (cb; parser, token), RET 8
constexpr uint32_t kCbManagerLoad = 0x0090CDC0;  // stdcall (manager, block): the call's vanilla target
constexpr uint32_t kCanPerform = 0x00911760;  // DiplomaticAction_CanPerform: ESI = action, (bool) -> AL
constexpr uint32_t kTokenAddDynamic = 0x009902D0; // cdecl (const std::string* name, bool allowExisting) -> id
constexpr uint32_t kLocalize = 0x009A8EE0;  // stdcall (out, const std::string* key), RET 8
constexpr uint32_t kOperatorNew = 0x00AAE9AF;  // cdecl (size)
constexpr uint32_t kPhysfsExists = 0x00B21820;  // cdecl (const char* path) -> nonzero when found
constexpr uint32_t kCbOnKeywordSlot = 0x00E33734;  // CCasusBelliType_vftable slot 4
constexpr uint32_t kSearchPaths = 0x012586E0;  // g_searchPaths (see event_background.cpp)
constexpr uint32_t kCountryManager = 0x012587E4;  // g_countryManager: +0 country count, +4 CCountry*[]
constexpr uint32_t kLexerReady = 0x01258A64;  // u8: the lexer's keyword table is built

// World (g_world)
constexpr uint32_t kWorldPlayers = 0x18;  // list of the players: id +0x1C (-1 = unused), next +0x3C
constexpr uint32_t kWorldMilitary = 0xAB4;
constexpr uint32_t kWorldProvinces = 0xACC;  // CProvince** indexed by province id
constexpr uint32_t kWorldHumans = 0xAEC;  // vector<int>: 0 = AI
constexpr uint32_t kWorldDate = 0xB0C;
constexpr uint32_t kWorldIdler = 0xB24;  // CInGameIdler*
constexpr uint32_t kWorldPlayerTag = 0xB5C;
constexpr uint32_t kWorldPlayerIndex = 0xB60;
constexpr uint32_t kWorldRunning = 0xD1C;

// CCountry
constexpr uint32_t kCountryTag = 0x1C;
constexpr uint32_t kCountryIndex = 0x20;
constexpr uint32_t kCountryGreatPower = 0x31;  // u8
constexpr uint32_t kCountryFlags = 0x1B0;  // CFlags
constexpr uint32_t kCountryAi = 0x364;
constexpr uint32_t kCountryAtWar = 0x67C;
constexpr uint32_t kCountryArmies = 0x7B4;
constexpr uint32_t kCountryProvinces = 0x9D8;  // vector<int>; empty = the country does not exist
constexpr uint32_t kCountryControlled = 0x9E8;  // list {id, ?, next}
constexpr uint32_t kCountryModifiers = 0xA60;
constexpr uint32_t kCountryTechnology = 0xBCC;
constexpr uint32_t kCountryCapital = 0xBE4;  // province id
constexpr uint32_t kCountryRelations = 0xBE8;
constexpr uint32_t kCountryPending = 0xCE4;  // list {action, prev, next}; +4 tail, +8 count
constexpr uint32_t kCountryIsSubstate = 0xCF4;
constexpr uint32_t kCountryIsVassal = 0xCF5;
constexpr uint32_t kCountryOverlord = 0xCFC;  // index, with the tag at +0xCF8
constexpr uint32_t kCountryNeighbours = 0xD08;  // u8 per country index (the neighbour trigger)
constexpr uint32_t kCountryStates = 0xE44;  // list of nodes {state, prev, next}
constexpr uint32_t kCountryStateCount = 0xE4C;
constexpr uint32_t kCountryAccepted = 0xE54;  // list of nodes {CCulture*, prev, next}
constexpr uint32_t kCountryPrimary = 0xE64;  // CCulture*
constexpr uint32_t kCountryTreasury = 0xE78;  // i64, 2^15 fixed point
constexpr uint32_t kCountryStockpile = 0x1184;
constexpr uint32_t kCountryCivilized = 0x12D0;  // u8
constexpr uint32_t kCountryRank = 0x1404;
constexpr uint32_t kCountrySphereLeader = 0x142C;  // index, with the tag at +0x1428
constexpr uint32_t kCountryInfamy = 0x1430;  // x1000
constexpr uint32_t kCountryCoresChanged = 0x1434;  // u8, set by add_core after Province_AddCore

// CProvince
constexpr uint32_t kProvinceId = 0x58;
constexpr uint32_t kProvinceGeo = 0x5C;  // +0x14 -> +0x34: byte[] min_build per building file index
constexpr uint32_t kProvinceModifiers = 0x9C;  // i64 per modifier definition
constexpr uint32_t kProvinceConstructions = 0xD8;  // list head; nodes {entry, ?, next}
constexpr uint32_t kProvinceBuildings = 0x118;  // vector<CProvinceBuilding*> by CBuilding+0x134
constexpr uint32_t kProvinceOwner = 0x12C;  // country index
constexpr uint32_t kProvinceController = 0x134;
constexpr uint32_t kProvinceCores = 0x148;  // vector<CountryRef> {tag, index}
constexpr uint32_t kProvinceCoastal = 0x158;  // CPort*; null = no port
constexpr uint32_t kProvinceState = 0x188;  // CState*
constexpr uint32_t kProvinceColonialLevel = 0x190;  // as kStateColonyStatus; `colonial` in saves and history
constexpr uint32_t kProvinceFlags = 0x328;  // CFlags
constexpr uint32_t kProvincePopLists = 0x194;  // vector of 16-byte entries, one per pop type: +0 first pop

// Pop, CPopType, CCulture
constexpr uint32_t kPopSize = 0x58;
constexpr uint32_t kPopProvince = 0x64;  // CProvince*; for a group of migrants, where it comes from
constexpr uint32_t kPopType = 0x68;  // CPopType*
constexpr uint32_t kPopCulture = 0x6C;  // CCulture*
constexpr uint32_t kPopNext = 0x27C;  // next pop of the same type in the province
constexpr uint32_t kPopTypeDb = 0x0131BB34;  // g_popTypeDb: +0xC vector<CPopType*>
constexpr uint32_t kPopTypeDbTypes = 0x0C;
constexpr uint32_t kPopTypeName = 0x08;  // std::string: the file name, also the localisation key
constexpr uint32_t kPopTypeSprite = 0x38;  // `sprite`, 1-based
constexpr uint32_t kPopTypeStrata = 0x3C;  // 0 poor, 1 middle, 2 rich
constexpr uint32_t kCultureName = 0x18;  // std::string
constexpr uint32_t kCultureText = 0x34;  // std::string: its localised name

// CState
constexpr uint32_t kStateProvinceIds = 0x48;  // vector<int>
constexpr uint32_t kStateOwnerIndex = 0x5C;
constexpr uint32_t kStateColonyStatus = 0x84;  // > 0: colonial (CIsColonialTrigger_Evaluate)
constexpr int kLevelProtectorate = 1;
constexpr int kLevelColony = 2;
constexpr int kLevelClaimed = 3;  // of claimed_land, below a protectorate; the game knows 0 (state), 1 and 2

// CBuilding, CProvinceBuilding, constructions, the technology levels
constexpr uint32_t kTechMaxLevels = 0x08;  // int[] indexed by CBuilding+0x58 (max_<building>)
constexpr uint32_t kBuildingType = 0x10;
constexpr uint32_t kBuildingName = 0x20;  // std::string (VS2010)
constexpr uint32_t kProvinceBuildingLevel = 0x20;  // x1000
constexpr uint32_t kConstructionIsBuilding = 0x30;  // entry vt slot 12: a CBuildingConstruction
constexpr uint32_t kBuildingFileIndex = 0x58;
constexpr uint32_t kConstructionBuilding = 0x58;
constexpr uint32_t kBuildingPort = 0xBD;
constexpr uint32_t kBuildingOnePerState = 0xBE;
constexpr uint32_t kBuildingMaxLevel = 0xC4;
constexpr uint32_t kBuildingProvinceIndex = 0x134;

// CEventScope
constexpr uint32_t kScopeCountryTag = 0x08;
constexpr uint32_t kScopeCountryIndex = 0x0C;
constexpr uint32_t kScopeProvince = 0x10;  // a province scope's province
constexpr uint32_t kScopeStateProvince = 0x18; // province scope (as WarGoal_IsValid / GetTargetStates set it)
constexpr uint32_t kScopeThis = 0x24;
constexpr uint32_t kScopeFromTag = 0x2C;  // in the THIS scope, as WarGoal_IsValid writes the goal's country
constexpr uint32_t kScopeFromIndex = 0x30;
constexpr uint32_t kScopeFromProvince = 0x34;  // FROM as a province
constexpr uint32_t kEventScopeSize = 0x48;

// The script parser: the key, the `=` and the value just read, each a 0x104-byte token record {type, text}
constexpr uint32_t kParserKeyToken = 0x20;
constexpr uint32_t kParserKeyText = 0x24;  // NUL-terminated
constexpr uint32_t kParserValueToken = 0x228;  // token of the value just read
constexpr uint32_t kParserValueType = 0x228;  // 3 = `{`
constexpr uint32_t kParserValueText = 0x22C;  // NUL-terminated value of the key just read
constexpr int kTokenYes = 0x29F;
constexpr uint32_t kParserBlockSize = 0x360;

// The rest
constexpr uint32_t kGfxFolder = 2;
constexpr uint32_t kCbName = 0x14;  // std::string
constexpr uint32_t kSessionQueueCommand = 0x18;
constexpr uint32_t kTriggerEvaluate = 0x18;  // trigger vt: bool (CEventScope*)
constexpr uint32_t kFlagSet = 0x1C;  // u8 in the entry (name std::string at +0)
constexpr uint32_t kFolderSize = 0x1C;
constexpr uint32_t kSessionOwnerSession = 0x38;
constexpr uint32_t kSearchMode = 0x4C;
constexpr uint32_t kGameFolders = 0x84;
constexpr uint32_t kModFolders = 0x244;
constexpr int kPoDemandState = 0x8A3;

}  // namespace se::game
