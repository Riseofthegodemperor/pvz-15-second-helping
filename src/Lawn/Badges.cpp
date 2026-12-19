// PvZ 1.5: the mod's badges (see Badges.h)
#include "Badges.h"
#include "Board.h"
#include "Cheats.h"
#include "../LawnApp.h"
#include "../Resources.h"
#include "../GameConstants.h"
#include "../PvzpLib/PvzpCommon.h"
#include "System/PlayerInfo.h"
#include "graphics/Graphics.h"
#include "graphics/Font.h"
#include "misc/Rect.h"
#include <format>

using namespace Sexy;

static const int BADGE_SLOT = 71;
static const int BADGE_FIRST_BIT = 13;

struct BadgeDef
{
    const char* mName;
    const char* mDesc;
    const char* mMark;      // drawn on the medal
    Color       mColor;
};

static const BadgeDef kBadges[NUM_BADGES] = {
    { "Sky High",          "Defend the airship in Sky City.",                                 "SC", Color(120, 190, 255) },
    { "Dragon Slayer",     "Defeat the Zombot Dark Dragon in Sky 5.",                         "D",  Color(150, 90, 200) },
    { "Sky Gardener",      "Win the Skyshooter, Spinapple, Moon Bean and Sky Pot.",           "SG", Color(110, 210, 230) },
    { "Extinction Event",  "Beat Dino Marsh.",                                                "DM", Color(150, 200, 90) },
    { "Primal Instinct",   "Beat all 5 Jurassic Marsh levels.",                               "JM", Color(210, 160, 70) },
    { "Wall Walker",       "Travel to the Great Wall.",                                       "GW", Color(200, 70, 50) },
    { "Ox Tamer",          "Defeat the Ox-Demon King on Great Wall 5.",                       "OX", Color(230, 120, 40) },
    { "Mega Collector",    "Buy all four Mega plants from Crazy Dave.",                       "M",  Color(90, 90, 100) },
    { "Snow Day",          "Beat the Blizzard holiday special.",                              "SD", Color(230, 240, 255) },
    { "Holiday Spirit",    "Play during December.",                                           "HS", Color(220, 50, 60) },
    { "Snowball Fight",    "Roll an ice ball over snow to make a giant snowball.",            "SB", Color(190, 215, 255) },
    { "Mapmaker",          "Save a map in the Map Editor.",                                   "MM", Color(170, 130, 80) },
    { "Road Tested",       "Beat a map in the Map Player.",                                   "RT", Color(120, 170, 90) },
    { "Up for a Challenge", "Beat a level in any More menu challenge.",                       "C",  Color(240, 200, 70) },
    { "Rebel Rouser",      "Beat the Rebellion challenge.",                                   "R",  Color(220, 110, 240) },
    { "Power Snack",       "Feed Plant Food to a plant.",                                     "PF", Color(80, 200, 80) },
    { "Fusion Power",      "Fuse a peashooter onto the Mega Gatling Pea.",                    "F",  Color(60, 160, 60) },
};

static uint32_t Bit(int theBadge)
{
    return 1u << (BADGE_FIRST_BIT + theBadge);
}

bool Badges_Has(LawnApp* theApp, int theBadge)
{
    return theApp && theApp->mPlayerInfo && theBadge >= 0 && theBadge < NUM_BADGES &&
        (theApp->mPlayerInfo->mPurchases[BADGE_SLOT] & Bit(theBadge)) != 0;
}

bool Badges_Give(LawnApp* theApp, int theBadge, bool theQuiet)
{
    if (theApp == nullptr || theApp->mPlayerInfo == nullptr || theBadge < 0 || theBadge >= NUM_BADGES || Badges_Has(theApp, theBadge))
        return false;
    theApp->mPlayerInfo->mPurchases[BADGE_SLOT] |= Bit(theBadge);
    theApp->mPlayerInfo->SaveDetails();
    if (!theQuiet && theApp->mBoard && theApp->mGameScene == GameScenes::SCENE_PLAYING)
    {
        theApp->mBoard->DisplayAdvice(std::format("{} Achievement!", kBadges[theBadge].mName), MESSAGE_STYLE_ACHIEVEMENT, AdviceType::ADVICE_NONE);
        theApp->PlaySample(SOUND_ACHIEVEMENT);
    }
    return true;
}

void Badges_GiveAll(uint32_t& theSlot)
{
    for (int i = 0; i < NUM_BADGES; i++)
        theSlot |= Bit(i);
}

