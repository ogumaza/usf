// SPDX-License-Identifier: MIT

#include "rip/profiles.h"

#include "rip/games/games.h"
#include "rip/games/tracks.h"

namespace usf::rip
{
namespace
{

// The profiles, with a version in the title of each track whose song has an earlier track in the set.
std::vector<GameProfile> WithVersionTitles(std::vector<GameProfile> profiles)
{
    for (GameProfile& profile : profiles)
    {
        games::AddVersionTitles(profile.tracks);
    }

    return profiles;
}

} // namespace

const std::vector<GameProfile>& Profiles()
{
    // Add each game's profile function here.
    static const std::vector<GameProfile> kProfiles = WithVersionTitles({
        games::Aleck64ElevenBeat(),
        games::Aleck64HanabiDeDoon(),
        games::Aleck64HiPaiParadise(),
        games::Aleck64HiPaiParadise2(),
        games::Aleck64KurukuruFever(),
        games::Aleck64MagicalTetrisChallenge(),
        games::Aleck64Mayjinsen3(),
        games::Aleck64StarSoldier(),
        games::Aleck64SuperRealMahjongVs(),
        games::Aleck64SuperRealMahjongVsStereo(),
        games::Aleck64TowerAndShaft(),
        games::Aleck64VividDolls(),
        games::NusCzleUsaRev2(),
        games::NusN2veUsa(),
        games::NusNafjJpn(),
        games::NusNcteUsaRev1(),
        games::NusNcweUsa(),
        games::NusNd3jJpn(),
        games::NusNd3jJpnEffects(),
        games::NusNd4jJpn(),
        games::NusNd4jJpnEffects(),
        games::NusNdqeUsa(),
        games::NusNdteUsa(),
        games::NusNgeeUsa(),
        games::NusNkteUsa(),
        games::NusNm8eUsa(),
        games::NusNmqeUsa(),
        games::NusNp3eUsa(),
        games::NusNpfeUsa(),
        games::NusNpgeUsa(),
        games::NusNpneUsa(),
        games::NusNpoeUsaRev2(),
        games::NusNs4jJpn(),
        games::NusNsijJpn(),
        games::NusNsijJpnEffects(),
        games::NusNsmeUsaMusic(),
        games::NusNsmeUsa(),
        games::NusNssjJpn(),
        games::NusNtheUsaRev1(),
        games::NusNwreUsaRev1(),
        games::NusNx2eUsa(),
        games::NusNyseUsa(),
        games::NusNywjJpnRev2(),
        games::NusNywjJpnRev2Effects(),
        games::NusNzseUsa(),
    });

    return kProfiles;
}

std::vector<const GameProfile*> FindProfiles(std::string_view sha1)
{
    std::vector<const GameProfile*> found;
    for (const GameProfile& profile : Profiles())
    {
        if (profile.sha1 == sha1)
        {
            found.push_back(&profile);
        }
    }

    return found;
}

} // namespace usf::rip
