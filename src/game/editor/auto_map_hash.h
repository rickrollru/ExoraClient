#ifndef GAME_EDITOR_AUTO_MAP_HASH_H
#define GAME_EDITOR_AUTO_MAP_HASH_H

#include <cstdint>

// XClient: keep the editor preview and the DDNet automapper deterministic together.
namespace AutomapHash
{
	// Based on triple32inc from https://github.com/skeeto/hash-prospector/tree/79a6074062a84907df6e45b756134b74e2956760
	inline uint32_t HashUInt32(uint32_t Num)
	{
		Num++;
		Num ^= Num >> 17;
		Num *= 0xed5ad4bbu;
		Num ^= Num >> 11;
		Num *= 0xac4c1b51u;
		Num ^= Num >> 15;
		Num *= 0x31848babu;
		Num ^= Num >> 14;
		return Num;
	}

	constexpr int HASH_MAX = 65536;

	inline int HashLocation(uint32_t Seed, uint32_t Run, uint32_t Rule, uint32_t X, uint32_t Y)
	{
		const uint32_t Prime = 31;
		uint32_t Hash = 1;
		Hash = Hash * Prime + HashUInt32(Seed);
		Hash = Hash * Prime + HashUInt32(Run);
		Hash = Hash * Prime + HashUInt32(Rule);
		Hash = Hash * Prime + HashUInt32(X);
		Hash = Hash * Prime + HashUInt32(Y);
		Hash = HashUInt32(Hash * Prime); // Just to double-check that values are well-distributed
		return Hash % HASH_MAX;
	}
}

#endif