static bool CheckState(LawnApp* theApp, bool theQuiet, std::string* theNew)
{
    PlayerInfo* p = theApp->mPlayerInfo;
    if (p == nullptr)
        return false;
    const uint32_t* s = p->mPurchases;
    bool aConds[NUM_BADGES] = {};
    aConds[BADGE_SKY_HIGH] = s[65] != 0;
    aConds[BADGE_DRAGON_SLAYER] = s[67] >= 5;
    aConds[BADGE_SKY_GARDENER] = s[66] && s[68] && s[69] && s[70];
    aConds[BADGE_EXTINCTION] = s[75] != 0;
    aConds[BADGE_PRIMAL] = s[76] >= 5;
    aConds[BADGE_WALL_WALKER] = (s[78] & 1) != 0;
    aConds[BADGE_OX_TAMER] = s[79] >= 5;
    aConds[BADGE_MEGA_COLLECTOR] = s[72] && s[73] && s[74] && s[77];
    aConds[BADGE_HOLIDAY_SPIRIT] = (s[71] & 4096) != 0;
    bool aAny = false;
    for (int i = 0; i < NUM_BADGES; i++)
    {
        if (aConds[i] && Badges_Give(theApp, i, theQuiet))
        {
            aAny = true;
            if (theNew)
                *theNew += std::format(" New achievement: {}!", kBadges[i].mName);
        }
    }
    return aAny;
}

void Badges_Check(LawnApp* theApp)
{
    static int sTimer = 0;
    if (++sTimer < 50)
        return;
    sTimer = 0;
    if (theApp->mPlayerInfo == nullptr || Cheats_IsFullUnlockProfile(theApp->mPlayerInfo))
        return;
    CheckState(theApp, false, nullptr);
}

std::string Badges_OnChallengeWon(LawnApp* theApp, int theChallengeType)
{
    std::string aNew;
    if (theApp->mPlayerInfo == nullptr)
        return aNew;
    CheckState(theApp, true, &aNew);   // the win may have just opened something (Sky City, a level...)
    int aBadge = -1, aSecond = -1;
    if (theChallengeType == CHALLENGE_HOLIDAY_BLIZZARD)
        aBadge = BADGE_SNOW_DAY;
    else if (theChallengeType == CHALLENGE_CUSTOM_MAP)
        aBadge = BADGE_ROAD_TESTED;
    else if (theChallengeType >= CHALLENGE_FRIENDLY_FIRE && theChallengeType <= CHALLENGE_MIRROR)
    {
        aBadge = BADGE_CHALLENGER;
        if (theChallengeType == CHALLENGE_REBELLION)
            aSecond = BADGE_REBEL;
    }
    for (int b : { aBadge, aSecond })
        if (b >= 0 && Badges_Give(theApp, b, true))
            aNew += std::format(" New achievement: {}!", kBadges[b].mName);
    return aNew;
}

// ---- the list on the Achievements screen, laid out like the vanilla one ----

static const int ROW_H = 57;

int Badges_ListHeight()
{
    return ((NUM_BADGES + 1) / 2) * ROW_H;
}

static void DrawMedal(Graphics* g, int x, int y, const BadgeDef& theBadge, bool theEarned)
{
    int a = theEarned ? 255 : 60;
    // ribbon
    g->SetColor(Color(200, 40, 40, a));
    g->FillRect(x + 16, y, 9, 20);
    g->SetColor(Color(40, 80, 200, a));
    g->FillRect(x + 31, y, 9, 20);
    // a round medal: rows of a circle, radius 18, centered at (28, 34)
    Color aRim(150, 110, 30, a);
    Color aFace = theEarned ? theBadge.mColor : Color(120, 120, 120, a);
    for (int dy = -19; dy <= 19; dy++)
    {
        int aHalf = static_cast<int>(sqrtf(static_cast<float>(19 * 19 - dy * dy)));
        g->SetColor(aRim);
        g->FillRect(x + 28 - aHalf, y + 34 + dy, aHalf * 2, 1);
        if (dy > -17 && dy < 17)
        {
            int aIn = static_cast<int>(sqrtf(static_cast<float>(16 * 16 - dy * dy)));
            g->SetColor(aFace);
            g->FillRect(x + 28 - aIn, y + 34 + dy, aIn * 2, 1);
        }
    }
    PvzpDrawString(g, theBadge.mMark, x + 28, y + 41, FONT_HOUSEOFTERROR16, theEarned ? Color(40, 30, 20) : Color(70, 70, 70, a), DS_ALIGN_CENTER);
}

void Badges_Draw(Graphics* g, LawnApp* theApp, int theTopY)
{
    // v2.25: they carry on the vanilla list (same rows, same fonts), right after the 20th
    for (int i = 0; i < NUM_BADGES; i++)
    {
        bool aHas = Badges_Has(theApp, i);
        int aX = i % 2 == 0 ? 120 : 410;
        int aY = theTopY + ROW_H * (i / 2);
        DrawMedal(g, aX, aY, kBadges[i], aHas);
        int aTextX = aX + 70, aTextY = aY + 16;
        g->SetFont(FONT_DWARVENTODCRAFT15);
        g->SetColor(Color(21, 175, 0));
        g->DrawString(kBadges[i].mName, aTextX, aTextY);
        g->SetFont(FONT_DWARVENTODCRAFT12);
        g->SetColor(Color(255, 255, 255));
        g->WriteWordWrapped(Rect(aTextX, aTextY + 3, 212, 60), kBadges[i].mDesc, 12);
    }
}
