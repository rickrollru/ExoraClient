#include "map_info.h"

#include <base/str.h>

#include <engine/external/json-parser/json.h>

#include <algorithm>
#include <cmath>

static double NumberOr0(const json_value &Value)
{
	if(Value.type == json_integer)
		return (double)Value.u.integer;
	if(Value.type == json_double)
		return Value.u.dbl;
	return 0.0;
}

static std::string StringOr(const json_value &Value, const char *pDefault = "")
{
	return Value.type == json_string ? std::string(Value.u.string.ptr) : std::string(pDefault);
}

bool ParseMapInfo(const json_value &Json, SMapInfo &Info)
{
	if(Json.type != json_object || Json["name"].type != json_string)
		return false;
	Info = SMapInfo();
	Info.m_Name = StringOr(Json["name"]);
	Info.m_Mapper = StringOr(Json["mapper"]);
	Info.m_Type = StringOr(Json["type"]);
	Info.m_Points = (int)NumberOr0(Json["points"]);
	Info.m_Stars = std::clamp((int)NumberOr0(Json["difficulty"]), 0, 5);
	Info.m_Release = (long long)NumberOr0(Json["release"]);
	Info.m_Finishes = (int)NumberOr0(Json["finishes"]);
	Info.m_MedianTime = (float)NumberOr0(Json["median_time"]);

	const json_value &Ranks = Json["ranks"];
	if(Ranks.type == json_array)
	{
		for(unsigned i = 0; i < Ranks.u.array.length && Info.m_vRanks.size() < 5; i++)
		{
			const json_value &Rank = *Ranks.u.array.values[i];
			SMapInfo::SRank Entry;
			Entry.m_Rank = (int)NumberOr0(Rank["rank"]);
			Entry.m_Name = StringOr(Rank["player"], "?");
			Entry.m_Time = (float)NumberOr0(Rank["time"]);
			Info.m_vRanks.push_back(Entry);
		}
	}
	const json_value &TeamRanks = Json["team_ranks"];
	if(TeamRanks.type == json_array)
	{
		for(unsigned i = 0; i < TeamRanks.u.array.length && Info.m_vTeamRanks.size() < 3; i++)
		{
			const json_value &Rank = *TeamRanks.u.array.values[i];
			SMapInfo::SRank Entry;
			Entry.m_Rank = (int)NumberOr0(Rank["rank"]);
			Entry.m_Time = (float)NumberOr0(Rank["time"]);
			const json_value &Players = Rank["players"];
			if(Players.type == json_array)
			{
				for(unsigned p = 0; p < Players.u.array.length; p++)
				{
					if(p > 0)
						Entry.m_Name += " & ";
					Entry.m_Name += StringOr(*Players.u.array.values[p], "?");
				}
			}
			Info.m_vTeamRanks.push_back(Entry);
		}
	}
	return true;
}

static bool KogDifficulty(const json_value &Json, SKogDifficulty &Out)
{
	if(Json.type != json_object || Json["stars"].type != json_integer || Json["difficulty"].type != json_string)
		return false;
	const auto Stars = Json["stars"].u.integer;
	if(Stars < 0 || Stars > 5 || !Json["difficulty"].u.string.length || Json["difficulty"].u.string.length > 32)
		return false;
	Out = {StringOr(Json["difficulty"]), (int)Stars};
	return true;
}

bool ParseKogCatalog(const json_value &Json, TKogCatalog &Catalog)
{
	if(Json.type != json_array || Json.u.array.length == 0 || Json.u.array.length > 20000)
		return false;
	TKogCatalog Next;
	for(unsigned i = 0; i < Json.u.array.length; ++i)
	{
		const auto &Row = *Json.u.array.values[i];
		SKogDifficulty Difficulty;
		if(!KogDifficulty(Row, Difficulty) || Row["map"].type != json_string || !Row["map"].u.string.length || Row["map"].u.string.length > 128)
			return false;
		Next.emplace(StringOr(Row["map"]), std::move(Difficulty));
	}
	Catalog.swap(Next);
	return true;
}

