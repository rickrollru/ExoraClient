#ifndef GAME_CLIENT_COMPONENTS_XCLIENT_UI_MAP_INFO_H
#define GAME_CLIENT_COMPONENTS_XCLIENT_UI_MAP_INFO_H

#include <map>
#include <string>
#include <vector>

typedef struct _json_value json_value;

// Current map metadata from DDNet or KoG.
struct SMapInfo
{
	struct SRank
	{
		int m_Rank = 0;
		std::string m_Name; // players of a team are joined with " & "
		float m_Time = 0.0f; // seconds
	};

	std::string m_Name;
	std::string m_Mapper;
	std::string m_Type; // server type: Novice, Moderate, ...
	bool m_Stale = false; // KoG returned the last successful snapshot
	int m_Points = 0;
	int m_Stars = 0; // difficulty 0..5
	long long m_Release = 0; // unix time, 0 = unknown
	int m_Finishes = 0;
	float m_MedianTime = 0.0f;
	std::vector<SRank> m_vRanks; // 5 DDNet players or 10 KoG players
	std::vector<SRank> m_vTeamRanks; // best teams, at most 3
};

struct SKogDifficulty
{
	std::string m_Type;
	int m_Stars = 0;
};

using TKogCatalog = std::map<std::string, SKogDifficulty, std::less<>>;
bool ParseKogCatalog(const json_value &Json, TKogCatalog &Catalog);
bool ParseKogMap(const json_value &Json, const char *pExpected, SMapInfo &Info);

// false when the answer is not a map (unknown map, error page)
bool ParseMapInfo(const json_value &Json, SMapInfo &Info);
// 75.3 -> "01:15.30", 3725 -> "1:02:05.00"
void FormatRaceTime(float Seconds, char *pBuf, int BufSize);

struct SXcPlayerProfile
{
	struct SMap
	{
		std::string m_Name, m_Time, m_Date;
		int m_Finishes;
	};
	std::string m_Player, m_Duration, m_Skin, m_Aliases, m_Fetched;
	int m_Points = 0, m_Rank = 0, m_Fixed = 0, m_Season = 0, m_Hours = 0;
	int m_Body = 0, m_Feet = 0;
	bool m_Stale = false, m_Refreshing = false, m_SkinColors = false, m_CachedHistory = false;
	std::vector<std::pair<std::string, int>> m_vHistory;
	std::vector<std::pair<std::string, std::string>> m_vProgress, m_vPartners, m_vRecent;
	std::vector<SMap> m_vFinished, m_vMissing;
};

bool ParsePlayerProfile(const json_value &Json, bool Kog, const char *pExpected, SXcPlayerProfile &Out);

#endif
