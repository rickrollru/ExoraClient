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