bool ParseKogMap(const json_value &Json, const char *pExpected, SMapInfo &Info)
{
	SKogDifficulty Difficulty;
	if(!KogDifficulty(Json, Difficulty) || Json["map"].type != json_string || str_comp_nocase(Json["map"].u.string.ptr, pExpected) != 0)
		return false;
	const auto &Top = Json["top"];
	if(Top.type != json_array)
		return false;
	SMapInfo Next;
	Next.m_Name = StringOr(Json["map"]);
	Next.m_Stale = Json["stale"].type == json_boolean && Json["stale"].u.boolean;
	Next.m_Type = Difficulty.m_Type;
	Next.m_Stars = Difficulty.m_Stars;
	for(unsigned i = 0; i < Top.u.array.length && Next.m_vRanks.size() < 10; ++i)
	{
		const auto &Row = *Top.u.array.values[i];
		if(Row.type != json_object || Row["rank"].type != json_integer)
			continue;
		const auto Rank = Row["rank"].u.integer;
		const double Seconds = NumberOr0(Row["seconds"]);
		if(Rank < 1 || Rank > 99999 || !std::isfinite(Seconds) || Seconds <= 0 || Seconds > 20000000)
			continue;
		auto Player = StringOr(Row["player"]);
		Next.m_vRanks.push_back({(int)Rank, Player.empty() ? "?" : Player, (float)Seconds});
	}
	if(Next.m_vRanks.empty())
		return false;
	Info = std::move(Next);
	return true;
}

void FormatRaceTime(float Seconds, char *pBuf, int BufSize)
{
	const int Centi = (int)std::round(Seconds * 100.0f);
	const int Hours = Centi / 360000;
	const int Minutes = Centi / 6000 % 60;
	const int Secs = Centi / 100 % 60;
	if(Hours > 0)
		str_format(pBuf, BufSize, "%d:%02d:%02d.%02d", Hours, Minutes, Secs, Centi % 100);
	else
		str_format(pBuf, BufSize, "%02d:%02d.%02d", Minutes, Secs, Centi % 100);
}

bool ParsePlayerProfile(const json_value &Json, bool Kog, const char *pExpected, SXcPlayerProfile &Out)
{
	if(Json.type != json_object || !pExpected[0] || StringOr(Json["player"]) != pExpected)
		return false;
	SXcPlayerProfile Profile;
	Profile.m_Player = pExpected;
	const auto Count = [](const json_value &Value) {
		return Value.type == json_array ? std::min<unsigned>(Value.u.array.length, 10000) : 0u;
	};
	const auto Int = [](const json_value &Value) {
		return (int)std::clamp(NumberOr0(Value), -1000000000.0, 1000000000.0);
	};
	if(Kog)
	{
		if(Json["points"].type != json_integer || Json["finished"].type != json_array || Json["unfinished"].type != json_array)
			return false;
		Profile.m_Points = Int(Json["points"]);
		Profile.m_Rank = Int(Json["rank"]);
		Profile.m_Fixed = Int(Json["fixed"]);
		Profile.m_Season = Int(Json["season"]);
		Profile.m_Stale = Json["stale"].type == json_boolean && Json["stale"].u.boolean;
		Profile.m_Duration = StringOr(Json["duration"]);
		Profile.m_Fetched = StringOr(Json["fetched_at"]).substr(0, 16);
		if(Profile.m_Fetched.size() > 10 && Profile.m_Fetched[10] == 'T')
			Profile.m_Fetched[10] = ' ';
		Profile.m_Skin = StringOr(Json["skin"]);
		Profile.m_Refreshing = Profile.m_Stale && Json["refreshing"].type == json_boolean && Json["refreshing"].u.boolean;
		Profile.m_CachedHistory = Json["history_cached"].type == json_boolean && Json["history_cached"].u.boolean;
		Profile.m_SkinColors = Json["body"].type == json_integer && Json["feet"].type == json_integer;
		Profile.m_Body = Int(Json["body"]);
		Profile.m_Feet = Int(Json["feet"]);
		for(unsigned i = 0; i < std::min(Count(Json["history"]), 240u); ++i)
		{
			const auto &Row = Json["history"][i];
			if(Count(Row) == 2 && Row[1].type == json_integer)
			{
				const std::string Month = StringOr(*Row.u.array.values[0]);
				if(Month.size() == 7 && Month[4] == '-')
					Profile.m_vHistory.emplace_back(Month, Int(Row[1]));
			}
		}
		for(unsigned i = 0; i < Count(Json["aliases"]); ++i)
		{
			if(i)
				Profile.m_Aliases += "  ·  ";
			Profile.m_Aliases += StringOr(Json["aliases"][i]);
		}
		for(unsigned i = 0; i < std::min(Count(Json["labels"]), Count(Json["progress"])); ++i)
			Profile.m_vProgress.emplace_back(StringOr(Json["labels"][i]), StringOr(Json["progress"][i]));
		for(unsigned i = 0; i < Count(Json["partners"]); ++i)
		{
			const auto &Row = Json["partners"][i];
			std::string Name, Detail;
			for(unsigned j = 0; j < Count(Row); ++j)
			{
				const std::string Text = StringOr(Row[j]);
				if(Name.empty())
					Name = Text;
				else if(!Text.empty())
					Detail += (Detail.empty() ? "" : " · ") + Text;
			}
			if(!Name.empty())
				Profile.m_vPartners.emplace_back(Name, Detail);
		}
		for(unsigned i = 0; i < Count(Json["finished"]); ++i)
		{
			const auto &Row = Json["finished"][i];
			if(Count(Row) == 4)
				Profile.m_vFinished.push_back({StringOr(*Row.u.array.values[0]), StringOr(Row[1u]), StringOr(Row[3u]), str_toint(StringOr(Row[2u]).c_str())});
		}
		for(unsigned i = 0; i < Count(Json["unfinished"]); ++i)
			Profile.m_vMissing.push_back({StringOr(Json["unfinished"][i]), {}, {}, 0});
	}
	else
	{
		if(Json["points"].type != json_object || Json["types"].type != json_object)
			return false;
		Profile.m_Points = Int(Json["points"]["points"]);
		Profile.m_Rank = Int(Json["points"]["rank"]);
		Profile.m_Hours = Int(Json["hours_played_past_365_days"]);
		const auto Time = [](const json_value &Value) {
			char aTime[64];
			FormatRaceTime((float)std::clamp(NumberOr0(Value), 0.0, 10000000.0), aTime, sizeof(aTime));
			return std::string(aTime);
		};
		for(unsigned i = 0; i < Count(Json["favorite_partners"]); ++i)
		{
			const auto &Row = Json["favorite_partners"][i];
			Profile.m_vPartners.emplace_back(StringOr(Row["name"]), std::to_string(Int(Row["finishes"])));
		}
		for(unsigned i = 0; i < Count(Json["last_finishes"]); ++i)
		{
			const auto &Row = Json["last_finishes"][i];
			Profile.m_vRecent.emplace_back(StringOr(Row["map"]), Time(Row["time"]));
		}
		const auto &Types = Json["types"].u.object;
		for(unsigned i = 0; i < Types.length; ++i)
		{
			const auto &Maps = (*Types.values[i].value)["maps"];
			if(Maps.type != json_object)
				continue;
			unsigned Done = 0;
			for(unsigned j = 0; j < Maps.u.object.length; ++j)
			{
				const auto &Entry = Maps.u.object.values[j];
				const auto &Map = *Entry.value;
				const int Finishes = Int(Map["finishes"]);
				if(Finishes > 0)
				{
					++Done;
					Profile.m_vFinished.push_back({Entry.name, Time(Map["time"]), Types.values[i].name, Finishes});
				}
				else
					Profile.m_vMissing.push_back({Entry.name, {}, Types.values[i].name, 0});
			}
			Profile.m_vProgress.emplace_back(Types.values[i].name, std::to_string(Done) + " / " + std::to_string(Maps.u.object.length));
		}
	}
	Out = std::move(Profile);
	return true;
}
