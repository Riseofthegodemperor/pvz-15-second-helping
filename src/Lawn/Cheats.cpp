#include "Board.h"
#include "ModArt.h"
#include "SandboxTiles.h"   // PvZ 1.5: the Sandbox TILES tab
#include "CustomMaps.h"     // PvZ 1.5: the Map Editor and Map Player
#include "Blizzard.h"       // PvZ 1.5: Blizzard weather, slowed plants
#include <vector>
#include "Plant.h"
#include "Zombie.h"
#include "Cheats.h"
#include "DinoMarsh.h"
#include "GreatWallImage.h"
#include "HolidayImage.h"
#include "PlantoweenImage.h"   // PvZ 1.5 (v2.27)
#include "FoodFightImage.h"    // PvZ 1.5 (v2.31)
#include "Street.h"   // PvZ 1.5 (v2.48): Crazy Dave's Street
#include "Badges.h"   // PvZ 1.5 (v2.24): the mod's badges   // PvZ 1.5 (v2.22): the Blizzard holiday picture
#include <ctime>
#include "graphics/GLImage.h"
#include <fstream>
#include <memory>
#include "Cutscene.h"
#include "PlantFood.h"
#include "SeedPacket.h"
#include "Projectile.h"
#include "GridItem.h"
#include "../PvzpLib/Reanimator.h"
#include "../PvzpLib/PvzpFoley.h"
#include "../PvzpLib/PvzpParticle.h"
#include "../PvzpLib/EffectSystem.h"
#include "Widget/GameButton.h"
#include "CursorObject.h"
#include "System/PlayerInfo.h"
#include "System/ProfileMgr.h"
#include "System/ReanimationLawn.h"
#include "Widget/GameSelector.h"
#include "Widget/SeedChooserScreen.h"
#include "FileSystem.h"
#include "misc/Buffer.h"
#include <sstream>
#include <map>
#include "widget/Widget.h"
#include "widget/Dialog.h"
#include "Widget/ChallengeScreen.h"
#include "Widget/AchievementsScreen.h"
#include "../LawnApp.h"
#include "../Resources.h"
#include "../GameConstants.h"
#include "../PvzpLib/PvzpCommon.h"
#include "graphics/Graphics.h"
#include "graphics/Font.h"
#include "../PvzpLib/PvzpStringFile.h"
#include "widget/WidgetManager.h"
#include <algorithm>
#include <cmath>
#include <format>
#include <vector>

using namespace Sexy;

// =====================================================================================
//  Full Unlock
// =====================================================================================

static const int CHEATS_DIALOG_ID = 20101;

bool Cheats_IsFullUnlockProfile(PlayerInfo* thePlayer)
{
    return thePlayer && thePlayer->mPurchases[CHEATS_FULL_UNLOCK_INDEX] == CHEATS_FULL_UNLOCK_MARK;
}

bool Cheats_CanFullUnlock(LawnApp* theApp)
{
    // Once you're on the clone, Full Unlock is gone
    return theApp->mPlayerInfo && !Cheats_IsFullUnlockProfile(theApp->mPlayerInfo);
}

bool Cheats_ConfirmFullUnlock(LawnApp* theApp)
{
    int aResult = theApp->LawnMessageBox(
        CHEATS_DIALOG_ID,
        "FULL UNLOCK",
        "WHEN YOU USE THIS YOUR SAVE FILE IS CLONED. YOU CAN SWITCH OVER ANY TIME.",
        "Clone It",
        "Cancel",
        2);
    return aResult == 1000;
}

static void AddPottedPlant(PlayerInfo* thePlayer, SeedType theSeedType, GardenType theGarden, int theX, int theY)
{
    if (thePlayer->mNumPottedPlants >= MAX_POTTED_PLANTS)
        return;

    PottedPlant* aPlant = &thePlayer->mPottedPlant[thePlayer->mNumPottedPlants++];
    aPlant->InitializePottedPlant(theSeedType);
    aPlant->mWhichZenGarden = theGarden;
    aPlant->mX = theX;
    aPlant->mY = theY;
    aPlant->mPlantAge = PottedPlantAge::PLANTAGE_FULL;
    aPlant->mPlantNeed = PottedPlantNeed::PLANTNEED_NONE;
}

// PvZ 1.5 (v2.28): just the mod's unlocks (plants, levels, flags, badges). Full Unlock runs it once when it makes the
// profile; Cheats_UpdateApp runs it again whenever a full-unlock profile is loaded, so one made by an older version
// gets whatever was added since (like the Ghost Pepper). Only ORs flags and fills in counts, so it's safe to repeat;
// it leaves the skins' on/off switches, coins, the Zen Garden and the consumables alone.
// v2.38: Full Unlock fills the gardens with full-grown plants, one of each of the 40 normal plants:
// mushrooms in the Mushroom Garden (8 spots, exactly the 8 mushrooms), Lily Pad, Tangle Kelp and Sea-shroom
// in the Aquarium, the other 29 in the Zen Garden (32 spots). A plant the profile already has anywhere is
// skipped, and it's done once (slot 78 bit 4096), so plants sold afterwards don't come back.
// v2.39: first, repeats in the gardens are taken out (one of each seed stays): Full Unlock used to fill every
// spot with 32 Melon-pults, 8 Magnet-shrooms and 8 Sea-shrooms, so v2.38 found no room (bit 2048 was that try).
static const uint32_t ZEN_FILLED_BIT = 4096;
static void FillZenGardens(PlayerInfo* thePlayer)
{
    if (thePlayer->mPurchases[78] & ZEN_FILLED_BIT)
        return;
    thePlayer->mPurchases[78] |= ZEN_FILLED_BIT | 2048;
    {
        bool aSeen[SeedType::NUM_SEEDS_IN_CHOOSER + 2] = {};
        int aKept = 0;
        for (int i = 0; i < thePlayer->mNumPottedPlants; i++)
        {
            PottedPlant aPot = thePlayer->mPottedPlant[i];
            int aSeed = aPot.mSeedType;
            bool aInGarden = aPot.mWhichZenGarden != GardenType::GARDEN_WHEELBARROW;
            if (aInGarden && aSeed >= 0 && aSeed < static_cast<int>(std::size(aSeen)))
            {
                if (aSeen[aSeed])
                    continue;   // a repeat: taken out to make room
                aSeen[aSeed] = true;
            }
            thePlayer->mPottedPlant[aKept++] = aPot;
        }
        thePlayer->mNumPottedPlants = aKept;
    }
    for (int s = SeedType::SEED_PEASHOOTER; s <= SeedType::SEED_MELONPULT; s++)
    {
        SeedType aSeed = static_cast<SeedType>(s);
        bool aHave = false;
        for (int i = 0; i < thePlayer->mNumPottedPlants; i++)
            if (thePlayer->mPottedPlant[i].mSeedType == aSeed)
                aHave = true;
        if (aHave || thePlayer->mNumPottedPlants >= MAX_POTTED_PLANTS)
            continue;
        GardenType aGarden = Plant::IsAquatic(aSeed) ? GardenType::GARDEN_AQUARIUM :
            Plant::IsNocturnal(aSeed) ? GardenType::GARDEN_MUSHROOM : GardenType::GARDEN_MAIN;
        int aRows = aGarden == GardenType::GARDEN_MAIN ? 4 : 1;   // the Mushroom Garden and Aquarium have 8 spots in one row
        int aSpotX = -1, aSpotY = -1;
        for (int y = 0; y < aRows && aSpotX < 0; y++)
            for (int x = 0; x < 8 && aSpotX < 0; x++)
            {
                bool aTaken = false;
                for (int i = 0; i < thePlayer->mNumPottedPlants; i++)
                {
                    const PottedPlant& aPot = thePlayer->mPottedPlant[i];
                    if (aPot.mWhichZenGarden == aGarden && aPot.mX == x && aPot.mY == y)
                        aTaken = true;
                }
                if (!aTaken)
                {
                    aSpotX = x;
                    aSpotY = y;
                }
            }
        if (aSpotX < 0)
            continue;   // that garden is full
        PottedPlant& aPot = thePlayer->mPottedPlant[thePlayer->mNumPottedPlants++];
        aPot.InitializePottedPlant(aSeed);
        aPot.mWhichZenGarden = aGarden;
        aPot.mX = aSpotX;
        aPot.mY = aSpotY;
        aPot.mPlantAge = PottedPlantAge::PLANTAGE_FULL;
    }
}

static void ApplyFullUnlockMod(PlayerInfo* thePlayer)
{
    uint32_t* aBuy = thePlayer->mPurchases;
    FillZenGardens(thePlayer);   // v2.38
    aBuy[71] |= 4096 | (1u << 30) | (1u << 31);   // the holiday specials and the Ghost Pepper
    aBuy[PURCHASE_AIR_ZOMBIES_SEEN] |= AIR_SEEN_CLOAK | AIR_SEEN_ATTACKER | AIR_SEEN_CARRIER | AIR_SEEN_DRAGON |
        (0x1Fu << 4) | (1u << 10) | (1u << 11);
    Badges_GiveAll(aBuy[71]);
    Street_FullUnlock(aBuy);   // v2.54/2.55: 999 of each Crazy Dave's Street thing
    for (int i = STORE_ITEM_PLANT_ICEBERG_LETTUCE; i <= STORE_ITEM_PLANT_HURRIKALE; i++)
        aBuy[i] = std::max<uint32_t>(aBuy[i], 1);
    for (int aSlot : { 65, 75, (int)STORE_ITEM_PLANT_SKYSHOOTER, (int)STORE_ITEM_PLANT_SPINAPPLE, (int)STORE_ITEM_PLANT_MOON_BEAN,
                       (int)STORE_ITEM_PLANT_SKY_POT, (int)STORE_ITEM_PLANT_MEGA_GATLING, (int)STORE_ITEM_PLANT_MEGA_DOOM,
                       (int)STORE_ITEM_PLANT_MEGA_THREEPEATER, (int)STORE_ITEM_PLANT_MEGA_CHOMPER })
        aBuy[aSlot] = std::max<uint32_t>(aBuy[aSlot], 1);
    aBuy[67] = 5;
    aBuy[76] = 5;
    aBuy[79] = 5;
    if ((aBuy[78] & 32) == 0)
        aBuy[78] |= 64;   // a newly won Snow Pea skin starts switched on
    aBuy[78] |= 1 | 2 | 4 | 32 | 512 | 1024 | 8192 | 16384;   // 8192: the April Fools holiday (v2.63), 16384: the Applejack Shooter (v2.64)   // the Great Wall, its Flower Pot skin, the Snow Pea skin, the Food Fight holiday (v2.31) and the Cornucopia-pult (v2.32)
    for (int i = 0; i < static_cast<int>(SeedType::NUM_SEEDS_IN_CHOOSER); i++)
        PlantFood_SetSoldCount(thePlayer, static_cast<SeedType>(i), PLANTFOOD_SALES_TO_BOOST);
}

static void ApplyFullUnlock(LawnApp* theApp, PlayerInfo* thePlayer)
{
    // Adventure + modes
    thePlayer->mFinishedAdventure = std::max<uint32_t>(thePlayer->mFinishedAdventure, 1);
    thePlayer->mHasUnlockedMinigames = 1;
    thePlayer->mHasUnlockedPuzzleMode = 1;
    thePlayer->mHasUnlockedSurvivalMode = 1;
    thePlayer->mHasNewMiniGame = 0;
    thePlayer->mHasNewScaryPotter = 0;
    thePlayer->mHasNewIZombie = 0;
    thePlayer->mHasNewSurvival = 0;
    thePlayer->mNeedsMessageOnGameSelector = 0;
    thePlayer->mNeedsMagicTacoReward = 0;
    thePlayer->mHasSeenUpsell = 1;
    thePlayer->mHasSeenStinky = 1;
    thePlayer->mPurchases[71] |= 4096 | (1u << 30) | (1u << 31);   // PvZ 1.5: the holiday specials (Blizzard v2.22, Plant-o-ween v2.27) and the Ghost Pepper (v2.28)
    Badges_GiveAll(thePlayer->mPurchases[71]);   // v2.24: and every badge, like the vanilla achievements

    // Every minigame, puzzle and survival trophy
    for (int i = 0; i < NUM_CHALLENGE_MODES && i < 100; i++)
    {
        GameMode aMode = static_cast<GameMode>(static_cast<int>(GameMode::GAMEMODE_SURVIVAL_NORMAL_STAGE_1) + i);
        uint32_t& aRecord = thePlayer->mChallengeRecords[i];
        if (aMode == GameMode::GAMEMODE_TREE_OF_WISDOM)
            aRecord = std::max<uint32_t>(aRecord, 1000);  // full-grown Tree of Wisdom
        else if (aMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN || aMode == GameMode::GAMEMODE_UPSELL || aMode == GameMode::GAMEMODE_INTRO)
            continue;
        else if (LawnApp::IsSurvivalNormal(aMode))
            aRecord = std::max<uint32_t>(aRecord, SURVIVAL_NORMAL_FLAGS);
        else if (LawnApp::IsSurvivalHard(aMode))
            aRecord = std::max<uint32_t>(aRecord, SURVIVAL_HARD_FLAGS);
        else if (LawnApp::IsSurvivalEndless(aMode) || LawnApp::IsEndlessScaryPotter(aMode) || LawnApp::IsEndlessIZombie(aMode))
            continue;
        else
            aRecord = std::max<uint32_t>(aRecord, 1);
    }

    // All achievements
    for (int i = 0; i < MAX_ACHIEVEMENTS; i++)
    {
        thePlayer->mEarnedAchievements[i] = true;
        thePlayer->mShownAchievements[i] = true;
    }

    // Everything bought from Crazy Dave
    uint32_t* aBuy = thePlayer->mPurchases;
    for (int i = STORE_ITEM_PLANT_GATLINGPEA; i <= STORE_ITEM_PLANT_IMITATER; i++)
        aBuy[i] = 1;
    for (int i = STORE_ITEM_PLANT_ICEBERG_LETTUCE; i <= STORE_ITEM_PLANT_HURRIKALE; i++)
        aBuy[i] = 1;   // PvZ 1.5: Iceberg Lettuce, every Power Mint, Macadamia Nut and Hurrikale
    aBuy[65] = 1;      // PvZ 1.5: Sky City counts as beaten (Sky map and jetpacks in Sandbox)
    aBuy[75] = 1;      // PvZ 1.5: Dino Marsh counts as beaten (Jurassic Marsh, Marsh map in Sandbox)
    aBuy[STORE_ITEM_PLANT_SKYSHOOTER] = 1;
    aBuy[67] = 5;      // PvZ 1.5: every Extra Level beaten
    aBuy[STORE_ITEM_PLANT_SPINAPPLE] = 1;
    aBuy[STORE_ITEM_PLANT_MOON_BEAN] = 1;
    aBuy[STORE_ITEM_PLANT_SKY_POT] = 1;
    aBuy[PURCHASE_AIR_ZOMBIES_SEEN] |= AIR_SEEN_CLOAK | AIR_SEEN_ATTACKER | AIR_SEEN_CARRIER | AIR_SEEN_DRAGON |
        (0x1Fu << 4) | (1u << 10) | (1u << 11);   // PvZ 1.5: the five dinosaurs, the Bully Zombie and the Brontosaurus stomp
    aBuy[STORE_ITEM_PLANT_MEGA_GATLING] = 1;
    aBuy[STORE_ITEM_PLANT_MEGA_DOOM] = 1;
    aBuy[STORE_ITEM_PLANT_MEGA_THREEPEATER] = 1;
    aBuy[76] = 5;      // PvZ 1.5: every Jurassic Marsh level beaten (the Primal plants)
    aBuy[78] = 1 | 2 | 4 | 32 | 64;   // PvZ 1.5: the Great Wall open, its Flower Pot skin (on), and the ice Snow Pea skin (on)
    aBuy[79] = 5;      // every Great Wall level beaten
    aBuy[STORE_ITEM_PLANT_MEGA_CHOMPER] = 1;
    aBuy[STORE_ITEM_BONUS_LAWN_MOWER] = 2;
    aBuy[STORE_ITEM_GOLD_WATERINGCAN] = 1;
    aBuy[STORE_ITEM_FERTILIZER] = PURCHASE_COUNT_OFFSET + 20;
    aBuy[STORE_ITEM_BUG_SPRAY] = PURCHASE_COUNT_OFFSET + 20;
    aBuy[STORE_ITEM_PHONOGRAPH] = 1;
    aBuy[STORE_ITEM_GARDENING_GLOVE] = 1;
    aBuy[STORE_ITEM_MUSHROOM_GARDEN] = 1;
    aBuy[STORE_ITEM_WHEEL_BARROW] = 1;
    aBuy[STORE_ITEM_STINKY_THE_SNAIL] = 1;
    aBuy[STORE_ITEM_PACKET_UPGRADE] = 4;
    aBuy[STORE_ITEM_POOL_CLEANER] = 1;
    aBuy[STORE_ITEM_ROOF_CLEANER] = 1;
    aBuy[STORE_ITEM_RAKE] = 3;
    aBuy[STORE_ITEM_AQUARIUM_GARDEN] = 1;
    aBuy[STORE_ITEM_CHOCOLATE] = PURCHASE_COUNT_OFFSET + 10;
    aBuy[STORE_ITEM_TREE_OF_WISDOM] = 1;
    aBuy[STORE_ITEM_TREE_FOOD] = PURCHASE_COUNT_OFFSET + 10;
    aBuy[STORE_ITEM_FIRSTAID] = 1;
    aBuy[STORE_ITEM_PLANT_FOOD_SLOT] = PLANTFOOD_MAX_SLOT_UPGRADES;
    aBuy[STORE_ITEM_PLANT_FOOD_FERTILIZER] = PURCHASE_COUNT_OFFSET + PLANTFOOD_MAX_FERTILIZER;

    // Every plant boosted
    for (int i = 0; i < static_cast<int>(SeedType::NUM_SEEDS_IN_CHOOSER); i++)
        PlantFood_SetSoldCount(thePlayer, static_cast<SeedType>(i), PLANTFOOD_SALES_TO_BOOST);
    // Max coins
    thePlayer->mCoins = 99999;

    // Zen Garden: emptied (anything in the wheelbarrow is kept), then ApplyFullUnlockMod puts one of each
    // normal plant in the gardens (v2.39; it used to be Melon-pults everywhere, Magnet-shrooms and Sea-shrooms).
    std::vector<PottedPlant> aKeep;
    for (int i = 0; i < thePlayer->mNumPottedPlants; i++)
    {
        if (thePlayer->mPottedPlant[i].mWhichZenGarden == GardenType::GARDEN_WHEELBARROW)
            aKeep.push_back(thePlayer->mPottedPlant[i]);
    }
    thePlayer->mNumPottedPlants = 0;
    for (const PottedPlant& aPlant : aKeep)
        thePlayer->mPottedPlant[thePlayer->mNumPottedPlants++] = aPlant;

    ApplyFullUnlockMod(thePlayer);   // v2.28: the mod's unlocks (also topped up later, see Cheats_UpdateApp); v2.39: after the gardens are emptied

    thePlayer->mPurchases[CHEATS_FULL_UNLOCK_INDEX] = CHEATS_FULL_UNLOCK_MARK;
    (void)theApp;
}

void Cheats_DoFullUnlock(LawnApp* theApp)
{
    PlayerInfo* aOld = theApp->mPlayerInfo;
    if (aOld == nullptr || Cheats_IsFullUnlockProfile(aOld))
        return;

    aOld->SaveDetails();
    PlayerInfo aCopy = *aOld;
    std::string aName = aOld->mName + " (full unlock)";

    PlayerInfo* aClone = theApp->mProfileMgr->GetProfile(aName);
    if (aClone == nullptr)
    {
        aClone = theApp->mProfileMgr->AddProfile(aName);
        if (aClone == nullptr)
            return;

        uint32_t aId = aClone->mId;
        uint32_t aUseSeq = aClone->mUseSeq;
        *aClone = aCopy;
        aClone->mName = aName;
        aClone->mId = aId;
        aClone->mUseSeq = aUseSeq;
    }

    ApplyFullUnlock(theApp, aClone);
    aClone->SaveDetails();

    theApp->mPlayerInfo = aClone;
    theApp->mProfileMgr->Save();
    theApp->mWidgetManager->MarkAllDirty();
    if (theApp->mGameSelector)
        theApp->mGameSelector->SyncProfile(true);
}

void Cheats_DrawFlexText(Graphics* g, LawnApp* theApp, int theRightX, int theBaselineY)
{
    if (!Cheats_IsFullUnlockProfile(theApp->mPlayerInfo))
        return;

    _Font* aFont = FONT_BRIANNETOD12 ? FONT_BRIANNETOD12 : FONT_BRIANNETOD16;
    if (aFont == nullptr)
        return;
    PvzpDrawString(g, "full unlock on, dont trust someone flexing.", theRightX, theBaselineY, aFont, Color(255, 255, 255, 70), DS_ALIGN_RIGHT);
}

// =====================================================================================
//  Challenges
// =====================================================================================

struct ModChallengeState
{
    int     mType = CHALLENGE_NONE;     // active challenge
    int     mLevel = 0;                 // 1..50
    int     mPendingType = CHALLENGE_NONE;
    int     mPendingLevel = 0;
    Board*  mAmbushBoard = nullptr;     // board that already got its ambush
    Board*  mRebellionBoard = nullptr;  // board the Rebellion health was set up for
    Board*  mEndangeredBoard = nullptr; // board that got its Puff-shrooms
    int     mEndangeredCount = 0;
    int     mPlayerHP = 0;
    int     mEnemyHP = 0;
    int     mExtraLevel = 0;            // Extra Levels: which sky level (1..NUM_EXTRA_LEVELS)
    int     mPendingExtraLevel = 0;
    int     mWorld = CHALLENGE_NONE;    // PvZ 1.5: a challenge played on an Extra Level (CHALLENGE_SKY_STORM or CHALLENGE_DINO_MARSH)
    int     mPendingWorld = CHALLENGE_NONE;
    Board*  mSkyBoard = nullptr;        // board the Sky City ship health was set up for
    int     mShipHP = 0;
    int     mSkyImpWave = 0;            // Extra Levels: last wave that sent Imp Attackers
    bool    mDragonSpawned = false;     // Sky 5 boss
    bool    mDragonDefeated = false;
    int     mDragonDelay = 0;           // Sky 5: ticks until the dragon arrives
    int     mShipFlash = 0;
    int     mEnemyTimer = 0;
    int     mHurtFlashPlayer = 0;
    int     mHurtFlashEnemy = 0;
    int     mOpeningPlants = 0;
    int     mEnemySun = 0;                              // Rebellion: the rebels' sun bank
    int     mEnemySunTimer = 0;                         // counts down to their next free sun
    int     mEnemyCooldown[SeedType::NUM_SEED_TYPES] = {};   // their seed packet recharge
    SeedType mEnemyNext = SeedType::SEED_NONE;          // what they're saving up for
    SeedType mGhostSeed = SeedType::SEED_NONE;          // a plant being carried from their packet to its tile
    int     mGhostCol = 0;
    int     mGhostRow = 0;
    int     mGhostAge = 0;
    float   mGhostFromX = 0.0f;
    float   mGhostFromY = 0.0f;
};
static const int REBEL_GHOST_TIME = 70;                 // ticks to carry a plant to its tile

static const int REBELLION_HP = 1000;         // your health
static const int REBELLION_ENEMY_HP = 1500;   // theirs: they get more
static ModChallengeState gChallenge;

// PvZ 1.5: true on that world's levels, also when another challenge is being played on one of them
static bool InWorld(int theType)
{
    return gChallenge.mType == theType || (gChallenge.mType != CHALLENGE_NONE && gChallenge.mWorld == theType);
}

// PvZ 1.5 Jurassic Marsh: a tab in Extra Levels. Its levels are Dino Marsh with mExtraLevel set.
// It opens (with the Marsh map in Sandbox) once you beat the Dino Marsh challenge.
static const int PURCHASE_DINO_MARSH_BEATEN = 75;   // PlayerInfo::mPurchases slot
static bool DinoMarshBeaten(LawnApp* theApp)
{
    return theApp && theApp->mPlayerInfo && theApp->mPlayerInfo->mPurchases[PURCHASE_DINO_MARSH_BEATEN] > 0;
}
static const int NUM_JURASSIC_LEVELS = 5;
// the Adventure level each one plays like (its waves and zombies): 1-4, 1-6, 1-7, 1-8, 1-9
static const int kJurassicAdventure[NUM_JURASSIC_LEVELS] = { 4, 6, 7, 8, 9 };
static const char* kJurassicNames[NUM_JURASSIC_LEVELS] = { "First Steps", "Raptor Run", "Stampede", "Tar Pits", "Extinction" };
static const char* kJurassicInfo[NUM_JURASSIC_LEVELS] = {
    "Easy: the dinosaurs come twice and leave sooner.",
    "The full herd, every 4 waves.",
    "The herd comes every 3 waves.",
    "The herd comes from wave 2 and stays longer.",
    "BOSS: the Zombot calls a Brontosaurus to stomp your plants!" };
// PvZ 1.5 Great Wall: a third Extra Levels tab. It opens from the Chinese zombies at the bottom of the
// Achievements screen ("TRAVEL TO GREAT WALL"). Flat stone: everything needs a Flower Pot, but nothing is slanted.
static const int PURCHASE_GREAT_WALL = 78;           // bits: 1 opened, 2 pot skin won, 4 skin on, 8 and 16 Almanac hints shown
static const int PURCHASE_GREAT_WALL_BEATEN = 79;    // how many Great Wall levels are beaten (in order)
static const uint32_t GW_OPEN = 1, GW_SKIN = 2, GW_SKIN_ON = 4, GW_HINT_ALMANAC = 8, GW_HINT_POT = 16;
static const int NUM_GREAT_WALL_LEVELS = 5;
static const int kGreatWallAdventure[NUM_GREAT_WALL_LEVELS] = { 4, 6, 7, 8, 9 };   // day levels: flat, no pool
static const char* kGreatWallNames[NUM_GREAT_WALL_LEVELS] = { "The Gate", "Watchtower", "Beacon Fire", "Dragon's Spine", "Ox-Demon King" };
static const char* kGreatWallInfo[NUM_GREAT_WALL_LEVELS] = {
    "Plain and Conehead zombies. Bring Flower Pots!",
    "Pole Vaulters and Buckets join in.",
    "Newspaper and Screen Door zombies.",
    "Footballers and Dancers storm the wall.",
    "BOSS: Dr. Zomboss as the Ox-Demon King!" };
static const char* kGreatWallReward[NUM_GREAT_WALL_LEVELS] = { "FLOWER POT SKIN", "", "", "", "" };
static uint32_t GreatWallBits(LawnApp* theApp)
{
    return theApp && theApp->mPlayerInfo ? static_cast<uint32_t>(theApp->mPlayerInfo->mPurchases[PURCHASE_GREAT_WALL]) : 0;
}
static void SetGreatWallBit(LawnApp* theApp, uint32_t theBit, bool theOn)
{
    if (theApp == nullptr || theApp->mPlayerInfo == nullptr)
        return;
    uint32_t aBits = GreatWallBits(theApp);
    uint32_t aNew = theOn ? (aBits | theBit) : (aBits & ~theBit);
    if (aNew != aBits)
    {
        theApp->mPlayerInfo->mPurchases[PURCHASE_GREAT_WALL] = aNew;
        theApp->mPlayerInfo->SaveDetails();
    }
}
static int GreatWallBeaten(LawnApp* theApp)
{
    if (theApp == nullptr || theApp->mPlayerInfo == nullptr)
        return 0;
    return std::clamp(static_cast<int>(theApp->mPlayerInfo->mPurchases[PURCHASE_GREAT_WALL_BEATEN]), 0, NUM_GREAT_WALL_LEVELS);
}
bool Cheats_GreatWallOpen(LawnApp* theApp) { return (GreatWallBits(theApp) & GW_OPEN) != 0; }
bool Cheats_PotSkinUnlocked(LawnApp* theApp) { return (GreatWallBits(theApp) & GW_SKIN) != 0; }
bool Cheats_PotSkinOn(LawnApp* theApp) { return (GreatWallBits(theApp) & (GW_SKIN | GW_SKIN_ON)) == (GW_SKIN | GW_SKIN_ON); }
void Cheats_TogglePotSkin(LawnApp* theApp)
{
    if (Cheats_PotSkinUnlocked(theApp))
        SetGreatWallBit(theApp, GW_SKIN_ON, !Cheats_PotSkinOn(theApp));
}
int Cheats_PotSkinHint(LawnApp* theApp, bool theMark, int theHint)
{
    uint32_t aBit = theHint == 1 ? GW_HINT_ALMANAC : GW_HINT_POT;
    if (!Cheats_PotSkinUnlocked(theApp) || (GreatWallBits(theApp) & aBit) != 0)
        return 0;   // nothing to say
    if (theMark)
        SetGreatWallBit(theApp, aBit, true);
    return theHint;
}
// PvZ 1.5 (v2.26): the ice Snow Pea skin, won by beating the Blizzard holiday special. Same slot as the pot skin.
static const uint32_t SP_SKIN = 32, SP_SKIN_ON = 64, SP_HINT_ALMANAC = 128, SP_HINT_ARROW = 256;
bool Cheats_SnowPeaSkinUnlocked(LawnApp* theApp) { return (GreatWallBits(theApp) & SP_SKIN) != 0; }
bool Cheats_SnowPeaSkinOn(LawnApp* theApp) { return (GreatWallBits(theApp) & (SP_SKIN | SP_SKIN_ON)) == (SP_SKIN | SP_SKIN_ON); }
void Cheats_ToggleSnowPeaSkin(LawnApp* theApp)
{
    if (Cheats_SnowPeaSkinUnlocked(theApp))
        SetGreatWallBit(theApp, SP_SKIN_ON, !Cheats_SnowPeaSkinOn(theApp));
}
int Cheats_SnowPeaSkinHint(LawnApp* theApp, bool theMark, int theHint)
{
    uint32_t aBit = theHint == 1 ? SP_HINT_ALMANAC : SP_HINT_ARROW;
    if (!Cheats_SnowPeaSkinUnlocked(theApp) || (GreatWallBits(theApp) & aBit) != 0)
        return 0;
    if (theMark)
        SetGreatWallBit(theApp, aBit, true);
    return theHint;
}
void Cheats_TravelToGreatWall(LawnApp* theApp)
{    if (theApp == nullptr || theApp->mPlayerInfo == nullptr)
        return;
    bool aFirst = !Cheats_GreatWallOpen(theApp);
    SetGreatWallBit(theApp, GW_OPEN, true);
    theApp->DoDialog(20106, true, "THE GREAT WALL", aFirst ?
        "You traveled to the Great Wall! Play its 5 levels in EXTRA LEVELS (in the MORE menu). Bring Flower Pots!" :
        "The Great Wall is open in EXTRA LEVELS (in the MORE menu).", "[DIALOG_BUTTON_OK]", Dialog::BUTTONS_FOOTER);
}
static const char* kJurassicReward[NUM_JURASSIC_LEVELS] = {
    "PRIMAL SUNFLOWER", "PRIMAL PEASHOOTER", "PRIMAL POTATO MINE", "PERFUME-SHROOM", "MEGA CHOMPER (shop)" };
// PvZ 1.5: how many Jurassic Marsh levels are beaten (you have to beat them in order)
static const int PURCHASE_JURASSIC_BEATEN = 76;     // PlayerInfo::mPurchases slot
int Cheats_JurassicBeaten(LawnApp* theApp)
{
    if (theApp == nullptr || theApp->mPlayerInfo == nullptr)
        return 0;
    return std::clamp(static_cast<int>(theApp->mPlayerInfo->mPurchases[PURCHASE_JURASSIC_BEATEN]), 0, NUM_JURASSIC_LEVELS);
}
bool Cheats_PrimalUnlocked(LawnApp* theApp, SeedType theSeedType)
{
    int aLevel = theSeedType == SeedType::SEED_PRIMAL_SUNFLOWER ? 1 : theSeedType == SeedType::SEED_PRIMAL_PEASHOOTER ? 2 :
        theSeedType == SeedType::SEED_PRIMAL_POTATOMINE ? 3 : theSeedType == SeedType::SEED_PERFUME_SHROOM ? 4 : 0;
    return aLevel > 0 && Cheats_JurassicBeaten(theApp) >= aLevel;
}

int Cheats_GreatWallLevel()
{
    return InWorld(CHALLENGE_GREAT_WALL) ? std::clamp(gChallenge.mExtraLevel, 0, NUM_GREAT_WALL_LEVELS) : 0;
}

static bool SandboxOnGreatWall();
bool Cheats_IsGreatWall()
{
    return Cheats_GreatWallLevel() > 0 || SandboxOnGreatWall();   // a Great Wall level, or Sandbox on the Wall map
}

int Cheats_JurassicLevel()
{
    return InWorld(CHALLENGE_DINO_MARSH) ? std::clamp(gChallenge.mExtraLevel, 0, NUM_JURASSIC_LEVELS) : 0;
}

static const char* ChallengeName(int theType)
{
    switch (theType)
    {
    case CHALLENGE_FRIENDLY_FIRE:   return "Friendly Fire";
    case CHALLENGE_AMBUSH:          return "Ambush";
    case CHALLENGE_REBELLION:       return "Rebellion";
    case CHALLENGE_SLEEP_DEPRIVED:  return "Sleep Deprived";
    case CHALLENGE_GIGA_GATHERING:  return "Giga Gathering";
    case CHALLENGE_INFLATION:       return "Inflation";
    case CHALLENGE_GOOD_CHOICE:     return "Good Choice";
    case CHALLENGE_ENDANGERED:      return "Endangered";
    case CHALLENGE_MIRROR:          return "Mirror";
    case CHALLENGE_SKY_CITY:        return "Sky City";
    case CHALLENGE_SKY_STORM:       return "Extra Level";
    case CHALLENGE_DINO_MARSH:      return "Dino Marsh";
    case CHALLENGE_GREAT_WALL:      return "Great Wall";
    case CHALLENGE_CUSTOM_MAP:      return "Custom Map";
    case CHALLENGE_HOLIDAY_BLIZZARD: return "Blizzard";
    case CHALLENGE_HOLIDAY_PLANTOWEEN: return "Plant-o-ween";
    case CHALLENGE_HOLIDAY_FOOD_FIGHT: return "Food Fight";
    case CHALLENGE_HOLIDAY_APRIL_FOOLS: return "April Fools";
    default:                        return "";
    }
}

// Levels a challenge can't be played on
static bool ChallengeLevelLocked(int theType, int theLevel)   // theLevel 1..50
{
    int aArea = (theLevel - 1) / 10;   // 0 day, 1 night, 2 pool, 3 fog, 4 roof
    if (theType == CHALLENGE_SLEEP_DEPRIVED && (aArea == 1 || aArea == 3))
        return true;   // night and fog: mushrooms would be awake anyway
    if (theType == CHALLENGE_REBELLION && (theLevel % 10 == 5 || theLevel == 50))
        return true;   // mini-game levels and Dr. Zomboss need zombies
    if (theType == CHALLENGE_GOOD_CHOICE && (theLevel % 10 == 5 || theLevel % 10 == 0))
        return true;   // mini-game and conveyor-belt levels have no seed picking
    if ((theType == CHALLENGE_ENDANGERED || theType == CHALLENGE_MIRROR) && theLevel % 10 == 5)
        return true;   // mini-game levels have their own rules
    return false;
}

bool Cheats_BlocksZombieSpawning()
{
    // Sky 5: no waves at all, every zombie comes from the dragon
    return Cheats_IsSandbox() || gChallenge.mType == CHALLENGE_REBELLION || gChallenge.mDragonDefeated || Cheats_ExtraLevel() == 5 ||
        Cheats_JurassicLevel() == 5 ||   // PvZ 1.5: the Jurassic Marsh 5 Zombot calls in its own zombies
        Cheats_GreatWallLevel() == 5 ||  // and Dr. Zomboss on Great Wall 5
        CustomMaps_Rule(GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_9);   // v2.69: an I, Zombie map
}

bool Cheats_DragonDefeated()
{
    return gChallenge.mDragonDefeated;
}

void Cheats_SetDragonDefeated()
{
    gChallenge.mDragonDefeated = true;
}

bool Cheats_ForceSleep(Plant* thePlant)
{
    if (gChallenge.mType != CHALLENGE_SLEEP_DEPRIVED || thePlant->mBoard == nullptr || thePlant->mApp->mGameScene != GameScenes::SCENE_PLAYING)
        return false;
    switch (thePlant->mSeedType)
    {
    case SeedType::SEED_INSTANT_COFFEE:
    case SeedType::SEED_LILYPAD:
    case SeedType::SEED_FLOWERPOT:
    case SeedType::SEED_IMITATER:
        return false;
    default:
        return true;
    }
}

bool Cheats_NoPlantFoodWakeUp()
{
    return gChallenge.mType == CHALLENGE_SLEEP_DEPRIVED;
}

// PvZ 1.5 (v2.63): April Fools: every Conehead wears 10 cones and every Buckethead 20 buckets, each with its own health
static const int APRIL_CONES = 10, APRIL_BUCKETS = 20;
static void MakeAprilStack(Zombie* theZombie)   // v2.65: also for the Sandbox's 10 CONE and 20 BUCKET
{
    if (theZombie == nullptr || theZombie->mAprilStack > 0)
        return;
    if (theZombie->mZombieType == ZombieType::ZOMBIE_TRAFFIC_CONE)
        theZombie->mAprilStack = APRIL_CONES;
    else if (theZombie->mZombieType == ZombieType::ZOMBIE_PAIL)
        theZombie->mAprilStack = APRIL_BUCKETS;
    else
        return;
    theZombie->mHelmHealth *= theZombie->mAprilStack;
    theZombie->mHelmMaxHealth = theZombie->mHelmHealth;
}
static void AprilFoolsZombie(Zombie* theZombie)
{
    if (gChallenge.mType != CHALLENGE_HOLIDAY_APRIL_FOOLS || !theZombie->IsOnBoard())
        return;
    MakeAprilStack(theZombie);
}

// v2.68: a Magnet-shroom can't lift 20 buckets. It tugs for a second (the pile shakes), then the whole pile
// flies off the zombie at it and crushes it and the plant behind it.
static const int APRIL_PULL_TICKS = 100, APRIL_FLY_TICKS = 40;

bool Cheats_AprilMagnetTry(Plant* theMagnet, Zombie* theZombie)
{
    if (theZombie->mAprilStack <= 1 || theZombie->mHelmType != HelmType::HELMTYPE_PAIL || theZombie->mHelmHealth <= 0)
        return false;
    theZombie->mAprilPull = APRIL_PULL_TICKS;
    theZombie->mAprilPullPlant = static_cast<PlantID>(theMagnet->mBoard->mPlants.DataArrayGetID(theMagnet));
    theZombie->mAprilCrushCol = theMagnet->mPlantCol;
    theZombie->mAprilCrushRow = theMagnet->mRow;
    return true;
}

static int AprilPiecesLeft(Zombie* theZombie)
{
    if (theZombie->mAprilStack <= 0 || theZombie->mHelmMaxHealth <= 0)
        return 0;
    int aPer = std::max(1, theZombie->mHelmMaxHealth / theZombie->mAprilStack);
    return std::clamp((theZombie->mHelmHealth + aPer - 1) / aPer, 1, theZombie->mAprilStack);
}

void Cheats_UpdateAprilPull(Zombie* theZombie)
{
    Board* aBoard = theZombie->mBoard;
    if (aBoard == nullptr || (theZombie->mAprilPull <= 0 && theZombie->mAprilFly <= 0))
        return;
    if (theZombie->mAprilPull > 0)
    {
        Plant* aMagnet = aBoard->mPlants.DataArrayTryToGet(static_cast<unsigned int>(theZombie->mAprilPullPlant));
        if (aMagnet == nullptr || aMagnet->mDead || theZombie->IsDeadOrDying() || theZombie->mHelmType != HelmType::HELMTYPE_PAIL)
        {
            theZombie->mAprilPull = 0;   // the magnet or the pile is gone: never mind
            return;
        }
        if (--theZombie->mAprilPull > 0)
            return;
        // it can't hold on: the pile comes off and flies at the magnet
        float aX = theZombie->mPosX + 60.0f, aY = theZombie->mPosY;
        theZombie->GetTrackPosition("anim_bucket", aX, aY);
        theZombie->mAprilFlyPieces = AprilPiecesLeft(theZombie);
        theZombie->mAprilFlyDX = aMagnet->mX + 20.0f - aX;
        theZombie->mAprilFlyDY = aMagnet->mY + 10.0f - aY;
        theZombie->mHelmHealth = 0;
        theZombie->mHelmType = HelmType::HELMTYPE_NONE;
        theZombie->ReanimShowPrefix("anim_bucket", RENDER_GROUP_HIDDEN);
        theZombie->ReanimShowPrefix("anim_hair", RENDER_GROUP_NORMAL);
        theZombie->mAprilFly = APRIL_FLY_TICKS;
        theZombie->mApp->PlayFoley(FoleyType::FOLEY_MAGNETSHROOM);
        return;
    }
    if (--theZombie->mAprilFly > 0)
        return;
    // CRASH: the magnet and the plant behind it are flattened
    for (Plant* aPlant : aBoard->mPlants)
    {
        if (aPlant->mDead || aPlant->mRow != theZombie->mAprilCrushRow)
            continue;
        if (aPlant->mPlantCol == theZombie->mAprilCrushCol || aPlant->mPlantCol == theZombie->mAprilCrushCol - 1)
            aPlant->Die();
    }
    theZombie->mApp->PlaySample(SOUND_GARGANTUAR_THUMP);
    aBoard->ShakeBoard(1, 4);
    theZombie->mAprilFlyPieces = 0;
}

void Cheats_DrawAprilStack(Zombie* theZombie, Reanimation* theBodyReanim, Graphics* g)
{
    if (theZombie->mAprilFly > 0 && theZombie->mAprilFlyPieces > 0 && theBodyReanim != nullptr && theBodyReanim->TrackExists("anim_bucket"))
    {
        // v2.68: the whole pile in the air, arcing over to the magnet
        int aIndex = theBodyReanim->FindTrackIndex("anim_bucket");
        float f = 1.0f - static_cast<float>(theZombie->mAprilFly) / APRIL_FLY_TICKS;
        float aStep = 17.0f * theBodyReanim->mOverlayMatrix.m11;
        float aOldX = theBodyReanim->mOverlayMatrix.m02, aOldY = theBodyReanim->mOverlayMatrix.m12;
        float aBaseX = aOldX + theZombie->mAprilFlyDX * f, aBaseY = aOldY + theZombie->mAprilFlyDY * f - sinf(f * 3.14159f) * 90.0f;
        PvzpTriangleGroup aGroup;
        for (int i = 0; i < theZombie->mAprilFlyPieces; i++)
        {
            theBodyReanim->mOverlayMatrix.m02 = aBaseX;
            theBodyReanim->mOverlayMatrix.m12 = aBaseY - aStep * i;
            theBodyReanim->DrawTrack(g, aIndex, RENDER_GROUP_NORMAL, &aGroup);
            aGroup.DrawGroup(g);
        }
        theBodyReanim->mOverlayMatrix.m02 = aOldX;
        theBodyReanim->mOverlayMatrix.m12 = aOldY;
        return;
    }
    if (theZombie->mAprilStack <= 1 || theZombie->mHelmHealth <= 0 || theZombie->mHelmMaxHealth <= 0 || theBodyReanim == nullptr)
        return;
    bool aCone = theZombie->mHelmType == HelmType::HELMTYPE_TRAFFIC_CONE;
    if (!aCone && theZombie->mHelmType != HelmType::HELMTYPE_PAIL)
        return;
    const char* aTrack = aCone ? "anim_cone" : "anim_bucket";
    if (!theBodyReanim->TrackExists(aTrack))
        return;
    int aIndex = theBodyReanim->FindTrackIndex(aTrack);
    // one piece falls off for every piece's worth of health lost
    int aPer = theZombie->mHelmMaxHealth / theZombie->mAprilStack;
    int aLeft = std::clamp((theZombie->mHelmHealth + aPer - 1) / aPer, 1, theZombie->mAprilStack);
    float aStep = (aCone ? 13.0f : 17.0f) * theBodyReanim->mOverlayMatrix.m11;   // how far up each one sits (a guess)
    float aOldY = theBodyReanim->mOverlayMatrix.m12, aOldX = theBodyReanim->mOverlayMatrix.m02;
    PvzpTriangleGroup aGroup;
    for (int i = 1; i < aLeft; i++)
    {
        // v2.68: while a magnet tugs, the pile wobbles, more at the top
        float aWobble = theZombie->mAprilPull > 0 ? sinf(theZombie->mAprilPull * 0.9f + i * 0.5f) * i * 0.6f : 0.0f;
        theBodyReanim->mOverlayMatrix.m02 = aOldX + aWobble;
        theBodyReanim->mOverlayMatrix.m12 = aOldY - aStep * i;
        theBodyReanim->DrawTrack(g, aIndex, RENDER_GROUP_NORMAL, &aGroup);
        aGroup.DrawGroup(g);
    }
    theBodyReanim->mOverlayMatrix.m02 = aOldX;
    theBodyReanim->mOverlayMatrix.m12 = aOldY;
}

void Cheats_OnZombieInit(Zombie* theZombie)
{
    AprilFoolsZombie(theZombie);
    if (gChallenge.mType != CHALLENGE_GIGA_GATHERING || !theZombie->IsOnBoard())
        return;
    theZombie->mBodyHealth *= 2;    theZombie->mBodyMaxHealth *= 2;
    theZombie->mHelmHealth *= 2;    theZombie->mHelmMaxHealth *= 2;
    theZombie->mShieldHealth *= 2;  theZombie->mShieldMaxHealth *= 2;
    theZombie->mFlyingHealth *= 2;  theZombie->mFlyingMaxHealth *= 2;
}

int Cheats_AdjustPlantCost(int theCost)
{
    return gChallenge.mType == CHALLENGE_INFLATION ? theCost * 2 : theCost;
}

// Good Choice kinds
enum SeedKind { KIND_BASE, KIND_SUN, KIND_ATTACKER, KIND_SUPPORT };

static SeedKind GetSeedKind(SeedType theSeedType)
{
    switch (theSeedType)
    {
    case SeedType::SEED_LILYPAD:
    case SeedType::SEED_FLOWERPOT:
        return KIND_BASE;
    case SeedType::SEED_SUNFLOWER:
    case SeedType::SEED_TWINSUNFLOWER:
    case SeedType::SEED_SUNSHROOM:
        return KIND_SUN;
    case SeedType::SEED_PEASHOOTER:
    case SeedType::SEED_SKYSHOOTER:
    case SeedType::SEED_SNOWPEA:
    case SeedType::SEED_REPEATER:
    case SeedType::SEED_THREEPEATER:
    case SeedType::SEED_SPLITPEA:
    case SeedType::SEED_GATLINGPEA:
    case SeedType::SEED_LEFTPEATER:
    case SeedType::SEED_PUFFSHROOM:
    case SeedType::SEED_SCAREDYSHROOM:
    case SeedType::SEED_FUMESHROOM:
    case SeedType::SEED_GLOOMSHROOM:
    case SeedType::SEED_SEASHROOM:
    case SeedType::SEED_CACTUS:
    case SeedType::SEED_STARFRUIT:
    case SeedType::SEED_CABBAGEPULT:
    case SeedType::SEED_ICEBERG_LETTUCE:
    case SeedType::SEED_KERNELPULT:
    case SeedType::SEED_MELONPULT:
    case SeedType::SEED_WINTERMELON:
    case SeedType::SEED_CATTAIL:
    case SeedType::SEED_CHOMPER:
    case SeedType::SEED_SPIKEWEED:
    case SeedType::SEED_SPIKEROCK:
    case SeedType::SEED_COBCANNON:
        return KIND_ATTACKER;
    default:
        return KIND_SUPPORT;   // instant-use and support plants
    }
}

static bool LevelNeedsBase(Board* theBoard)
{
    return theBoard->StageHasPool() || theBoard->StageHasRoof();
}

int Cheats_SeedBankSizeOverride(Board* theBoard)
{
    if (gChallenge.mType != CHALLENGE_GOOD_CHOICE)
        return 0;
    return LevelNeedsBase(theBoard) ? 4 : 3;
}

bool Cheats_GoodChoiceBlocks(SeedChooserScreen* theChooser, SeedType theSeedType)
{
    if (gChallenge.mType != CHALLENGE_GOOD_CHOICE || theSeedType == SeedType::SEED_NONE)
        return false;

    SeedKind aKind = GetSeedKind(theSeedType);
    if (aKind == KIND_BASE && !LevelNeedsBase(theChooser->mBoard))
        return true;   // no water or roof here: no spare slot for pots and lily pads

    if (theChooser->mChosenSeeds[theSeedType].mSeedState != ChosenSeedState::SEED_IN_CHOOSER)
        return false;  // already picked: let it be clicked back out

    for (int i = 0; i < static_cast<int>(SeedType::NUM_SEEDS_IN_CHOOSER); i++)
    {
        const ChosenSeed& aChosen = theChooser->mChosenSeeds[i];
        bool aPicked = aChosen.mSeedState == ChosenSeedState::SEED_IN_BANK || aChosen.mSeedState == ChosenSeedState::SEED_FLYING_TO_BANK;
        if (aPicked && GetSeedKind(static_cast<SeedType>(i)) == aKind)
            return true;   // already have one of this kind
    }
    return false;
}

bool Cheats_SkipDavePicks()
{
    return gChallenge.mType == CHALLENGE_GOOD_CHOICE;
}

bool Cheats_IsChallenge()
{
    return gChallenge.mType != CHALLENGE_NONE;
}

int Cheats_ChallengeLevel()
{
    return gChallenge.mType != CHALLENGE_NONE ? gChallenge.mLevel : 0;
}

// Wipes everything a challenge remembers about the board it was played on (health bars, ship,
// rebels...), keeping only which challenge and level it is. A new board is often made at the
// same address as the old one, so without this the old health (even 0) carried over.
static void ResetChallengeBoardState()
{
    ModChallengeState aFresh;
    aFresh.mType = gChallenge.mType;
    aFresh.mLevel = gChallenge.mLevel;
    aFresh.mExtraLevel = gChallenge.mExtraLevel;
    aFresh.mPendingType = gChallenge.mPendingType;
    aFresh.mPendingLevel = gChallenge.mPendingLevel;
    aFresh.mPendingExtraLevel = gChallenge.mPendingExtraLevel;
    aFresh.mWorld = gChallenge.mWorld;
    aFresh.mPendingWorld = gChallenge.mPendingWorld;
    gChallenge = aFresh;
}

void Cheats_ResetChallengeBoard()
{
    ResetChallengeBoardState();
}

static void StartChallenge(LawnApp* theApp)
{
    theApp->KillGameSelector();
    ResetChallengeBoardState();
    theApp->mGameMode = gChallenge.mType == CHALLENGE_CUSTOM_MAP ? static_cast<GameMode>(CustomMaps_PlayGameMode()) : GameMode::GAMEMODE_ADVENTURE;   // v2.69: I, Zombie maps
    theApp->NewGame();     // not PreNewGame: that would erase the real Adventure save
}

bool Cheats_RestartChallenge(LawnApp* theApp, GameMode theGameMode)
{
    if (gChallenge.mType == CHALLENGE_NONE)
        return false;
    if (theGameMode != GameMode::GAMEMODE_ADVENTURE && !(gChallenge.mType == CHALLENGE_CUSTOM_MAP && theGameMode == CustomMaps_PlayGameMode()))
    {
        gChallenge = ModChallengeState();
        return false;
    }
    StartChallenge(theApp);   // "Restart Level" replays the same challenge level
    return true;
}

static bool SkyCityBeaten(LawnApp* theApp);
static void CheckHolidayUnlock(LawnApp* theApp);

// PvZ 1.5 holiday specials (v2.22+): each opens for good once the game is played in its month
static const int PURCHASE_HOLIDAY = 71;          // the unlock-flags slot (air zombies, dinosaurs, achievements...)
struct HolidayDef
{
    int         mType;          // CHALLENGE_HOLIDAY_*
    const char* mName;
    const char* mInfo;
    const char* mMonthName;
    int         mMonth;         // tm_mon: 0 January .. 11 December
    int         mSlot;          // the mPurchases slot its unlock bit is in (71 was full by v2.31)
    uint32_t    mBit;
    int         mLevel;         // the Adventure level it's played on
};
static const HolidayDef kHolidays[] = {
    { CHALLENGE_HOLIDAY_BLIZZARD,   "BLIZZARD",     "Dr. Zomboss on a snowy roof, in a blizzard",       "DECEMBER", 11, 71, 4096,     50 },   // 5-10
    { CHALLENGE_HOLIDAY_PLANTOWEEN, "PLANT-O-WEEN", "A spooky conveyor belt night, lost in the fog",    "OCTOBER",  9,  71, 1u << 30, 20 },   // 2-10, with fog (v2.27)
    { CHALLENGE_HOLIDAY_FOOD_FIGHT, "FOOD FIGHT",   "A Thanksgiving conveyor belt of pults and Squash", "NOVEMBER", 10, 78, 512,      10 },   // 1-10 (v2.31)
    { CHALLENGE_HOLIDAY_APRIL_FOOLS, "APRIL FOOLS", "Coneheads with 10 cones, Bucketheads with 20 buckets!", "APRIL", 3, 78, 8192, 9 },   // 1-9 (v2.63)
};

// v2.70: Blizzard Survival / Endless are the Roof survival game modes with this flag on
static bool gBlizzardSurvival = false;
void Cheats_StartBlizzardSurvival(LawnApp* theApp, bool theEndless)
{
    gBlizzardSurvival = true;   // from page 2 of the Survival screen
    theApp->PreNewGame(theEndless ? GameMode::GAMEMODE_SURVIVAL_ENDLESS_STAGE_5 : GameMode::GAMEMODE_SURVIVAL_NORMAL_STAGE_5, false);
}
bool Cheats_BlizzardSurvival()
{
    LawnApp* aApp = static_cast<LawnApp*>(gSexyAppBase);
    return gBlizzardSurvival && aApp && (aApp->mGameMode == GameMode::GAMEMODE_SURVIVAL_NORMAL_STAGE_5 ||
        aApp->mGameMode == GameMode::GAMEMODE_SURVIVAL_ENDLESS_STAGE_5);
}
static constexpr int NUM_HOLIDAYS = static_cast<int>(sizeof(kHolidays) / sizeof(kHolidays[0]));
static bool HolidayUnlocked(LawnApp* theApp, int theHoliday)
{
    return theApp->mPlayerInfo && (theApp->mPlayerInfo->mPurchases[kHolidays[theHoliday].mSlot] & kHolidays[theHoliday].mBit) != 0;
}
static bool HolidayBlizzardUnlocked(LawnApp* theApp) { return HolidayUnlocked(theApp, 0); }

bool Cheats_IsPlantoween()
{
    return gChallenge.mType == CHALLENGE_HOLIDAY_PLANTOWEEN;
}
bool Cheats_IsFoodFight()
{
    return gChallenge.mType == CHALLENGE_HOLIDAY_FOOD_FIGHT;
}

// v2.28: the Ghost Pepper, won by beating Plant-o-ween (the last free bit of slot 71)
static const uint32_t GHOST_PEPPER_BIT = 1u << 31;
bool Cheats_GhostPepperUnlocked(LawnApp* theApp)
{
    return theApp->mPlayerInfo && (theApp->mPlayerInfo->mPurchases[PURCHASE_HOLIDAY] & GHOST_PEPPER_BIT) != 0;
}

// v2.64: the Applejack Shooter, won by beating April Fools (slot 78 bit 16384)
static const uint32_t APPLEJACK_BIT = 16384;
bool Cheats_ApplejackUnlocked(LawnApp* theApp)
{
    return theApp->mPlayerInfo && (theApp->mPlayerInfo->mPurchases[78] & APPLEJACK_BIT) != 0;
}

// v2.32: the Cornucopia-pult, won by beating Food Fight (slot 78 bit 1024)
static const uint32_t CORNUCOPIA_BIT = 1024;
bool Cheats_CornucopiaUnlocked(LawnApp* theApp)
{
    return theApp->mPlayerInfo && (theApp->mPlayerInfo->mPurchases[78] & CORNUCOPIA_BIT) != 0;
}
// ---- Extra Levels: a sky world that starts easy (like the first level of a world) and ramps up ----
static const int NUM_EXTRA_LEVELS = 5;
static const int PURCHASE_EXTRA_LEVELS_BEATEN = 67;   // mPurchases slot: how many extra levels are beaten

struct ExtraLevelDef
{
    const char* mName;
    const char* mInfo;
    int         mWaves;
    int         mPointsPercent;    // zombie points per wave, 100 = normal
    int         mShipHP;
    std::vector<ZombieType> mZombies;
};

static const ExtraLevelDef gExtraLevels[NUM_EXTRA_LEVELS] = {
    { "Takeoff",         "One flag. Plain and Conehead zombies only.", 10, 100, 1000,
      { ZombieType::ZOMBIE_NORMAL, ZombieType::ZOMBIE_FLAG, ZombieType::ZOMBIE_TRAFFIC_CONE } },
    { "Cloud Cover",     "Two flags. CLOAK ZOMBIES, Buckets and Pole Vaulters.", 20, 100, 1000,
      { ZombieType::ZOMBIE_NORMAL, ZombieType::ZOMBIE_FLAG, ZombieType::ZOMBIE_TRAFFIC_CONE, ZombieType::ZOMBIE_PAIL,
        ZombieType::ZOMBIE_POLEVAULTER } },
    { "Headwind",        "Two flags. IMP ATTACKERS and IMP CARRIERS!", 20, 125, 1000,
      { ZombieType::ZOMBIE_NORMAL, ZombieType::ZOMBIE_FLAG, ZombieType::ZOMBIE_TRAFFIC_CONE, ZombieType::ZOMBIE_PAIL,
        ZombieType::ZOMBIE_NEWSPAPER, ZombieType::ZOMBIE_DOOR, ZombieType::ZOMBIE_BALLOON } },
    { "Turbulence",      "Three flags. Football, Dancers and more Imp Carriers.", 30, 125, 1000,
      { ZombieType::ZOMBIE_NORMAL, ZombieType::ZOMBIE_FLAG, ZombieType::ZOMBIE_TRAFFIC_CONE, ZombieType::ZOMBIE_PAIL,
        ZombieType::ZOMBIE_DOOR, ZombieType::ZOMBIE_BALLOON, ZombieType::ZOMBIE_FOOTBALL, ZombieType::ZOMBIE_DANCER } },
    { "Dark Dragon",     "BOSS: the Zombot Dark Dragon calls in every zombie. Mushrooms stay awake in the storm.", 10, 100, 1000,
      { ZombieType::ZOMBIE_NORMAL, ZombieType::ZOMBIE_FLAG, ZombieType::ZOMBIE_TRAFFIC_CONE, ZombieType::ZOMBIE_PAIL,
        ZombieType::ZOMBIE_DOOR, ZombieType::ZOMBIE_BALLOON, ZombieType::ZOMBIE_FOOTBALL } },
};

static const ExtraLevelDef* CurrentExtraLevel()
{
    if (!InWorld(CHALLENGE_SKY_STORM))
        return nullptr;
    return &gExtraLevels[std::clamp(gChallenge.mExtraLevel, 1, NUM_EXTRA_LEVELS) - 1];
}

static int ExtraLevelsBeaten(LawnApp* theApp)
{
    if (theApp == nullptr || theApp->mPlayerInfo == nullptr)
        return 0;
    int aBeaten = static_cast<int>(theApp->mPlayerInfo->mPurchases[PURCHASE_EXTRA_LEVELS_BEATEN]);
    if (theApp->mPlayerInfo->mPurchases[STORE_ITEM_PLANT_SKYSHOOTER] > 0)
        aBeaten = std::max(aBeaten, 1);   // old saves that beat the first Storm Front
    return std::clamp(aBeaten, 0, NUM_EXTRA_LEVELS);
}

static int ShipMaxHP()
{
    const ExtraLevelDef* aDef = CurrentExtraLevel();
    return aDef ? aDef->mShipHP : 1000;
}

int Cheats_SkyNumWaves(int theNumWaves)
{
    if (const ExtraLevelDef* aDef = CurrentExtraLevel())
        return aDef->mWaves;
    return Cheats_IsSkyCity() ? std::min(theNumWaves, 20) : theNumWaves;
}

int Cheats_ExtraLevelsBeaten(LawnApp* theApp)
{
    return ExtraLevelsBeaten(theApp);
}

int Cheats_ExtraLevel()
{
    return InWorld(CHALLENGE_SKY_STORM) ? std::clamp(gChallenge.mExtraLevel, 1, NUM_EXTRA_LEVELS) : 0;
}

int Cheats_SkyZombiePoints(int thePoints)
{
    if (const ExtraLevelDef* aDef = CurrentExtraLevel())
        return std::max(1, thePoints * aDef->mPointsPercent / 100);
    return thePoints;
}

// PvZ 1.5 (v2.67): a challenge that gives a new plant drops its seed packet and shows it on the award screen,
// like a new plant in Adventure
static SeedType gModAwardSeed = SeedType::SEED_NONE;
static std::string gModAwardMessage;
static const char* gModAwardTitle = "CHALLENGE COMPLETE!";

SeedType Cheats_WinSeed(LawnApp* theApp)
{
    if (theApp == nullptr || theApp->mPlayerInfo == nullptr || gChallenge.mType == CHALLENGE_NONE)
        return SeedType::SEED_NONE;
    if (gChallenge.mWorld != CHALLENGE_NONE && gChallenge.mWorld != gChallenge.mType)
        return SeedType::SEED_NONE;   // a challenge played on an Extra Level gives no Extra Level rewards
    if (gChallenge.mType == CHALLENGE_SKY_STORM)
    {
        int aLevel = std::clamp(gChallenge.mExtraLevel, 1, NUM_EXTRA_LEVELS);
        static const int kItems[4] = { STORE_ITEM_PLANT_SKYSHOOTER, STORE_ITEM_PLANT_SPINAPPLE, STORE_ITEM_PLANT_MOON_BEAN, STORE_ITEM_PLANT_SKY_POT };
        static const SeedType kSeeds[4] = { SeedType::SEED_SKYSHOOTER, SeedType::SEED_SPINAPPLE, SeedType::SEED_MOON_BEAN, SeedType::SEED_SKY_POT };
        return aLevel <= 4 && theApp->mPlayerInfo->mPurchases[kItems[aLevel - 1]] == 0 ? kSeeds[aLevel - 1] : SeedType::SEED_NONE;
    }
    if (Cheats_GreatWallLevel() > 0)
        return SeedType::SEED_NONE;
    if (int aLevel = Cheats_JurassicLevel(); aLevel >= 1 && aLevel <= 4)
    {
        static const SeedType kSeeds[4] = { SeedType::SEED_PRIMAL_SUNFLOWER, SeedType::SEED_PRIMAL_PEASHOOTER, SeedType::SEED_PRIMAL_POTATOMINE, SeedType::SEED_PERFUME_SHROOM };
        return Cheats_JurassicBeaten(theApp) < aLevel ? kSeeds[aLevel - 1] : SeedType::SEED_NONE;
    }
    if (gChallenge.mType == CHALLENGE_HOLIDAY_PLANTOWEEN && !Cheats_GhostPepperUnlocked(theApp))
        return SeedType::SEED_GHOST_PEPPER;
    if (gChallenge.mType == CHALLENGE_HOLIDAY_FOOD_FIGHT && !Cheats_CornucopiaUnlocked(theApp))
        return SeedType::SEED_CORNUCOPIA_PULT;
    if (gChallenge.mType == CHALLENGE_HOLIDAY_APRIL_FOOLS && !Cheats_ApplejackUnlocked(theApp))
        return SeedType::SEED_APPLEJACK_SHOOTER;
    return SeedType::SEED_NONE;
}

SeedType Cheats_ModAwardSeed()
{
    return gModAwardSeed;
}

void Cheats_ModAwardDone(LawnApp* theApp)
{
    gModAwardSeed = SeedType::SEED_NONE;
    theApp->ShowGameSelector();   // leaves the challenge
    theApp->DoDialog(20102, true, gModAwardTitle, gModAwardMessage, "[DIALOG_BUTTON_OK]", Dialog::BUTTONS_FOOTER);
}

bool Cheats_FinishChallenge(LawnApp* theApp)
{
    if (gChallenge.mType == CHALLENGE_NONE)
        return false;
    SeedType aWonSeed = Cheats_WinSeed(theApp);   // v2.67: before the rewards below are saved

    std::string aMessage;
    if (gChallenge.mType == CHALLENGE_CUSTOM_MAP)
        aMessage = std::format("You beat {}!", CustomMaps_PlayMap().mName);   // PvZ 1.5
    else if (gChallenge.mWorld == CHALLENGE_SKY_STORM && gChallenge.mType != CHALLENGE_SKY_STORM)
    {
        int aLevel = std::clamp(gChallenge.mExtraLevel, 1, NUM_EXTRA_LEVELS);   // PvZ 1.5: a challenge on an Extra Level
        aMessage = std::format("You beat {} on Sky {}: {}!", ChallengeName(gChallenge.mType), aLevel, gExtraLevels[aLevel - 1].mName);
    }
    else if (gChallenge.mWorld == CHALLENGE_DINO_MARSH && gChallenge.mType != CHALLENGE_DINO_MARSH)
    {
        int aLevel = std::clamp(gChallenge.mExtraLevel, 1, NUM_JURASSIC_LEVELS);
        aMessage = std::format("You beat {} on Jurassic Marsh {}: {}!", ChallengeName(gChallenge.mType), aLevel, kJurassicNames[aLevel - 1]);
    }
    else if (gChallenge.mWorld == CHALLENGE_GREAT_WALL && gChallenge.mType != CHALLENGE_GREAT_WALL)
    {
        int aLevel = std::clamp(gChallenge.mExtraLevel, 1, NUM_GREAT_WALL_LEVELS);
        aMessage = std::format("You beat {} on Great Wall {}: {}!", ChallengeName(gChallenge.mType), aLevel, kGreatWallNames[aLevel - 1]);
    }
    else if (Cheats_GreatWallLevel() > 0)
    {
        // PvZ 1.5: level 1 gives the Flower Pot skin
        int aLevel = Cheats_GreatWallLevel();
        const char* aName = kGreatWallNames[aLevel - 1];
        bool aFirst = theApp->mPlayerInfo && GreatWallBeaten(theApp) < aLevel;
        bool aSkin = aLevel == 1 && theApp->mPlayerInfo && !Cheats_PotSkinUnlocked(theApp);
        if (aFirst)
        {
            theApp->mPlayerInfo->mPurchases[PURCHASE_GREAT_WALL_BEATEN] = aLevel;
            theApp->mPlayerInfo->SaveDetails();
        }
        if (aSkin)
            SetGreatWallBit(theApp, GW_SKIN | GW_SKIN_ON, true);
        if (aSkin)
            aMessage = "You unlocked a skin! Check out the Almanac!";
        else if (aFirst && aLevel < NUM_GREAT_WALL_LEVELS)
            aMessage = std::format("You beat Great Wall {}: {}! Great Wall {} is now open in EXTRA LEVELS.", aLevel, aName, aLevel + 1);
        else if (aFirst)
            aMessage = std::format("You beat Great Wall {}: {}! You beat the Ox-Demon King and the whole Great Wall!", aLevel, aName);
        else
            aMessage = std::format("You beat Great Wall {}: {} again!", aLevel, aName);
    }
    else if (gChallenge.mType == CHALLENGE_SKY_CITY)
    {
        bool aFirst = theApp->mPlayerInfo && !SkyCityBeaten(theApp);
        if (aFirst)
        {
            theApp->mPlayerInfo->mPurchases[65] = 1;   // PURCHASE_SKY_CITY_BEATEN: Sky map, jetpacks, Extra Levels
            theApp->mPlayerInfo->SaveDetails();
        }
        aMessage = aFirst ? "You defended the airship! You unlocked EXTRA LEVELS in the MORE menu, and the Sky map and jetpack zombies in Sandbox." :
            "You defended the airship!";
    }
    else if (gChallenge.mType == CHALLENGE_SKY_STORM)
    {
        int aLevel = std::clamp(gChallenge.mExtraLevel, 1, NUM_EXTRA_LEVELS);
        const char* aName = gExtraLevels[aLevel - 1].mName;
        bool aFirst = theApp->mPlayerInfo && ExtraLevelsBeaten(theApp) < aLevel;
        int aRewardItem = aLevel == 1 ? STORE_ITEM_PLANT_SKYSHOOTER : aLevel == 2 ? STORE_ITEM_PLANT_SPINAPPLE :
            aLevel == 3 ? STORE_ITEM_PLANT_MOON_BEAN : aLevel == 4 ? STORE_ITEM_PLANT_SKY_POT : -1;
        bool aReward = theApp->mPlayerInfo && aRewardItem >= 0 && theApp->mPlayerInfo->mPurchases[aRewardItem] == 0;
        bool aDragonReward = theApp->mPlayerInfo && aLevel == 5 &&
            (theApp->mPlayerInfo->mPurchases[PURCHASE_AIR_ZOMBIES_SEEN] & AIR_SEEN_DRAGON) == 0;
        if (aDragonReward)
            theApp->mPlayerInfo->mPurchases[PURCHASE_AIR_ZOMBIES_SEEN] |= AIR_SEEN_DRAGON;   // saved just below
        if (aFirst || aReward || aDragonReward)
        {
            if (aFirst)
                theApp->mPlayerInfo->mPurchases[PURCHASE_EXTRA_LEVELS_BEATEN] = aLevel;
            if (aReward)
                theApp->mPlayerInfo->mPurchases[aRewardItem] = 1;
            theApp->mPlayerInfo->SaveDetails();
        }
        if (aDragonReward)
            aMessage = std::format("You beat Sky {}: {}! You unlocked the ZOMBOT DARK DRAGON in Sandbox! Something unlocked in the shop...", aLevel, aName);
        else if (aReward && aLevel == 1)
            aMessage = std::format("You beat Sky {}: {}! You unlocked the SKYSHOOTER: he shoots twice as fast and can fly!", aLevel, aName);
        else if (aReward && aLevel == 4)
            aMessage = std::format("You beat Sky {}: {}! You unlocked the SKY POT: a Flower Pot with wings that goes anywhere, even open sky!", aLevel, aName);
        else if (aReward && aLevel == 3)
            aMessage = std::format("You beat Sky {}: {}! You unlocked the MOON BEAN: cheap, hurts every zombie around it, and leaves sun when eaten!", aLevel, aName);
        else if (aReward && aLevel == 2)
            aMessage = std::format("You beat Sky {}: {}! You unlocked the SPINAPPLE: a flying wall that bats Imp Attacker shots back!", aLevel, aName);
        else if (aFirst && aLevel < NUM_EXTRA_LEVELS)
            aMessage = std::format("You beat Sky {}: {}! Sky {} is now open in EXTRA LEVELS.", aLevel, aName, aLevel + 1);
        else if (aFirst)
            aMessage = std::format("You beat Sky {}: {}! You beat every Extra Level!", aLevel, aName);
        else
            aMessage = std::format("You beat Sky {}: {} again!", aLevel, aName);
    }
    else if (Cheats_JurassicLevel() > 0)
    {
        // PvZ 1.5: each level beaten for the first time gives its plant (level 5: the Mega Chomper in the shop)
        int aLevel = Cheats_JurassicLevel();
        const char* aName = kJurassicNames[aLevel - 1];
        bool aFirst = theApp->mPlayerInfo && Cheats_JurassicBeaten(theApp) < aLevel;
        if (aFirst)
        {
            theApp->mPlayerInfo->mPurchases[PURCHASE_JURASSIC_BEATEN] = aLevel;
            theApp->mPlayerInfo->SaveDetails();
        }
        static const char* kUnlockText[NUM_JURASSIC_LEVELS] = {
            "You unlocked the PRIMAL SUNFLOWER: it makes big suns worth 50!",
            "You unlocked the PRIMAL PEASHOOTER: heavy peas that knock zombies back!",
            "You unlocked the PRIMAL POTATO MINE: it arms fast, blows up bigger and leaves a new Potato Mine!",
            "You unlocked the PERFUME-SHROOM: it hypnotizes every zombie AND dinosaur in its lane!",
            "The MEGA CHOMPER is now in Crazy Dave's shop!" };
        if (aFirst)
            aMessage = std::format("You beat Jurassic Marsh {}: {}! {}", aLevel, aName, kUnlockText[aLevel - 1]);
        else
            aMessage = std::format("You beat Jurassic Marsh {}: {} again!", aLevel, aName);
    }
    else if (gChallenge.mType == CHALLENGE_DINO_MARSH)
    {
        bool aFirst = theApp->mPlayerInfo && !DinoMarshBeaten(theApp);
        if (aFirst)
        {
            theApp->mPlayerInfo->mPurchases[PURCHASE_DINO_MARSH_BEATEN] = 1;
            theApp->mPlayerInfo->SaveDetails();
        }
        aMessage = aFirst ? "You beat Dino Marsh! You unlocked JURASSIC MARSH in EXTRA LEVELS, and the Marsh map in Sandbox." :
            "You beat Dino Marsh!";
    }
    else if (gChallenge.mType == CHALLENGE_HOLIDAY_BLIZZARD)
    {
        // PvZ 1.5 (v2.26): the first win gives the ice Snow Pea skin
        bool aSkin = theApp->mPlayerInfo && !Cheats_SnowPeaSkinUnlocked(theApp);
        if (aSkin)
            SetGreatWallBit(theApp, SP_SKIN | SP_SKIN_ON, true);
        aMessage = aSkin ? "You beat Dr. Zomboss in the Blizzard! You unlocked a SKIN for the Snow Pea! Check out the Almanac!" :
            "You beat Dr. Zomboss in the Blizzard!";
    }
    else if (gChallenge.mType == CHALLENGE_HOLIDAY_PLANTOWEEN)
    {
        // v2.28: the first win gives the Ghost Pepper
        bool aNew = theApp->mPlayerInfo && !Cheats_GhostPepperUnlocked(theApp);
        if (aNew)
        {
            theApp->mPlayerInfo->mPurchases[PURCHASE_HOLIDAY] |= GHOST_PEPPER_BIT;
            theApp->mPlayerInfo->SaveDetails();
        }
        aMessage = aNew ? "You survived Plant-o-ween! Happy Halloween! You won the GHOST PEPPER! Check out the Almanac!" :
            "You survived Plant-o-ween! Happy Halloween!";
    }
    else if (gChallenge.mType == CHALLENGE_HOLIDAY_FOOD_FIGHT)
    {
        // v2.32: the first win gives the Cornucopia-pult
        bool aNew = theApp->mPlayerInfo && !Cheats_CornucopiaUnlocked(theApp);
        if (aNew)
            SetGreatWallBit(theApp, CORNUCOPIA_BIT, true);
        aMessage = aNew ? "You won the Food Fight! Happy Thanksgiving! You won the CORNUCOPIA-PULT! Check out the Almanac!" :
            "You won the Food Fight! Happy Thanksgiving!";
    }
    else if (gChallenge.mType == CHALLENGE_HOLIDAY_APRIL_FOOLS)
    {
        // v2.64: the first win gives the Applejack Shooter
        bool aNew = theApp->mPlayerInfo && !Cheats_ApplejackUnlocked(theApp);
        if (aNew)
            SetGreatWallBit(theApp, APPLEJACK_BIT, true);
        aMessage = aNew ? "You knocked over every cone and bucket! Happy April Fools! You won the APPLEJACK SHOOTER! Check out the Almanac!" :
            "You knocked over every cone and bucket! Happy April Fools!";
    }
    else
        aMessage = std::format("You beat {} on level {}-{}!", ChallengeName(gChallenge.mType), (gChallenge.mLevel - 1) / 10 + 1, (gChallenge.mLevel - 1) % 10 + 1);
    aMessage += Badges_OnChallengeWon(theApp, gChallenge.mType);   // PvZ 1.5 (v2.24): badges earned by this win
    theApp->KillBoard();          // challenge still active, so the real Adventure save is left alone
    if (aWonSeed != SeedType::SEED_NONE)
    {
        // v2.67: the NEW PLANT screen first, like Adventure; its button goes on to the message
        gModAwardSeed = aWonSeed;
        gModAwardMessage = aMessage;
        theApp->ShowAwardScreen(AwardType::AWARD_MOD_PLANT, false);
        return true;
    }
    theApp->ShowGameSelector();   // leaves the challenge
    theApp->DoDialog(20102, true, gChallenge.mType == CHALLENGE_CUSTOM_MAP ? "MAP COMPLETE!" : "CHALLENGE COMPLETE!", aMessage, "[DIALOG_BUTTON_OK]", Dialog::BUTTONS_FOOTER);
    return true;
}

void Cheats_LeaveChallenge(LawnApp* theApp)
{
    (void)theApp;
    gChallenge.mType = CHALLENGE_NONE;
    gChallenge.mLevel = 0;
    gChallenge.mExtraLevel = 0;
    gChallenge.mWorld = CHALLENGE_NONE;
    gBlizzardSurvival = false;    // v2.70
    ResetChallengeBoardState();   // no health bars or ship left over for the next game
    DinoMarsh_Reset();
    CustomMaps_SetPlaying(false);   // PvZ 1.5
}

void Cheats_DecorateLevelName(std::string& theLevelName)
{
    if (gChallenge.mType == CHALLENGE_CUSTOM_MAP)
        theLevelName = CustomMaps_PlayMap().mName;   // PvZ 1.5
    else if (Cheats_GreatWallLevel() > 0 && gChallenge.mType != CHALLENGE_GREAT_WALL)
        theLevelName = std::format("{} - Great Wall {}", ChallengeName(gChallenge.mType), Cheats_GreatWallLevel());   // PvZ 1.5
    else if (Cheats_GreatWallLevel() > 0)
        theLevelName = std::format("Great Wall {}: {}", Cheats_GreatWallLevel(), kGreatWallNames[Cheats_GreatWallLevel() - 1]);
    else if (Cheats_JurassicLevel() > 0 && gChallenge.mType != CHALLENGE_DINO_MARSH)
        theLevelName = std::format("{} - Jurassic Marsh {}", ChallengeName(gChallenge.mType), Cheats_JurassicLevel());   // PvZ 1.5
    else if (Cheats_ExtraLevel() > 0 && gChallenge.mType != CHALLENGE_SKY_STORM)
        theLevelName = std::format("{} - Sky {}", ChallengeName(gChallenge.mType), Cheats_ExtraLevel());
    else if (Cheats_JurassicLevel() > 0)
        theLevelName = std::format("Jurassic Marsh {}: {}", Cheats_JurassicLevel(), kJurassicNames[Cheats_JurassicLevel() - 1]);
    else if (gChallenge.mType != CHALLENGE_NONE)
        theLevelName = std::format("{} - {}", ChallengeName(gChallenge.mType), theLevelName);
}

static bool PvpActive();
static bool StartRebelGhost(Board* theBoard, SeedType theSeed);
static void UpdateRebelGhost(Board* theBoard);
static void RebellionThink(Board* theBoard);

static void UpdateRebellion(Board* theBoard)
{
    if (gChallenge.mRebellionBoard != theBoard)
    {
        gChallenge.mRebellionBoard = theBoard;
        gChallenge.mPlayerHP = REBELLION_HP;
        gChallenge.mEnemyHP = REBELLION_ENEMY_HP;
        gChallenge.mEnemyTimer = 150;
        gChallenge.mOpeningPlants = 1 + std::max(gChallenge.mLevel, 1) / 25;   // a free sunflower or two to start
        gChallenge.mEnemySun = 150;
        gChallenge.mEnemySunTimer = 600;
        gChallenge.mEnemyNext = SeedType::SEED_NONE;
        gChallenge.mGhostSeed = SeedType::SEED_NONE;
        std::fill(std::begin(gChallenge.mEnemyCooldown), std::end(gChallenge.mEnemyCooldown), 0);
    }
    if (theBoard->mApp->mGameScene != GameScenes::SCENE_PLAYING)
        return;

    if (gChallenge.mHurtFlashPlayer > 0) gChallenge.mHurtFlashPlayer--;
    if (gChallenge.mHurtFlashEnemy > 0) gChallenge.mHurtFlashEnemy--;

    // Packet recharge and free sun, like a player gets from the sky
    for (int& aCooldown : gChallenge.mEnemyCooldown)
    {
        if (aCooldown > 0)
            aCooldown--;
    }
    if (--gChallenge.mEnemySunTimer <= 0)
    {
        gChallenge.mEnemySun = std::min(gChallenge.mEnemySun + 25, 9990);
        gChallenge.mEnemySunTimer = std::max(700, 1000 - std::max(gChallenge.mLevel, 1) * 5);   // 25 sun every 10s (7s late)
    }

    UpdateRebelGhost(theBoard);
    if (gChallenge.mGhostSeed == SeedType::SEED_NONE && --gChallenge.mEnemyTimer <= 0)
    {
        if (gChallenge.mOpeningPlants > 0)
        {
            gChallenge.mOpeningPlants--;
            StartRebelGhost(theBoard, SeedType::SEED_SUNFLOWER);   // free
            gChallenge.mEnemyTimer = 200;
        }
        else
        {
            RebellionThink(theBoard);
            gChallenge.mEnemyTimer = 100 + Rand(150);   // they look at their packets every 1 to 2.5 seconds
        }
    }

    if (gChallenge.mEnemyHP <= 0 && !theBoard->mLevelComplete)
    {
        theBoard->mLevelComplete = true;   // their health is gone: you win
    }
    else if (gChallenge.mPlayerHP <= 0 && theBoard->mApp->mGameScene == GameScenes::SCENE_PLAYING)
    {
        gChallenge.mPlayerHP = 0;
        theBoard->ZombiesWon(nullptr);     // your health is gone: game over
    }
}

// Endangered: a Puff-shroom in column 6 of every lane; losing any of them loses the level
static void UpdateEndangered(Board* theBoard)
{
    if (theBoard->mApp->mGameScene != GameScenes::SCENE_PLAYING)
        return;

    const int aCol = 5;   // column 6
    if (gChallenge.mEndangeredBoard != theBoard)
    {
        gChallenge.mEndangeredBoard = theBoard;
        gChallenge.mEndangeredCount = 0;
        for (int aRow = 0; aRow < MAX_GRID_SIZE_Y; aRow++)
        {
            if (!theBoard->RowCanHaveZombies(aRow))
                continue;
            if (theBoard->CanPlantAt(aCol, aRow, SeedType::SEED_PUFFSHROOM) != PlantingReason::PLANTING_OK)
            {
                SeedType aBase = theBoard->mPlantRow[aRow] == PlantRowType::PLANTROW_POOL ? SeedType::SEED_LILYPAD : SeedType::SEED_FLOWERPOT;
                if (theBoard->CanPlantAt(aCol, aRow, aBase) == PlantingReason::PLANTING_OK)
                    theBoard->NewPlant(aCol, aRow, aBase, SeedType::SEED_NONE);
                if (theBoard->CanPlantAt(aCol, aRow, SeedType::SEED_PUFFSHROOM) != PlantingReason::PLANTING_OK)
                    continue;
            }
            Plant* aPuff = theBoard->NewPlant(aCol, aRow, SeedType::SEED_PUFFSHROOM, SeedType::SEED_NONE);
            aPuff->mEndangered = true;
            theBoard->DoPlantingEffects(aCol, aRow, aPuff);
            gChallenge.mEndangeredCount++;
        }
        return;
    }

    int aAlive = 0;
    for (Plant* aPlant : theBoard->mPlants)
    {
        if (!aPlant->mDead && aPlant->mEndangered)
            aAlive++;
    }
    if (aAlive < gChallenge.mEndangeredCount)
    {
        gChallenge.mEndangeredCount = 0;   // only trigger once
        theBoard->ZombiesWon(nullptr);
    }
}

// ---- Sky City -----------------------------------------------------------------------
//  The lawn is an airship: columns 1-3 are the metal deck and everything else is open sky,
//  where nothing can be planted. The ship has health instead of a house: jetpack zombies
//  torch it once they reach the deck, every zombie that gets all the way across does more
//  damage, and planting Blover or Hurrikale blows away half the ship's full health.
static const int SKY_SHIP_HP = 1000;
static const int SKY_DECK_COLUMNS = 3;

static const int SKY_LEVEL = 9;            // waves and sun like level 1-9, with Sky City's own zombies


// PvZ 1.5: Dino Marsh is one set level too, played like level 1-9
static const int DINO_LEVEL = 9;

bool Cheats_IsDinoMarsh()
{
    return InWorld(CHALLENGE_DINO_MARSH);
}

bool Cheats_IsSkyCity()
{
    return gChallenge.mType == CHALLENGE_SKY_CITY || InWorld(CHALLENGE_SKY_STORM);
}

int Cheats_SkyPlantingRule(Board* theBoard, int theGridX, int theGridY, SeedType theSeedType, bool theHasPot)
{
    (void)theBoard;
    (void)theGridY;
    if (!Cheats_IsSkyMap() || theGridX < SKY_DECK_COLUMNS)
        return -1;
    if (theSeedType == SeedType::SEED_SKYSHOOTER || theSeedType == SeedType::SEED_SPINAPPLE || theSeedType == SeedType::SEED_SKY_POT)
        return -1;                                           // it flies
    if (theHasPot)
        return -1;                                           // anything can sit in a Sky Pot
    return PlantingReason::PLANTING_NOT_HERE;                // nothing else grows on air, not even in a normal pot
}

static int SkyZombieDamage(ZombieType theType)
{
    switch (theType)
    {
    case ZombieType::ZOMBIE_PAIL:
    case ZombieType::ZOMBIE_DOOR:       return 250;
    case ZombieType::ZOMBIE_FOOTBALL:   return 350;
    case ZombieType::ZOMBIE_TRAFFIC_CONE:
    case ZombieType::ZOMBIE_POLEVAULTER:
    case ZombieType::ZOMBIE_NEWSPAPER:  return 175;
    default:                            return 125;
    }
}

static void HurtShip(Board* theBoard, int theDamage)
{
    gChallenge.mShipHP = std::max(gChallenge.mShipHP - theDamage, 0);
    gChallenge.mShipFlash = 40;
    theBoard->ShakeBoard(2, 3);
}

bool Cheats_SkyShipActive(Board* theBoard)
{
    return Cheats_IsSkyCity() && gChallenge.mSkyBoard == theBoard && gChallenge.mShipHP > 0;
}

// An Imp Attacker's shot reached the ship (where the zombies park and burn it)
void Cheats_SkyShotHitShip(Board* theBoard, int theDamage)
{
    if (!Cheats_SkyShipActive(theBoard))
        return;
    HurtShip(theBoard, theDamage);
    if (gChallenge.mShipHP <= 0)
        theBoard->ZombiesWon(nullptr);
}

bool Cheats_SkyZombieReachedShip(Board* theBoard, Zombie* theZombie)
{
    if (!Cheats_IsSkyCity() || theZombie == nullptr || gChallenge.mSkyBoard != theBoard || gChallenge.mShipHP <= 0)
        return false;
    HurtShip(theBoard, SkyZombieDamage(theZombie->mZombieType));
    theBoard->mApp->PlayFoley(FoleyType::FOLEY_SPLAT);
    if (gChallenge.mShipHP <= 0)
        return false;          // the ship is done for: the zombies win
    theZombie->DieNoLoot();
    return true;
}

void Cheats_SkyPickZombies(Board* theBoard)
{
    if (int aWall = Cheats_GreatWallLevel())
    {
        // PvZ 1.5 Great Wall: each level adds a few kinds of zombie
        std::fill(std::begin(theBoard->mZombieAllowed), std::end(theBoard->mZombieAllowed), false);
        std::vector<ZombieType> aList = { ZombieType::ZOMBIE_NORMAL, ZombieType::ZOMBIE_FLAG, ZombieType::ZOMBIE_TRAFFIC_CONE };
        if (aWall >= 2) { aList.push_back(ZombieType::ZOMBIE_POLEVAULTER); aList.push_back(ZombieType::ZOMBIE_PAIL); }
        if (aWall >= 3) { aList.push_back(ZombieType::ZOMBIE_NEWSPAPER); aList.push_back(ZombieType::ZOMBIE_DOOR); }
        if (aWall >= 4) { aList.push_back(ZombieType::ZOMBIE_FOOTBALL); aList.push_back(ZombieType::ZOMBIE_DANCER); }
        for (ZombieType aType : aList)
            theBoard->mZombieAllowed[aType] = true;
        return;
    }
    if (!Cheats_IsSkyCity())
        return;
    std::fill(std::begin(theBoard->mZombieAllowed), std::end(theBoard->mZombieAllowed), false);
    for (ZombieType aType : { ZombieType::ZOMBIE_NORMAL, ZombieType::ZOMBIE_FLAG, ZombieType::ZOMBIE_TRAFFIC_CONE, ZombieType::ZOMBIE_PAIL,
                              ZombieType::ZOMBIE_POLEVAULTER, ZombieType::ZOMBIE_NEWSPAPER, ZombieType::ZOMBIE_DOOR,
                              ZombieType::ZOMBIE_BALLOON, ZombieType::ZOMBIE_FOOTBALL })
        theBoard->mZombieAllowed[aType] = true;
    if (const ExtraLevelDef* aDef = CurrentExtraLevel())
    {
        std::fill(std::begin(theBoard->mZombieAllowed), std::end(theBoard->mZombieAllowed), false);
        for (ZombieType aType : aDef->mZombies)
            theBoard->mZombieAllowed[aType] = true;
    }
}

static void SkyOnPlant(Board* theBoard, SeedType theSeedType)
{
    if (!Cheats_IsSkyCity() || gChallenge.mSkyBoard != theBoard || theBoard->mApp->mGameScene != GameScenes::SCENE_PLAYING)
        return;
    if (theSeedType == SeedType::SEED_BLOVER || theSeedType == SeedType::SEED_HURRIKALE)
    {
        HurtShip(theBoard, ShipMaxHP() / 2);   // the wind blows away half the ship's health: twice and the ship is gone
        if (gChallenge.mShipHP <= 0)
            theBoard->ZombiesWon(nullptr);
    }
}

bool Cheats_SkyStorm()
{
    return Cheats_IsSkyCity() && Cheats_ExtraLevel() == 5;
}

bool Cheats_MushroomsAwake()
{
    return Cheats_SkyStorm() || Cheats_SandboxWeather() == WEATHER_STORM || Cheats_SandboxWeather() == WEATHER_STORMY_NIGHT;   // PvZ 1.5: a Sandbox storm too
}

static void UpdateSkyCity(Board* theBoard)
{
    if (gChallenge.mSkyBoard != theBoard)
    {
        gChallenge.mSkyBoard = theBoard;
        gChallenge.mShipHP = ShipMaxHP();
        gChallenge.mShipFlash = 0;
        gChallenge.mSkyImpWave = 0;
        SkyCity_ResetStorm();
        if (Cheats_SkyStorm())
            theBoard->mApp->PlayFoley(FoleyType::FOLEY_RAIN);
        theBoard->DisplayAdvice("Defend the airship! Jetpack zombies torch the ship once they reach the deck.", MessageStyle::MESSAGE_STYLE_HINT_LONG, AdviceType::ADVICE_NONE);
    }
    if (gChallenge.mShipFlash > 0)
        gChallenge.mShipFlash--;
    if (Cheats_SkyStorm())
        SkyCity_UpdateStorm(theBoard);

    // Sky 5 is a boss battle: no waves, the Zombot Dark Dragon arrives after a short setup time
    // and calls in every zombie itself
    int aExtra = Cheats_ExtraLevel();
    if (aExtra == 5 && !gChallenge.mDragonSpawned && ++gChallenge.mDragonDelay >= 1500)
    {
        if (Zombie* aDragon = theBoard->AddZombie(ZombieType::ZOMBIE_NORMAL, 0))
        {
            gChallenge.mDragonSpawned = true;
            SkyCity_MakeDragon(aDragon);
            theBoard->DisplayAdvice("The Zombot Dark Dragon is coming! Shoot it from every lane, and watch for lightning!", MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_NONE);
        }
    }
    // Sky 3 on: a few Imp Attackers come with every wave from the third
    if (aExtra >= 3 && theBoard->mCurrentWave != gChallenge.mSkyImpWave)
    {
        gChallenge.mSkyImpWave = theBoard->mCurrentWave;
        int aWave = theBoard->mCurrentWave - 1;
        if (aWave >= 2)
        {
            int aCount = 1 + (aExtra >= 5 ? 1 : 0) + (theBoard->IsFlagWave(aWave) ? 1 : 0);
            for (int i = 0; i < aCount; i++)
                theBoard->AddZombie(ZombieType::ZOMBIE_IMP, aWave);
        }
        // Imp Carriers: from the fifth wave, every fourth wave and every flag
        if (aWave >= 4 && (aWave % 4 == 0 || theBoard->IsFlagWave(aWave)))
        {
            if (Zombie* aCarrier = theBoard->AddZombie(ZombieType::ZOMBIE_NORMAL, aWave))
                SkyCity_MakeCarrier(aCarrier);
        }
    }

    // Flamethrowers: every zombie over the deck burns the ship a little (about 4 health a second each)
    if (theBoard->mMainCounter % 25 == 0 && gChallenge.mShipHP > 0)
    {
        int aBurn = 0;
        for (Zombie* aZombie : theBoard->mZombies)
        {
            if (SkyCity_IsFlaming(aZombie))
                aBurn++;
        }
        if (aBurn > 0)
        {
            gChallenge.mShipHP = std::max(gChallenge.mShipHP - aBurn, 0);
            if (gChallenge.mShipFlash < 8)
                gChallenge.mShipFlash = 8;
            if (gChallenge.mShipHP <= 0)
                theBoard->ZombiesWon(nullptr);
        }
    }
}

static void DrawShipBar(Graphics* g)
{
    Rect aRect(8, 562, 220, 26);
    g->SetColor(Color(0, 0, 0, 180));
    g->FillRect(aRect);
    int aFill = (aRect.mWidth - 4) * std::clamp(gChallenge.mShipHP, 0, ShipMaxHP()) / ShipMaxHP();
    g->SetColor(gChallenge.mShipFlash > 0 && gChallenge.mShipFlash % 6 < 3 ? Color(255, 80, 80) : Color(90, 200, 255));
    g->FillRect(aRect.mX + 2, aRect.mY + 2, aFill, aRect.mHeight - 4);
    g->SetColor(Color(255, 255, 255));
    g->DrawRect(aRect.mX, aRect.mY, aRect.mWidth - 1, aRect.mHeight - 1);
    PvzpDrawString(g, std::format("SHIP  {}", gChallenge.mShipHP), aRect.mX + aRect.mWidth / 2, aRect.mY + 19, FONT_BRIANNETOD16, Color(255, 255, 255), DS_ALIGN_CENTER);
}

static void UpdateChallengeBoard(Board* theBoard)
{
    if (Cheats_IsSkyCity() && theBoard->mApp->mGameScene == GameScenes::SCENE_PLAYING)
        UpdateSkyCity(theBoard);
    if (gChallenge.mType == CHALLENGE_REBELLION)
        UpdateRebellion(theBoard);
    if (gChallenge.mType == CHALLENGE_ENDANGERED)
        UpdateEndangered(theBoard);
    if (InWorld(CHALLENGE_DINO_MARSH) && theBoard->mApp->mGameScene == GameScenes::SCENE_PLAYING)
    {
        DinoMarsh_Update(theBoard);   // PvZ 1.5
        // Jurassic Marsh 5 is a boss battle: the Zombot Dinotronic Mechasaur comes after a short setup time
        if (Cheats_JurassicLevel() == 5 && !gChallenge.mDragonSpawned)
        {
            for (Zombie* aZombie : theBoard->mZombies)
                if (!aZombie->mDead && aZombie->mSkyDragon)
                    gChallenge.mDragonSpawned = true;   // (a loaded game already has it)
            if (!gChallenge.mDragonSpawned && ++gChallenge.mDragonDelay >= 1500)
            {
                if (Zombie* aBoss = theBoard->AddZombie(ZombieType::ZOMBIE_NORMAL, 0))
                {
                    gChallenge.mDragonSpawned = true;
                    aBoss->mJurassicBully = false;
                    SkyCity_MakeDragon(aBoss);
                    theBoard->DisplayAdvice("The Zombot Dinotronic Mechasaur is here! Shoot it from every lane, and watch out for the Brontosaurus's foot!",
                        MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_NONE);
                }
            }
        }
    }

    // PvZ 1.5 Great Wall 5: Dr. Zomboss (as the Ox-Demon King) comes after a short setup time
    if (Cheats_GreatWallLevel() == 5 && theBoard->mApp->mGameScene == GameScenes::SCENE_PLAYING && !gChallenge.mDragonSpawned)
    {
        for (Zombie* aZombie : theBoard->mZombies)
            if (!aZombie->mDead && aZombie->mZombieType == ZombieType::ZOMBIE_BOSS)
                gChallenge.mDragonSpawned = true;   // (a loaded game already has him)
        if (!gChallenge.mDragonSpawned && ++gChallenge.mDragonDelay >= 1000)
        {
            if (theBoard->AddZombieInRow(ZombieType::ZOMBIE_BOSS, 0, Zombie::ZOMBIE_WAVE_DEBUG))
            {
                gChallenge.mDragonSpawned = true;
                theBoard->DisplayAdvice("The Ox-Demon King is here! Melt his fire and ice balls, and hit him when his head comes down!",
                    MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_NONE);
            }
        }
    }

    // Ambush: once the first wave arrives, every other wave comes with it
    if (gChallenge.mType == CHALLENGE_AMBUSH && gChallenge.mAmbushBoard != theBoard &&
        theBoard->mApp->mGameScene == GameScenes::SCENE_PLAYING && theBoard->mCurrentWave >= 1)
    {
        gChallenge.mAmbushBoard = theBoard;
        while (theBoard->mCurrentWave < theBoard->mNumWaves)
            theBoard->SpawnZombieWave();
        theBoard->mApp->PlaySample(SOUND_HUGE_WAVE);
    }
}

// Weighted: mostly basic plants and walls, strong shooters are rare and only come later
static std::vector<std::pair<SeedType, int>> RebelPool(int theLevel)
{
    std::vector<std::pair<SeedType, int>> aPool = {
        { SeedType::SEED_PEASHOOTER, 6 }, { SeedType::SEED_WALLNUT, 4 }, { SeedType::SEED_CABBAGEPULT, 3 }, { SeedType::SEED_SNOWPEA, 2 },
    };
    if (theLevel >= 5)  { aPool.push_back({ SeedType::SEED_KERNELPULT, 2 }); aPool.push_back({ SeedType::SEED_CHOMPER, 2 }); }
    if (theLevel >= 10) { aPool.push_back({ SeedType::SEED_REPEATER, 1 }); aPool.push_back({ SeedType::SEED_SPLITPEA, 1 }); }
    if (theLevel >= 20) { aPool.push_back({ SeedType::SEED_TALLNUT, 2 }); aPool.push_back({ SeedType::SEED_MELONPULT, 1 }); }
    if (theLevel >= 35) { aPool.push_back({ SeedType::SEED_WINTERMELON, 1 }); aPool.push_back({ SeedType::SEED_GATLINGPEA, 1 }); }
    return aPool;
}

// The rebels' seed packets, in the order they're shown: Sunflower first, then their pool
static std::vector<SeedType> RebelPackets(int theLevel)
{
    std::vector<SeedType> aPackets = { SeedType::SEED_SUNFLOWER };
    for (const auto& aEntry : RebelPool(theLevel))
        aPackets.push_back(aEntry.first);
    return aPackets;
}

// The packets share the space right of the sun counter; more packets means smaller ones
static const int REBEL_PACKET_X = 518;
struct RebelPacketLayout { int mGap; int mW; int mH; int mY; float mScale; };
static RebelPacketLayout GetRebelPacketLayout(int theCount)
{
    RebelPacketLayout aLayout;
    aLayout.mGap = std::min(31, (BOARD_WIDTH - 4 - REBEL_PACKET_X) / std::max(theCount, 1));
    aLayout.mW = aLayout.mGap - 1;
    aLayout.mScale = aLayout.mW / 50.0f;
    aLayout.mH = static_cast<int>(70.0f * aLayout.mScale);
    aLayout.mY = 592 - aLayout.mH;
    return aLayout;
}

static SeedType PickRebelSeed(int theLevel)
{
    auto aPool = RebelPool(theLevel);
    int aTotal = 0;
    for (const auto& aEntry : aPool)
        aTotal += aEntry.second;
    int aPick = Rand(aTotal);
    for (const auto& aEntry : aPool)
    {
        if (aPick < aEntry.second)
            return aEntry.first;
        aPick -= aEntry.second;
    }
    return SeedType::SEED_PEASHOOTER;
}

static bool IsRebelWall(SeedType theSeed)
{
    return theSeed == SeedType::SEED_WALLNUT || theSeed == SeedType::SEED_TALLNUT;
}

static int RebelCost(SeedType theSeed)
{
    return Plant::GetCost(theSeed, SeedType::SEED_NONE);
}

// Where would the rebels put this plant? (right side of the lawn, facing your house)
static bool FindRebelSpot(Board* theBoard, SeedType theSeed, int& theCol, int& theRow)
{
    bool aWall = IsRebelWall(theSeed);
    bool aSun = theSeed == SeedType::SEED_SUNFLOWER;
    for (int aTry = 0; aTry < 40; aTry++)
    {
        int aRow = Rand(MAX_GRID_SIZE_Y);
        int aCol = aSun ? 8 : aWall ? 5 + Rand(2) : 6 + Rand(3);   // sunflowers at the back, walls up front
        if (!theBoard->RowCanHaveZombies(aRow))
            continue;
        if (theBoard->CanPlantAt(aCol, aRow, theSeed) != PlantingReason::PLANTING_OK)
        {
            // Water needs a lily pad and the roof needs a pot first (placed when the plant lands)
            SeedType aBase = theBoard->mPlantRow[aRow] == PlantRowType::PLANTROW_POOL ? SeedType::SEED_LILYPAD : SeedType::SEED_FLOWERPOT;
            if (theBoard->GetTopPlantAt(aCol, aRow, PlantPriority::TOPPLANT_ANY) != nullptr ||
                theBoard->CanPlantAt(aCol, aRow, aBase) != PlantingReason::PLANTING_OK)
                continue;
        }
        theCol = aCol;
        theRow = aRow;
        return true;
    }
    return false;
}

// The plant lands: returns false if the tile got taken meanwhile
static bool RebellionPlant(Board* theBoard, SeedType theSeed, int theCol, int theRow)
{
    if (theBoard->CanPlantAt(theCol, theRow, theSeed) != PlantingReason::PLANTING_OK)
    {
        SeedType aBase = theBoard->mPlantRow[theRow] == PlantRowType::PLANTROW_POOL ? SeedType::SEED_LILYPAD : SeedType::SEED_FLOWERPOT;
        if (theBoard->CanPlantAt(theCol, theRow, aBase) != PlantingReason::PLANTING_OK)
            return false;
        theBoard->NewPlant(theCol, theRow, aBase, SeedType::SEED_NONE);   // stays neutral
        if (theBoard->CanPlantAt(theCol, theRow, theSeed) != PlantingReason::PLANTING_OK)
            return false;
    }

    Plant* aPlant = theBoard->NewPlant(theCol, theRow, theSeed, SeedType::SEED_NONE);
    aPlant->mSandboxHypno = true;
    aPlant->mSandboxBackward = true;
    theBoard->DoPlantingEffects(theCol, theRow, aPlant);
    if (theSeed != SeedType::SEED_SUNFLOWER && Rand(100) < 5 + std::min(gChallenge.mLevel, 50) / 5)
        PlantFood_Apply(aPlant, false);   // some rebels show up already Plant Fooded
    return true;
}

// Pick the plant up from its packet: it's carried to the tile like when you plant
static bool StartRebelGhost(Board* theBoard, SeedType theSeed)
{
    int aCol, aRow;
    if (!FindRebelSpot(theBoard, theSeed, aCol, aRow))
        return false;
    auto aPackets = RebelPackets(std::clamp(gChallenge.mLevel, 1, 50));
    int aIndex = static_cast<int>(std::find(aPackets.begin(), aPackets.end(), theSeed) - aPackets.begin());
    gChallenge.mGhostSeed = theSeed;
    gChallenge.mGhostCol = aCol;
    gChallenge.mGhostRow = aRow;
    gChallenge.mGhostAge = 0;
    RebelPacketLayout aLayout = GetRebelPacketLayout(static_cast<int>(aPackets.size()));
    gChallenge.mGhostFromX = static_cast<float>(REBEL_PACKET_X + aIndex * aLayout.mGap - 30);
    gChallenge.mGhostFromY = static_cast<float>(aLayout.mY - 50);
    theBoard->mApp->PlaySample(SOUND_SEEDLIFT);
    return true;
}

static void UpdateRebelGhost(Board* theBoard)
{
    if (gChallenge.mGhostSeed == SeedType::SEED_NONE)
        return;
    if (++gChallenge.mGhostAge >= REBEL_GHOST_TIME)
    {
        SeedType aSeed = gChallenge.mGhostSeed;
        gChallenge.mGhostSeed = SeedType::SEED_NONE;
        if (!RebellionPlant(theBoard, aSeed, gChallenge.mGhostCol, gChallenge.mGhostRow))
            gChallenge.mEnemySun = std::min(gChallenge.mEnemySun + RebelCost(aSeed), 9990);   // tile got taken: refund
    }
}

// The rebels' turn: like a player, they need the sun and a recharged packet for every plant
static void RebellionThink(Board* theBoard)
{
    int aLevel = std::clamp(gChallenge.mLevel, 1, 50);
    int aRebels = 0, aShooters = 0, aSunflowers = 0;
    for (Plant* aPlant : theBoard->mPlants)
    {
        if (aPlant->mDead || !aPlant->mSandboxHypno)
            continue;
        aRebels++;
        if (aPlant->mSeedType == SeedType::SEED_SUNFLOWER)
            aSunflowers++;
        else if (!IsRebelWall(aPlant->mSeedType))
            aShooters++;
    }
    if (aRebels >= 14 + aLevel / 5)   // 14 plants early, up to 24 late
        return;

    if (gChallenge.mEnemyNext == SeedType::SEED_NONE)
    {
        // A few sunflowers first, then whatever the level allows
        if (aSunflowers < 2 + aLevel / 15 && gChallenge.mEnemyCooldown[SeedType::SEED_SUNFLOWER] <= 0)
            gChallenge.mEnemyNext = SeedType::SEED_SUNFLOWER;
        else
        {
            SeedType aSeed = PickRebelSeed(aLevel);
            if (aShooters >= 8 + aLevel / 10 && aSeed != SeedType::SEED_TALLNUT)
                aSeed = SeedType::SEED_WALLNUT;   // enough attackers already: they shore up instead
            gChallenge.mEnemyNext = aSeed;
        }
    }

    SeedType aSeed = gChallenge.mEnemyNext;
    if (gChallenge.mEnemyCooldown[aSeed] > 0)
    {
        gChallenge.mEnemyNext = SeedType::SEED_NONE;   // still recharging: think of something else next time
        return;
    }
    int aCost = RebelCost(aSeed);
    if (gChallenge.mEnemySun < aCost)
        return;                                         // saving up for it

    if (StartRebelGhost(theBoard, aSeed))
    {
        gChallenge.mEnemySun -= aCost;
        gChallenge.mEnemyCooldown[aSeed] = Plant::GetRefreshTime(aSeed, SeedType::SEED_NONE);
    }
    gChallenge.mEnemyNext = SeedType::SEED_NONE;
}

bool Cheats_RebelTakesSun(Plant* thePlant, int theAmount)
{
    if (gChallenge.mType != CHALLENGE_REBELLION || !thePlant->mSandboxHypno)
        return false;
    gChallenge.mEnemySun = std::min(gChallenge.mEnemySun + theAmount, 9990);   // rebel sunflowers fill the rebels' bank
    return true;
}

static bool IsHypnoShot(Projectile* theProjectile)
{
    return (theProjectile->mDamageRangeFlags & (1 << static_cast<int>(DamageRangeFlags::DAMAGES_ONLY_MINDCONTROLLED))) != 0;
}

static void HurtSide(bool thePlayer, int theDamage)
{
    if (thePlayer)
    {
        gChallenge.mPlayerHP = std::max(gChallenge.mPlayerHP - theDamage, 0);
        gChallenge.mHurtFlashPlayer = 20;
    }
    else
    {
        gChallenge.mEnemyHP = std::max(gChallenge.mEnemyHP - theDamage, 0);
        gChallenge.mHurtFlashEnemy = 20;
    }
}

void Cheats_ProjectileLeftLawn(Projectile* theProjectile)
{
    if (gChallenge.mType != CHALLENGE_REBELLION || theProjectile->mShooterCol < 0)
        return;
    int aDamage = theProjectile->GetDamage();
    bool aHypno = IsHypnoShot(theProjectile);
    if (aHypno && theProjectile->mPosX + theProjectile->mWidth < 0)
        HurtSide(true, aDamage / 2);             // a rebel shot reached your house (half damage)
    else if (!aHypno && theProjectile->mPosX > WIDE_BOARD_WIDTH)
        HurtSide(false, aDamage);                // your shot got through an open lane
}

void Cheats_LobLanded(Projectile* theProjectile, Zombie* theZombie)
{
    if (gChallenge.mType != CHALLENGE_REBELLION || theZombie != nullptr || theProjectile->mShooterCol < 0)
        return;
    int aDamage = theProjectile->GetDamage();
    bool aHypno = IsHypnoShot(theProjectile);
    if (aHypno && theProjectile->mPosX <= 150.0f)
        HurtSide(true, aDamage / 2);
    else if (!aHypno && theProjectile->mPosX >= 600.0f)
        HurtSide(false, aDamage);
}

static void FillCircle(Graphics* g, float theCX, float theCY, float theR);

static void DrawRebellionBars(Board* theBoard, Graphics* g)
{
    struct { const char* mLabel; int mHP; int mX; Color mColor; int mFlash; } aBars[2] = {
        { "YOU",    gChallenge.mPlayerHP, 8,   Color(90, 220, 70),  gChallenge.mHurtFlashPlayer },
        { "REBELS", gChallenge.mEnemyHP,  188, Color(210, 100, 255), gChallenge.mHurtFlashEnemy },
    };
    int aMaxHP[2] = { REBELLION_HP, REBELLION_ENEMY_HP };
    int aBarIndex = 0;
    for (auto& aBar : aBars)
    {
        Rect aRect(aBar.mX, 562, 174, 26);
        g->SetColor(Color(0, 0, 0, 180));
        g->FillRect(aRect);
        int aMax = aMaxHP[aBarIndex++];
        int aFill = (aRect.mWidth - 4) * std::clamp(aBar.mHP, 0, aMax) / aMax;
        g->SetColor(aBar.mFlash > 0 && aBar.mFlash % 6 < 3 ? Color(255, 80, 80) : aBar.mColor);
        g->FillRect(aRect.mX + 2, aRect.mY + 2, aFill, aRect.mHeight - 4);
        g->SetColor(Color(255, 255, 255));
        g->DrawRect(aRect.mX, aRect.mY, aRect.mWidth - 1, aRect.mHeight - 1);
        PvzpDrawString(g, std::format("{}  {}", aBar.mLabel, aBar.mHP), aRect.mX + aRect.mWidth / 2, aRect.mY + 19, FONT_BRIANNETOD16, Color(255, 255, 255), DS_ALIGN_CENTER);
    }

    // The rebels' sun bank
    Rect aSunRect(368, 562, 144, 26);
    g->SetColor(Color(0, 0, 0, 180));
    g->FillRect(aSunRect);
    g->SetColor(Color(255, 220, 80));
    g->DrawRect(aSunRect.mX, aSunRect.mY, aSunRect.mWidth - 1, aSunRect.mHeight - 1);
    g->SetColor(Color(255, 200, 40));
    FillCircle(g, aSunRect.mX + 15.0f, aSunRect.mY + 13.0f, 9.0f);
    g->SetColor(Color(255, 245, 150));
    FillCircle(g, aSunRect.mX + 13.0f, aSunRect.mY + 11.0f, 4.0f);
    PvzpDrawString(g, std::format("REBEL SUN {}", gChallenge.mEnemySun), aSunRect.mX + aSunRect.mWidth / 2 + 10, aSunRect.mY + 19, FONT_BRIANNETOD12,
        Color(255, 240, 150), DS_ALIGN_CENTER);

    // The rebels' seed packets: dark while recharging, gray when they can't afford it, gold edge on the one they want
    auto aPackets = RebelPackets(std::clamp(gChallenge.mLevel, 1, 50));
    RebelPacketLayout aL = GetRebelPacketLayout(static_cast<int>(aPackets.size()));
    for (size_t i = 0; i < aPackets.size(); i++)
    {
        SeedType aSeed = aPackets[i];
        int aX = REBEL_PACKET_X + static_cast<int>(i) * aL.mGap;
        if (aX + aL.mW > BOARD_WIDTH - 2)
            break;
        int aCost = RebelCost(aSeed);
        bool aAfford = gChallenge.mEnemySun >= aCost;
        Graphics aPacketG(*g);
        aPacketG.mScaleX = aL.mScale;
        aPacketG.mScaleY = aL.mScale;
        DrawSeedPacket(&aPacketG, static_cast<float>(aX), static_cast<float>(aL.mY), aSeed, SeedType::SEED_NONE, 0.0f, aAfford ? 255 : 128, false, false);

        int aRefresh = std::max(Plant::GetRefreshTime(aSeed, SeedType::SEED_NONE), 1);
        int aCooldown = gChallenge.mEnemyCooldown[aSeed];
        if (aCooldown > 0)
        {
            int aDark = aL.mH * std::clamp(aCooldown, 0, aRefresh) / aRefresh;
            g->SetColor(Color(0, 0, 0, 140));
            g->FillRect(aX, aL.mY, aL.mW, aDark);
        }
        if (aSeed == gChallenge.mEnemyNext || aSeed == gChallenge.mGhostSeed)
        {
            g->SetColor(Color(255, 220, 60));
            g->DrawRect(aX - 1, aL.mY - 1, aL.mW + 1, aL.mH + 1);
        }
        _Font* aCostFont = FONT_PICO129 ? FONT_PICO129 : FONT_BRIANNETOD12;
        PvzpDrawString(g, std::to_string(aCost), aX + aL.mW / 2, aL.mY + aL.mH - 3, aCostFont,
            aAfford ? Color(0, 0, 0) : Color(160, 0, 0), DS_ALIGN_CENTER);
    }

    // A plant on its way from their packet to its tile, like a player planting
    if (gChallenge.mGhostSeed != SeedType::SEED_NONE)
    {
        float aT = std::clamp(gChallenge.mGhostAge / static_cast<float>(REBEL_GHOST_TIME), 0.0f, 1.0f);
        aT = aT * aT * (3.0f - 2.0f * aT);   // ease in and out
        float aToX = static_cast<float>(theBoard->GridToPixelX(gChallenge.mGhostCol, gChallenge.mGhostRow));
        float aToY = static_cast<float>(theBoard->GridToPixelY(gChallenge.mGhostCol, gChallenge.mGhostRow));
        float aX = gChallenge.mGhostFromX + (aToX - gChallenge.mGhostFromX) * aT;
        float aY = gChallenge.mGhostFromY + (aToY - gChallenge.mGhostFromY) * aT;

        // faint copy waiting on the target tile, the carried plant on top
        Graphics aTileG(*g);
        aTileG.SetColorizeImages(true);
        aTileG.SetColor(Color(235, 160, 255, 90));
        aTileG.mScaleX = -1.0f;   // rebels face your house
        Plant::DrawSeedType(&aTileG, gChallenge.mGhostSeed, SeedType::SEED_NONE, DrawVariation::VARIATION_NORMAL, aToX + 80.0f, aToY);

        Graphics aGhostG(*g);
        aGhostG.SetColorizeImages(true);
        aGhostG.SetColor(Color(235, 160, 255, 200));
        aGhostG.mScaleX = -1.0f;
        Plant::DrawSeedType(&aGhostG, gChallenge.mGhostSeed, SeedType::SEED_NONE, DrawVariation::VARIATION_NORMAL, aX + 80.0f, aY);
    }
}

// ---- The More menu ------------------------------------------------------------------------

static const Rect kArrowRect(24, 252, 176, 46);

static void RequestMapEditor(LawnApp* theApp, const CustomMap& theMap);   // PvZ 1.5: Custom Maps
static int gPresetLevel = 0;   // v2.36: a NEW MAP copied from this Adventure level: its waves are filled in once the editor's board exists
static bool PlayCustomMap(LawnApp* theApp, const std::string& theName);

class MoreMenuWidget : public Widget
{
public:
    enum Page { PAGE_MAIN, PAGE_CHALLENGES, PAGE_LEVELS, PAGE_EXTRA, PAGE_JURASSIC, PAGE_GREAT_WALL, PAGE_CUSTOM, PAGE_MAP_EDIT, PAGE_MAP_PLAY, PAGE_HOLIDAY, PAGE_MAP_PRESET };   // v2.36: PAGE_MAP_PRESET, what a NEW MAP starts from   // PvZ 1.5 (v2.23): PAGE_HOLIDAY, the holiday specials
    // PvZ 1.5: Custom Maps. PAGE_CUSTOM picks MAP EDITOR or MAP PLAYER, then a list of the saved maps
    static bool IsMapListPage(int thePage) { return thePage == PAGE_MAP_EDIT || thePage == PAGE_MAP_PLAY; }
    static Rect CustomButton(int i) { return Rect(250, 175 + i * 120, 300, 70); }
    static constexpr int kMapRows = 6;
    static Rect MapRow(int i) { return Rect(170, 160 + i * 48, 400, 42); }
    static Rect MapDelete(int i) { return Rect(576, 160 + i * 48, 56, 42); }
    static Rect NewMapRect() { return Rect(250, 104, 300, 46); }
    static Rect PresetBlankRect() { return Rect(160, 104, 236, 46); }   // v2.36
    static Rect PresetSnowRect()  { return Rect(404, 104, 236, 46); }
    std::string FreeMapName(const std::string& theBase) const
    {
        for (int n = 1; n < 1000; n++)
        {
            std::string aName = n == 1 ? theBase : std::format("{} {}", theBase, n);
            if (std::find(mMaps.begin(), mMaps.end(), aName) == mMaps.end())
                return aName;
        }
        return theBase;
    }
    static Rect MapPrevRect() { return Rect(162, 116, 48, 30); }
    static Rect MapNextRect() { return Rect(590, 116, 48, 30); }
    std::vector<std::string> mMaps;
    int         mMapScroll = 0;
    int FirstMapRowY() const { return mPage == PAGE_MAP_EDIT ? 1 : 0; }   // the editor's list starts below NEW MAP
    Rect ListRow(int i) const { return MapRow(i + FirstMapRowY()); }
    Rect ListDelete(int i) const { return MapDelete(i + FirstMapRowY()); }
    int ListRows() const { return kMapRows - FirstMapRowY(); }
    void OpenMapList(int thePage)
    {
        mPage = thePage;
        mMaps = CustomMaps_List();
        mMapScroll = 0;
    }    // Extra Levels has three tabs: the Sky levels (PAGE_EXTRA), Jurassic Marsh (PAGE_JURASSIC) and the Great Wall
    static Rect ExtraTabRect(int i) { return Rect(146 + i * 172, 106, 168, 38); }
    static bool IsExtraPage(int thePage) { return thePage == PAGE_EXTRA || thePage == PAGE_JURASSIC || thePage == PAGE_GREAT_WALL; }
    static int TabPage(int i) { return i == 0 ? PAGE_EXTRA : i == 1 ? PAGE_JURASSIC : PAGE_GREAT_WALL; }
    int FirstOpenTab() const { for (int i = 0; i < 3; i++) if (ExtraTabOpen(i)) return i; return 0; }
    static constexpr int kNumExtraLevels = 5;
    static Rect ExtraLevelButton(int i) { return Rect(170, 158 + i * 60, 460, 54); }
    bool HasExtraButton() const { return SkyCityBeaten(mApp) || DinoMarshBeaten(mApp) || Cheats_GreatWallOpen(mApp); }
    int NumMainButtons() const { return HasExtraButton() ? 6 : 5; }
    int MainKind(int i) const { return !HasExtraButton() && i >= 2 ? i + 1 : i; }   // 0 Sandbox, 1 Challenges, 2 Extra Levels, 3 Custom Maps, 4 Holiday Specials, 5 Crazy Dave's Street (v2.48)
    static constexpr int kNumHolidays = NUM_HOLIDAYS;   // v2.23: Blizzard (December); v2.27: Plant-o-ween (October)
    bool ExtraTabOpen(int i) const { return i == 0 ? SkyCityBeaten(mApp) : i == 1 ? DinoMarshBeaten(mApp) : Cheats_GreatWallOpen(mApp); }
    static Rect JurassicLevelButton(int i) { return Rect(150, 150 + i * 56, 500, 52); }

    LawnApp*    mApp;
    int         mPage = PAGE_MAIN;
    int         mPickedChallenge = CHALLENGE_NONE;
    int         mMouseX = -1;
    int         mMouseY = -1;

    explicit MoreMenuWidget(LawnApp* theApp) : mApp(theApp) {}

    static Rect PanelRect()      { return Rect(130, 80, 540, 450); }
    static Rect BackRect()       { return Rect(300, 462, 200, 48); }
    Rect MainButton(int i) const
    {
        if (NumMainButtons() == 6)   // v2.48
            return Rect(250, 140 + i * 53, 300, 36);
        if (NumMainButtons() == 5)
            return Rect(250, 146 + i * 60, 300, 42);
        return Rect(250, 158 + i * 74, 300, 52);
    }
    static Rect ChallengeButton(int i) { return Rect(144 + (i % 3) * 172, 152 + (i / 3) * 98, 166, 92); }
    static constexpr int kNumChallenges = CHALLENGE_SKY_CITY + 1;   // the cards (Extra Levels have their own page), Dino Marsh last (holiday specials: PAGE_HOLIDAY)
    // the challenge on card i (they're in enum order, except Dino Marsh comes after the Extra Levels' entry)
    static int CardType(int i) { return i + 1 <= CHALLENGE_SKY_CITY ? i + 1 : CHALLENGE_DINO_MARSH; }
    static constexpr int kCardsPerPage = 9;
    int         mChallengePage = 0;
    static Rect PageArrowRect() { return Rect(600, 116, 48, 30); }
    static int NumChallengePages() { return (kNumChallenges + kCardsPerPage - 1) / kCardsPerPage; }
    static Rect LevelButton(int theLevel)   // theLevel 0..49
    {
        int aRow = theLevel / 10, aCol = theLevel % 10;
        return Rect(160 + aCol * 49, 162 + aRow * 48, 44, 44);
    }
    // PvZ 1.5: the Extra Levels under them: 0..4 Sky 1-5, 5..9 Jurassic Marsh 1-5
    static Rect WorldLevelButton(int i) { return Rect(160 + i * 49, 410, 44, 44); }
    bool WorldLevelLocked(int i) const
    {
        bool aSky = i < 5;
        int aLevel = i % 5;   // 0..4
        if (aSky ? !SkyCityBeaten(mApp) || aLevel > ExtraLevelsBeaten(mApp) : !DinoMarshBeaten(mApp) || aLevel > Cheats_JurassicBeaten(mApp))
            return true;   // open it in EXTRA LEVELS first
        if (mPickedChallenge == CHALLENGE_REBELLION && aLevel == 4)
            return true;   // the boss levels need zombies
        if (mPickedChallenge == CHALLENGE_GOOD_CHOICE || mPickedChallenge == CHALLENGE_ENDANGERED)
            return aSky;   // the airship deck has no room for these rules
        return false;
    }

    bool Over(const Rect& theRect) const { return theRect.Contains(mMouseX, mMouseY); }

    void DrawWoodButton(Graphics* g, const Rect& theRect, bool theHover)
    {
        g->SetColor(theHover ? Color(170, 115, 60) : Color(130, 85, 40));
        g->FillRect(theRect);
        g->SetColor(Color(95, 60, 25));
        for (int y = theRect.mY + 12; y < theRect.mY + theRect.mHeight - 4; y += 14)
            g->FillRect(theRect.mX + 4, y, theRect.mWidth - 8, 1);   // plank lines
        g->SetColor(Color(60, 35, 15));
        g->DrawRect(theRect.mX, theRect.mY, theRect.mWidth - 1, theRect.mHeight - 1);
        g->DrawRect(theRect.mX + 1, theRect.mY + 1, theRect.mWidth - 3, theRect.mHeight - 3);
    }

    static void DrawDisc(Graphics* g, int theCX, int theCY, int theR, const Color& theColor)
    {
        g->SetColor(theColor);
        for (int dy = -theR; dy <= theR; dy++)
        {
            int aHalf = static_cast<int>(sqrtf(static_cast<float>(theR * theR - dy * dy)) + 0.5f);
            g->FillRect(theCX - aHalf, theCY + dy, aHalf * 2 + 1, 1);
        }
    }

    // Icon in a ~56x60 box whose top-left is (x, y)
    void DrawChallengeIcon(Graphics* g, int theType, int x, int y)
    {
        Graphics aG(*g);
        aG.ClipRect(x, y - 4, 58, 64);
        ReanimatorCache* aCache = mApp->mReanimatorCache.get();
        switch (theType)
        {
        case CHALLENGE_FRIENDLY_FIRE:
            aG.mScaleX = aG.mScaleY = 0.32f;
            aCache->DrawCachedPlant(&aG, x - 2, y + 18, SeedType::SEED_PEASHOOTER, DrawVariation::VARIATION_NORMAL);
            aCache->DrawCachedPlant(&aG, x + 24, y + 18, SeedType::SEED_WALLNUT, DrawVariation::VARIATION_NORMAL);
            DrawDisc(g, x + 25, y + 25, 4, Color(40, 120, 20));   // the pea
            DrawDisc(g, x + 25, y + 25, 3, Color(130, 230, 60));
            break;
        case CHALLENGE_AMBUSH:
            aG.mScaleX = aG.mScaleY = 0.26f;
            aCache->DrawCachedZombie(&aG, x - 6, y - 6, ZombieType::ZOMBIE_NORMAL);
            aCache->DrawCachedZombie(&aG, x + 10, y - 2, ZombieType::ZOMBIE_TRAFFIC_CONE);
            break;
        case CHALLENGE_REBELLION:
            aG.mScaleX = -0.45f;
            aG.mScaleY = 0.45f;
            aG.SetColorizeImages(true);
            aG.SetColor(Color(235, 120, 255));
            aCache->DrawCachedPlant(&aG, x + 6 + 0.45f * 80.0f, y + 6, SeedType::SEED_PEASHOOTER, DrawVariation::VARIATION_NORMAL);
            break;
        case CHALLENGE_SLEEP_DEPRIVED:
            aG.mScaleX = aG.mScaleY = 0.45f;
            aCache->DrawCachedPlant(&aG, x + 2, y + 10, SeedType::SEED_SUNFLOWER, DrawVariation::VARIATION_NORMAL);
            PvzpDrawString(g, "Zzz", x + 42, y + 10, FONT_HOUSEOFTERROR16, Color(200, 220, 255), DS_ALIGN_CENTER);
            break;
        case CHALLENGE_GIGA_GATHERING:
            aG.mScaleX = aG.mScaleY = 0.22f;
            aCache->DrawCachedZombie(&aG, x - 4, y - 4, ZombieType::ZOMBIE_GARGANTUAR);
            PvzpDrawString(g, "x2", x + 44, y + 54, FONT_HOUSEOFTERROR16, Color(255, 90, 70), DS_ALIGN_CENTER);
            break;
        case CHALLENGE_INFLATION:
            DrawDisc(g, x + 24, y + 26, 17, Color(255, 200, 40));    // a sun
            DrawDisc(g, x + 24, y + 26, 12, Color(255, 240, 120));
            PvzpDrawString(g, "x2", x + 44, y + 54, FONT_HOUSEOFTERROR16, Color(255, 90, 70), DS_ALIGN_CENTER);
            break;
        case CHALLENGE_ENDANGERED:
            aG.mScaleX = aG.mScaleY = 0.55f;
            aCache->DrawCachedPlant(&aG, x + 2, y + 12, SeedType::SEED_PUFFSHROOM, DrawVariation::VARIATION_NORMAL);
            PvzpDrawString(g, "!", x + 44, y + 30, FONT_HOUSEOFTERROR28, Color(255, 70, 60), DS_ALIGN_CENTER);
            break;
        case CHALLENGE_SKY_CITY:
        {
            // sky, the edge of the metal deck, and a jetpack zombie
            g->SetColor(Color(80, 190, 235));
            g->FillRect(x + 2, y + 2, 52, 54);
            g->SetColor(Color(235, 245, 255, 200));
            g->FillRect(x + 30, y + 10, 18, 5);
            g->FillRect(x + 26, y + 14, 24, 5);
            for (int aRow = 0; aRow < 3; aRow++)
            {
                g->SetColor(aRow % 2 ? Color(120, 125, 135) : Color(170, 175, 185));
                g->FillRect(x + 2, y + 2 + aRow * 18, 12, 17);
            }
            Graphics aZombieG(aG);
            aZombieG.mScaleX = aZombieG.mScaleY = 0.26f;
            g->SetColor(Color(150, 160, 175));
            g->FillRect(x + 40, y + 22, 5, 14);   // jetpack
            g->SetColor(Color(255, 160, 40));
            g->FillRect(x + 41, y + 36, 3, 6);    // exhaust
            aCache->DrawCachedZombie(&aZombieG, x + 18, y + 2, ZombieType::ZOMBIE_NORMAL);
            break;
        }
        case CHALLENGE_MIRROR:
        {
            // a Peashooter facing its mirror zombie
            Graphics aPlantG(aG);
            aPlantG.mScaleX = aPlantG.mScaleY = 0.3f;
            aCache->DrawCachedPlant(&aPlantG, x - 2, y + 22, SeedType::SEED_PEASHOOTER, DrawVariation::VARIATION_NORMAL);
            g->SetColor(Color(200, 230, 255));
            g->FillRect(x + 27, y + 2, 2, 54);   // the mirror
            Graphics aZombieG(aG);
            aZombieG.mScaleX = aZombieG.mScaleY = 0.24f;
            aCache->DrawCachedZombie(&aZombieG, x + 22, y - 2, ZombieType::ZOMBIE_NORMAL);
            break;
        }
        case CHALLENGE_DINO_MARSH:
            DinoMarsh_DrawIcon(&aG, x, y);
            break;
        case CHALLENGE_HOLIDAY_FOOD_FIGHT:
        {
            // v2.31: a pumpkin pie and a melon on an autumn orange sky
            g->SetColor(Color(230, 140, 60));
            g->FillRect(x, y, 52, 54);
            g->SetColor(Color(120, 190, 70));   // a melon
            g->FillRect(x + 28, y + 6, 18, 16);
            g->SetColor(Color(70, 130, 40));
            g->FillRect(x + 31, y + 9, 3, 10);
            g->FillRect(x + 38, y + 9, 3, 10);
            g->SetColor(Color(200, 150, 80));   // pie crust
            g->FillRect(x + 5, y + 30, 42, 16);
            g->SetColor(Color(215, 110, 30));   // pumpkin filling
            g->FillRect(x + 9, y + 26, 34, 10);
            g->SetColor(Color(255, 245, 225));  // whipped cream
            g->FillRect(x + 22, y + 21, 8, 6);
            break;
        }
        case CHALLENGE_HOLIDAY_APRIL_FOOLS:
        {
            // v2.63: a tall pile of orange cones and a pile of buckets on a sky
            g->SetColor(Color(130, 200, 255));
            g->FillRect(x, y, 52, 54);
            for (int i = 0; i < 6; i++)
            {
                g->SetColor(i % 2 ? Color(255, 150, 40) : Color(240, 110, 20));
                g->FillRect(x + 8 + i, y + 46 - i * 7, 14 - i * 2, 7);
            }
            for (int i = 0; i < 7; i++)
            {
                g->SetColor(i % 2 ? Color(200, 200, 210) : Color(150, 150, 165));
                g->FillRect(x + 30, y + 47 - i * 6, 16, 6);
            }
            break;
        }
        case CHALLENGE_HOLIDAY_PLANTOWEEN:
        {
            // a jack-o'-lantern under a purple moon
            g->SetColor(Color(45, 20, 70));
            g->FillRect(x, y, 52, 54);
            g->SetColor(Color(230, 220, 255));
            g->FillRect(x + 36, y + 5, 10, 10);
            g->SetColor(Color(240, 130, 30));
            g->FillRect(x + 10, y + 22, 32, 26);
            g->FillRect(x + 7, y + 27, 38, 16);
            g->SetColor(Color(70, 140, 40));
            g->FillRect(x + 24, y + 16, 4, 7);
            g->SetColor(Color(255, 230, 80));
            g->FillRect(x + 15, y + 28, 6, 5);
            g->FillRect(x + 31, y + 28, 6, 5);
            g->FillRect(x + 15, y + 38, 22, 3);
            g->FillRect(x + 19, y + 41, 3, 2);
            g->FillRect(x + 30, y + 41, 3, 2);
            break;
        }
        case CHALLENGE_HOLIDAY_BLIZZARD:
        {
            // a snowman under falling snow
            g->SetColor(Color(30, 40, 90));
            g->FillRect(x, y, 52, 54);
            g->SetColor(Color(245, 250, 255));
            g->FillRect(x + 16, y + 30, 20, 18);
            g->FillRect(x + 19, y + 16, 14, 14);
            g->SetColor(Color(20, 20, 20));
            g->FillRect(x + 22, y + 20, 2, 2);
            g->FillRect(x + 28, y + 20, 2, 2);
            g->FillRect(x + 25, y + 35, 2, 2);
            g->FillRect(x + 25, y + 41, 2, 2);
            g->SetColor(Color(255, 140, 40));
            g->FillRect(x + 25, y + 24, 6, 2);
            g->SetColor(Color(200, 40, 40));
            g->FillRect(x + 18, y + 29, 16, 3);
            g->SetColor(Color(255, 255, 255));
            for (int k = 0; k < 9; k++)
                g->FillRect(x + 3 + (k * 17) % 46, y + 3 + (k * 11) % 26, 2, 2);
            break;
        }
        case CHALLENGE_GOOD_CHOICE:
            aG.mScaleX = aG.mScaleY = 0.26f;
            aCache->DrawCachedPlant(&aG, x - 2, y + 4, SeedType::SEED_PEASHOOTER, DrawVariation::VARIATION_NORMAL);
            aCache->DrawCachedPlant(&aG, x + 22, y + 4, SeedType::SEED_SUNFLOWER, DrawVariation::VARIATION_NORMAL);
            aCache->DrawCachedPlant(&aG, x + 10, y + 30, SeedType::SEED_CHERRYBOMB, DrawVariation::VARIATION_NORMAL);
            break;
        default:
            break;
        }
    }

    void Draw(Graphics* g) override
    {
        g->SetColor(Color(0, 0, 0, 150));
        g->FillRect(0, 0, mWidth, mHeight);

        Rect aPanel = PanelRect();
        g->SetColor(Color(35, 40, 30, 240));
        g->FillRect(aPanel);
        g->SetColor(Color(140, 230, 90));
        g->DrawRect(aPanel.mX, aPanel.mY, aPanel.mWidth - 1, aPanel.mHeight - 1);
        g->DrawRect(aPanel.mX + 2, aPanel.mY + 2, aPanel.mWidth - 5, aPanel.mHeight - 5);

        Color aGold(255, 230, 120);
        Color aCream(255, 245, 210);
        if (mPage == PAGE_MAIN)
        {
            PvzpDrawString(g, "MORE", 400, 140, FONT_HOUSEOFTERROR28, aGold, DS_ALIGN_CENTER);
            const char* aNames[6] = { "SANDBOX", "CHALLENGES", "EXTRA LEVELS", "CUSTOM MAPS", "HOLIDAY SPECIALS", "CRAZY DAVE'S STREET" };
            const char* aInfo[6] = { "Build any lawn and spawn any zombie", "Replay Adventure levels with a twist", "Sky City, Jurassic Marsh and Great Wall",
                "Make your own levels and play them", "Levels that open during the holidays", "Build a street with things from Dave's shop" };
            for (int i = 0; i < NumMainButtons(); i++)
            {
                Rect aRect = MainButton(i);
                int aKind = MainKind(i);
                DrawWoodButton(g, aRect, Over(aRect));
                PvzpDrawString(g, aNames[aKind], aRect.mX + aRect.mWidth / 2, aRect.mY + aRect.mHeight / 2 + 11, NumMainButtons() >= 5 ? FONT_HOUSEOFTERROR20 : FONT_HOUSEOFTERROR28, aCream, DS_ALIGN_CENTER);
                PvzpDrawString(g, aInfo[aKind], aRect.mX + aRect.mWidth / 2, aRect.mY + aRect.mHeight + 15, FONT_BRIANNETOD12, Color(200, 230, 180), DS_ALIGN_CENTER);
            }
        }
        if (mPage == PAGE_CUSTOM)
        {
            PvzpDrawString(g, "CUSTOM MAPS", 400, 140, FONT_HOUSEOFTERROR28, aGold, DS_ALIGN_CENTER);
            const char* aNames[2] = { "MAP EDITOR", "MAP PLAYER" };
            const char* aInfo[2] = { "Build a level: lawn, plants, zombies, waves", "Play any map you made" };
            for (int i = 0; i < 2; i++)
            {
                Rect aRect = CustomButton(i);
                DrawWoodButton(g, aRect, Over(aRect));
                PvzpDrawString(g, aNames[i], aRect.mX + aRect.mWidth / 2, aRect.mY + 46, FONT_HOUSEOFTERROR28, aCream, DS_ALIGN_CENTER);
                PvzpDrawString(g, aInfo[i], aRect.mX + aRect.mWidth / 2, aRect.mY + aRect.mHeight + 22, FONT_BRIANNETOD16, Color(200, 230, 180), DS_ALIGN_CENTER);
            }
        }
        if (IsMapListPage(mPage))
        {
            bool aEdit = mPage == PAGE_MAP_EDIT;
            if (aEdit)
            {
                Rect aNew = NewMapRect();
                DrawWoodButton(g, aNew, Over(aNew));
                PvzpDrawString(g, "+ NEW MAP", aNew.mX + aNew.mWidth / 2, aNew.mY + 32, FONT_HOUSEOFTERROR20, aCream, DS_ALIGN_CENTER);
            }
            else
                PvzpDrawString(g, "MAP PLAYER", 400, 140, FONT_HOUSEOFTERROR28, aGold, DS_ALIGN_CENTER);
            int aCount = static_cast<int>(mMaps.size());
            if (aCount == 0)
                PvzpDrawString(g, aEdit ? "No maps yet. Click NEW MAP to make one!" : "No maps yet. Make one in the MAP EDITOR.", 400, aEdit ? 200 : 250,
                    FONT_BRIANNETOD16, Color(200, 230, 180), DS_ALIGN_CENTER);
            for (int i = 0; i < ListRows(); i++)
            {
                int aIndex = mMapScroll + i;
                if (aIndex >= aCount)
                    break;
                Rect aRow = ListRow(i);
                DrawWoodButton(g, aRow, Over(aRow));
                PvzpDrawString(g, mMaps[aIndex], aRow.mX + 16, aRow.mY + 28, FONT_HOUSEOFTERROR20, aCream, DS_ALIGN_LEFT);
                PvzpDrawString(g, aEdit ? "EDIT" : "PLAY", aRow.mX + aRow.mWidth - 14, aRow.mY + 27, FONT_BRIANNETOD16, aGold, DS_ALIGN_RIGHT);
                {   // every saved map has an X to delete it (editor and player)
                    Rect aDel = ListDelete(i);
                    DrawWoodButton(g, aDel, Over(aDel));
                    PvzpDrawString(g, "X", aDel.mX + aDel.mWidth / 2, aDel.mY + 30, FONT_HOUSEOFTERROR20, Color(255, 120, 100), DS_ALIGN_CENTER);
                }
            }
            if (mMapScroll > 0)
            {
                DrawWoodButton(g, MapPrevRect(), Over(MapPrevRect()));
                PvzpDrawString(g, "<", MapPrevRect().mX + 24, MapPrevRect().mY + 22, FONT_HOUSEOFTERROR20, aCream, DS_ALIGN_CENTER);
            }
            if (mMapScroll + ListRows() < aCount)
            {
                DrawWoodButton(g, MapNextRect(), Over(MapNextRect()));
                PvzpDrawString(g, ">", MapNextRect().mX + 24, MapNextRect().mY + 22, FONT_HOUSEOFTERROR20, aCream, DS_ALIGN_CENTER);
            }
        }
        if (IsExtraPage(mPage))
        {
            // PvZ 1.5: the three Extra Levels tabs
            const char* aTabs[3] = { "SKY CITY", "JURASSIC MARSH", "GREAT WALL" };
            for (int t = 0; t < 3; t++)
            {
                Rect aRect = ExtraTabRect(t);
                bool aOn = TabPage(t) == mPage;
                bool aOpen = ExtraTabOpen(t);
                DrawWoodButton(g, aRect, aOn || (aOpen && Over(aRect)));
                if (!aOn)
                {
                    g->SetColor(Color(0, 0, 0, aOpen ? 110 : 160));
                    g->FillRect(aRect);
                }
                PvzpDrawString(g, aOpen ? aTabs[t] : "LOCKED", aRect.mX + aRect.mWidth / 2, aRect.mY + 25, FONT_HOUSEOFTERROR16,
                    aOn ? aGold : Color(180, 170, 150), DS_ALIGN_CENTER);
            }
            if (!ExtraTabOpen(0) && Over(ExtraTabRect(0)))
                PvzpDrawString(g, "Beat Sky City in CHALLENGES to open", 400, 100, FONT_BRIANNETOD12, Color(255, 200, 160), DS_ALIGN_CENTER);
            if (!ExtraTabOpen(1) && Over(ExtraTabRect(1)))
                PvzpDrawString(g, "Beat Dino Marsh in CHALLENGES to open", 400, 100, FONT_BRIANNETOD12, Color(255, 200, 160), DS_ALIGN_CENTER);
            if (!ExtraTabOpen(2) && Over(ExtraTabRect(2)))
                PvzpDrawString(g, "Find the Chinese zombies in ACHIEVEMENTS to open", 400, 100, FONT_BRIANNETOD12, Color(255, 200, 160), DS_ALIGN_CENTER);
            {
            }
        }
        if (mPage == PAGE_MAP_PRESET)
        {
            // v2.36: what a new map starts from
            DrawWoodButton(g, PresetBlankRect(), Over(PresetBlankRect()));
            PvzpDrawString(g, "BLANK (ALL DIRT)", PresetBlankRect().mX + PresetBlankRect().mWidth / 2, PresetBlankRect().mY + 30, FONT_HOUSEOFTERROR16, aCream, DS_ALIGN_CENTER);
            DrawWoodButton(g, PresetSnowRect(), Over(PresetSnowRect()));
            PvzpDrawString(g, "SNOWY ROOF", PresetSnowRect().mX + PresetSnowRect().mWidth / 2, PresetSnowRect().mY + 30, FONT_HOUSEOFTERROR16, Color(200, 230, 255), DS_ALIGN_CENTER);
            for (int aLevel = 0; aLevel < 50; aLevel++)
            {
                Rect aRect = LevelButton(aLevel);
                DrawWoodButton(g, aRect, Over(aRect));
                PvzpDrawString(g, std::format("{}-{}", aLevel / 10 + 1, aLevel % 10 + 1), aRect.mX + aRect.mWidth / 2, aRect.mY + 28, FONT_BRIANNETOD16, aCream, DS_ALIGN_CENTER);
            }
            PvzpDrawString(g, "Or copy an Adventure level: its lawn, waves, sun and conveyor belt.", 400, 425, FONT_BRIANNETOD12, Color(200, 230, 180), DS_ALIGN_CENTER);
        }
        if (mPage == PAGE_MAIN || mPage == PAGE_CUSTOM || IsMapListPage(mPage) || mPage == PAGE_MAP_PRESET)
        {
        }
else if (mPage == PAGE_HOLIDAY)
        {
            // PvZ 1.5 (v2.23): the holiday specials, each open once played in its month
            PvzpDrawString(g, "HOLIDAY SPECIALS", 400, 140, FONT_HOUSEOFTERROR28, aGold, DS_ALIGN_CENTER);
            for (int i = 0; i < kNumHolidays; i++)
            {
                const HolidayDef& aDef = kHolidays[i];
                Rect aRect = JurassicLevelButton(i);
                bool aOpen = HolidayUnlocked(mApp, i);
                DrawWoodButton(g, aRect, aOpen && Over(aRect));
                DrawChallengeIcon(g, aDef.mType, aRect.mX + 4, aRect.mY - 1);
                Color aText = aOpen ? aCream : Color(150, 140, 120);
                PvzpDrawString(g, aDef.mName, aRect.mX + 66, aRect.mY + 22, FONT_HOUSEOFTERROR20, aText, DS_ALIGN_LEFT);
                PvzpDrawString(g, aDef.mInfo, aRect.mX + 66, aRect.mY + 42, FONT_BRIANNETOD12,
                    aOpen ? Color(255, 235, 190) : Color(170, 160, 140), DS_ALIGN_LEFT);
                PvzpDrawString(g, aOpen ? aDef.mMonthName : "LOCKED", aRect.mX + aRect.mWidth - 14, aRect.mY + 22, FONT_BRIANNETOD16,
                    aOpen ? Color(190, 225, 255) : Color(200, 120, 100), DS_ALIGN_RIGHT);
                if (!aOpen)
                {
                    std::string aMonth = aDef.mMonthName;   // "OCTOBER" -> "October"
                    for (size_t c = 1; c < aMonth.size(); c++)
                        aMonth[c] = static_cast<char>(std::tolower(static_cast<unsigned char>(aMonth[c])));
                    std::string aWhen = std::format("Play in {} to open", aMonth);
                    PvzpDrawString(g, aWhen, aRect.mX + aRect.mWidth - 14, aRect.mY + 42, FONT_BRIANNETOD12, Color(190, 225, 255), DS_ALIGN_RIGHT);
                    g->SetColor(Color(0, 0, 0, 100));
                    g->FillRect(aRect);
                }
            }            PvzpDrawString(g, "Play the game during a holiday to open its special for good.", 400, 448, FONT_BRIANNETOD12, Color(200, 230, 180), DS_ALIGN_CENTER);
        }
        else if (mPage == PAGE_GREAT_WALL)
        {
            int aBeatenCount = GreatWallBeaten(mApp);
            for (int i = 0; i < NUM_GREAT_WALL_LEVELS; i++)
            {
                Rect aRect = JurassicLevelButton(i);
                bool aOpen = i <= aBeatenCount;
                DrawWoodButton(g, aRect, aOpen && Over(aRect));
                if (!aOpen)
                {
                    g->SetColor(Color(0, 0, 0, 120));
                    g->FillRect(aRect);
                }
                Color aText = aOpen ? aCream : Color(150, 140, 120);
                PvzpDrawString(g, std::format("LEVEL {}: {}", i + 1, kGreatWallNames[i]), aRect.mX + 14, aRect.mY + 22, FONT_HOUSEOFTERROR20, aText, DS_ALIGN_LEFT);
                PvzpDrawString(g, aOpen ? kGreatWallInfo[i] : std::format("Beat level {} to open", i).c_str(), aRect.mX + 14, aRect.mY + 42, FONT_BRIANNETOD12,
                    aOpen ? Color(255, 235, 190) : Color(170, 160, 140), DS_ALIGN_LEFT);
                if (i < aBeatenCount)
                    PvzpDrawString(g, "BEATEN!", aRect.mX + aRect.mWidth - 14, aRect.mY + 22, FONT_BRIANNETOD16, Color(140, 255, 120), DS_ALIGN_RIGHT);
                else if (!aOpen)
                    PvzpDrawString(g, "LOCKED", aRect.mX + aRect.mWidth - 14, aRect.mY + 22, FONT_BRIANNETOD16, Color(200, 120, 100), DS_ALIGN_RIGHT);
                if (kGreatWallReward[i][0] != 0)
                    PvzpDrawString(g, std::format("Reward: {}", kGreatWallReward[i]), aRect.mX + aRect.mWidth - 14, aRect.mY + 42, FONT_BRIANNETOD12,
                        Color(255, 215, 90), DS_ALIGN_RIGHT);
            }
            PvzpDrawString(g, "Flat stone: every plant needs a Flower Pot.", 400, 448, FONT_BRIANNETOD12, Color(200, 230, 180), DS_ALIGN_CENTER);
        }
        else if (mPage == PAGE_JURASSIC)
        {
            int aBeatenCount = Cheats_JurassicBeaten(mApp);
            for (int i = 0; i < NUM_JURASSIC_LEVELS; i++)
            {
                Rect aRect = JurassicLevelButton(i);
                bool aOpen = i <= aBeatenCount;
                DrawWoodButton(g, aRect, aOpen && Over(aRect));
                if (!aOpen)
                {
                    g->SetColor(Color(0, 0, 0, 120));
                    g->FillRect(aRect);
                }
                Color aText = aOpen ? aCream : Color(150, 140, 120);
                PvzpDrawString(g, std::format("LEVEL {}: {}", i + 1, kJurassicNames[i]), aRect.mX + 14, aRect.mY + 22, FONT_HOUSEOFTERROR20, aText, DS_ALIGN_LEFT);
                PvzpDrawString(g, aOpen ? kJurassicInfo[i] : std::format("Beat level {} to open", i).c_str(), aRect.mX + 14, aRect.mY + 42, FONT_BRIANNETOD12,
                    aOpen ? Color(255, 235, 190) : Color(170, 160, 140), DS_ALIGN_LEFT);
                if (i < aBeatenCount)
                    PvzpDrawString(g, "BEATEN!", aRect.mX + aRect.mWidth - 14, aRect.mY + 22, FONT_BRIANNETOD16, Color(140, 255, 120), DS_ALIGN_RIGHT);
                else if (!aOpen)
                    PvzpDrawString(g, "LOCKED", aRect.mX + aRect.mWidth - 14, aRect.mY + 22, FONT_BRIANNETOD16, Color(200, 120, 100), DS_ALIGN_RIGHT);
                PvzpDrawString(g, std::format("Reward: {}", kJurassicReward[i]), aRect.mX + aRect.mWidth - 14, aRect.mY + 42, FONT_BRIANNETOD12,
                    Color(255, 215, 90), DS_ALIGN_RIGHT);
            }
            PvzpDrawString(g, "For the full challenge, play Dino Marsh in CHALLENGES.", 400, 448, FONT_BRIANNETOD12, Color(200, 230, 180), DS_ALIGN_CENTER);
        }
        else if (mPage == PAGE_EXTRA)
        {
            for (int i = 0; i < kNumExtraLevels; i++)
            {
                Rect aRect = ExtraLevelButton(i);
                int aBeatenCount = ExtraLevelsBeaten(mApp);
                bool aOpen = i <= aBeatenCount;
                bool aBeaten = i < aBeatenCount;
                const ExtraLevelDef& aDef = gExtraLevels[i];
                DrawWoodButton(g, aRect, aOpen && Over(aRect));
                if (!aOpen)
                {
                    g->SetColor(Color(0, 0, 0, 120));
                    g->FillRect(aRect);
                }
                Color aText = aOpen ? aCream : Color(150, 140, 120);
                PvzpDrawString(g, std::format("SKY {}: {}", i + 1, aDef.mName), aRect.mX + 14, aRect.mY + 24, FONT_HOUSEOFTERROR20, aText, DS_ALIGN_LEFT);
                PvzpDrawString(g, aOpen ? aDef.mInfo : std::format("Beat Sky {} to open", i).c_str(), aRect.mX + 14, aRect.mY + 44, FONT_BRIANNETOD12,
                    aOpen ? Color(255, 235, 190) : Color(170, 160, 140), DS_ALIGN_LEFT);
                if (aBeaten)
                    PvzpDrawString(g, "BEATEN!", aRect.mX + aRect.mWidth - 14, aRect.mY + 24, FONT_BRIANNETOD16, Color(140, 255, 120), DS_ALIGN_RIGHT);
                else if (!aOpen)
                    PvzpDrawString(g, "LOCKED", aRect.mX + aRect.mWidth - 14, aRect.mY + 24, FONT_BRIANNETOD16, Color(200, 120, 100), DS_ALIGN_RIGHT);
                if (i == 3)
                    PvzpDrawString(g, "Reward: SKY POT", aRect.mX + aRect.mWidth - 14, aRect.mY + 44, FONT_BRIANNETOD12, aGold, DS_ALIGN_RIGHT);
                if (i == 2)
                    PvzpDrawString(g, "Reward: MOON BEAN", aRect.mX + aRect.mWidth - 14, aRect.mY + 44, FONT_BRIANNETOD12, aGold, DS_ALIGN_RIGHT);
                if (i == 1)
                    PvzpDrawString(g, "Reward: SPINAPPLE", aRect.mX + aRect.mWidth - 14, aRect.mY + 44, FONT_BRIANNETOD12, aGold, DS_ALIGN_RIGHT);
                if (i == 0)
                    PvzpDrawString(g, "Reward: SKYSHOOTER", aRect.mX + aRect.mWidth - 14, aRect.mY + 44, FONT_BRIANNETOD12, aGold, DS_ALIGN_RIGHT);
            }
        }
        else if (mPage == PAGE_CHALLENGES)
        {
            PvzpDrawString(g, "CHALLENGES", 400, 140, FONT_HOUSEOFTERROR28, aGold, DS_ALIGN_CENTER);
            const char* aInfo[kNumChallenges][3] = {
                { "Your shots hit", "your own plants", "in the way." },
                { "Every wave", "attacks at once.", "" },
                { "Hypno plants", "attack! Drain", "their health." },
                { "All plants sleep.", "Only Coffee", "wakes them." },
                { "Every zombie", "has double", "health." },
                { "Every plant", "costs double", "the sun." },
                { "1 attacker,", "1 sun maker,", "1 instant/support." },
                { "Protect the", "Puff-shrooms in", "column 6!" },
                { "Every plant sends", "a zombie worth", "the same sun." },
                { "Defend the", "airship from", "jetpack zombies!" },
                { "Dinosaurs show", "up and help", "the zombies!" },
            };
            // arrow to the next page of challenges
            {
                Rect aArrow = PageArrowRect();
                DrawWoodButton(g, aArrow, Over(aArrow));
                bool aLeft = mChallengePage == NumChallengePages() - 1;
                int aCX = aArrow.mX + aArrow.mWidth / 2, aCY = aArrow.mY + aArrow.mHeight / 2;
                g->SetColor(Color(255, 225, 80));
                for (int i = 0; i <= 8; i++)
                {
                    int aHalf = 8 - i;
                    g->FillRect(aLeft ? aCX + 5 - i : aCX - 5 + i, aCY - aHalf, 1, aHalf * 2 + 1);
                }
                g->FillRect(aLeft ? aCX + 5 : aCX - 13, aCY - 3, 9, 7);
                PvzpDrawString(g, std::format("{}/{}", mChallengePage + 1, NumChallengePages()), aArrow.mX - 8, aArrow.mY + 21, FONT_BRIANNETOD16, aCream, DS_ALIGN_RIGHT);
            }
            for (int i = mChallengePage * kCardsPerPage; i < std::min(kNumChallenges, (mChallengePage + 1) * kCardsPerPage); i++)
            {
                Rect aRect = ChallengeButton(i % kCardsPerPage);
                DrawWoodButton(g, aRect, Over(aRect));
                PvzpDrawString(g, ChallengeName(CardType(i)), aRect.mX + aRect.mWidth / 2, aRect.mY + 20, FONT_HOUSEOFTERROR16, aCream, DS_ALIGN_CENTER);
                DrawChallengeIcon(g, CardType(i), aRect.mX + 4, aRect.mY + 28);
                for (int aLine = 0; aLine < 3; aLine++)
                    PvzpDrawString(g, aInfo[i][aLine], aRect.mX + 60 + (aRect.mWidth - 62) / 2, aRect.mY + 44 + aLine * 15, FONT_BRIANNETOD12, Color(255, 235, 190), DS_ALIGN_CENTER);
                if (CardType(i) == CHALLENGE_HOLIDAY_BLIZZARD && !HolidayBlizzardUnlocked(mApp))
                {
                    g->SetColor(Color(0, 0, 0, 160));   // PvZ 1.5: locked until played in December
                    g->FillRect(aRect);
                    PvzpDrawString(g, "PLAY IN DECEMBER", aRect.mX + aRect.mWidth / 2, aRect.mY + 56, FONT_BRIANNETOD16, Color(190, 225, 255), DS_ALIGN_CENTER);
                }
            }
            PvzpDrawString(g, mChallengePage == 0 ? "No lawnmowers in challenges. You pick the level next." : "Sky City and Dino Marsh are their own levels. Beat Sky City to unlock the Sky map in Sandbox.",
                400, 452, FONT_BRIANNETOD12, Color(200, 230, 180), DS_ALIGN_CENTER);
        }
        else
        {
            PvzpDrawString(g, std::format("{}: PICK A LEVEL", ChallengeName(mPickedChallenge)), 400, 136, FONT_HOUSEOFTERROR20, aGold, DS_ALIGN_CENTER);
            for (int i = 0; i < 10; i++)
            {
                Rect aRect = WorldLevelButton(i);
                bool aLocked = WorldLevelLocked(i);
                DrawWoodButton(g, aRect, Over(aRect) && !aLocked);
                Color aText = aLocked ? Color(120, 100, 80) : (i < 5 ? Color(190, 230, 255) : Color(200, 240, 170));
                PvzpDrawString(g, i < 5 ? "SKY" : "DINO", aRect.mX + aRect.mWidth / 2, aRect.mY + 18, FONT_BRIANNETOD12, aText, DS_ALIGN_CENTER);
                PvzpDrawString(g, std::format("{}", i % 5 + 1), aRect.mX + aRect.mWidth / 2, aRect.mY + 37, FONT_BRIANNETOD16, aText, DS_ALIGN_CENTER);
                if (aLocked)
                {
                    g->SetColor(Color(0, 0, 0, 140));
                    g->FillRect(aRect);
                }
            }
            PvzpDrawString(g, "EXTRA LEVELS (open them in EXTRA LEVELS first)", 400, 405, FONT_BRIANNETOD12, Color(255, 235, 190), DS_ALIGN_CENTER);
            for (int aLevel = 0; aLevel < 50; aLevel++)
            {
                Rect aRect = LevelButton(aLevel);
                bool aLocked = ChallengeLevelLocked(mPickedChallenge, aLevel + 1);
                DrawWoodButton(g, aRect, Over(aRect) && !aLocked);
                PvzpDrawString(g, std::format("{}-{}", aLevel / 10 + 1, aLevel % 10 + 1), aRect.mX + aRect.mWidth / 2, aRect.mY + 28, FONT_BRIANNETOD16, aLocked ? Color(120, 100, 80) : aCream, DS_ALIGN_CENTER);
                if (aLocked)
                {
                    g->SetColor(Color(0, 0, 0, 140));
                    g->FillRect(aRect);
                }
            }
            if (mPickedChallenge == CHALLENGE_SLEEP_DEPRIVED)
                PvzpDrawString(g, "Night and Fog levels are locked.", 400, 156, FONT_BRIANNETOD12, Color(200, 230, 180), DS_ALIGN_CENTER);
            else if (mPickedChallenge == CHALLENGE_REBELLION)
                PvzpDrawString(g, "Mini-game levels and Dr. Zomboss are locked.", 400, 156, FONT_BRIANNETOD12, Color(200, 230, 180), DS_ALIGN_CENTER);
            else if (mPickedChallenge == CHALLENGE_ENDANGERED || mPickedChallenge == CHALLENGE_MIRROR)
                PvzpDrawString(g, "Mini-game levels are locked.", 400, 156, FONT_BRIANNETOD12, Color(200, 230, 180), DS_ALIGN_CENTER);
            else if (mPickedChallenge == CHALLENGE_GOOD_CHOICE)
                PvzpDrawString(g, "Mini-game and conveyor-belt levels are locked.", 400, 156, FONT_BRIANNETOD12, Color(200, 230, 180), DS_ALIGN_CENTER);
        }

        Rect aBack = BackRect();
        DrawWoodButton(g, aBack, Over(aBack));
        PvzpDrawString(g, mPage == PAGE_MAIN ? "CLOSE" : "BACK", aBack.mX + aBack.mWidth / 2, aBack.mY + 33, FONT_HOUSEOFTERROR20, aCream, DS_ALIGN_CENTER);
    }

    void MouseMove(int x, int y) override
    {
        mMouseX = x;
        mMouseY = y;
        MarkDirty();
    }

    void GoBack()
    {
        mApp->PlaySample(SOUND_TAP);
        if (mPage == PAGE_MAIN)
            Cheats_CloseMoreMenu(mApp);
        else
        {
            mPage = mPage == PAGE_LEVELS ? PAGE_CHALLENGES : mPage == PAGE_MAP_PRESET ? PAGE_MAP_EDIT : IsMapListPage(mPage) ? PAGE_CUSTOM : PAGE_MAIN;
            MarkDirty();
        }
    }

    void MouseDown(int x, int y, int theClickCount) override
    {
        mMouseX = x;
        mMouseY = y;
        if (theClickCount < 0)
            return;

        if (BackRect().Contains(x, y))
        {
            GoBack();
            return;
        }

        if (mPage == PAGE_MAIN)
        {
            int aKind = -1;
            for (int i = 0; i < NumMainButtons(); i++)
                if (MainButton(i).Contains(x, y))
                    aKind = MainKind(i);
            if (aKind == 0)
            {
                mApp->PlaySample(SOUND_GRAVEBUTTON);
                Cheats_RequestSandbox(mApp);
                Cheats_CloseMoreMenu(mApp);
            }
            else if (aKind == 1)
            {
                mApp->PlaySample(SOUND_TAP);
                mPage = PAGE_CHALLENGES;
            }
            else if (aKind == 2)
            {
                mApp->PlaySample(SOUND_TAP);
                mPage = TabPage(FirstOpenTab());
            }
            else if (aKind == 3)
            {
                mApp->PlaySample(SOUND_TAP);
                mPage = PAGE_CUSTOM;
            }
            else if (aKind == 4)
            {
                mApp->PlaySample(SOUND_TAP);
                mPage = PAGE_HOLIDAY;
            }
            else if (aKind == 5)   // v2.48
            {
                mApp->PlaySample(SOUND_TAP);
                Street_Open(mApp);
            }
        }
        else if (mPage == PAGE_CUSTOM)
        {
            for (int i = 0; i < 2; i++)
            {
                if (!CustomButton(i).Contains(x, y))
                    continue;
                mApp->PlaySample(SOUND_TAP);
                OpenMapList(i == 0 ? PAGE_MAP_EDIT : PAGE_MAP_PLAY);
            }
        }
        else if (IsMapListPage(mPage))
        {
            bool aEdit = mPage == PAGE_MAP_EDIT;
            int aCount = static_cast<int>(mMaps.size());
            if (aEdit && NewMapRect().Contains(x, y))
            {
                mApp->PlaySample(SOUND_TAP);
                mPage = PAGE_MAP_PRESET;   // v2.36: pick what it starts from
                MarkDirty();
                return;
            }
            if (mMapScroll > 0 && MapPrevRect().Contains(x, y))
            {
                mApp->PlaySample(SOUND_TAP);
                mMapScroll = std::max(0, mMapScroll - ListRows());
            }
            else if (mMapScroll + ListRows() < aCount && MapNextRect().Contains(x, y))
            {
                mApp->PlaySample(SOUND_TAP);
                mMapScroll += ListRows();
            }
            for (int i = 0; i < ListRows(); i++)
            {
                int aIndex = mMapScroll + i;
                if (aIndex >= aCount)
                    break;
                std::string aName = mMaps[aIndex];
                if (ListDelete(i).Contains(x, y))
                {
                    if (mApp->LawnMessageBox(20104, "DELETE MAP?", std::format("Are you sure you want to delete \"{}\"? It can't be brought back.", aName).c_str(), "Delete", "Cancel", 2) != 1000)
                        return;
                    CustomMaps_Delete(aName);
                    mApp->PlaySample(SOUND_TAP);
                    OpenMapList(mPage);
                    mMapScroll = std::min(mMapScroll, std::max(0, static_cast<int>(mMaps.size()) - 1) / ListRows() * ListRows());
                    MarkDirty();
                    return;
                }
                if (!ListRow(i).Contains(x, y))
                    continue;
                if (aEdit)
                {
                    CustomMap aMap;
                    if (!CustomMaps_Load(aName, aMap))
                    {
                        mApp->PlaySample(SOUND_BUZZER);
                        return;
                    }
                    mApp->PlaySample(SOUND_GRAVEBUTTON);
                    RequestMapEditor(mApp, aMap);
                }
                else
                {
                    if (!PlayCustomMap(mApp, aName))
                    {
                        mApp->PlaySample(SOUND_BUZZER);
                        return;
                    }
                    mApp->PlaySample(SOUND_GRAVEBUTTON);
                }
                Cheats_CloseMoreMenu(mApp);
                return;
            }
        }
        else if (mPage == PAGE_MAP_PRESET)
        {
            // v2.36: a blank map, the Snowy Roof, or a copy of an Adventure level
            CustomMap aMap = CustomMaps_NewMap();
            int aLevel = 0;
            for (int i = 0; i < 50; i++)
                if (LevelButton(i).Contains(x, y))
                    aLevel = i + 1;
            if (PresetBlankRect().Contains(x, y))
                aMap.mName = FreeMapName("My Map");
            else if (PresetSnowRect().Contains(x, y))
            {
                for (std::vector<int>& aTile : aMap.mTiles)
                    aTile.clear();                       // the roof picture, not dirt
                aMap.mLawn = 9;                          // SANDBOX_SNOW_ROOF_MAP (declared further down)
                aMap.mWeather = WEATHER_SNOW;
                aMap.mSkySun = false;                    // a snowy night
                aMap.mName = FreeMapName("Snowy Roof");
            }
            else if (aLevel > 0)
            {
                for (std::vector<int>& aTile : aMap.mTiles)
                    aTile.clear();                       // the level's own lawn
                int aWorld = (aLevel - 1) / 10;
                aMap.mLawn = aLevel >= 50 ? 5 : aWorld;
                aMap.mSun = 50;
                aMap.mSkySun = aLevel < 50 && (aWorld == 0 || aWorld == 2 || aWorld == 4);   // no sun falls at night
                aMap.mWaves.clear();                     // filled in from the level once the editor is up
                if (aLevel % 10 == 0)                    // the x-10 levels are conveyor belts
                {
                    static const std::vector<int> kBelts[5] = {
                        { SEED_PEASHOOTER, SEED_CHERRYBOMB, SEED_WALLNUT, SEED_REPEATER, SEED_POTATOMINE, SEED_SNOWPEA, SEED_CHOMPER },
                        { SEED_PUFFSHROOM, SEED_FUMESHROOM, SEED_SCAREDYSHROOM, SEED_HYPNOSHROOM, SEED_ICESHROOM, SEED_DOOMSHROOM, SEED_GRAVEBUSTER },
                        { SEED_LILYPAD, SEED_SQUASH, SEED_THREEPEATER, SEED_TANGLEKELP, SEED_JALAPENO, SEED_SPIKEWEED, SEED_TORCHWOOD, SEED_TALLNUT },
                        { SEED_PLANTERN, SEED_CACTUS, SEED_BLOVER, SEED_SPLITPEA, SEED_STARFRUIT, SEED_PUMPKINSHELL, SEED_MAGNETSHROOM, SEED_SEASHROOM },
                        { SEED_FLOWERPOT, SEED_CABBAGEPULT, SEED_KERNELPULT, SEED_MELONPULT, SEED_JALAPENO, SEED_ICESHROOM, SEED_PUMPKINSHELL } };
                    aMap.mConveyor = true;
                    aMap.mBelt = kBelts[std::clamp(aWorld, 0, 4)];
                }
                aMap.mName = FreeMapName(std::format("Level {}-{}", aWorld + 1, (aLevel - 1) % 10 + 1));
                gPresetLevel = aLevel;
            }
            else
                return;
            mApp->PlaySample(SOUND_GRAVEBUTTON);
            RequestMapEditor(mApp, aMap);
            Cheats_CloseMoreMenu(mApp);
            return;
        }
        else if (IsExtraPage(mPage) && (ExtraTabRect(0).Contains(x, y) || ExtraTabRect(1).Contains(x, y) || ExtraTabRect(2).Contains(x, y)))
        {
            int aTab = ExtraTabRect(0).Contains(x, y) ? 0 : ExtraTabRect(1).Contains(x, y) ? 1 : 2;
            if (!ExtraTabOpen(aTab))
            {
                mApp->PlaySample(SOUND_BUZZER);
                return;
            }
            mApp->PlaySample(SOUND_TAP);
            mPage = TabPage(aTab);
        }
else if (mPage == PAGE_HOLIDAY)
        {
            for (int i = 0; i < kNumHolidays; i++)
            {
                if (!JurassicLevelButton(i).Contains(x, y))
                    continue;
                if (!HolidayUnlocked(mApp, i))
                {
                    mApp->PlaySample(SOUND_BUZZER);   // not its month yet
                    return;
                }
                mApp->PlaySample(SOUND_GRAVEBUTTON);
                gChallenge.mPendingType = kHolidays[i].mType;
                gChallenge.mPendingLevel = kHolidays[i].mLevel;
                Cheats_CloseMoreMenu(mApp);
                return;
            }        }
        else if (mPage == PAGE_GREAT_WALL)
        {
            for (int i = 0; i < NUM_GREAT_WALL_LEVELS; i++)            {
                if (!JurassicLevelButton(i).Contains(x, y))
                    continue;
                if (i > GreatWallBeaten(mApp))
                {
                    mApp->PlaySample(SOUND_BUZZER);   // beat the one before first
                    return;
                }
                mApp->PlaySample(SOUND_GRAVEBUTTON);
                gChallenge.mPendingType = CHALLENGE_GREAT_WALL;
                gChallenge.mPendingLevel = kGreatWallAdventure[i];
                gChallenge.mPendingExtraLevel = i + 1;
                Cheats_CloseMoreMenu(mApp);
                return;
            }
        }
        else if (mPage == PAGE_JURASSIC)
        {
            for (int i = 0; i < NUM_JURASSIC_LEVELS; i++)
            {
                if (!JurassicLevelButton(i).Contains(x, y))
                    continue;
                if (i > Cheats_JurassicBeaten(mApp))
                {
                    mApp->PlaySample(SOUND_BUZZER);   // beat the one before first
                    return;
                }
                mApp->PlaySample(SOUND_GRAVEBUTTON);
                gChallenge.mPendingType = CHALLENGE_DINO_MARSH;
                gChallenge.mPendingLevel = kJurassicAdventure[i];
                gChallenge.mPendingExtraLevel = i + 1;
                Cheats_CloseMoreMenu(mApp);
                return;
            }
        }
        else if (mPage == PAGE_EXTRA)
        {
            for (int i = 0; i < kNumExtraLevels; i++)
            {
                if (!ExtraLevelButton(i).Contains(x, y))
                    continue;
                if (i > ExtraLevelsBeaten(mApp))
                {
                    mApp->PlaySample(SOUND_BUZZER);
                    return;
                }
                mApp->PlaySample(SOUND_GRAVEBUTTON);
                gChallenge.mPendingType = CHALLENGE_SKY_STORM;
                gChallenge.mPendingLevel = SKY_LEVEL;
                gChallenge.mPendingExtraLevel = i + 1;
                Cheats_CloseMoreMenu(mApp);
                return;
            }
        }
        else if (mPage == PAGE_CHALLENGES)
        {
            if (PageArrowRect().Contains(x, y))
            {
                mApp->PlaySample(SOUND_TAP);
                mChallengePage = (mChallengePage + 1) % NumChallengePages();
                MarkDirty();
                return;
            }
            for (int i = mChallengePage * kCardsPerPage; i < std::min(kNumChallenges, (mChallengePage + 1) * kCardsPerPage); i++)
            {
                if (ChallengeButton(i % kCardsPerPage).Contains(x, y))
                {
                    if (CardType(i) == CHALLENGE_HOLIDAY_BLIZZARD)
                    {
                        // PvZ 1.5 (v2.22): the holiday special is one set level: Dr. Zomboss (5-10)
                        if (!HolidayBlizzardUnlocked(mApp))
                        {
                            mApp->PlaySample(SOUND_BUZZER);
                            return;
                        }
                        mApp->PlaySample(SOUND_GRAVEBUTTON);
                        gChallenge.mPendingType = CHALLENGE_HOLIDAY_BLIZZARD;
                        gChallenge.mPendingLevel = 50;
                        Cheats_CloseMoreMenu(mApp);
                        return;
                    }
                    if (CardType(i) == CHALLENGE_DINO_MARSH)
                    {
                        // PvZ 1.5: Dino Marsh is one set level on its own map
                        mApp->PlaySample(SOUND_GRAVEBUTTON);
                        gChallenge.mPendingType = CHALLENGE_DINO_MARSH;
                        gChallenge.mPendingLevel = DINO_LEVEL;
                        Cheats_CloseMoreMenu(mApp);
                        return;
                    }
                    if (i + 1 == CHALLENGE_SKY_CITY)
                    {
                        // Sky City is one set level: no level picker
                        mApp->PlaySample(SOUND_GRAVEBUTTON);
                        gChallenge.mPendingType = CHALLENGE_SKY_CITY;
                        gChallenge.mPendingLevel = SKY_LEVEL;
                        Cheats_CloseMoreMenu(mApp);
                        return;
                    }
                    mApp->PlaySample(SOUND_TAP);
                    mPickedChallenge = i + 1;
                    mPage = PAGE_LEVELS;
                }
            }
        }
        else
        {
            for (int i = 0; i < 10; i++)
            {
                if (!WorldLevelButton(i).Contains(x, y))
                    continue;
                if (WorldLevelLocked(i))
                {
                    mApp->PlaySample(SOUND_BUZZER);
                    return;
                }
                // PvZ 1.5: this challenge on an Extra Level
                mApp->PlaySample(SOUND_GRAVEBUTTON);
                gChallenge.mPendingType = mPickedChallenge;
                gChallenge.mPendingLevel = i < 5 ? SKY_LEVEL : kJurassicAdventure[i - 5];
                gChallenge.mPendingExtraLevel = i % 5 + 1;
                gChallenge.mPendingWorld = i < 5 ? CHALLENGE_SKY_STORM : CHALLENGE_DINO_MARSH;
                Cheats_CloseMoreMenu(mApp);
                return;
            }
            for (int aLevel = 0; aLevel < 50; aLevel++)
            {
                if (LevelButton(aLevel).Contains(x, y) && !ChallengeLevelLocked(mPickedChallenge, aLevel + 1))
                {
                    if (aLevel + 1 == 50 && mApp->LawnMessageBox(20103, "WARNING", "ZOMBOSS MIGHT NOT WORK FOR SOME CHALLENGES.", "Play Anyway", "Cancel", 2) != 1000)
                        return;   // Dr. Zomboss's fight has its own rules
                    mApp->PlaySample(SOUND_GRAVEBUTTON);
                    gChallenge.mPendingType = mPickedChallenge;
                    gChallenge.mPendingLevel = aLevel + 1;
                    Cheats_CloseMoreMenu(mApp);
                    return;
                }
            }
        }
        MarkDirty();
    }

    void KeyDown(KeyCode theKey) override
    {
        if (theKey == KeyCode::KEYCODE_ESCAPE)
            GoBack();
    }
};

static MoreMenuWidget* gMoreMenu = nullptr;

void Cheats_FocusMoreMenu(LawnApp* theApp)
{
    if (gMoreMenu)
        theApp->mWidgetManager->SetFocus(gMoreMenu);
}

void Cheats_CloseMoreMenu(LawnApp* theApp)
{
    if (gMoreMenu == nullptr)
        return;
    theApp->mWidgetManager->RemoveWidget(gMoreMenu);
    theApp->SafeDeleteWidget(gMoreMenu);
    gMoreMenu = nullptr;
}

static bool PvpActive()
{
    return Cheats_IsSandbox() || gChallenge.mType == CHALLENGE_REBELLION || CustomMaps_IsPlaying();   // PvZ 1.5: hypnotized plants on a custom map
}

static bool CanShowMenuArrow(LawnApp* theApp)
{
    GameSelector* aSelector = theApp->mGameSelector.get();
    return aSelector && theApp->mPlayerInfo && theApp->HasFinishedAdventure() && gMoreMenu == nullptr &&
        !aSelector->mStartingGame && !aSelector->mShowStartButton && aSelector->mX == 0 && aSelector->mY == 0;
}


void Cheats_DrawMenuArrow(Graphics* g, LawnApp* theApp)
{
    if (!CanShowMenuArrow(theApp))
        return;

    const Rect& r = kArrowRect;
    int aMouseX = theApp->mWidgetManager->mLastMouseX;
    int aMouseY = theApp->mWidgetManager->mLastMouseY;
    bool aHover = r.Contains(aMouseX, aMouseY);
    int aBodyW = r.mWidth - 34;

    // Wooden arrow sign pointing right
    g->SetColor(Color(60, 35, 15));
    g->FillRect(r.mX + 30, r.mY + r.mHeight, 8, 18);   // post
    Color aWood = aHover ? Color(185, 125, 65) : Color(150, 100, 50);
    g->SetColor(Color(60, 35, 15));
    g->FillRect(r.mX - 2, r.mY - 2, aBodyW + 2, r.mHeight + 4);
    for (int i = 0; i <= 36; i++)
    {
        int aHalf = (r.mHeight / 2 + 4) - i * (r.mHeight / 2 + 4) / 36;
        g->FillRect(r.mX + aBodyW + i, r.mY + r.mHeight / 2 - aHalf, 1, aHalf * 2);
    }
    g->SetColor(aWood);
    g->FillRect(r.mX, r.mY, aBodyW, r.mHeight);
    for (int i = 0; i < 34; i++)
    {
        int aHalf = (r.mHeight / 2) - i * (r.mHeight / 2) / 34;
        g->FillRect(r.mX + aBodyW + i, r.mY + r.mHeight / 2 - aHalf, 1, aHalf * 2);
    }
    g->SetColor(Color(110, 70, 30));
    g->FillRect(r.mX + 4, r.mY + r.mHeight / 2, aBodyW - 4, 1);   // plank seam
    PvzpDrawString(g, "MORE", r.mX + aBodyW / 2 + 6, r.mY + 32, FONT_HOUSEOFTERROR28, aHover ? Color(255, 255, 160) : Color(255, 235, 140), DS_ALIGN_CENTER);
}

bool Cheats_MenuMouseDown(LawnApp* theApp, int x, int y)
{
    if (!CanShowMenuArrow(theApp) || !kArrowRect.Contains(x, y))
        return false;

    theApp->PlaySample(SOUND_GRAVEBUTTON);
    gMoreMenu = new MoreMenuWidget(theApp);
    gMoreMenu->Resize(0, 0, BOARD_WIDTH, BOARD_HEIGHT);
    theApp->mWidgetManager->AddWidget(gMoreMenu);
    theApp->mWidgetManager->BringToFront(gMoreMenu);
    theApp->mWidgetManager->SetFocus(gMoreMenu);
    return true;
}

// =====================================================================================
//  Sandbox
// =====================================================================================

static const int SANDBOX_NUM_REAL_PLANTS = static_cast<int>(SeedType::NUM_SEEDS_IN_CHOOSER) - 1 + 2;   // every plant except Imitater, plus the bowling nuts
static SeedType SandboxPlantAt(int theEntry)
{
    // Entries skip the Imitater: 0..47 are the original plants, then Iceberg Lettuce and the mints,
    // then Explode-o-nut and Giant Wall-nut
    int aChooserEntries = static_cast<int>(SeedType::NUM_SEEDS_IN_CHOOSER) - 1;
    if (theEntry == aChooserEntries)
        return SeedType::SEED_EXPLODE_O_NUT;
    if (theEntry == aChooserEntries + 1)
        return SeedType::SEED_GIANT_WALLNUT;
    return static_cast<SeedType>(theEntry < static_cast<int>(SeedType::SEED_IMITATER) ? theEntry : theEntry + 1);
}
static const int SANDBOX_NUM_ITEMS = 4;                                                 // rake and the three vases (ITEMS tab)
static const int SANDBOX_NUM_EXTRAS = SANDBOX_NUM_ITEMS + NUM_TILE_TOOLS;                // PvZ 1.5: then the TILES tab
// The bottom bar: every zombie, then Dr. Zomboss's tricks and lawn objects
enum SandboxObject
{
    OBJ_GRAVESTONE = static_cast<int>(ZombieType::NUM_ZOMBIE_TYPES),
    OBJ_AMBUSH,
    OBJ_CAMPER_VAN,
    OBJ_FIREBALL,
    OBJ_ICEBALL,
    OBJ_LADDER,
    OBJ_CLOAK_ZOMBIE,      // PvZ 1.5 air zombies: unlock when you first meet them in Extra Levels
    OBJ_IMP_ATTACKER,
    OBJ_IMP_CARRIER,
    OBJ_DARK_DRAGON,       // unlocks by beating Sky 5
    OBJ_DINO_RAPTOR,       // PvZ 1.5 Dino Marsh dinosaurs (Hazards tab): unlock when you first see them
    OBJ_DINO_LAST = OBJ_DINO_RAPTOR + DINO_NUM_KINDS - 1,
    OBJ_BULLY,             // PvZ 1.5 Jurassic Marsh: unlocks when you first meet one
    OBJ_MECHASAUR,         // the Jurassic Marsh 5 Zombot: unlocks by beating it
    OBJ_OX_ZOMBOSS,        // PvZ 1.5 Great Wall: Dr. Zomboss as the Ox-Demon King, unlocks by beating Great Wall 5
    OBJ_BRONTO_STOMP,      // the Brontosaurus's foot (Hazards tab): unlocks when you first see it
    OBJ_CONE_10,           // PvZ 1.5 (v2.65): the April Fools Conehead with 10 cones
    OBJ_BUCKET_20,         // and the Buckethead with 20 buckets
    OBJ_COUNT,      // end of the zombie bar
    OBJ_RAKE = OBJ_COUNT,  // these live at the end of the plant list instead:
    OBJ_VASE,              // Vasebreaker vase: a random plant or zombie inside
    OBJ_PLANT_VASE,        // leaf vase: a plant inside
    OBJ_ZOMBIE_VASE,       // zombie vase: a zombie inside
    OBJ_TILE_FIRST,        // PvZ 1.5 TILES tab: OBJ_TILE_FIRST + TILE_TOOL_* (SandboxTiles.h)
    OBJ_TILE_LAST = OBJ_TILE_FIRST + NUM_TILE_TOOLS - 1,
};
static bool IsTileObject(int theObject) { return theObject >= OBJ_TILE_FIRST && theObject <= OBJ_TILE_LAST; }
static const int SANDBOX_NUM_MAPS = 10;   // v2.36: the 10th, Snow Roof (Danny's snowy night roof picture)
static const int SANDBOX_SNOW_ROOF_MAP = 9;   // the 7th, Sky, unlocks by beating Sky City; the 8th, Marsh, by beating Dino Marsh; the 9th, Wall, by traveling to the Great Wall
static const int SANDBOX_SKY_MAP = 6;
static const int SANDBOX_MARSH_MAP = 7;
static const int SANDBOX_GREAT_WALL_MAP = 8;
static const int PURCHASE_SKY_CITY_BEATEN = 65;   // PlayerInfo::mPurchases slot

// Air zombies show in the bar as "?" until you've met them (the dragon: until you've beaten it)
static bool AirEntryLocked(LawnApp* theApp, int theEntry)
{
    int aBit = theEntry == OBJ_CLOAK_ZOMBIE ? AIR_SEEN_CLOAK : theEntry == OBJ_IMP_ATTACKER ? AIR_SEEN_ATTACKER :
        theEntry == OBJ_IMP_CARRIER ? AIR_SEEN_CARRIER : theEntry == OBJ_DARK_DRAGON ? AIR_SEEN_DRAGON : 0;
    if (aBit == 0)
        return false;
    if (theApp == nullptr || theApp->mPlayerInfo == nullptr)
        return true;
    return (theApp->mPlayerInfo->mPurchases[PURCHASE_AIR_ZOMBIES_SEEN] & aBit) == 0;
}

static bool IsAirEntry(int theEntry)
{
    return theEntry >= OBJ_CLOAK_ZOMBIE && theEntry <= OBJ_DARK_DRAGON;
}

static bool IsDinoEntry(int theEntry)
{
    return theEntry >= OBJ_DINO_RAPTOR && theEntry <= OBJ_DINO_LAST;
}

static bool EntryLocked(LawnApp* theApp, int theEntry)
{
    if (theEntry == OBJ_BULLY)
        return !DinoMarsh_BullySeen(theApp);
    if (theEntry == OBJ_OX_ZOMBOSS)
        return GreatWallBeaten(theApp) < NUM_GREAT_WALL_LEVELS;
    if (theEntry == OBJ_MECHASAUR)
        return Cheats_JurassicBeaten(theApp) < 5;
    if (theEntry == OBJ_BRONTO_STOMP)
        return !DinoMarsh_StompSeen(theApp);
    if (IsDinoEntry(theEntry))
        return !DinoMarsh_Seen(theApp, theEntry - OBJ_DINO_RAPTOR);
    return AirEntryLocked(theApp, theEntry);
}

static const int BAR_Y = 548;
static const int BAR_H = 50;
static const int ARROW1_X = 8;
static const int ARROW2_X = 56;
static const int ARROW_W = 44;
static const int STATUS_X = 104;        // third button: zombie modifiers
static const int PLANT_STATUS_X = 152;  // fourth button: plant modifiers
static const int SLOTS_X = 200;
static const int SLOT_W = 50;
static const int NUM_SLOTS = 10;

// Extra statuses a spawned zombie can have (toggled in the STATUS menu)
enum SandboxStatus
{
    STATUS_INVISIBLE,   // Invisi-ghoul
    STATUS_TINY,        // Big Trouble Little Zombie
    STATUS_PLANT_FOOD,  // glows and drops Plant Food
    STATUS_CHILLED,
    STATUS_FROZEN,
    STATUS_BUTTERED,
    STATUS_DOUBLE_HP,
    STATUS_JETPACK,     // Sky City: flies on a jetpack
    NUM_SANDBOX_STATUSES
};
static const char* kStatusNames[NUM_SANDBOX_STATUSES] = {
    "Invisible (Invisi-ghoul)", "Tiny (Little Trouble)", "Drops Plant Food", "Chilled", "Frozen", "Buttered", "Double health", "Jetpack (Sky City)"
};

// Extra statuses a placed plant can have (toggled in the PLANT menu)
enum SandboxPlantStatus
{
    PSTATUS_COLUMN,     // Column Like You See 'Em: fills the whole column
    PSTATUS_BOWLING,    // Wall-nut Bowling: rolls down the lane
    PSTATUS_CARDBOARD,  // I, Zombie: cardboard cutout
    NUM_PLANT_STATUSES
};
static const char* kPlantStatusNames[NUM_PLANT_STATUSES] = {
    "Whole column (Column Like You See 'Em)", "Rolls (Wall-nut Bowling)", "Cardboard (I, Zombie)"
};

enum { MENU_NONE = -1, MENU_ZOMBIE = 0, MENU_PLANT = 1 };
static const int STATUS_ROW_H = 22;
static const int STATUS_TITLE_H = 22;
static bool SkyCityBeaten(LawnApp* theApp);
static int MenuRows(int theMenu)
{
    if (theMenu == MENU_PLANT)
        return NUM_PLANT_STATUSES;
    return SkyCityBeaten(gLawnApp) ? NUM_SANDBOX_STATUSES : NUM_SANDBOX_STATUSES - 1;   // Jetpack unlocks with Sky City
}
static int MenuButtonX(int theMenu)     { return theMenu == MENU_PLANT ? PLANT_STATUS_X : STATUS_X; }
static const char* MenuName(int theMenu, int theRow) { return theMenu == MENU_PLANT ? kPlantStatusNames[theRow] : kStatusNames[theRow]; }
static Rect StatusMenuRect(int theMenu)
{
    int aWidth = theMenu == MENU_PLANT ? 250 : 180;
    int aHeight = STATUS_TITLE_H + MenuRows(theMenu) * STATUS_ROW_H + 10;
    return Rect(MenuButtonX(theMenu), BAR_Y - 4 - aHeight, aWidth, aHeight);
}
static Rect StatusRowRect(int theMenu, int theRow)
{
    Rect aMenu = StatusMenuRect(theMenu);
    return Rect(aMenu.mX + 5, aMenu.mY + 5 + STATUS_TITLE_H + theRow * STATUS_ROW_H, aMenu.mWidth - 10, STATUS_ROW_H);
}

struct SandboxState
{
    bool    mActive = false;
    bool    mPendingStart = false;
    bool    mPrevEasyPlanting = false;
    int     mMap = 0;
    int     mPlantScroll = 0;
    int     mZombieScroll = 0;
    int     mHeldZombie = -1;
    bool    mBackward = false;
    bool    mHypno = false;
    bool    mStatus[NUM_SANDBOX_STATUSES] = {};
    bool    mPlantStatus[NUM_PLANT_STATUSES] = {};
    int     mStatusMenuOpen = -1;   // MENU_NONE, MENU_ZOMBIE or MENU_PLANT
    int     mZombieTab = 0;         // PvZ 1.5: ZTAB_*
    int     mPlantTab = 0;          // PvZ 1.5: PTAB_*
};

static SandboxState gSandbox;

// ---- PvZ 1.5 tabs (Danny): Zombies / Hazards on the bottom bar, Plants / Upgrades / Items on the seed bank ----
enum { ZTAB_ZOMBIES, ZTAB_HAZARDS, NUM_ZOMBIE_TABS };
enum { PTAB_PLANTS, PTAB_UPGRADES, PTAB_ITEMS, PTAB_TILES, NUM_PLANT_TABS };
static const char* kZombieTabNames[NUM_ZOMBIE_TABS] = { "ZOMBIES", "HAZARDS" };
static const char* kPlantTabNames[NUM_PLANT_TABS] = { "PLANTS", "UPGRADES", "ITEMS", "TILES" };
static const int ITEM_ENTRY = 1000;   // seed bank entries at or past this are objects (ITEM_ENTRY + OBJ_RAKE...)
static const int TAB_W = 84, TAB_H = 19;

static std::vector<int> ZombieBarEntries(int theTab)
{
    std::vector<int> aList;
    if (theTab == ZTAB_HAZARDS)
    {
        for (int i = OBJ_DINO_RAPTOR; i <= OBJ_DINO_LAST; i++)
            aList.push_back(i);
        aList.push_back(OBJ_BRONTO_STOMP);
        aList.push_back(static_cast<int>(ZombieType::ZOMBIE_BUNGEE));
        for (int aObj : { OBJ_AMBUSH, OBJ_GRAVESTONE, OBJ_CAMPER_VAN, OBJ_FIREBALL, OBJ_ICEBALL, OBJ_LADDER })
            aList.push_back(aObj);
        return aList;
    }
    for (int i = 0; i < static_cast<int>(ZombieType::NUM_ZOMBIE_TYPES); i++)
    {
        if (i != static_cast<int>(ZombieType::ZOMBIE_BUNGEE))
            aList.push_back(i);
    }
    for (int i = OBJ_CLOAK_ZOMBIE; i <= OBJ_DARK_DRAGON; i++)
        aList.push_back(i);
    aList.push_back(OBJ_BULLY);
    aList.push_back(OBJ_MECHASAUR);
    aList.push_back(OBJ_OX_ZOMBOSS);
    aList.push_back(OBJ_CONE_10);   // v2.65
    aList.push_back(OBJ_BUCKET_20);
    return aList;
}

static bool IsUpgradeEntry(SeedType theSeed)
{
    return Plant::IsUpgrade(theSeed) || theSeed == SeedType::SEED_MEGA_GATLING || theSeed == SeedType::SEED_MEGA_DOOM ||
        theSeed == SeedType::SEED_MEGA_THREEPEATER || theSeed == SeedType::SEED_MEGA_CHOMPER;
}

static std::vector<int> PlantBankEntries(int theTab)
{
    std::vector<int> aList;
    if (theTab == PTAB_ITEMS)
    {
        for (int aObj = OBJ_RAKE; aObj < OBJ_RAKE + SANDBOX_NUM_ITEMS; aObj++)
            aList.push_back(ITEM_ENTRY + aObj);
        return aList;
    }
    if (theTab == PTAB_TILES)   // PvZ 1.5
    {
        for (int aObj = OBJ_TILE_FIRST; aObj <= OBJ_TILE_LAST; aObj++)
            aList.push_back(ITEM_ENTRY + aObj);
        return aList;
    }
    for (int i = 0; i < SANDBOX_NUM_REAL_PLANTS; i++)
    {
        SeedType aSeed = SandboxPlantAt(i);
        // PvZ 1.5: the Jurassic Marsh plants only show once you've won (or bought) them
        if (aSeed >= SeedType::SEED_PRIMAL_SUNFLOWER && aSeed <= SeedType::SEED_APPLEJACK_SHOOTER && (gLawnApp == nullptr || !gLawnApp->HasSeedType(aSeed)))
            continue;
        if (IsUpgradeEntry(aSeed) == (theTab == PTAB_UPGRADES))
            aList.push_back(i);
    }
    return aList;
}

static Rect ZombieTabRect(int theTab)
{
    return Rect(SLOTS_X + theTab * (TAB_W + 2), BAR_Y - TAB_H - 1, TAB_W, TAB_H);
}

static Rect PlantTabRect(Board* theBoard, int theTab)
{
    SeedBank* aBank = theBoard->mSeedBank.get();
    return Rect(aBank->mX + 10 + theTab * (TAB_W + 2), aBank->mY + aBank->mHeight, TAB_W, TAB_H);
}

static int ZombieScrollMax()
{
    return std::max(0, static_cast<int>(ZombieBarEntries(gSandbox.mZombieTab).size()) - NUM_SLOTS);
}

struct SandboxBall
{
    ReanimationID   mReanimID;
    int             mRow;
    bool            mFire;
    bool            mGiant = false;   // PvZ 1.5 (v2.21): an ice ball that rolled over snow
};

struct SandboxVan
{
    ReanimationID   mReanimID;
    int             mCol;
    int             mRow;
    bool            mLanded;
};

static std::vector<SandboxBall> gBalls;
static std::vector<SandboxVan> gVans;

static const BackgroundType gSandboxMaps[SANDBOX_NUM_MAPS] = {
    BackgroundType::BACKGROUND_1_DAY,
    BackgroundType::BACKGROUND_2_NIGHT,
    BackgroundType::BACKGROUND_3_POOL,
    BackgroundType::BACKGROUND_4_FOG,
    BackgroundType::BACKGROUND_5_ROOF,
    BackgroundType::BACKGROUND_6_BOSS,
    BackgroundType::BACKGROUND_1_DAY,   // Sky: the airship picture is drawn over a day lawn's grid
    BackgroundType::BACKGROUND_1_DAY,   // Marsh: Danny's marsh picture over a day lawn's grid
    BackgroundType::BACKGROUND_1_DAY,   // Wall: Danny's Great Wall picture over a day lawn's grid (pots needed)
    BackgroundType::BACKGROUND_6_BOSS,  // v2.36 Snow Roof: the Blizzard holiday's snowy roof picture over the 5-10 roof
};

static const char* gSandboxMapNames[SANDBOX_NUM_MAPS] = { "Day", "Night", "Pool", "Fog", "Roof", "Moon", "Sky", "Marsh", "Wall", "Snow Roof" };

static bool SkyCityBeaten(LawnApp* theApp)
{
    return theApp->mPlayerInfo && theApp->mPlayerInfo->mPurchases[PURCHASE_SKY_CITY_BEATEN] > 0;
}

static bool SandboxMapOpen(LawnApp* theApp, int theMap)
{
    if (theMap == SANDBOX_SKY_MAP)
        return SkyCityBeaten(theApp);
    if (theMap == SANDBOX_MARSH_MAP)
        return DinoMarshBeaten(theApp);
    if (theMap == SANDBOX_GREAT_WALL_MAP)
        return Cheats_GreatWallOpen(theApp);
    return true;
}

static bool SandboxOnGreatWall()
{
    return (gSandbox.mActive && gSandbox.mMap % SANDBOX_NUM_MAPS == SANDBOX_GREAT_WALL_MAP) ||
        (CustomMaps_IsPlaying() && CustomMaps_PlayingLawn() == SANDBOX_GREAT_WALL_MAP);   // PvZ 1.5: a custom map on the Wall
}

// v2.36: the Snow Roof map (Sandbox, or a custom map on it)
bool Cheats_IsSnowRoofMap()
{
    return (gSandbox.mActive && gSandbox.mMap % SANDBOX_NUM_MAPS == SANDBOX_SNOW_ROOF_MAP) ||
        (CustomMaps_IsPlaying() && CustomMaps_PlayingLawn() == SANDBOX_SNOW_ROOF_MAP);
}

static int NextSandboxMap(LawnApp* theApp, int theMap)
{
    for (int i = 1; i <= SANDBOX_NUM_MAPS; i++)
    {
        int aMap = (theMap + i) % SANDBOX_NUM_MAPS;
        if (SandboxMapOpen(theApp, aMap))
            return aMap;
    }
    return 0;
}

bool Cheats_IsMarshMap()
{
    return Cheats_IsDinoMarsh() || (gSandbox.mActive && gSandbox.mMap % SANDBOX_NUM_MAPS == SANDBOX_MARSH_MAP) ||
        (CustomMaps_IsPlaying() && CustomMaps_PlayingLawn() == SANDBOX_MARSH_MAP);
}

bool Cheats_IsSkyMap()
{
    return Cheats_IsSkyCity() || (gSandbox.mActive && gSandbox.mMap % SANDBOX_NUM_MAPS == SANDBOX_SKY_MAP) ||
        (CustomMaps_IsPlaying() && CustomMaps_PlayingLawn() == SANDBOX_SKY_MAP);
}

bool Cheats_IsSandbox()
{
    return gSandbox.mActive;
}

// ---- PvZ 1.5 (v2.19): weather and the Shift+F6 freeze ----
static int gSandboxWeather = WEATHER_CLEAR;
static bool gSandboxFrozen = false;
static const char* kWeatherNames[NUM_WEATHERS] = { "CLEAR", "RAIN", "STORM", "SNOW", "BLIZZARD", "STORMY NIGHT" };

int Cheats_SandboxWeather()
{
    if (gChallenge.mType == CHALLENGE_HOLIDAY_BLIZZARD || Cheats_BlizzardSurvival())
        return WEATHER_BLIZZARD;   // v2.22: the Blizzard holiday special (v2.70: and Blizzard Survival)
    if (gSandbox.mActive)
        return gSandboxWeather;
    return CustomMaps_PlayingWeather();
}

bool Cheats_WeatherRain()
{
    int aWeather = Cheats_SandboxWeather();
    return Cheats_SkyStorm() || aWeather == WEATHER_RAIN || aWeather == WEATHER_STORM || aWeather == WEATHER_STORMY_NIGHT;
}

bool Cheats_WeatherStorm()
{
    return Cheats_SkyStorm() || Cheats_SandboxWeather() == WEATHER_STORM;
}

bool Cheats_SandboxFrozen()
{
    return gSandbox.mActive && gSandboxFrozen;
}

static Board* gWeatherBoard = nullptr;
static bool gRainSoundOn = false;

static void UpdateWeather(Board* theBoard)
{
    int aWeather = Cheats_SandboxWeather();
    bool aRain = aWeather == WEATHER_RAIN || aWeather == WEATHER_STORM || aWeather == WEATHER_STORMY_NIGHT;
    if (gWeatherBoard != theBoard)
    {
        gWeatherBoard = theBoard;
        gRainSoundOn = false;
        SkyCity_ResetStorm();
    }
    if (aRain != gRainSoundOn)
    {
        gRainSoundOn = aRain;
        if (aRain)
            theBoard->mApp->PlayFoley(FoleyType::FOLEY_RAIN);
        else
            theBoard->mApp->mSoundSystem->StopFoley(FoleyType::FOLEY_RAIN);
    }
    if (aWeather == WEATHER_STORM)
        SkyCity_UpdateStorm(theBoard);   // thunder and lightning flashes, like Sky 5
    Blizzard_Update(theBoard);           // v2.20: snow piles, snowballs, slowed plants
}

// snowflakes drifting down, drawn with the weather (over the zombies, under the seed bank)
void Cheats_DrawSnow(Board* theBoard, Graphics* g)
{
    Blizzard_Draw(theBoard, g);   // v2.20: snow piles and snowballs
    int aWeather = Cheats_SandboxWeather();
    if (aWeather != WEATHER_SNOW && aWeather != WEATHER_BLIZZARD)
        return;
    bool aBlizzard = aWeather == WEATHER_BLIZZARD;
    g->SetColor(Color(220, 232, 255, aBlizzard ? 70 : 40));
    g->FillRect(-1000, -1000, 2800, 2600);
    int aTime = theBoard->mEffectCounter * (aBlizzard ? 3 : 1);   // a blizzard blows hard
    for (int i = 0; i < (aBlizzard ? 320 : 140); i++)
    {
        int aSeed = (i * 7919 + 104729) % 10007;
        int aSpeed = 1 + aSeed % 3;                  // big flakes fall faster
        int aSize = 2 + aSeed % 3;
        int y = (aSeed * 13 + aTime * aSpeed / 2) % 660 - 30;
        int aSway = static_cast<int>(12.0f * sinf((aTime + aSeed) * 0.02f));
        int x = (aSeed * 31 + aTime / 4) % 860 - 30 + aSway;
        g->SetColor(Color(255, 255, 255, 150 + aSeed % 100));
        g->FillRect(x, y, aSize, aSize);
    }
}

static void DrawButtonBox(Graphics* g, int x, int y, int w, int h, bool theLit, const Color& theEdge);

static Rect WeatherButtonRect()
{
    return Rect(700, CustomMaps_EditorActive() ? 114 : 66, 92, 22);   // under the speed button (the editor's SAVE)
}

static void DrawWeatherButton(Board* theBoard, Graphics* g)
{
    if (!gSandbox.mActive || theBoard->mApp->mGameScene != GameScenes::SCENE_PLAYING)
        return;
    Rect aRect = WeatherButtonRect();
    bool aOn = gSandboxWeather != WEATHER_CLEAR;
    DrawButtonBox(g, aRect.mX, aRect.mY, aRect.mWidth, aRect.mHeight, aOn, aOn ? Color(140, 190, 255) : Color(200, 200, 200));
    PvzpDrawString(g, gSandboxWeather == WEATHER_CLEAR ? std::string("WEATHER: CLEAR") : std::string(kWeatherNames[gSandboxWeather]), aRect.mX + aRect.mWidth / 2, aRect.mY + 16, FONT_BRIANNETOD12,
        aOn ? Color(200, 225, 255) : Color(235, 235, 235), DS_ALIGN_CENTER);
    if (gSandboxFrozen && !CustomMaps_EditorActive())
    {
        g->SetColor(Color(0, 0, 0, 140));
        g->FillRect(290, 88, 220, 26);
        PvzpDrawString(g, "LAWN FROZEN  (Shift+F6)", 400, 106, FONT_BRIANNETOD12, Color(170, 220, 255), DS_ALIGN_CENTER);
    }
}

static bool ClickWeatherButton(Board* theBoard, int x, int y, int theClickCount)
{
    if (!gSandbox.mActive || theBoard->mApp->mGameScene != GameScenes::SCENE_PLAYING || !WeatherButtonRect().Contains(x, y))
        return false;
    int aStep = theClickCount < 0 ? NUM_WEATHERS - 1 : 1;   // right click goes back
    gSandboxWeather = (gSandboxWeather + aStep) % NUM_WEATHERS;
    theBoard->mApp->PlaySample(SOUND_TAP);
    return true;
}

// =====================================================================================
//  PvZ 1.5 (v2.36): any Adventure level's waves, for the Sandbox LEVELS button and the
//  Map Editor's NEW MAP presets. The board is switched to Adventure on that level for a
//  moment, the game's own PickZombieWaves runs, and everything is put back.
// =====================================================================================
static int LevelMap(int theLevel)   // the Sandbox lawn for an Adventure level
{
    return theLevel >= 50 ? 5 : std::clamp((theLevel - 1) / 10, 0, 4);
}

static std::vector<std::vector<int>> LevelWaves(Board* theBoard, int theLevel)
{
    LawnApp* aApp = theBoard->mApp;
    GameMode aMode = aApp->mGameMode;
    int aLevel = theBoard->mLevel, aNumWaves = theBoard->mNumWaves;
    bool aSawYeti = aApp->mSawYeti;
    static ZombieType sWaves[MAX_ZOMBIE_WAVES][MAX_ZOMBIES_IN_WAVE];
    bool aAllowed[100];
    memcpy(sWaves, theBoard->mZombiesInWave, sizeof(sWaves));
    memcpy(aAllowed, theBoard->mZombieAllowed, sizeof(aAllowed));

    aApp->mGameMode = GameMode::GAMEMODE_ADVENTURE;
    theBoard->mLevel = theLevel;
    memset(theBoard->mZombieAllowed, 0, sizeof(theBoard->mZombieAllowed));
    theBoard->InitZombieWavesForLevel(theLevel);
    theBoard->PickZombieWaves();

    std::vector<std::vector<int>> aResult;
    for (int w = 0; w < std::min(theBoard->mNumWaves, static_cast<int>(MAX_ZOMBIE_WAVES)); w++)
    {
        std::vector<int> aWave;
        for (int i = 0; i < MAX_ZOMBIES_IN_WAVE; i++)
        {
            ZombieType aType = theBoard->mZombiesInWave[w][i];
            if (aType == ZombieType::ZOMBIE_INVALID)
                break;
            if (aType == ZombieType::ZOMBIE_BOSS || aType == ZombieType::ZOMBIE_BACKUP_DANCER || aType < 0 || aType >= ZombieType::NUM_ZOMBIE_TYPES)
                continue;
            aWave.push_back(aType);
        }
        aResult.push_back(aWave);
    }

    aApp->mGameMode = aMode;
    theBoard->mLevel = aLevel;
    theBoard->mNumWaves = aNumWaves;
    aApp->mSawYeti = aSawYeti;
    memcpy(theBoard->mZombiesInWave, sWaves, sizeof(sWaves));
    memcpy(theBoard->mZombieAllowed, aAllowed, sizeof(aAllowed));
    return aResult;
}

struct SandboxLevelRun
{
    int                             mLevel = 0;
    int                             mOnlyWave = -1;       // one wave, or -1 for the full level
    bool                            mWaitingForLawn = false;
    bool                            mActive = false;      // the full level is still sending waves
    std::vector<std::vector<int>>   mWaves;
    int                             mNext = 0;
    int                             mTimer = 0;
    int                             mMsgTime = 0;
    std::string                     mMsg;
    bool                            mMsgRed = false;
};
static SandboxLevelRun gLevelRun;
static bool gLevelPanel = false;
static int gPickLevel = 0;                              // the level picked in the panel (0 none)
static std::vector<std::vector<int>> gPickWaves;

static const int LEVEL_WAVE_TICKS = 2500;              // the next wave comes after 25 seconds...
static const int LEVEL_WAVE_EMPTY_TICKS = 500;         // ...or 5 seconds after the last zombie is gone

static std::string LevelName(int theLevel) { return std::format("{}-{}", (theLevel - 1) / 10 + 1, (theLevel - 1) % 10 + 1); }

static void LevelMessage(const std::string& theText, bool theRed)
{
    gLevelRun.mMsg = theText;
    gLevelRun.mMsgRed = theRed;
    gLevelRun.mMsgTime = 250;
}

static void SpawnLevelWave(Board* theBoard, int theWave)
{
    if (theWave < 0 || theWave >= static_cast<int>(gLevelRun.mWaves.size()))
        return;
    const std::vector<int>& aWave = gLevelRun.mWaves[theWave];
    for (int aType : aWave)
    {
        if (aType == ZombieType::ZOMBIE_BOBSLED && !theBoard->CanAddBobSled())
        {
            for (int i = 0; i < 4; i++)
                theBoard->AddZombie(ZombieType::ZOMBIE_NORMAL, theWave);   // no ice for the bobsled: 4 plain zombies, like the game does
        }
        else
        {
            // v2.37: the lawn isn't the level's, so pool zombies with no pool come in a ducky tube (like custom maps)
            if ((aType == ZombieType::ZOMBIE_SNORKEL || aType == ZombieType::ZOMBIE_DOLPHIN_RIDER) && !theBoard->StageHasPool())
                aType = ZombieType::ZOMBIE_DUCKY_TUBE;
            theBoard->AddZombie(static_cast<ZombieType>(aType), theWave);
        }
    }
    int aCount = static_cast<int>(gLevelRun.mWaves.size());
    bool aFlag = std::find(aWave.begin(), aWave.end(), static_cast<int>(ZombieType::ZOMBIE_FLAG)) != aWave.end();
    bool aFinal = theWave == aCount - 1 && gLevelRun.mOnlyWave < 0;
    if (aFinal)
    {
        theBoard->mApp->PlaySample(SOUND_FINALWAVE);
        LevelMessage(std::format("{}: FINAL WAVE!", LevelName(gLevelRun.mLevel)), true);
    }
    else if (aFlag)
    {
        theBoard->mApp->PlaySample(SOUND_HUGE_WAVE);
        LevelMessage(std::format("{}: A HUGE WAVE! ({}/{})", LevelName(gLevelRun.mLevel), theWave + 1, aCount), true);
    }
    else
    {
        theBoard->mApp->PlaySample(SOUND_SIREN);
        LevelMessage(std::format("{}: WAVE {}/{}", LevelName(gLevelRun.mLevel), theWave + 1, aCount), false);
    }
}

static void BeginLevelRun(Board* theBoard)
{
    if (gLevelRun.mOnlyWave >= 0)
    {
        SpawnLevelWave(theBoard, gLevelRun.mOnlyWave);
        gLevelRun.mActive = false;
        return;
    }
    gLevelRun.mActive = true;
    gLevelRun.mNext = 0;
    gLevelRun.mTimer = 300;   // 3 seconds to get ready
    LevelMessage(std::format("LEVEL {}: {} WAVES COMING!", LevelName(gLevelRun.mLevel), gLevelRun.mWaves.size()), false);
}

static void UpdateLevelRun(Board* theBoard)
{
    if (gLevelRun.mMsgTime > 0)
        gLevelRun.mMsgTime--;
    if (!gLevelRun.mActive || CustomMaps_LawnStill() || theBoard->mApp->mGameScene != GameScenes::SCENE_PLAYING)
        return;
    int aAlive = 0;
    for (Zombie* aZombie : theBoard->mZombies)
        if (!aZombie->mDead && !aZombie->IsDeadOrDying() && !aZombie->mMindControlled)
            aAlive++;
    if (gLevelRun.mNext < static_cast<int>(gLevelRun.mWaves.size()))
    {
        if (aAlive == 0 && gLevelRun.mTimer > LEVEL_WAVE_EMPTY_TICKS)
            gLevelRun.mTimer = LEVEL_WAVE_EMPTY_TICKS;
        if (--gLevelRun.mTimer <= 0)
        {
            SpawnLevelWave(theBoard, gLevelRun.mNext++);
            gLevelRun.mTimer = LEVEL_WAVE_TICKS;
        }
    }
    else if (aAlive == 0)
    {
        gLevelRun.mActive = false;
        theBoard->mApp->PlaySample(SOUND_WINMUSIC);
        LevelMessage(std::format("LEVEL {} BEATEN!", LevelName(gLevelRun.mLevel)), false);
    }
}

static Rect LevelsButtonRect()      { return Rect(700, 90, 92, 22); }   // under the weather button
static Rect LevelPanelRect()        { return Rect(100, 80, 600, 400); }
static Rect LevelPanelClose()       { return Rect(600, 86, 90, 24); }
static Rect LevelPanelStop()        { return Rect(500, 86, 90, 24); }
static Rect LevelPickRect(int i)    { return Rect(115 + (i % 10) * 57, 122 + (i / 10) * 40, 52, 34); }
static Rect LevelFullRect()         { return Rect(115, 345, 110, 28); }
static Rect LevelWaveRect(int i)    { return Rect(235 + (i % 12) * 38, 345 + (i / 12) * 32, 34, 28); }

static bool LevelsButtonShown(Board* theBoard)
{
    return gSandbox.mActive && !CustomMaps_EditorActive() && theBoard->mApp->mGameScene == GameScenes::SCENE_PLAYING;
}

static void DrawLevelsButton(Board* theBoard, Graphics* g)
{
    if (!LevelsButtonShown(theBoard))
        return;
    Rect aRect = LevelsButtonRect();
    bool aOn = gLevelRun.mActive || gLevelPanel;
    DrawButtonBox(g, aRect.mX, aRect.mY, aRect.mWidth, aRect.mHeight, aOn, aOn ? Color(255, 200, 120) : Color(200, 200, 200));
    std::string aText = gLevelRun.mActive ? std::format("{}: {}/{}", LevelName(gLevelRun.mLevel), gLevelRun.mNext, gLevelRun.mWaves.size()) : std::string("LEVELS");
    PvzpDrawString(g, aText, aRect.mX + aRect.mWidth / 2, aRect.mY + 16, FONT_BRIANNETOD12, aOn ? Color(255, 225, 170) : Color(235, 235, 235), DS_ALIGN_CENTER);

    if (gLevelRun.mMsgTime > 0 && !gLevelPanel)
    {
        int aAlpha = std::min(255, gLevelRun.mMsgTime * 6);
        g->SetColor(Color(0, 0, 0, aAlpha * 140 / 255));
        g->FillRect(200, 118, 400, 30);
        PvzpDrawString(g, gLevelRun.mMsg, 400, 139, FONT_HOUSEOFTERROR20,
            gLevelRun.mMsgRed ? Color(255, 90, 70, aAlpha) : Color(255, 235, 160, aAlpha), DS_ALIGN_CENTER);
    }
    if (!gLevelPanel)
        return;

    Rect aPanel = LevelPanelRect();
    g->SetColor(Color(25, 30, 20, 235));
    g->FillRect(aPanel);
    g->SetColor(Color(140, 230, 90));
    g->DrawRect(aPanel.mX, aPanel.mY, aPanel.mWidth - 1, aPanel.mHeight - 1);
    PvzpDrawString(g, "SEND A LEVEL'S ZOMBIES", 115, 105, FONT_HOUSEOFTERROR20, Color(255, 230, 120), DS_ALIGN_LEFT);
    DrawButtonBox(g, LevelPanelClose().mX, LevelPanelClose().mY, LevelPanelClose().mWidth, LevelPanelClose().mHeight, false, Color(200, 200, 200));
    PvzpDrawString(g, "CLOSE", LevelPanelClose().mX + 45, LevelPanelClose().mY + 17, FONT_BRIANNETOD12, Color(235, 235, 235), DS_ALIGN_CENTER);
    if (gLevelRun.mActive)
    {
        DrawButtonBox(g, LevelPanelStop().mX, LevelPanelStop().mY, LevelPanelStop().mWidth, LevelPanelStop().mHeight, true, Color(255, 120, 100));
        PvzpDrawString(g, "STOP LEVEL", LevelPanelStop().mX + 45, LevelPanelStop().mY + 17, FONT_BRIANNETOD12, Color(255, 190, 170), DS_ALIGN_CENTER);
    }
    for (int i = 0; i < 50; i++)
    {
        Rect aRect = LevelPickRect(i);
        bool aSel = gPickLevel == i + 1;
        DrawButtonBox(g, aRect.mX, aRect.mY, aRect.mWidth, aRect.mHeight, aSel, aSel ? Color(255, 230, 120) : Color(170, 200, 150));
        PvzpDrawString(g, LevelName(i + 1), aRect.mX + aRect.mWidth / 2, aRect.mY + 23, FONT_BRIANNETOD16, aSel ? Color(255, 235, 150) : Color(240, 240, 230), DS_ALIGN_CENTER);
    }
    if (gPickLevel == 0)
    {
        PvzpDrawString(g, "Pick a level, then one wave or the full level. Your lawn and plants stay.", 400, 352, FONT_BRIANNETOD12, Color(200, 230, 180), DS_ALIGN_CENTER);
        return;
    }
    PvzpDrawString(g, std::format("{} has {} waves:", LevelName(gPickLevel), gPickWaves.size()), 115, 338, FONT_BRIANNETOD12, Color(200, 230, 180), DS_ALIGN_LEFT);
    DrawButtonBox(g, LevelFullRect().mX, LevelFullRect().mY, LevelFullRect().mWidth, LevelFullRect().mHeight, true, Color(255, 200, 120));
    PvzpDrawString(g, "FULL LEVEL", LevelFullRect().mX + 55, LevelFullRect().mY + 19, FONT_BRIANNETOD12, Color(255, 225, 170), DS_ALIGN_CENTER);
    for (int i = 0; i < std::min(static_cast<int>(gPickWaves.size()), 48); i++)
    {
        Rect aRect = LevelWaveRect(i);
        bool aFlag = std::find(gPickWaves[i].begin(), gPickWaves[i].end(), static_cast<int>(ZombieType::ZOMBIE_FLAG)) != gPickWaves[i].end();
        DrawButtonBox(g, aRect.mX, aRect.mY, aRect.mWidth, aRect.mHeight, false, aFlag ? Color(255, 120, 100) : Color(200, 200, 200));
        PvzpDrawString(g, std::format("{}", i + 1), aRect.mX + aRect.mWidth / 2, aRect.mY + 19, FONT_BRIANNETOD12, aFlag ? Color(255, 170, 150) : Color(235, 235, 235), DS_ALIGN_CENTER);
    }
}

static void StartLevelRun(Board* theBoard, int theWave)
{
    gLevelRun = SandboxLevelRun();
    gLevelRun.mLevel = gPickLevel;
    gLevelRun.mOnlyWave = theWave;
    gLevelRun.mWaves = gPickWaves;
    gLevelPanel = false;
    BeginLevelRun(theBoard);   // v2.37: on the lawn as it is, plants kept (it used to switch to the level's own lawn)
}

static bool ClickLevels(Board* theBoard, int x, int y, int theClickCount)
{
    if (!LevelsButtonShown(theBoard))
        return false;
    if (!gLevelPanel)
    {
        if (!LevelsButtonRect().Contains(x, y))
            return false;
        if (theClickCount > 0)
        {
            gLevelPanel = true;
            theBoard->mApp->PlaySample(SOUND_TAP);
        }
        return true;
    }
    if (theClickCount < 0)
        return true;   // the panel takes every click while it's open
    LawnApp* aApp = theBoard->mApp;
    if (LevelPanelClose().Contains(x, y) || !LevelPanelRect().Contains(x, y))
    {
        gLevelPanel = false;
        aApp->PlaySample(SOUND_TAP);
        return true;
    }
    if (gLevelRun.mActive && LevelPanelStop().Contains(x, y))
    {
        gLevelRun.mActive = false;
        LevelMessage("LEVEL STOPPED", false);
        aApp->PlaySample(SOUND_TAP);
        return true;
    }
    for (int i = 0; i < 50; i++)
    {
        if (!LevelPickRect(i).Contains(x, y))
            continue;
        gPickLevel = i + 1;
        gPickWaves = LevelWaves(theBoard, gPickLevel);
        aApp->PlaySample(SOUND_TAP);
        return true;
    }
    if (gPickLevel > 0 && !gPickWaves.empty())
    {
        if (LevelFullRect().Contains(x, y))
        {
            aApp->PlaySample(SOUND_GRAVEBUTTON);
            StartLevelRun(theBoard, -1);
            return true;
        }
        for (int i = 0; i < std::min(static_cast<int>(gPickWaves.size()), 48); i++)
        {
            if (!LevelWaveRect(i).Contains(x, y))
                continue;
            aApp->PlaySample(SOUND_GRAVEBUTTON);
            StartLevelRun(theBoard, i);
            return true;
        }
    }
    return true;
}

void Cheats_RequestSandbox(LawnApp* theApp)
{
    (void)theApp;
    gSandbox.mPendingStart = true;
    gSandbox.mMap = 0;
    gSandbox.mHeldZombie = -1;
    CustomMaps_SetEditor(false);
    gSandboxWeather = WEATHER_CLEAR;   // a new Sandbox starts clear and moving
    gSandboxFrozen = false;
    gLevelRun = SandboxLevelRun();     // v2.36
    gLevelPanel = false;
    gPickLevel = 0;
}

// PvZ 1.5: the Map Editor is the Sandbox on the map's lawn, with the map put on it
static void RequestMapEditor(LawnApp* theApp, const CustomMap& theMap)
{
    (void)theApp;
    CustomMaps_EditMap() = theMap;
    CustomMaps_SetEditor(true);
    gSandboxWeather = std::clamp(theMap.mWeather, 0, NUM_WEATHERS - 1);
    gSandboxFrozen = false;
    gSandbox.mPendingStart = true;
    gSandbox.mMap = theMap.mLawn;
    gSandbox.mHeldZombie = -1;
}

static int PrevSandboxMap(LawnApp* theApp, int theMap)
{
    for (int i = 1; i <= SANDBOX_NUM_MAPS; i++)
    {
        int aMap = (theMap - i + SANDBOX_NUM_MAPS * 2) % SANDBOX_NUM_MAPS;
        if (SandboxMapOpen(theApp, aMap))
            return aMap;
    }
    return 0;
}

void Cheats_EditorChangeLawn(LawnApp* theApp, int theDir)
{
    CustomMap& aMap = CustomMaps_EditMap();
    aMap.mLawn = theDir < 0 ? PrevSandboxMap(theApp, aMap.mLawn) : NextSandboxMap(theApp, aMap.mLawn);
    gSandbox.mMap = aMap.mLawn;
    gSandbox.mPendingStart = true;   // rebuilt next frame, then the map goes back on
}

static bool PlayCustomMap(LawnApp* theApp, const std::string& theName)
{
    CustomMap aMap;
    if (!CustomMaps_Load(theName, aMap))
        return false;
    if (!SandboxMapOpen(theApp, aMap.mLawn))
        aMap.mLawn = 0;   // a lawn this save hasn't opened yet: play it on Day
    CustomMaps_PlayMap() = aMap;
    CustomMaps_SetPlaying(true);
    gChallenge.mPendingType = CHALLENGE_CUSTOM_MAP;
    gChallenge.mPendingLevel = CustomMaps_LevelForLawn(aMap.mLawn);
    return true;
}

static int PlantScrollMax(Board* theBoard)
{
    return std::max(0, static_cast<int>(PlantBankEntries(gSandbox.mPlantTab).size()) - theBoard->mSeedBank->mNumPackets);
}

static void FillSeedBank(Board* theBoard)
{
    std::vector<int> aList = PlantBankEntries(gSandbox.mPlantTab);
    gSandbox.mPlantScroll = std::clamp(gSandbox.mPlantScroll, 0, PlantScrollMax(theBoard));
    for (int i = 0; i < theBoard->mSeedBank->mNumPackets; i++)
    {
        int aIndex = gSandbox.mPlantScroll + i;
        int aEntry = aIndex < static_cast<int>(aList.size()) ? aList[aIndex] : -1;
        // Item slots are empty packets; the sandbox draws the rake or vase on them and handles their clicks
        theBoard->mSeedBank->mSeedPackets[i].SetPacketType(aEntry >= 0 && aEntry < ITEM_ENTRY ? SandboxPlantAt(aEntry) : SeedType::SEED_NONE, SeedType::SEED_NONE);
    }
}

static void StartSandbox(LawnApp* theApp)
{
    if (!gSandbox.mActive)
        gSandbox.mPrevEasyPlanting = theApp->mEasyPlantingCheat;
    gBalls.clear();
    gVans.clear();
    DinoMarsh_Reset();
    SandboxTiles_Reset();   // PvZ 1.5: a new lawn starts with no tiles
    gSandbox.mActive = true;
    gSandbox.mHeldZombie = -1;
    theApp->mEasyPlantingCheat = true;   // free planting, no recharge

    theApp->KillGameSelector();
    theApp->mGameMode = GameMode::GAMEMODE_SURVIVAL_NORMAL_STAGE_1;
    theApp->mFirstTimeGameSelector = false;
    theApp->MakeNewBoard();

    Board* aBoard = theApp->mBoard;
    aBoard->InitLevel();
    theApp->mBoardResult = BoardResult::BOARDRESULT_NONE;
    theApp->mGameScene = GameScenes::SCENE_LEVEL_INTRO;

    // Skip the seed chooser and the intro
    FillSeedBank(aBoard);
    aBoard->mSeedBank->Move(SEED_BANK_OFFSET_X_END, 0);
    aBoard->mShowShovel = true;
    aBoard->mEnableGraveStones = true;
    aBoard->mMenuButton->mBtnNoDraw = false;
    aBoard->mSunMoney = 9990;

    theApp->StartPlaying();

    // v2.36: a level picked from LEVELS on another lawn starts once its lawn is up; any other rebuild stops it
    if (gLevelRun.mWaitingForLawn && !CustomMaps_EditorActive())
    {
        gLevelRun.mWaitingForLawn = false;
        BeginLevelRun(aBoard);
    }
    else
        gLevelRun = SandboxLevelRun();

    if (CustomMaps_EditorActive())   // PvZ 1.5: the Map Editor puts the map on the lawn
    {
        if (gPresetLevel > 0)   // v2.36: a NEW MAP copied from a level gets that level's waves
        {
            std::vector<std::vector<int>> aWaves = LevelWaves(aBoard, gPresetLevel);
            if (aWaves.size() > 50)
                aWaves.resize(50);
            if (!aWaves.empty())
                CustomMaps_EditMap().mWaves = aWaves;
            gPresetLevel = 0;
        }
        CustomMaps_ApplyLawn(aBoard, CustomMaps_EditMap());
        CustomMaps_ApplyZombies(aBoard, CustomMaps_EditMap());
    }
}

void Cheats_UpdateApp(LawnApp* theApp)
{
    {
        // v2.28: a full-unlock profile made by an older version gets the newer unlocks (once each time one is loaded)
        static uint32_t sToppedUpId = 0xFFFFFFFFu;
        PlayerInfo* aPlayer = theApp->mPlayerInfo;
        if (aPlayer != nullptr && aPlayer->mId != sToppedUpId)
        {
            sToppedUpId = aPlayer->mId;
            if (Cheats_IsFullUnlockProfile(aPlayer))
            {
                ApplyFullUnlockMod(aPlayer);
                aPlayer->SaveDetails();
            }
        }
    }
    CheckHolidayUnlock(theApp);   // v2.22: playing in December unlocks the Blizzard holiday special
    Badges_Check(theApp);         // v2.24: badges that follow from the save
    if (gChallenge.mPendingType != CHALLENGE_NONE)
    {
        gChallenge.mType = gChallenge.mPendingType;
        gChallenge.mLevel = gChallenge.mPendingLevel;
        gChallenge.mExtraLevel = gChallenge.mPendingExtraLevel;
        gChallenge.mPendingExtraLevel = 0;
        gChallenge.mWorld = gChallenge.mPendingWorld;
        gChallenge.mPendingWorld = CHALLENGE_NONE;
        gChallenge.mPendingType = CHALLENGE_NONE;
        if (theApp->mPlayerInfo)
            StartChallenge(theApp);
        else
            gChallenge = ModChallengeState();
        return;
    }

    if (!gSandbox.mPendingStart)
        return;
    if (theApp->mPlayerInfo == nullptr)
    {
        gSandbox.mPendingStart = false;
        return;
    }

    gSandbox.mPendingStart = false;
    StartSandbox(theApp);
}

void Cheats_LeaveSandbox(LawnApp* theApp)
{
    if (!gSandbox.mActive)
        return;
    gSandbox.mActive = false;
    gSandbox.mHeldZombie = -1;
    gBalls.clear();
    gVans.clear();
    SandboxTiles_Reset();   // PvZ 1.5
    CustomMaps_SetEditor(false);
    gSandboxFrozen = false;
    gLevelRun = SandboxLevelRun();   // v2.36
    gLevelPanel = false;
    theApp->mEasyPlantingCheat = gSandbox.mPrevEasyPlanting;
}

void Cheats_PickBackground(Board* theBoard)
{
    if (gSandbox.mActive)
        theBoard->mBackground = gSandboxMaps[gSandbox.mMap % SANDBOX_NUM_MAPS];
    else if (CustomMaps_IsPlaying())
        theBoard->mBackground = gSandboxMaps[CustomMaps_PlayingLawn() % SANDBOX_NUM_MAPS];   // PvZ 1.5: a custom map's lawn
    else if (Cheats_IsDinoMarsh())
        theBoard->mBackground = BackgroundType::BACKGROUND_1_DAY;   // a plain 5-lane lawn under the marsh picture
}

void Cheats_UpdateBoard(Board* theBoard)
{
    if (gChallenge.mType != CHALLENGE_NONE)
        UpdateChallengeBoard(theBoard);
    if (CustomMaps_IsPlaying())
    {
        SandboxTiles_Update(theBoard);       // PvZ 1.5: a custom map's tiles
        UpdateWeather(theBoard);             // and its weather
        CustomMaps_UpdatePlaying(theBoard);  // and its zombies
    }
    if (gChallenge.mType == CHALLENGE_HOLIDAY_BLIZZARD || Cheats_BlizzardSurvival())
        UpdateWeather(theBoard);             // v2.22: the Blizzard holiday special (v2.70: and Blizzard Survival)
    if (!gSandbox.mActive)
        return;

    DinoMarsh_Update(theBoard);   // PvZ 1.5: dinosaurs placed from the Hazards tab
    UpdateLevelRun(theBoard);     // v2.36: a level's waves sent from LEVELS
    SandboxTiles_Update(theBoard);   // PvZ 1.5: fog, mining zones
    UpdateWeather(theBoard);         // v2.19
    CustomMaps_PruneFrozen(theBoard);
    CustomMaps_UpdateEditor(theBoard);
    {
        // PvZ 1.5: holding a tile and dragging with the left button paints every tile passed over
        WidgetManager* aWM = theBoard->mApp->mWidgetManager.get();
        int aMouseX = aWM->mLastMouseX - theBoard->mX, aMouseY = aWM->mLastMouseY - theBoard->mY;
        if (IsTileObject(gSandbox.mHeldZombie) && (aWM->mDownButtons & 1) && aMouseY >= 90 && aMouseY < BAR_Y - 4 && !CustomMaps_PanelOpen() &&
            gSandbox.mStatusMenuOpen == MENU_NONE)
        {
            int aCol = theBoard->PixelToGridX(aMouseX, aMouseY), aRow = theBoard->PixelToGridY(aMouseX, aMouseY);
            if (aCol >= 0 && aRow >= 0)
                SandboxTiles_Apply(theBoard, aCol, aRow, gSandbox.mHeldZombie - OBJ_TILE_FIRST);
        }
    }
    theBoard->mSunMoney = 9990;
    theBoard->mPlantFood.mCount = PlantFood_GetMaxSlots(theBoard->mApp);
    theBoard->mPlantFood.mGlowQueue = 0;

    LawnApp* aApp = theBoard->mApp;

    // Rolling fire/ice balls (like Dr. Zomboss's)
    for (size_t i = 0; i < gBalls.size();)
    {
        SandboxBall& aBall = gBalls[i];
        Reanimation* aReanim = aApp->ReanimationTryToGet(aBall.mReanimID);
        if (aReanim == nullptr)
        {
            gBalls.erase(gBalls.begin() + i);
            continue;
        }

        if (aReanim->mLoopType == ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD && aReanim->mLoopCount > 0)
        {
            aReanim->PlayReanim("anim_role", ReanimLoopType::REANIM_LOOP, 0, 2.0f);
            aReanim->mRenderOrder = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_PARTICLE, aBall.mRow, 0);
        }

        if (aReanim->mLoopType == ReanimLoopType::REANIM_LOOP)
        {
            aReanim->mOverlayMatrix.m02 -= aReanim->GetTrackVelocity("_ground");
            float aPosX = aReanim->mOverlayMatrix.m02;
            float aPosY = theBoard->GetPosYBasedOnRow(aPosX + 75.0f, aBall.mRow) - 90.0f;
            float aCenterX = aPosX + (aBall.mGiant ? 112.0f : 75.0f);   // a giant snowball is drawn 1.5x from its corner
            aReanim->mOverlayMatrix.m12 = aBall.mGiant ? aPosY - 50.0f : aPosY;

            int aCol = theBoard->PixelToGridX(static_cast<int>(aCenterX), static_cast<int>(aPosY));
            if (aCol >= 0)
            {
                // PvZ 1.5 (v2.21): an ice ball rolling over snow scoops it up and becomes a giant snowball
                if (!aBall.mFire && Blizzard_TakeSnow(theBoard, aCol, aBall.mRow) > 0 && !aBall.mGiant)
                {
                    aBall.mGiant = true;
                    aReanim->OverrideScale(1.5f, 1.5f);
                    aReanim->mExtraAdditiveColor = Color(110, 110, 110);   // whiter
                    aReanim->mEnableExtraAdditiveDraw = true;
                    aApp->PlaySample(SOUND_FROZEN);
                }
                for (Plant* aPlant : theBoard->mPlants)
                {
                    if (!aPlant->mDead && !aPlant->mSquished && aPlant->mPlantCol == aCol && aPlant->mRow == aBall.mRow)
                    {
                        aPlant->Squish();
                        if (aBall.mGiant)   // every plant it crushes: 5 snowballs fly out ahead of it
                            Blizzard_SnowSpray(theBoard, aCenterX, aPosY + 60.0f, aCol, aBall.mRow);
                    }
                }
            }

            if (Rand(10) == 0)
            {
                float aTrailX = aPosX + 100.0f + RandRangeFloat(0.0f, 20.0f);
                float aTrailY = theBoard->GetPosYBasedOnRow(aTrailX - 40.0f, aBall.mRow) + 90.0f + RandRangeFloat(-50.0f, 0.0f);
                int aRenderPosition = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_GRAVE_STONE, aBall.mRow, 6);
                aApp->AddPvzpParticle(aTrailX, aTrailY, aRenderPosition, aBall.mFire ? ParticleEffect::PARTICLE_FIREBALL_TRAIL : ParticleEffect::PARTICLE_ICEBALL_TRAIL);
            }

            if (aPosX < -180.0f)
            {
                aReanim->ReanimationDie();
                gBalls.erase(gBalls.begin() + i);
                continue;
            }
        }
        i++;
    }

    // Camper vans dropping onto the lawn
    for (size_t i = 0; i < gVans.size();)
    {
        SandboxVan& aVan = gVans[i];
        Reanimation* aReanim = aApp->ReanimationTryToGet(aVan.mReanimID);
        if (aReanim == nullptr)
        {
            gVans.erase(gVans.begin() + i);
            continue;
        }

        if (!aVan.mLanded && aReanim->mAnimTime >= 0.65f)
        {
            aVan.mLanded = true;
            for (Plant* aPlant : theBoard->mPlants)
            {
                if (aPlant->mDead || aPlant->mSquished)
                    continue;
                if (aPlant->mRow >= aVan.mRow && aPlant->mRow <= aVan.mRow + 1 && aPlant->mPlantCol >= aVan.mCol && aPlant->mPlantCol <= aVan.mCol + 2)
                    aPlant->Squish();
            }
            theBoard->ShakeBoard(1, 2);
            aApp->PlaySample(SOUND_RVTHROW);
        }

        if (aReanim->mLoopCount > 0)
        {
            aReanim->ReanimationDie();
            gVans.erase(gVans.begin() + i);
            continue;
        }
        i++;
    }
}

// ---- Lawn objects --------------------------------------------------------------------

static int RowMax(Board* theBoard)
{
    return theBoard->StageHas6Rows() ? 6 : 5;
}

static void SpawnBall(Board* theBoard, int theX, int theRow, bool theFire)
{
    float aPosX = static_cast<float>(theX) - 75.0f;
    float aPosY = theBoard->GetPosYBasedOnRow(aPosX + 75.0f, theRow) - 90.0f;
    Reanimation* aReanim = theBoard->mApp->AddReanimation(aPosX, aPosY, Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_PARTICLE, theRow, 0),
        theFire ? ReanimationType::REANIM_BOSS_FIREBALL : ReanimationType::REANIM_BOSS_ICEBALL);
    aReanim->PlayReanim("anim_form", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, 16.0f);
    if (theFire)
        aReanim->AssignRenderGroupToTrack("superglow", RENDER_GROUP_HIDDEN);
    gBalls.push_back({ theBoard->mApp->ReanimationGetID(aReanim), theRow, theFire });
    theBoard->mApp->PlayFoley(FoleyType::FOLEY_HYDRAULIC_SHORT);
}

static void SpawnVan(Board* theBoard, int theCol, int theRow)
{
    int aCol = std::clamp(theCol - 1, 0, MAX_GRID_SIZE_X - 3);
    int aRow = std::clamp(theRow, 0, RowMax(theBoard) - 2);
    float aOffsetX = static_cast<float>(theBoard->GridToPixelX(aCol, aRow) - LAWN_XMIN);
    float aOffsetY = static_cast<float>(theBoard->GridToPixelY(aCol, aRow) - (LAWN_YMIN + 175));  // lines up with Dr. Zomboss's own throw
    Reanimation* aReanim = theBoard->mApp->AddReanimation(aOffsetX, aOffsetY, Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_TOP, 0, 0), ReanimationType::REANIM_BOSS);
    aReanim->PlayReanim("anim_RV_1", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, 16.0f);
    aReanim->AssignRenderGroupToPrefix("", RENDER_GROUP_HIDDEN);       // just the camper van, not the robot
    aReanim->AssignRenderGroupToPrefix("Boss_RV", RENDER_GROUP_NORMAL);
    gVans.push_back({ theBoard->mApp->ReanimationGetID(aReanim), aCol, aRow, false });
    theBoard->mApp->PlayFoley(FoleyType::FOLEY_HYDRAULIC_SHORT);
}

static bool IsLandTile(Board* theBoard, int theCol, int theRow)
{
    return theBoard->mPlantRow[theRow] != PlantRowType::PLANTROW_POOL && theBoard->mPlantRow[theRow] != PlantRowType::PLANTROW_DIRT;
}

static void PlaceGraveStone(Board* theBoard, int theCol, int theRow)
{
    if (!IsLandTile(theBoard, theCol, theRow) || theBoard->GetGraveStoneAt(theCol, theRow))
        return;
    for (Plant* aPlant : theBoard->mPlants)
    {
        if (!aPlant->mDead && aPlant->mPlantCol == theCol && aPlant->mRow == theRow)
            aPlant->Die();
    }
    GridItem* aCrater = theBoard->GetCraterAt(theCol, theRow);
    if (aCrater)
        aCrater->GridItemDie();
    theBoard->AddAGraveStone(theCol, theRow);
    theBoard->mApp->PlayFoley(FoleyType::FOLEY_GRAVESTONE_RUMBLE);
}

static void PlaceRake(Board* theBoard, int theCol, int theRow)
{
    if (!IsLandTile(theBoard, theCol, theRow))
        return;
    GridItem* aRake = theBoard->mGridItems.DataArrayAlloc();
    aRake->mGridItemType = GridItemType::GRIDITEM_RAKE;
    aRake->mGridX = theCol;
    aRake->mGridY = theRow;
    aRake->mPosX = theBoard->GridToPixelX(theCol, theRow);
    aRake->mPosY = theBoard->GridToPixelY(theCol, theRow);
    aRake->mRenderOrder = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_GRAVE_STONE, theRow, 9);
    aRake->mGridItemReanimID = theBoard->mApp->ReanimationGetID(theBoard->CreateRakeReanim(aRake->mPosX, aRake->mPosY, 0));
    aRake->mGridItemState = GridItemState::GRIDITEM_STATE_RAKE_ATTRACTING;
    theBoard->mApp->PlayFoley(FoleyType::FOLEY_PLANT);
}

// ---- Vases (Vasebreaker) --------------------------------------------------------------

static void ApplySpawnToggles(Zombie* theZombie);

static void PlaceVase(Board* theBoard, int theCol, int theRow, int theKind)
{
    bool aWater = theBoard->IsPoolSquare(theCol, theRow);
    if ((!IsLandTile(theBoard, theCol, theRow) && !aWater) || theBoard->GetScaryPotAt(theCol, theRow) ||
        theBoard->GetTopPlantAt(theCol, theRow, PlantPriority::TOPPLANT_ANY) || theBoard->GetGraveStoneAt(theCol, theRow))
        return;
    if (aWater)
        ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_TANGLEKELP, true);   // its waterline goes around the vase

    static const ZombieType kZombies[] = {
        ZombieType::ZOMBIE_NORMAL, ZombieType::ZOMBIE_TRAFFIC_CONE, ZombieType::ZOMBIE_PAIL, ZombieType::ZOMBIE_FOOTBALL,
        ZombieType::ZOMBIE_NEWSPAPER, ZombieType::ZOMBIE_DOOR, ZombieType::ZOMBIE_POLEVAULTER, ZombieType::ZOMBIE_DANCER,
        ZombieType::ZOMBIE_JACK_IN_THE_BOX, ZombieType::ZOMBIE_DIGGER, ZombieType::ZOMBIE_LADDER, ZombieType::ZOMBIE_GARGANTUAR,
    };
    bool aZombie = theKind == OBJ_ZOMBIE_VASE || (theKind == OBJ_VASE && Rand(2) == 0);

    GridItem* aVase = theBoard->mGridItems.DataArrayAlloc();
    aVase->mGridItemType = GridItemType::GRIDITEM_SCARY_POT;
    aVase->mGridItemState = theKind == OBJ_PLANT_VASE ? GridItemState::GRIDITEM_STATE_SCARY_POT_LEAF :
                            theKind == OBJ_ZOMBIE_VASE ? GridItemState::GRIDITEM_STATE_SCARY_POT_ZOMBIE : GridItemState::GRIDITEM_STATE_SCARY_POT_QUESTION;
    aVase->mGridX = theCol;
    aVase->mGridY = theRow;
    aVase->mRenderOrder = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_PLANT, theRow, 0);
    if (aZombie)
    {
        aVase->mScaryPotType = ScaryPotType::SCARYPOT_ZOMBIE;
        // only zombies that can swim come out of a vase in the pool
        aVase->mZombieType = kZombies[Rand(aWater ? 3 : static_cast<int>(std::size(kZombies)))];
        aVase->mSeedType = SeedType::SEED_NONE;
    }
    else
    {
        aVase->mScaryPotType = ScaryPotType::SCARYPOT_SEED;
        aVase->mSeedType = static_cast<SeedType>(Rand(static_cast<int>(SeedType::SEED_IMITATER)));   // any original plant
        aVase->mZombieType = ZombieType::ZOMBIE_INVALID;
    }
    theBoard->mApp->PlayFoley(FoleyType::FOLEY_PLANT);
}

// Like Vasebreaker's, but without ending the level when the last vase breaks
static void OpenVase(Board* theBoard, GridItem* theVase)
{
    int aX = theBoard->GridToPixelX(theVase->mGridX, theVase->mGridY);
    int aY = theBoard->GridToPixelY(theVase->mGridX, theVase->mGridY);
    if (theVase->mScaryPotType == ScaryPotType::SCARYPOT_SEED)
    {
        theBoard->AddCoin(aX + 20, aY, CoinType::COIN_USABLE_SEED_PACKET, CoinMotion::COIN_MOTION_FROM_PLANT)->mUsableSeedType = theVase->mSeedType;
    }
    else if (theVase->mScaryPotType == ScaryPotType::SCARYPOT_ZOMBIE)
    {
        Zombie* aZombie = theBoard->AddZombieInRow(theVase->mZombieType, theVase->mGridY, 0);
        if (aZombie)
        {
            if (theBoard->IsPoolSquare(theVase->mGridX, theVase->mGridY))
                aZombie->RiseFromGrave(theVase->mGridX, theVase->mGridY);   // comes up out of the water, swimming
            else
                aZombie->mPosX = static_cast<float>(aX);
            ApplySpawnToggles(aZombie);   // zombie modifiers apply to what comes out
        }
    }
    ParticleEffect aEffect =
        theVase->mGridItemState == GridItemState::GRIDITEM_STATE_SCARY_POT_LEAF ? ParticleEffect::PARTICLE_VASE_SHATTER_LEAF :
        theVase->mGridItemState == GridItemState::GRIDITEM_STATE_SCARY_POT_ZOMBIE ? ParticleEffect::PARTICLE_VASE_SHATTER_ZOMBIE :
        ParticleEffect::PARTICLE_VASE_SHATTER;
    theVase->GridItemDie();
    theBoard->mApp->PlaySample(SOUND_BONK);
    theBoard->mApp->PlayFoley(FoleyType::FOLEY_VASE_BREAKING);
    theBoard->mApp->AddPvzpParticle(aX + 20, aY, static_cast<int>(RenderLayer::RENDER_LAYER_GROUND), aEffect);
}

static void PlaceLadder(Board* theBoard, int theCol, int theRow)
{
    if (!IsLandTile(theBoard, theCol, theRow) || theBoard->GetLadderAt(theCol, theRow))
        return;
    theBoard->AddALadder(theCol, theRow);
    theBoard->mApp->PlayFoley(FoleyType::FOLEY_PLANT);
}

static void ApplySpawnToggles(Zombie* theZombie);

static void SpawnAmbush(Board* theBoard, int theCol, int theRow, bool theUseToggles = true)
{
    static const ZombieType kTypes[] = { ZombieType::ZOMBIE_NORMAL, ZombieType::ZOMBIE_TRAFFIC_CONE, ZombieType::ZOMBIE_PAIL };
    ZombieType aType = kTypes[Rand(3)];

    if (theBoard->StageHasRoof())
    {
        // Roof: the ambush comes from the sky, a Bungee Zombie drops the zombie onto the tile
        Zombie* aBungee = theBoard->AddZombie(ZombieType::ZOMBIE_BUNGEE, Zombie::ZOMBIE_WAVE_DEBUG);
        Zombie* aDropped = theBoard->AddZombie(aType, Zombie::ZOMBIE_WAVE_DEBUG);
        if (aBungee == nullptr || aDropped == nullptr)
        {
            if (aBungee) aBungee->DieNoLoot();
            if (aDropped) aDropped->DieNoLoot();
            return;
        }
        aBungee->BungeeDropZombie(aDropped, theCol, theRow);
        if (theUseToggles)
            ApplySpawnToggles(aDropped);
        return;
    }

    Zombie* aZombie = theBoard->AddZombieInRow(aType, theRow, Zombie::ZOMBIE_WAVE_DEBUG);
    if (aZombie == nullptr)
        return;

    if (!theBoard->StageHasPool() || theBoard->mPlantRow[theRow] == PlantRowType::PLANTROW_POOL)
    {
        aZombie->RiseFromGrave(theCol, theRow);   // out of the ground, or out of the water in the pool
    }
    else
    {
        // Land lane of a pool lawn: rise out of the dirt
        aZombie->mPosX = theBoard->GridToPixelX(theCol, theRow) - 25;
        aZombie->mPosY = aZombie->GetPosYBasedOnRow(theRow);
        aZombie->SetRow(theRow);
        aZombie->mX = static_cast<int>(aZombie->mPosX);
        aZombie->mY = static_cast<int>(aZombie->mPosY);
        aZombie->mAltitude = -200.0f;
        aZombie->mZombiePhase = ZombiePhase::PHASE_RISING_FROM_GRAVE;
        aZombie->mPhaseCounter = 150;
        int aRenderOrder = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_PARTICLE, theRow, 0);
        theBoard->mApp->PlayFoley(FoleyType::FOLEY_GRAVESTONE_RUMBLE);
        theBoard->mApp->AddPvzpParticle(aZombie->mPosX + 60, aZombie->mPosY + 110, aRenderOrder, ParticleEffect::PARTICLE_ZOMBIE_RISE);
    }
    if (theUseToggles)
        ApplySpawnToggles(aZombie);
}

static void ClearZombies(Board* theBoard)
{
    DinoMarsh_Reset();   // the dinosaurs go too
    theBoard->RemoveAllZombies();
    for (SandboxBall& aBall : gBalls)
    {
        Reanimation* aReanim = theBoard->mApp->ReanimationTryToGet(aBall.mReanimID);
        if (aReanim)
            aReanim->ReanimationDie();
    }
    gBalls.clear();
}

static void ClearPlants(Board* theBoard)
{
    for (Plant* aPlant : theBoard->mPlants)
    {
        if (!aPlant->mDead)
            aPlant->Die();
    }
    if (theBoard->mCursorObject->mCursorType != CursorType::CURSOR_TYPE_NORMAL)
        theBoard->ClearCursor();
}

static void ClearLawn(Board* theBoard)
{
    ClearZombies(theBoard);
    ClearPlants(theBoard);
    for (GridItem* aGridItem : theBoard->mGridItems)
    {
        if (aGridItem->mDead)
            continue;
        if (aGridItem->mGridItemType == GridItemType::GRIDITEM_GRAVESTONE || aGridItem->mGridItemType == GridItemType::GRIDITEM_CRATER ||
            aGridItem->mGridItemType == GridItemType::GRIDITEM_LADDER || aGridItem->mGridItemType == GridItemType::GRIDITEM_RAKE)
            aGridItem->GridItemDie();
    }
    for (SandboxVan& aVan : gVans)
    {
        Reanimation* aReanim = theBoard->mApp->ReanimationTryToGet(aVan.mReanimID);
        if (aReanim)
            aReanim->ReanimationDie();
    }
    gVans.clear();
}

static void SpawnRandomWave(Board* theBoard)
{
    // A surprise wave from the right: a flag zombie leading a random crowd
    static const ZombieType kLand[] = {
        ZombieType::ZOMBIE_NORMAL, ZombieType::ZOMBIE_NORMAL, ZombieType::ZOMBIE_TRAFFIC_CONE, ZombieType::ZOMBIE_TRAFFIC_CONE,
        ZombieType::ZOMBIE_PAIL, ZombieType::ZOMBIE_POLEVAULTER, ZombieType::ZOMBIE_NEWSPAPER, ZombieType::ZOMBIE_DOOR,
        ZombieType::ZOMBIE_FOOTBALL, ZombieType::ZOMBIE_DANCER, ZombieType::ZOMBIE_JACK_IN_THE_BOX, ZombieType::ZOMBIE_BALLOON,
        ZombieType::ZOMBIE_DIGGER, ZombieType::ZOMBIE_POGO, ZombieType::ZOMBIE_LADDER, ZombieType::ZOMBIE_GARGANTUAR,
        ZombieType::ZOMBIE_BUNGEE, ZombieType::ZOMBIE_ZAMBONI, ZombieType::ZOMBIE_CATAPULT, ZombieType::ZOMBIE_PEA_HEAD,
        ZombieType::ZOMBIE_WALLNUT_HEAD, ZombieType::ZOMBIE_SQUASH_HEAD, ZombieType::ZOMBIE_JALAPENO_HEAD, ZombieType::ZOMBIE_GATLING_HEAD
    };
    static const ZombieType kPool[] = { ZombieType::ZOMBIE_SNORKEL, ZombieType::ZOMBIE_DOLPHIN_RIDER };

    theBoard->AddZombie(ZombieType::ZOMBIE_FLAG, Zombie::ZOMBIE_WAVE_DEBUG);
    int aCount = 8 + Rand(6);
    for (int i = 0; i < aCount; i++)
    {
        ZombieType aType = kLand[Rand(static_cast<int>(std::size(kLand)))];
        if (theBoard->StageHasPool() && Rand(4) == 0)
            aType = kPool[Rand(2)];
        if (theBoard->StageHasRoof() && (aType == ZombieType::ZOMBIE_DIGGER || aType == ZombieType::ZOMBIE_DANCER || aType == ZombieType::ZOMBIE_ZAMBONI))
            aType = ZombieType::ZOMBIE_PAIL;   // these can't work on the roof
        theBoard->AddZombie(aType, Zombie::ZOMBIE_WAVE_DEBUG);
    }
    // Zombies also climb out of every gravestone, like the final wave of a night level
    for (GridItem* aGridItem : theBoard->mGridItems)
    {
        if (!aGridItem->mDead && aGridItem->mGridItemType == GridItemType::GRIDITEM_GRAVESTONE && aGridItem->mGridItemCounter >= 100)
            SpawnAmbush(theBoard, aGridItem->mGridX, aGridItem->mGridY, false);
    }
    theBoard->mApp->PlaySample(SOUND_AWOOGA);
}


// ---- Skip Wave (Full Unlock saves, normal levels) ---------------------------------------

static const int SKIP_X = 668, SKIP_Y = 548, SKIP_W = 124, SKIP_H = 24;

// ---- Speed button: 1x, 2x or 3x, under the Menu button -------------------------------
static const int SPEED_X = 700, SPEED_Y = 42, SPEED_W = 92, SPEED_H = 22;
static void DrawButtonBox(Graphics* g, int x, int y, int w, int h, bool theLit, const Color& theEdge);
static int gGameSpeed = 1;

static bool CanChangeSpeed(Board* theBoard)
{
    LawnApp* aApp = theBoard->mApp;
    return aApp->mBoard == theBoard && aApp->mGameScene == GameScenes::SCENE_PLAYING && aApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN &&
        !CustomMaps_EditorActive() &&   // PvZ 1.5: the WAVES button sits there
        aApp->mGameMode != GameMode::GAMEMODE_TREE_OF_WISDOM;
}

int Cheats_GameSpeed(LawnApp* theApp)
{
    Board* aBoard = theApp->mBoard;
    if (aBoard == nullptr || gGameSpeed <= 1 || !CanChangeSpeed(aBoard) || aBoard->mPaused || theApp->GetDialogCount() > 0)
        return 1;
    return gGameSpeed;
}

static void DrawSpeedButton(Board* theBoard, Graphics* g)
{
    if (!CanChangeSpeed(theBoard))
        return;
    DrawButtonBox(g, SPEED_X, SPEED_Y, SPEED_W, SPEED_H, gGameSpeed > 1, gGameSpeed > 1 ? Color(120, 230, 120) : Color(200, 200, 200));
    PvzpDrawString(g, std::format("SPEED  {}x", gGameSpeed), SPEED_X + SPEED_W / 2, SPEED_Y + 16, FONT_BRIANNETOD12,
        gGameSpeed > 1 ? Color(180, 255, 170) : Color(235, 235, 235), DS_ALIGN_CENTER);
}

static bool ClickSpeedButton(Board* theBoard, int x, int y)
{
    if (!CanChangeSpeed(theBoard) || x < SPEED_X || x >= SPEED_X + SPEED_W || y < SPEED_Y || y >= SPEED_Y + SPEED_H)
        return false;
    gGameSpeed = gGameSpeed % 3 + 1;   // 1x -> 2x -> 3x -> 1x
    theBoard->mApp->PlaySample(SOUND_TAP);
    return true;
}

static bool CanSkipWave(Board* theBoard)
{
    LawnApp* aApp = theBoard->mApp;
    // Every Adventure level gets the button; Full Unlock saves also get it in the other modes
    if (gSandbox.mActive || gChallenge.mType == CHALLENGE_REBELLION || (!aApp->IsAdventureMode() && !Cheats_IsFullUnlockProfile(aApp->mPlayerInfo)))
        return false;
    if (aApp->mGameScene != GameScenes::SCENE_PLAYING || theBoard->HasLevelAwardDropped())
        return false;
    if (aApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN || aApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM)
        return false;
    if (theBoard->mNumWaves <= 0 || theBoard->mCurrentWave >= theBoard->mNumWaves)
        return false;
    return true;
}

static void SkipWave(Board* theBoard)
{
    if (theBoard->mHugeWaveCountDown > 1)
        theBoard->mHugeWaveCountDown = 1;          // skip the "huge wave" warning
    else if (theBoard->mZombieCountDown > 6)
        theBoard->mZombieCountDown = 6;            // next wave comes right now
    theBoard->mApp->PlaySample(SOUND_TAP);
}

// The seed packet slot showing an extra (rake or vase), or -1 when it's scrolled out of view
static int ExtraPacketIndex(Board* theBoard, int theObject)
{
    std::vector<int> aList = PlantBankEntries(gSandbox.mPlantTab);
    auto aIt = std::find(aList.begin(), aList.end(), ITEM_ENTRY + theObject);
    if (aIt == aList.end())
        return -1;
    int aIndex = static_cast<int>(aIt - aList.begin()) - gSandbox.mPlantScroll;
    return (aIndex >= 0 && aIndex < theBoard->mSeedBank->mNumPackets) ? aIndex : -1;
}

static Rect RakePacketRect(Board* theBoard, int theIndex)
{
    SeedPacket* aPacket = &theBoard->mSeedBank->mSeedPackets[theIndex];
    return Rect(theBoard->mSeedBank->mX + aPacket->mX, theBoard->mSeedBank->mY + aPacket->mY, aPacket->mWidth, aPacket->mHeight);
}

// ---- Drawing -------------------------------------------------------------------------

static void DrawArrow(Graphics* g, int theCenterX, int theCenterY, bool thePointLeft, const Color& theColor)
{
    g->SetColor(theColor);
    int aDir = thePointLeft ? -1 : 1;
    // shaft
    g->FillRect(thePointLeft ? theCenterX - 2 : theCenterX - 14, theCenterY - 4, 16, 8);
    // head: stacked columns that shrink toward the tip
    for (int i = 0; i < 12; i++)
    {
        int aX = theCenterX + aDir * (2 + i);
        int aHalf = 11 - i;
        g->FillRect(aX, theCenterY - aHalf, 1, aHalf * 2 + 1);
    }
}

static void DrawButtonBox(Graphics* g, int x, int y, int w, int h, bool theLit, const Color& theEdge)
{
    g->SetColor(theLit ? Color(60, 60, 60, 230) : Color(25, 25, 25, 210));
    g->FillRect(x, y, w, h);
    g->SetColor(theEdge);
    g->DrawRect(x, y, w - 1, h - 1);
}

static void FillCircle(Graphics* g, float theCX, float theCY, float theR)
{
    for (int dy = -static_cast<int>(theR); dy <= static_cast<int>(theR); dy++)
    {
        float aHalf = sqrtf(theR * theR - static_cast<float>(dy * dy));
        g->FillRect(static_cast<int>(theCX - aHalf), static_cast<int>(theCY) + dy, static_cast<int>(aHalf * 2.0f) + 1, 1);
    }
}

static const char* ObjectLabel(int theObject)
{
    if (IsTileObject(theObject))
        return SandboxTiles_ToolLabel(theObject - OBJ_TILE_FIRST);
    switch (theObject)
    {
    case OBJ_GRAVESTONE: return "GRAVE";
    case OBJ_AMBUSH:     return "AMBUSH";
    case OBJ_CAMPER_VAN: return "RV";
    case OBJ_FIREBALL:   return "FIRE";
    case OBJ_ICEBALL:    return "ICE";
    case OBJ_LADDER:     return "LADDER";
    case OBJ_CLOAK_ZOMBIE: return "CLOAK";
    case OBJ_IMP_ATTACKER: return "ATTACK";
    case OBJ_IMP_CARRIER:  return "CARRIER";
    case OBJ_DARK_DRAGON:  return "DRAGON";
    case OBJ_BULLY:        return "BULLY";
    case OBJ_MECHASAUR:    return "ZOMBOT";
    case OBJ_OX_ZOMBOSS:   return "OX KING";
    case OBJ_BRONTO_STOMP: return "STOMP";
    case OBJ_CONE_10:      return "10 CONE";
    case OBJ_BUCKET_20:    return "20 BUCKET";
    case OBJ_DINO_RAPTOR: case OBJ_DINO_RAPTOR + 1: case OBJ_DINO_RAPTOR + 2: case OBJ_DINO_RAPTOR + 3: case OBJ_DINO_LAST:
        return DinoMarsh_KindLabel(theObject - OBJ_DINO_RAPTOR);
    case OBJ_RAKE:       return "RAKE";
    case OBJ_VASE:       return "VASE";
    case OBJ_PLANT_VASE: return "PLANT";
    case OBJ_ZOMBIE_VASE: return "ZOMBIE";
    default:             return "";
    }
}

// Icon for a non-zombie bar entry, drawn inside a box whose top-left is (x, y) and size theSize
static void DrawArtFit(Graphics* g, const char* theName, float x, float y, float theSize)
{
    Image* aImage = ModArt_Get(theName);
    if (aImage == nullptr || aImage->mWidth <= 0 || aImage->mHeight <= 0)
        return;
    float aScale = theSize / static_cast<float>(std::max(aImage->mWidth, aImage->mHeight));
    float aW = aImage->mWidth * aScale, aH = aImage->mHeight * aScale;
    ModArt_DrawScaled(g, theName, x + (theSize - aW) / 2, y + (theSize - aH) / 2, aScale);
}

static void DrawObjectIcon(Graphics* g, LawnApp* theApp, int theObject, float x, float y, float theSize)
{
    if (IsTileObject(theObject))
    {
        SandboxTiles_DrawToolIcon(g, theObject - OBJ_TILE_FIRST, x, y, theSize);
        return;
    }
    float aS = theSize / 46.0f;
    switch (theObject)
    {
    case OBJ_CLOAK_ZOMBIE:
        DrawArtFit(g, "zombie_cloak", x + 4 * aS, y, 36 * aS);
        break;
    case OBJ_IMP_ATTACKER:
        DrawArtFit(g, "imp_ship", x + 4 * aS, y, 36 * aS);
        break;
    case OBJ_IMP_CARRIER:
        DrawArtFit(g, "imp_carrier_cannon", x + 4 * aS, y, 36 * aS);
        break;
    case OBJ_DARK_DRAGON:
        DrawArtFit(g, "sky_dragon", x + 2 * aS, y, 40 * aS);
        break;
    case OBJ_MECHASAUR:
        DrawArtFit(g, "jurassic_zombot", x + 2 * aS, y, 40 * aS);
        break;
    case OBJ_OX_ZOMBOSS:
        DrawArtFit(g, "gw_ox_head", x + 2 * aS, y, 40 * aS);
        break;
    case OBJ_BULLY:
        DinoMarsh_DrawBullyIcon(g, theApp, x, y, theSize);
        break;
    case OBJ_CONE_10:
    case OBJ_BUCKET_20:
    {
        // v2.65: the zombie with a tall pile on his head
        bool aCone = theObject == OBJ_CONE_10;
        Graphics aG(*g);
        aG.ClipRect(static_cast<int>(x), static_cast<int>(y), static_cast<int>(theSize), static_cast<int>(30 * aS));
        aG.mScaleX = 0.3f * aS;
        aG.mScaleY = 0.3f * aS;
        theApp->mReanimatorCache->DrawCachedZombie(&aG, x - 6 * aS, y + 4 * aS, aCone ? ZombieType::ZOMBIE_TRAFFIC_CONE : ZombieType::ZOMBIE_PAIL);
        for (int i = 0; i < 5; i++)
        {
            g->SetColor(aCone ? (i % 2 ? Color(255, 150, 40) : Color(235, 105, 20)) : (i % 2 ? Color(205, 205, 215) : Color(150, 150, 165)));
            g->FillRect(static_cast<int>(x + (aCone ? 12 + i : 11) * aS), static_cast<int>(y + (12 - i * 3) * aS), static_cast<int>((aCone ? 10 - i * 2 : 10) * aS), std::max(1, static_cast<int>(3 * aS)));
        }
        PvzpDrawString(g, aCone ? "x10" : "x20", static_cast<int>(x + theSize - 2), static_cast<int>(y + 28 * aS), FONT_BRIANNETOD12, Color(255, 255, 160), DS_ALIGN_RIGHT);
        break;
    }
    case OBJ_BRONTO_STOMP:
        DinoMarsh_DrawStompIcon(g, x, y, theSize);
        break;
    case OBJ_DINO_RAPTOR: case OBJ_DINO_RAPTOR + 1: case OBJ_DINO_RAPTOR + 2: case OBJ_DINO_RAPTOR + 3: case OBJ_DINO_LAST:
        DinoMarsh_DrawKindIcon(g, theObject - OBJ_DINO_RAPTOR, x, y, theSize);
        break;
    case OBJ_GRAVESTONE:
        PvzpDrawImageCelScaledF(g, IMAGE_TOMBSTONES, x + 4 * aS, y + 2 * aS, 0, 0, 0.45f * aS, 0.45f * aS);
        break;
    case OBJ_AMBUSH:
    {
        Graphics aG(*g);
        aG.ClipRect(static_cast<int>(x), static_cast<int>(y), static_cast<int>(theSize), static_cast<int>(30 * aS));
        aG.mScaleX = 0.3f * aS;
        aG.mScaleY = 0.3f * aS;
        theApp->mReanimatorCache->DrawCachedZombie(&aG, x - 6 * aS, y + 4 * aS, ZombieType::ZOMBIE_NORMAL);
        g->SetColor(Color(110, 75, 40));
        FillCircle(g, x + theSize / 2, y + 34 * aS, 12 * aS);
        break;
    }
    case OBJ_CAMPER_VAN:
        g->SetColor(Color(235, 235, 220));
        g->FillRect(static_cast<int>(x + 4 * aS), static_cast<int>(y + 10 * aS), static_cast<int>(38 * aS), static_cast<int>(20 * aS));
        g->SetColor(Color(200, 70, 60));
        g->FillRect(static_cast<int>(x + 4 * aS), static_cast<int>(y + 21 * aS), static_cast<int>(38 * aS), static_cast<int>(4 * aS));
        g->SetColor(Color(110, 170, 220));
        g->FillRect(static_cast<int>(x + 8 * aS), static_cast<int>(y + 13 * aS), static_cast<int>(8 * aS), static_cast<int>(6 * aS));
        g->FillRect(static_cast<int>(x + 32 * aS), static_cast<int>(y + 13 * aS), static_cast<int>(8 * aS), static_cast<int>(6 * aS));
        g->SetColor(Color(30, 30, 30));
        FillCircle(g, x + 13 * aS, y + 31 * aS, 4 * aS);
        FillCircle(g, x + 33 * aS, y + 31 * aS, 4 * aS);
        break;
    case OBJ_FIREBALL:
        g->SetColor(Color(255, 120, 20));
        FillCircle(g, x + theSize / 2, y + 20 * aS, 14 * aS);
        g->SetColor(Color(255, 230, 80));
        FillCircle(g, x + theSize / 2 - 3 * aS, y + 17 * aS, 7 * aS);
        break;
    case OBJ_ICEBALL:
        g->SetColor(Color(90, 170, 255));
        FillCircle(g, x + theSize / 2, y + 20 * aS, 14 * aS);
        g->SetColor(Color(220, 245, 255));
        FillCircle(g, x + theSize / 2 - 3 * aS, y + 17 * aS, 6 * aS);
        break;
    case OBJ_LADDER:
        g->SetColor(Color(150, 105, 55));
        g->FillRect(static_cast<int>(x + 12 * aS), static_cast<int>(y + 4 * aS), static_cast<int>(4 * aS) + 1, static_cast<int>(34 * aS));
        g->FillRect(static_cast<int>(x + 30 * aS), static_cast<int>(y + 4 * aS), static_cast<int>(4 * aS) + 1, static_cast<int>(34 * aS));
        for (int r = 0; r < 5; r++)
            g->FillRect(static_cast<int>(x + 12 * aS), static_cast<int>(y + (8 + r * 7) * aS), static_cast<int>(22 * aS), static_cast<int>(3 * aS) + 1);
        break;
    case OBJ_RAKE:
        g->SetColor(Color(160, 110, 60));
        for (int i = 0; i < 26; i++)
            g->FillRect(static_cast<int>(x + (8 + i) * aS), static_cast<int>(y + (32 - i) * aS), static_cast<int>(3 * aS) + 1, static_cast<int>(3 * aS) + 1);
        g->SetColor(Color(150, 150, 160));
        g->FillRect(static_cast<int>(x + 4 * aS), static_cast<int>(y + 30 * aS), static_cast<int>(16 * aS), static_cast<int>(3 * aS) + 1);
        for (int t = 0; t < 5; t++)
            g->FillRect(static_cast<int>(x + (4 + t * 4) * aS), static_cast<int>(y + 33 * aS), static_cast<int>(2 * aS) + 1, static_cast<int>(5 * aS));
        break;
    case OBJ_VASE:
    case OBJ_PLANT_VASE:
    case OBJ_ZOMBIE_VASE:
        if (IMAGE_SCARY_POT)
            PvzpDrawImageCelScaledF(g, IMAGE_SCARY_POT, x + 3 * aS, y, theObject - OBJ_VASE, 0, 0.5f * aS, 0.5f * aS);
        break;
    default:
        break;
    }
}

// Tooltip in the game's own style (pale yellow box, bold title, small red note).
// theAnchorY is the top edge when theAbove is false, or the bottom edge when theAbove is true.
static void DrawSandboxTooltip(Graphics* g, int theCenterX, int theAnchorY, bool theAbove, const std::string& theTitle, const std::string& theNote)
{
    if (FONT_TINYBOLD == nullptr || FONT_PICO129 == nullptr)
        return;

    int aWidth = FONT_TINYBOLD->StringWidth(theTitle);
    if (!theNote.empty())
        aWidth = std::max(aWidth, FONT_PICO129->StringWidth(theNote));
    aWidth += 10;
    int aHeight = FONT_TINYBOLD->GetAscent() + 5;
    if (!theNote.empty())
        aHeight += FONT_PICO129->GetAscent() + 2;

    int aX = std::clamp(theCenterX - aWidth / 2, 2, BOARD_WIDTH - aWidth - 2);
    int aY = theAbove ? theAnchorY - aHeight : theAnchorY;

    g->SetColor(Color(255, 255, 200, 255));
    g->FillRect(aX, aY, aWidth, aHeight);
    g->SetColor(Color::Black);
    g->DrawRect(aX, aY, aWidth - 1, aHeight - 1);

    int aTextY = aY + 1;
    if (!theNote.empty())
    {
        g->SetFont(FONT_PICO129);
        g->SetColor(Color(255, 0, 0));
        g->DrawString(theNote, aX + (aWidth - FONT_PICO129->StringWidth(theNote)) / 2, aTextY + FONT_PICO129->GetAscent());
        aTextY += FONT_PICO129->GetAscent() + 2;
    }
    g->SetFont(FONT_TINYBOLD);
    g->SetColor(Color::Black);
    g->DrawString(theTitle, aX + (aWidth - FONT_TINYBOLD->StringWidth(theTitle)) / 2, aTextY + FONT_TINYBOLD->GetAscent());
}

static std::string BarEntryName(int theEntry)
{
    if (IsTileObject(theEntry))
        return SandboxTiles_ToolName(theEntry - OBJ_TILE_FIRST);
    switch (theEntry)
    {
    case OBJ_GRAVESTONE: return "Gravestone";
    case OBJ_AMBUSH:     return "Ambush (rises from the ground)";
    case OBJ_CAMPER_VAN: return "Camper Van";
    case OBJ_FIREBALL:   return "Zomboss Fire Ball";
    case OBJ_ICEBALL:    return "Zomboss Ice Ball";
    case OBJ_LADDER:     return "Ladder";
    case OBJ_CLOAK_ZOMBIE: return "Cloak Zombie";
    case OBJ_IMP_ATTACKER: return "Imp Attacker";
    case OBJ_IMP_CARRIER:  return "Imp Carrier";
    case OBJ_DARK_DRAGON:  return "Zombot Dark Dragon";
    case OBJ_BULLY:        return "Bully Zombie";
    case OBJ_MECHASAUR:    return "Zombot Dinotronic Mechasaur";
    case OBJ_OX_ZOMBOSS:   return "Dr. Zomboss: Ox-Demon King";
    case OBJ_BRONTO_STOMP: return "Brontosaurus Stomp (3x3)";
    case OBJ_CONE_10:      return "Conehead with 10 cones";
    case OBJ_BUCKET_20:    return "Buckethead with 20 buckets";
    case OBJ_DINO_RAPTOR: case OBJ_DINO_RAPTOR + 1: case OBJ_DINO_RAPTOR + 2: case OBJ_DINO_RAPTOR + 3: case OBJ_DINO_LAST:
        return DinoMarsh_KindName(theEntry - OBJ_DINO_RAPTOR);
    case OBJ_RAKE:       return "Rake";
    case OBJ_VASE:       return "Vase (random plant or zombie inside)";
    case OBJ_PLANT_VASE: return "Plant Vase";
    case OBJ_ZOMBIE_VASE: return "Zombie Vase";
    case ZombieType::ZOMBIE_PEA_HEAD:      return "Peashooter Zombie";
    case ZombieType::ZOMBIE_WALLNUT_HEAD:  return "Wall-nut Zombie";
    case ZombieType::ZOMBIE_JALAPENO_HEAD: return "Jalapeno Zombie";
    case ZombieType::ZOMBIE_GATLING_HEAD:  return "Gatling Pea Zombie";
    case ZombieType::ZOMBIE_SQUASH_HEAD:   return "Squash Zombie";
    case ZombieType::ZOMBIE_TALLNUT_HEAD:  return "Tall-nut Zombie";
    default:
    {
        std::string aKey = std::format("[{}]", GetZombieDefinition(static_cast<ZombieType>(theEntry)).mZombieName);
        return std::string(PvzpStringTranslate(aKey));
    }
    }
}

static std::string SpawnNote(bool thePlant);

std::string Cheats_SpawnNote()
{
    return SpawnNote(true);   // the seed packet tooltip: how a plant will be placed
}

static std::string SpawnNote(bool thePlant = false)
{
    static const char* kShort[NUM_SANDBOX_STATUSES] = { "INVISIBLE", "TINY", "PLANT FOOD", "CHILLED", "FROZEN", "BUTTERED", "x2 HEALTH", "JETPACK" };
    static const char* kPlantShort[NUM_PLANT_STATUSES] = { "WHOLE COLUMN", "ROLLING", "CARDBOARD" };
    std::string aNote;
    auto aAdd = [&aNote](const char* theText) {
        if (!aNote.empty())
            aNote += ", ";
        aNote += theText;
    };
    if (gSandbox.mHypno)
        aAdd("HYPNOTIZED");
    if (gSandbox.mBackward)
        aAdd("BACKWARD");
    if (thePlant)
    {
        for (int i = 0; i < NUM_PLANT_STATUSES; i++)
        {
            if (gSandbox.mPlantStatus[i])
                aAdd(kPlantShort[i]);
        }
    }
    else
    {
        for (int i = 0; i < NUM_SANDBOX_STATUSES; i++)
        {
            if (gSandbox.mStatus[i])
                aAdd(kShort[i]);
        }
    }
    return aNote;
}

static void DrawBoardInner(Board* theBoard, Graphics* g);
void Cheats_DrawBoard(Board* theBoard, Graphics* g)
{
    DrawBoardInner(theBoard, g);
    SandboxTiles_DrawOverlay(theBoard, g);   // PvZ 1.5: the Endangered warning
    DrawWeatherButton(theBoard, g);          // v2.19
    DrawLevelsButton(theBoard, g);           // v2.36: LEVELS, its panel and wave messages
    CustomMaps_DrawEditor(theBoard, g);      // and the Map Editor's buttons and panels
}

static void DrawBoardInner(Board* theBoard, Graphics* g)
{
    ModArt_DrawProblems(g);   // PvZ 1.5: if any of Bubba's pictures failed to load, say which
    SkyCity_DrawBossOverlay(theBoard, g);   // the dragon's lightning and health bar (only if it's here)
    DinoMarsh_DrawOverlay(theBoard, g);     // PvZ 1.5: flying Pterodactyls
    LawnApp* aApp = theBoard->mApp;
    DrawSpeedButton(theBoard, g);
    if (!gSandbox.mActive)
    {
        if (gChallenge.mType == CHALLENGE_REBELLION && gChallenge.mRebellionBoard == theBoard)
            DrawRebellionBars(theBoard, g);
        if (Cheats_IsSkyCity() && gChallenge.mSkyBoard == theBoard)
            DrawShipBar(g);
        if (CanSkipWave(theBoard))
        {
            DrawButtonBox(g, SKIP_X, SKIP_Y, SKIP_W, SKIP_H, true, Color(255, 200, 80));
            PvzpDrawString(g, std::format("SKIP WAVE  ({}/{})", theBoard->mCurrentWave, theBoard->mNumWaves), SKIP_X + SKIP_W / 2, SKIP_Y + 17, FONT_BRIANNETOD12, Color(255, 230, 140), DS_ALIGN_CENTER);
        }
        Cheats_DrawFlexText(g, aApp, 795, 572 - (CanSkipWave(theBoard) ? 30 : 0));
        return;
    }

    Graphics aG(*g);
    aG.SetColorizeImages(false);

    // Bar background
    aG.SetColor(Color(0, 0, 0, 160));
    aG.FillRect(4, BAR_Y - 2, 792, BAR_H + 2);
    aG.SetColor(Color(120, 200, 90, 200));
    aG.DrawRect(4, BAR_Y - 2, 791, BAR_H + 1);

    // Arrow 1 (green): facing
    DrawButtonBox(&aG, ARROW1_X, BAR_Y + 1, ARROW_W, BAR_H - 4, true, Color(90, 230, 90));
    DrawArrow(&aG, ARROW1_X + ARROW_W / 2, BAR_Y + 18, gSandbox.mBackward, Color(90, 240, 90));
    PvzpDrawString(&aG, gSandbox.mBackward ? "BACK" : "FWD", ARROW1_X + ARROW_W / 2, BAR_Y + 42, FONT_BRIANNETOD12, Color(200, 255, 200), DS_ALIGN_CENTER);

    // Arrow 2 (red): hypnotized
    DrawButtonBox(&aG, ARROW2_X, BAR_Y + 1, ARROW_W, BAR_H - 4, gSandbox.mHypno, gSandbox.mHypno ? Color(255, 70, 70) : Color(110, 60, 60));
    DrawArrow(&aG, ARROW2_X + ARROW_W / 2, BAR_Y + 18, gSandbox.mBackward, gSandbox.mHypno ? Color(255, 60, 60) : Color(90, 50, 50));
    PvzpDrawString(&aG, gSandbox.mHypno ? "HYPNO" : "NORMAL", ARROW2_X + ARROW_W / 2, BAR_Y + 42, FONT_BRIANNETOD12, gSandbox.mHypno ? Color(255, 190, 190) : Color(170, 140, 140), DS_ALIGN_CENTER);

    // Buttons 3 and 4: zombie and plant modifier menus
    for (int aMenu = MENU_ZOMBIE; aMenu <= MENU_PLANT; aMenu++)
    {
        int aCount = 0;
        for (int i = 0; i < MenuRows(aMenu); i++)
            aCount += (aMenu == MENU_PLANT ? gSandbox.mPlantStatus[i] : gSandbox.mStatus[i]) ? 1 : 0;
        int aBX = MenuButtonX(aMenu);
        bool aPlant = aMenu == MENU_PLANT;
        Color aEdge = aCount > 0 ? (aPlant ? Color(130, 230, 90) : Color(110, 200, 255)) : (aPlant ? Color(70, 100, 60) : Color(70, 90, 110));
        DrawButtonBox(&aG, aBX, BAR_Y + 1, ARROW_W, BAR_H - 4, gSandbox.mStatusMenuOpen == aMenu || aCount > 0, aEdge);
        PvzpDrawString(&aG, aCount > 0 ? std::to_string(aCount) : "+", aBX + ARROW_W / 2, BAR_Y + 22, FONT_BRIANNETOD12,
            aPlant ? Color(190, 250, 160) : Color(170, 230, 255), DS_ALIGN_CENTER);
        _Font* aSmall = FONT_PICO129 ? FONT_PICO129 : FONT_BRIANNETOD12;
        PvzpDrawString(&aG, aPlant ? "PLANT" : "ZOMBIE", aBX + ARROW_W / 2, BAR_Y + 34, aSmall, aPlant ? Color(190, 250, 160) : Color(170, 210, 240), DS_ALIGN_CENTER);
        PvzpDrawString(&aG, "STATUS", aBX + ARROW_W / 2, BAR_Y + 43, aSmall, Color(220, 220, 220), DS_ALIGN_CENTER);
    }

    // Tabs: Zombies / Hazards above the bar, Plants / Upgrades / Items under the seed bank
    for (int t = 0; t < static_cast<int>(NUM_ZOMBIE_TABS) + static_cast<int>(NUM_PLANT_TABS); t++)
    {
        bool aPlantTab = t >= NUM_ZOMBIE_TABS;
        int aTab = aPlantTab ? t - NUM_ZOMBIE_TABS : t;
        Rect aRect = aPlantTab ? PlantTabRect(theBoard, aTab) : ZombieTabRect(aTab);
        bool aOn = (aPlantTab ? gSandbox.mPlantTab : gSandbox.mZombieTab) == aTab;
        DrawButtonBox(&aG, aRect.mX, aRect.mY, aRect.mWidth, aRect.mHeight, aOn,
            aOn ? Color(255, 240, 120) : (aPlantTab ? Color(70, 100, 60) : Color(100, 120, 90)));
        PvzpDrawString(&aG, aPlantTab ? kPlantTabNames[aTab] : kZombieTabNames[aTab], aRect.mX + aRect.mWidth / 2, aRect.mY + 14,
            FONT_BRIANNETOD12, aOn ? Color(255, 240, 150) : Color(190, 190, 190), DS_ALIGN_CENTER);
    }

    // Zombie slots
    std::vector<int> aBar = ZombieBarEntries(gSandbox.mZombieTab);
    gSandbox.mZombieScroll = std::clamp(gSandbox.mZombieScroll, 0, ZombieScrollMax());
    for (int s = 0; s < NUM_SLOTS; s++)
    {
        int aBarIndex = gSandbox.mZombieScroll + s;
        if (aBarIndex >= static_cast<int>(aBar.size()))
            break;
        int aType = aBar[aBarIndex];

        int aSlotX = SLOTS_X + s * SLOT_W;
        bool aHeld = gSandbox.mHeldZombie == aType;
        DrawButtonBox(&aG, aSlotX, BAR_Y + 1, SLOT_W - 2, BAR_H - 4, aHeld, aHeld ? Color(255, 240, 120) : Color(100, 120, 90));

        Graphics aSlotG(aG);
        aSlotG.ClipRect(aSlotX + 1, BAR_Y + 2, SLOT_W - 4, BAR_H - 6);
        if (EntryLocked(aApp, aType))
        {
            aSlotG.SetColor(Color(0, 0, 0, 140));
            aSlotG.FillRect(aSlotX + 1, BAR_Y + 2, SLOT_W - 4, BAR_H - 6);
            PvzpDrawString(&aSlotG, "?", aSlotX + (SLOT_W - 2) / 2, BAR_Y + 32, FONT_HOUSEOFTERROR28, Color(160, 160, 160), DS_ALIGN_CENTER);
            continue;
        }
        if (aType >= OBJ_GRAVESTONE)
        {
            DrawObjectIcon(&aSlotG, aApp, aType, static_cast<float>(aSlotX + 1), static_cast<float>(BAR_Y + 1), 46.0f);
            // Small label so longer names like AMBUSH fit inside the slot
            _Font* aLabelFont = FONT_PICO129 ? FONT_PICO129 : FONT_BRIANNETOD12;
            PvzpDrawString(&aSlotG, ObjectLabel(aType), aSlotX + (SLOT_W - 2) / 2, BAR_Y + 43, aLabelFont, Color(255, 255, 255), DS_ALIGN_CENTER);
            continue;
        }
        float aScale = 0.3f;
        float aOffX = -6.0f, aOffY = -10.0f;
        if (aType == ZombieType::ZOMBIE_BOSS)
        {
            aScale = 0.16f;
            aOffX = -2.0f;
            aOffY = -2.0f;
        }
        else if (aType == ZombieType::ZOMBIE_GARGANTUAR || aType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR || aType == ZombieType::ZOMBIE_ZAMBONI || aType == ZombieType::ZOMBIE_CATAPULT)
        {
            aScale = 0.22f;
            aOffX = -2.0f;
            aOffY = -4.0f;
        }
        aSlotG.mScaleX = aScale;
        aSlotG.mScaleY = aScale;
        aApp->mReanimatorCache->DrawCachedZombie(&aSlotG, aSlotX + aOffX, BAR_Y + aOffY, static_cast<ZombieType>(aType));

        // Zombotany heads are separate animations the icon cache leaves out, so draw the plant head on top
        SeedType aHeadSeed = SeedType::SEED_NONE;
        switch (aType)
        {
        case ZombieType::ZOMBIE_PEA_HEAD:      aHeadSeed = SeedType::SEED_PEASHOOTER; break;
        case ZombieType::ZOMBIE_WALLNUT_HEAD:  aHeadSeed = SeedType::SEED_WALLNUT;    break;
        case ZombieType::ZOMBIE_JALAPENO_HEAD: aHeadSeed = SeedType::SEED_JALAPENO;   break;
        case ZombieType::ZOMBIE_GATLING_HEAD:  aHeadSeed = SeedType::SEED_GATLINGPEA; break;
        case ZombieType::ZOMBIE_SQUASH_HEAD:   aHeadSeed = SeedType::SEED_SQUASH;     break;
        case ZombieType::ZOMBIE_TALLNUT_HEAD:  aHeadSeed = SeedType::SEED_TALLNUT;    break;
        default: break;
        }
        if (aHeadSeed != SeedType::SEED_NONE)
        {
            Graphics aHeadG(aSlotG);
            aHeadG.mScaleX = -0.24f;   // mirrored: zombies face left
            aHeadG.mScaleY = 0.24f;
            aApp->mReanimatorCache->DrawCachedPlant(&aHeadG, aSlotX + 6.0f + 0.24f * 80.0f, BAR_Y - 2.0f, aHeadSeed, DrawVariation::VARIATION_NORMAL);
        }
    }

    // Rake and vase packets at the end of the plants
    for (int aObj = OBJ_RAKE; aObj < OBJ_RAKE + SANDBOX_NUM_EXTRAS; aObj++)
    {
        int aIndex = ExtraPacketIndex(theBoard, aObj);
        if (aIndex < 0)
            continue;
        Rect aRect = RakePacketRect(theBoard, aIndex);
        Graphics aPacketG(aG);
        aPacketG.DrawImageCel(IMAGE_SEEDS, aRect.mX, aRect.mY, 0);
        if (gSandbox.mHeldZombie == aObj)
        {
            aPacketG.SetColor(Color(0, 0, 0, 120));
            aPacketG.FillRect(aRect);
        }
        DrawObjectIcon(&aPacketG, aApp, aObj, static_cast<float>(aRect.mX + 4), static_cast<float>(aRect.mY + 8), 42.0f);
        _Font* aLabelFont = FONT_PICO129 ? FONT_PICO129 : FONT_BRIANNETOD12;
        PvzpDrawString(&aPacketG, ObjectLabel(aObj), aRect.mX + aRect.mWidth / 2, aRect.mY + 64, aLabelFont, Color(0, 0, 0), DS_ALIGN_CENTER);
    }

    // Label
    bool aEditor = CustomMaps_EditorActive();   // PvZ 1.5
    PvzpDrawString(&aG, aEditor ? "MAP EDITOR" : "SANDBOX", 752, BAR_Y + 18, FONT_BRIANNETOD12, Color(255, 236, 90), DS_ALIGN_CENTER);
    PvzpDrawString(&aG, gSandboxMapNames[gSandbox.mMap % SANDBOX_NUM_MAPS], 752, BAR_Y + 32, FONT_BRIANNETOD12, Color(255, 255, 255), DS_ALIGN_CENTER);
    PvzpDrawString(&aG, aEditor ? "SETTINGS: lawn" : "Shift+F5", 752, BAR_Y + 45, FONT_BRIANNETOD12, Color(180, 180, 180), DS_ALIGN_CENTER);

    // Modifier menu pops up above its button
    if (gSandbox.mStatusMenuOpen != MENU_NONE)
    {
        int aWhich = gSandbox.mStatusMenuOpen;
        bool aPlant = aWhich == MENU_PLANT;
        bool* aFlags = aPlant ? gSandbox.mPlantStatus : gSandbox.mStatus;
        Rect aMenu = StatusMenuRect(aWhich);
        aG.SetColor(Color(20, 30, 40, 225));
        aG.FillRect(aMenu);
        aG.SetColor(aPlant ? Color(130, 230, 90) : Color(110, 200, 255));
        aG.DrawRect(aMenu.mX, aMenu.mY, aMenu.mWidth - 1, aMenu.mHeight - 1);
        PvzpDrawString(&aG, aPlant ? "PLANT MODIFIERS (new plants)" : "ZOMBIE MODIFIERS (new zombies)", aMenu.mX + aMenu.mWidth / 2, aMenu.mY + 19,
            FONT_BRIANNETOD12, aPlant ? Color(190, 250, 160) : Color(170, 230, 255), DS_ALIGN_CENTER);
        int aMouseX = aApp->mWidgetManager->mLastMouseX - theBoard->mX;
        int aMouseY = aApp->mWidgetManager->mLastMouseY - theBoard->mY;
        for (int i = 0; i < MenuRows(aWhich); i++)
        {
            Rect aRow = StatusRowRect(aWhich, i);
            if (aRow.Contains(aMouseX, aMouseY))
            {
                aG.SetColor(Color(60, 90, 120, 200));
                aG.FillRect(aRow);
            }
            Rect aBox(aRow.mX + 4, aRow.mY + 4, 14, 14);
            aG.SetColor(Color(200, 220, 240));
            aG.DrawRect(aBox.mX, aBox.mY, aBox.mWidth - 1, aBox.mHeight - 1);
            if (aFlags[i])
            {
                aG.SetColor(Color(120, 230, 120));
                aG.FillRect(aBox.mX + 3, aBox.mY + 3, aBox.mWidth - 6, aBox.mHeight - 6);
            }
            PvzpDrawString(&aG, MenuName(aWhich, i), aRow.mX + 24, aRow.mY + 16, FONT_BRIANNETOD12,
                aFlags[i] ? Color(255, 255, 255) : Color(170, 180, 190), DS_ALIGN_LEFT);
        }
    }

    // Held zombie follows the mouse
    if (gSandbox.mHeldZombie >= 0)
    {
        int aMouseX = aApp->mWidgetManager->mLastMouseX - theBoard->mX;
        int aMouseY = aApp->mWidgetManager->mLastMouseY - theBoard->mY;
        if (aMouseY < BAR_Y - 2 && IsTileObject(gSandbox.mHeldZombie))
        {
            // PvZ 1.5 tiles: outline the tile under the mouse, small icon at the cursor
            Graphics aHeldG(*g);
            int aCol = theBoard->PixelToGridX(aMouseX, aMouseY), aRow = theBoard->PixelToGridY(aMouseX, aMouseY);
            if (aCol >= 0 && aRow >= 0 && aMouseY >= 80)
            {
                int aTileH = (theBoard->StageHasPool() || theBoard->StageHasRoof()) ? 85 : 100;
                int aTX = theBoard->GridToPixelX(aCol, aRow), aTY = theBoard->GridToPixelY(aCol, aRow);
                aHeldG.SetColor(gSandbox.mHeldZombie == OBJ_TILE_FIRST + TILE_TOOL_DELETE ? Color(255, 90, 80, 220) : Color(255, 240, 120, 220));
                aHeldG.DrawRect(aTX, aTY, 79, aTileH - 1);
                aHeldG.DrawRect(aTX + 1, aTY + 1, 77, aTileH - 3);
            }
            DrawObjectIcon(&aHeldG, aApp, gSandbox.mHeldZombie, static_cast<float>(aMouseX + 6), static_cast<float>(aMouseY + 6), 34.0f);
        }
        else if (aMouseY < BAR_Y - 2 && gSandbox.mHeldZombie >= OBJ_GRAVESTONE)
        {
            Graphics aHeldG(*g);
            DrawObjectIcon(&aHeldG, aApp, gSandbox.mHeldZombie, static_cast<float>(aMouseX - 35), static_cast<float>(aMouseY - 35), 70.0f);
        }
        else if (aMouseY < BAR_Y - 2)
        {
            Graphics aHeldG(*g);
            aHeldG.SetColorizeImages(true);
            aHeldG.SetColor(gSandbox.mHypno ? Color(255, 140, 255, 170) : Color(255, 255, 255, 170));
            aHeldG.mScaleX = gSandbox.mBackward != gSandbox.mHypno ? -0.6f : 0.6f;
            aHeldG.mScaleY = 0.6f;
            float aDrawX = aHeldG.mScaleX < 0 ? aMouseX + 50.0f : aMouseX - 50.0f;
            aApp->mReanimatorCache->DrawCachedZombie(&aHeldG, aDrawX, aMouseY - 70.0f, static_cast<ZombieType>(gSandbox.mHeldZombie));
        }
    }

    Cheats_DrawFlexText(g, aApp, 795, BAR_Y - 6);

    // Tooltips: above the bottom bar, below the seed bank (like the plant packets)
    int aHoverX = aApp->mWidgetManager->mLastMouseX - theBoard->mX;
    int aHoverY = aApp->mWidgetManager->mLastMouseY - theBoard->mY;
    if (aHoverY >= BAR_Y - 2 && aHoverY < BAR_Y + BAR_H)
    {
        if (aHoverX >= ARROW1_X && aHoverX < ARROW1_X + ARROW_W)
        {
            DrawSandboxTooltip(g, ARROW1_X + ARROW_W / 2, BAR_Y - 4, true, gSandbox.mBackward ? "Plants and zombies face backward" : "Plants and zombies face forward", "CLICK TO FLIP");
        }
        else if (aHoverX >= ARROW2_X && aHoverX < ARROW2_X + ARROW_W)
        {
            DrawSandboxTooltip(g, ARROW2_X + ARROW_W / 2, BAR_Y - 4, true, gSandbox.mHypno ? "Plants and zombies: hypnotized" : "Plants and zombies: normal", "CLICK TO SWITCH");
        }
        else if (aHoverX >= STATUS_X && aHoverX < STATUS_X + ARROW_W && gSandbox.mStatusMenuOpen == MENU_NONE)
        {
            DrawSandboxTooltip(g, STATUS_X + ARROW_W / 2, BAR_Y - 4, true, "Zombie modifiers", "FOR ZOMBIES YOU PLACE");
        }
        else if (aHoverX >= PLANT_STATUS_X && aHoverX < PLANT_STATUS_X + ARROW_W && gSandbox.mStatusMenuOpen == MENU_NONE)
        {
            DrawSandboxTooltip(g, PLANT_STATUS_X + ARROW_W / 2, BAR_Y - 4, true, "Plant modifiers", "FOR PLANTS YOU PLACE");
        }
        else if (aHoverX >= SLOTS_X && aHoverX < SLOTS_X + NUM_SLOTS * SLOT_W)
        {
            int aSlot = (aHoverX - SLOTS_X) / SLOT_W;
            int aBarIndex = gSandbox.mZombieScroll + aSlot;
            if (aBarIndex < static_cast<int>(aBar.size()))
            {
                int aEntry = aBar[aBarIndex];
                bool aIsZombie = aEntry < static_cast<int>(ZombieType::NUM_ZOMBIE_TYPES) || aEntry == OBJ_AMBUSH || aEntry == OBJ_BULLY || aEntry == OBJ_CONE_10 || aEntry == OBJ_BUCKET_20 ||
                    (IsAirEntry(aEntry) && aEntry != OBJ_DARK_DRAGON);
                std::string aNote = aIsZombie && aEntry != ZombieType::ZOMBIE_BOSS ? SpawnNote() : "";
                if (EntryLocked(theBoard->mApp, aEntry))
                    DrawSandboxTooltip(g, SLOTS_X + aSlot * SLOT_W + (SLOT_W - 2) / 2, BAR_Y - 4, true, "???",
                        aEntry == OBJ_DARK_DRAGON ? "BEAT SKY 5 TO UNLOCK" : aEntry == OBJ_MECHASAUR ? "BEAT JURASSIC MARSH 5 TO UNLOCK" : aEntry == OBJ_OX_ZOMBOSS ? "BEAT GREAT WALL 5 TO UNLOCK" :
                        aEntry == OBJ_BULLY ? "MEET ONE IN DINO MARSH TO UNLOCK" : aEntry == OBJ_BRONTO_STOMP ? "SEE IT IN JURASSIC MARSH 5 TO UNLOCK" :
                        IsDinoEntry(aEntry) ? "SEE IT IN DINO MARSH TO UNLOCK" : "MEET IT IN EXTRA LEVELS TO UNLOCK");
                else
                    DrawSandboxTooltip(g, SLOTS_X + aSlot * SLOT_W + (SLOT_W - 2) / 2, BAR_Y - 4, true, BarEntryName(aEntry), aNote);
            }
        }
    }
    else
    {
        for (int aObj = OBJ_RAKE; aObj < OBJ_RAKE + SANDBOX_NUM_EXTRAS; aObj++)
        {
            int aIndex = ExtraPacketIndex(theBoard, aObj);
            if (aIndex >= 0 && RakePacketRect(theBoard, aIndex).Contains(aHoverX, aHoverY))
            {
                Rect aRect = RakePacketRect(theBoard, aIndex);
                DrawSandboxTooltip(g, aRect.mX + aRect.mWidth / 2, aRect.mY + aRect.mHeight + 2, false, BarEntryName(aObj),
                    IsTileObject(aObj) ? SandboxTiles_ToolNote(aObj - OBJ_TILE_FIRST) : aObj == OBJ_RAKE ? "" : "CLICK A VASE ON THE LAWN TO BREAK IT");
            }
        }
    }
}

// ---- Input ---------------------------------------------------------------------------

static void SpawnZombie(Board* theBoard, ZombieType theType, int theRow, int theX)
{
    if (theType == ZombieType::ZOMBIE_BOSS)
    {
        for (Zombie* aZombie : theBoard->mZombies)
        {
            if (!aZombie->mDead && aZombie->mZombieType == ZombieType::ZOMBIE_BOSS)
                return;  // one Zomboss at a time
        }
        theRow = 0;
    }

    Zombie* aZombie = theBoard->AddZombieInRow(theType, theRow, Zombie::ZOMBIE_WAVE_DEBUG);
    if (aZombie == nullptr)
        return;

    if (theType != ZombieType::ZOMBIE_BOSS && theType != ZombieType::ZOMBIE_BUNGEE && theType != ZombieType::ZOMBIE_BOBSLED)
    {
        aZombie->mPosX = std::clamp(static_cast<float>(theX - 60), -40.0f, 760.0f);
        aZombie->mX = static_cast<int>(aZombie->mPosX);
    }

    if (theType == ZombieType::ZOMBIE_BOSS)
        return;  // Dr. Zomboss can't be hypnotized or turned around (his robot only works facing the house)
    ApplySpawnToggles(aZombie);
}

// PvZ 1.5 air zombies from the Sandbox bar
static void SpawnAirZombie(Board* theBoard, int theEntry, int theRow, int theX)
{
    if (theEntry == OBJ_DARK_DRAGON)
    {
        for (Zombie* aZombie : theBoard->mZombies)
        {
            if (!aZombie->mDead && aZombie->mSkyDragon)
                return;   // one dragon at a time
        }
        if (Zombie* aDragon = theBoard->AddZombieInRow(ZombieType::ZOMBIE_NORMAL, 2, Zombie::ZOMBIE_WAVE_DEBUG))
            SkyCity_MakeDragon(aDragon);
        return;
    }
    ZombieType aType = theEntry == OBJ_IMP_ATTACKER ? ZombieType::ZOMBIE_IMP : ZombieType::ZOMBIE_NORMAL;
    Zombie* aZombie = theBoard->AddZombieInRow(aType, theRow, Zombie::ZOMBIE_WAVE_DEBUG);
    if (aZombie == nullptr)
        return;
    aZombie->mPosX = std::clamp(static_cast<float>(theX - 60), -40.0f, 760.0f);
    aZombie->mX = static_cast<int>(aZombie->mPosX);
    aZombie->mSkyCloakHP = 0;
    if (theEntry == OBJ_CLOAK_ZOMBIE)
        SkyCity_MakeCloak(aZombie);
    else if (theEntry == OBJ_IMP_ATTACKER)
        SkyCity_MakeAttacker(aZombie);
    else
    {
        aZombie->mSandboxJetpack = true;
        SkyCity_MakeCarrier(aZombie);
    }
    if (!aZombie->mIsEating && aZombie->mZombiePhase == ZombiePhase::PHASE_ZOMBIE_NORMAL)
        aZombie->StartWalkAnim(0);   // hover instead of walk
    ApplySpawnToggles(aZombie);
}

static void ApplySpawnToggles(Zombie* theZombie)
{
    if (gSandbox.mStatus[STATUS_TINY] && theZombie->mScaleZombie >= 1.0f)
    {
        theZombie->mScaleZombie = 0.5f;
        theZombie->mBodyHealth /= 4;    theZombie->mBodyMaxHealth /= 4;
        theZombie->mHelmHealth /= 4;    theZombie->mHelmMaxHealth /= 4;
        theZombie->mShieldHealth /= 4;  theZombie->mShieldMaxHealth /= 4;
        theZombie->mFlyingHealth /= 4;  theZombie->mFlyingMaxHealth /= 4;
    }
    if (gSandbox.mStatus[STATUS_DOUBLE_HP])
    {
        theZombie->mBodyHealth *= 2;    theZombie->mBodyMaxHealth *= 2;
        theZombie->mHelmHealth *= 2;    theZombie->mHelmMaxHealth *= 2;
        theZombie->mShieldHealth *= 2;  theZombie->mShieldMaxHealth *= 2;
        theZombie->mFlyingHealth *= 2;  theZombie->mFlyingMaxHealth *= 2;
    }
    if (gSandbox.mStatus[STATUS_INVISIBLE])
        theZombie->mSandboxInvisible = true;
    if (gSandbox.mStatus[STATUS_JETPACK] && !theZombie->mSandboxJetpack)
    {
        theZombie->mSandboxJetpack = true;
        if (!theZombie->mIsEating && theZombie->mZombiePhase == ZombiePhase::PHASE_ZOMBIE_NORMAL)
            theZombie->StartWalkAnim(0);   // hover instead of walk
    }
    if (gSandbox.mStatus[STATUS_PLANT_FOOD])
        theZombie->mHasPlantFood = true;
    if (gSandbox.mHypno)
        theZombie->StartMindControlled();
    if (gSandbox.mBackward)
        theZombie->mSandboxFlip = true;
    if (gSandbox.mStatus[STATUS_BUTTERED])
        theZombie->ApplyButter();
    if (gSandbox.mStatus[STATUS_FROZEN])
        theZombie->HitIceTrap();
    else if (gSandbox.mStatus[STATUS_CHILLED])
        theZombie->ApplyChill(false);
}

bool Cheats_BoardMouseDown(Board* theBoard, int x, int y, int theClickCount)
{
    if (CustomMaps_EditorMouseDown(theBoard, x, y, theClickCount))
        return true;   // PvZ 1.5: the Map Editor's buttons and panels
    if (ClickLevels(theBoard, x, y, theClickCount))
        return true;   // v2.36: the LEVELS panel
    if (ClickWeatherButton(theBoard, x, y, theClickCount))
        return true;   // v2.19
    if (Blizzard_MouseDown(theBoard, x, y, theClickCount))
        return true;   // v2.20: shovel snow away by hand
    if (SandboxTiles_MouseDown(theBoard, x, y, theClickCount))
        return true;   // v2.53: grab a Dave's plant
    if (theClickCount > 0 && ClickSpeedButton(theBoard, x, y))
        return true;
    if (!gSandbox.mActive)
    {
        if (theClickCount > 0 && CanSkipWave(theBoard) && x >= SKIP_X && x < SKIP_X + SKIP_W && y >= SKIP_Y && y < SKIP_Y + SKIP_H)
        {
            SkipWave(theBoard);
            return true;
        }
        return false;
    }

    LawnApp* aApp = theBoard->mApp;

    // PvZ 1.5 tabs
    if (theClickCount > 0)
    {
        for (int t = 0; t < NUM_ZOMBIE_TABS; t++)
        {
            if (!ZombieTabRect(t).Contains(x, y))
                continue;
            if (gSandbox.mZombieTab != t)
            {
                gSandbox.mZombieTab = t;
                gSandbox.mZombieScroll = 0;
                if (gSandbox.mHeldZombie >= 0 && gSandbox.mHeldZombie < OBJ_RAKE)
                    gSandbox.mHeldZombie = -1;
                aApp->PlaySample(SOUND_TAP);
            }
            return true;
        }
        for (int t = 0; t < NUM_PLANT_TABS; t++)
        {
            if (!PlantTabRect(theBoard, t).Contains(x, y))
                continue;
            if (gSandbox.mPlantTab != t)
            {
                gSandbox.mPlantTab = t;
                gSandbox.mPlantScroll = 0;
                if (theBoard->mCursorObject->mCursorType == CursorType::CURSOR_TYPE_PLANT_FROM_BANK)
                    theBoard->ClearCursor();
                if (gSandbox.mHeldZombie >= OBJ_RAKE)
                    gSandbox.mHeldZombie = -1;
                FillSeedBank(theBoard);
                aApp->PlaySample(SOUND_TAP);
            }
            return true;
        }
    }

    // The rake and vase packets in the seed bank
    for (int aObj = OBJ_RAKE; aObj < OBJ_RAKE + SANDBOX_NUM_EXTRAS; aObj++)
    {
        int aIndex = ExtraPacketIndex(theBoard, aObj);
        if (aIndex >= 0 && theClickCount > 0 && RakePacketRect(theBoard, aIndex).Contains(x, y))
        {
            gSandbox.mHeldZombie = (gSandbox.mHeldZombie == aObj) ? -1 : aObj;
            theBoard->ClearCursor();
            aApp->PlaySample(SOUND_SEEDLIFT);
            return true;
        }
    }

    // Clicking a vase on the lawn (with nothing held) breaks it open
    if (gSandbox.mHeldZombie < 0 && theClickCount > 0 && theBoard->mCursorObject->mCursorType == CursorType::CURSOR_TYPE_NORMAL)
    {
        GridItem* aVase = theBoard->GetScaryPotAt(theBoard->PixelToGridX(x, y), theBoard->PixelToGridY(x, y));
        if (aVase && y >= 90 && y < BAR_Y - 4)
        {
            OpenVase(theBoard, aVase);
            return true;
        }
    }

    // Modifier menu: tick boxes, anywhere else closes it
    if (gSandbox.mStatusMenuOpen != MENU_NONE && theClickCount > 0)
    {
        int aWhich = gSandbox.mStatusMenuOpen;
        for (int i = 0; i < MenuRows(aWhich); i++)
        {
            if (StatusRowRect(aWhich, i).Contains(x, y))
            {
                if (aWhich == MENU_PLANT)
                {
                    gSandbox.mPlantStatus[i] = !gSandbox.mPlantStatus[i];
                }
                else
                {
                    gSandbox.mStatus[i] = !gSandbox.mStatus[i];
                    if (i == STATUS_FROZEN && gSandbox.mStatus[i])
                        gSandbox.mStatus[STATUS_CHILLED] = false;
                    if (i == STATUS_CHILLED && gSandbox.mStatus[i])
                        gSandbox.mStatus[STATUS_FROZEN] = false;
                }
                aApp->PlaySample(SOUND_TAP);
                return true;
            }
        }
        int aButtonX = MenuButtonX(aWhich);
        bool aOnButton = y >= BAR_Y - 2 && y < BAR_Y + BAR_H && x >= aButtonX && x < aButtonX + ARROW_W;
        if (!aOnButton)
        {
            gSandbox.mStatusMenuOpen = MENU_NONE;
            if (StatusMenuRect(aWhich).Contains(x, y))
                return true;
        }
    }

    if (y >= BAR_Y - 2 && y < BAR_Y + BAR_H)
    {
        if (x >= STATUS_X && x < STATUS_X + ARROW_W)
        {
            gSandbox.mStatusMenuOpen = gSandbox.mStatusMenuOpen == MENU_ZOMBIE ? MENU_NONE : MENU_ZOMBIE;
            aApp->PlaySample(SOUND_TAP);
        }
        else if (x >= PLANT_STATUS_X && x < PLANT_STATUS_X + ARROW_W)
        {
            gSandbox.mStatusMenuOpen = gSandbox.mStatusMenuOpen == MENU_PLANT ? MENU_NONE : MENU_PLANT;
            aApp->PlaySample(SOUND_TAP);
        }
        else if (x >= ARROW1_X && x < ARROW1_X + ARROW_W)
        {
            gSandbox.mBackward = !gSandbox.mBackward;
            aApp->PlaySample(SOUND_TAP);
        }
        else if (x >= ARROW2_X && x < ARROW2_X + ARROW_W)
        {
            gSandbox.mHypno = !gSandbox.mHypno;
            aApp->PlaySample(gSandbox.mHypno ? SOUND_MINDCONTROLLED : SOUND_TAP);
        }
        else if (x >= SLOTS_X && x < SLOTS_X + NUM_SLOTS * SLOT_W)
        {
            std::vector<int> aBar = ZombieBarEntries(gSandbox.mZombieTab);
            int aBarIndex = gSandbox.mZombieScroll + (x - SLOTS_X) / SLOT_W;
            int aType = aBarIndex < static_cast<int>(aBar.size()) ? aBar[aBarIndex] : -1;
            if (aType >= 0 && EntryLocked(aApp, aType))
                aApp->PlaySample(SOUND_BUZZER);
            else if (aType >= 0)
            {
                gSandbox.mHeldZombie = (gSandbox.mHeldZombie == aType) ? -1 : aType;
                theBoard->ClearCursor();
                aApp->PlaySample(SOUND_SEEDLIFT);
            }
        }
        return true;  // the bar eats its clicks
    }

    if (gSandbox.mHeldZombie >= 0)
    {
        if (theClickCount < 0)
        {
            gSandbox.mHeldZombie = -1;  // right click drops the zombie
            return true;
        }
        if (y < 90)
        {
            gSandbox.mHeldZombie = -1;  // clicking the seed bank switches back to plants
            return false;
        }

        int aRow = theBoard->PixelToGridY(x, y);
        int aCol = theBoard->PixelToGridX(x, y);
        if (IsTileObject(gSandbox.mHeldZombie))   // PvZ 1.5: paint a tile (dragging keeps painting, see Cheats_UpdateBoard)
        {
            SandboxTiles_NewStroke();   // v2.21: a new click adds another snow layer
            if (aCol >= 0 && aRow >= 0)
                SandboxTiles_Apply(theBoard, aCol, aRow, gSandbox.mHeldZombie - OBJ_TILE_FIRST);
            return true;
        }
        if (aRow < 0 || aRow >= MAX_GRID_SIZE_Y || !theBoard->RowCanHaveZombies(aRow))
            return true;

        switch (gSandbox.mHeldZombie)
        {
        case OBJ_GRAVESTONE: if (aCol >= 0) PlaceGraveStone(theBoard, aCol, aRow); break;
        case OBJ_AMBUSH:     if (aCol >= 0) SpawnAmbush(theBoard, aCol, aRow);     break;
        case OBJ_CAMPER_VAN: if (aCol >= 0) SpawnVan(theBoard, aCol, aRow);        break;
        case OBJ_FIREBALL:   SpawnBall(theBoard, x, aRow, true);                   break;
        case OBJ_ICEBALL:    SpawnBall(theBoard, x, aRow, false);                  break;
        case OBJ_RAKE:       if (aCol >= 0) PlaceRake(theBoard, aCol, aRow);       break;
        case OBJ_VASE:
        case OBJ_PLANT_VASE:
        case OBJ_ZOMBIE_VASE: if (aCol >= 0) PlaceVase(theBoard, aCol, aRow, gSandbox.mHeldZombie); break;
        case OBJ_LADDER:     if (aCol >= 0) PlaceLadder(theBoard, aCol, aRow);     break;
        case OBJ_CLOAK_ZOMBIE:
        case OBJ_IMP_ATTACKER:
        case OBJ_IMP_CARRIER:
        case OBJ_DARK_DRAGON:
            SpawnAirZombie(theBoard, gSandbox.mHeldZombie, aRow, x);
            aApp->PlaySample(SOUND_PLANT);
            break;
        case OBJ_DINO_RAPTOR: case OBJ_DINO_RAPTOR + 1: case OBJ_DINO_RAPTOR + 2: case OBJ_DINO_RAPTOR + 3: case OBJ_DINO_LAST:
            DinoMarsh_SandboxSpawn(theBoard, gSandbox.mHeldZombie - OBJ_DINO_RAPTOR, aRow, x);
            break;
        case OBJ_BULLY:
        {
            Zombie* aBully = theBoard->AddZombieInRow(ZombieType::ZOMBIE_NORMAL, aRow, Zombie::ZOMBIE_WAVE_DEBUG);
            if (aBully)
            {
                aBully->mPosX = std::clamp(static_cast<float>(x - 60), -40.0f, 760.0f);
                aBully->mX = static_cast<int>(aBully->mPosX);
                DinoMarsh_MakeBully(aBully);
                ApplySpawnToggles(aBully);
            }
            aApp->PlaySample(SOUND_PLANT);
            break;
        }
        case OBJ_CONE_10:     // v2.65
        case OBJ_BUCKET_20:
        {
            Zombie* aStack = theBoard->AddZombieInRow(gSandbox.mHeldZombie == OBJ_CONE_10 ? ZombieType::ZOMBIE_TRAFFIC_CONE : ZombieType::ZOMBIE_PAIL, aRow, Zombie::ZOMBIE_WAVE_DEBUG);
            if (aStack)
            {
                aStack->mPosX = std::clamp(static_cast<float>(x - 60), -40.0f, 760.0f);
                aStack->mX = static_cast<int>(aStack->mPosX);
                MakeAprilStack(aStack);
                ApplySpawnToggles(aStack);
            }
            aApp->PlaySample(SOUND_PLANT);
            break;
        }
        case OBJ_OX_ZOMBOSS:
        {
            bool aHasBoss = false;
            for (Zombie* aZombie : theBoard->mZombies)
                if (!aZombie->mDead && aZombie->mZombieType == ZombieType::ZOMBIE_BOSS)
                    aHasBoss = true;   // one Zomboss at a time
            if (!aHasBoss)
            {
                if (Zombie* aBoss = theBoard->AddZombieInRow(ZombieType::ZOMBIE_BOSS, 0, Zombie::ZOMBIE_WAVE_DEBUG))
                {
                    aBoss->mJurassicBully = true;   // (on Dr. Zomboss this marks the Ox-Demon King look)
                    Cheats_GreatWallBossLook(aBoss);
                }
            }
            aApp->PlaySample(SOUND_PLANT);
            break;
        }
        case OBJ_MECHASAUR:
        {
            bool aHasBoss = false;
            for (Zombie* aZombie : theBoard->mZombies)
                if (!aZombie->mDead && aZombie->mSkyDragon)
                    aHasBoss = true;   // one boss at a time
            if (!aHasBoss)
            {
                if (Zombie* aMech = theBoard->AddZombieInRow(ZombieType::ZOMBIE_NORMAL, 2, Zombie::ZOMBIE_WAVE_DEBUG))
                    SkyCity_MakeMechasaur(aMech);
            }
            aApp->PlaySample(SOUND_PLANT);
            break;
        }
        case OBJ_BRONTO_STOMP:
            if (aCol >= 0)
                DinoMarsh_SandboxStomp(theBoard, aCol, aRow);
            break;
        default:
            SpawnZombie(theBoard, static_cast<ZombieType>(gSandbox.mHeldZombie), aRow, x);
            aApp->PlaySample(SOUND_PLANT);
            break;
        }
        return true;
    }

    return false;
}

void Cheats_BoardMouseWheel(Board* theBoard, int theDelta)
{
    if (CustomMaps_EditorWheel(theBoard, theDelta))
        return;   // PvZ 1.5
    if (!gSandbox.mActive || theDelta == 0)
        return;

    int aStep = theDelta > 0 ? -1 : 1;
    int aMouseY = theBoard->mApp->mWidgetManager->mLastMouseY - theBoard->mY;
    if (aMouseY >= BAR_Y - 2)
    {
        gSandbox.mZombieScroll = std::clamp(gSandbox.mZombieScroll + aStep, 0, ZombieScrollMax());
    }
    else
    {
        int aOld = gSandbox.mPlantScroll;
        gSandbox.mPlantScroll = std::clamp(gSandbox.mPlantScroll + aStep, 0, PlantScrollMax(theBoard));
        if (aOld != gSandbox.mPlantScroll)
        {
            if (theBoard->mCursorObject->mCursorType == CursorType::CURSOR_TYPE_PLANT_FROM_BANK)
                theBoard->ClearCursor();
            FillSeedBank(theBoard);
        }
    }
}

bool Cheats_BoardKeyDown(Board* theBoard, KeyCode theKey)
{
    if (CustomMaps_EditorKeyDown(theBoard, theKey))
        return true;   // PvZ 1.5: a Map Editor panel is open
    if (!gSandbox.mActive)
        return false;

    LawnApp* aApp = theBoard->mApp;
    bool aShift = aApp->mWidgetManager->mKeyDown[KeyCode::KEYCODE_SHIFT];
    if (aShift && theKey == KeyCode::KEYCODE_F1) { SpawnRandomWave(theBoard); return true; }
    if (aShift && theKey == KeyCode::KEYCODE_F2) { ClearLawn(theBoard);       return true; }
    if (aShift && theKey == KeyCode::KEYCODE_F3) { ClearPlants(theBoard);     return true; }
    if (aShift && theKey == KeyCode::KEYCODE_F4) { ClearZombies(theBoard);    return true; }
    if (theKey == KeyCode::KEYCODE_F6 && aShift && !CustomMaps_EditorActive())
    {
        gSandboxFrozen = !gSandboxFrozen;   // v2.19: freeze / unfreeze the lawn
        CustomMaps_ClearFrozen();
        aApp->PlaySample(gSandboxFrozen ? SOUND_FROZEN : SOUND_TAP);
        return true;
    }
    if (theKey == KeyCode::KEYCODE_F5 && aShift && CustomMaps_EditorActive())
    {
        CustomMaps_Capture(theBoard, CustomMaps_EditMap());   // PvZ 1.5: keep the map on the next lawn
        Cheats_EditorChangeLawn(aApp, 1);
        return true;
    }
    if (theKey == KeyCode::KEYCODE_F5 && aShift)
    {
        gSandbox.mMap = NextSandboxMap(aApp, gSandbox.mMap % SANDBOX_NUM_MAPS);
        if (gSandbox.mMap == SANDBOX_SNOW_ROOF_MAP && gSandboxWeather == WEATHER_CLEAR)
            gSandboxWeather = WEATHER_SNOW;   // v2.36: it's snowing on the Snow Roof
        gSandbox.mPendingStart = true;   // rebuilt next frame on the new map
        return true;
    }
    if (theKey == KeyCode::KEYCODE_ESCAPE && gSandbox.mHeldZombie >= 0)
    {
        gSandbox.mHeldZombie = -1;
        return true;
    }
    return false;
}

// ---- Plants ----------------------------------------------------------------------------

static bool IsNeutralPlant(Plant* thePlant)
{
    // Lily pads and pots just hold other plants; they don't take sides
    return thePlant->mSeedType == SeedType::SEED_LILYPAD || thePlant->mSeedType == SeedType::SEED_FLOWERPOT;
}

void Cheats_OnPlantAdded(Board* theBoard, Plant* thePlant)
{
    if (!gSandbox.mActive || thePlant == nullptr || IsNeutralPlant(thePlant))
        return;
    thePlant->mSandboxBackward = gSandbox.mBackward;
    thePlant->mSandboxHypno = gSandbox.mHypno;
    thePlant->mSandboxCardboard = gSandbox.mPlantStatus[PSTATUS_CARDBOARD];
    if (gSandbox.mPlantStatus[PSTATUS_BOWLING] && !Family_IsMint(thePlant->mSeedType))
    {
        thePlant->mSandboxBowling = true;
        thePlant->mRenderOrder = thePlant->CalcRenderOrder();
        Reanimation* aBody = theBoard->mApp->ReanimationTryToGet(thePlant->mBodyReanimID);
        if (aBody && aBody->TrackExists("_ground"))
        {
            aBody->SetFramesForLayer("_ground");
            aBody->mAnimRate = RandRangeFloat(12.0f, 18.0f);
        }
        theBoard->mApp->PlaySample(SOUND_BOWLING);
    }
}

// Mirror: the zombie worth what you just spent
void Cheats_MirrorPlant(Board* theBoard, SeedType theSeedType, SeedType theImitaterType, int theRow)
{
    SkyOnPlant(theBoard, theSeedType);
    if (gChallenge.mType != CHALLENGE_MIRROR || theBoard->mApp->mGameScene != GameScenes::SCENE_PLAYING)
        return;
    if (theRow < 0 || theRow >= MAX_GRID_SIZE_Y || !theBoard->RowCanHaveZombies(theRow))
        return;

    int aCost = Plant::GetCost(theSeedType, theImitaterType);
    if (aCost <= 0)
        return;   // free plants are worth nothing

    ZombieType aType =
        aCost <= 50  ? ZombieType::ZOMBIE_IMP :
        aCost <= 100 ? ZombieType::ZOMBIE_NORMAL :
        aCost <= 125 ? ZombieType::ZOMBIE_TRAFFIC_CONE :
        aCost <= 150 ? ZombieType::ZOMBIE_POLEVAULTER :
        aCost <= 175 ? ZombieType::ZOMBIE_PAIL :
        aCost <= 200 ? ZombieType::ZOMBIE_DOOR :
        aCost <= 250 ? ZombieType::ZOMBIE_FOOTBALL :
        aCost <= 325 ? ZombieType::ZOMBIE_DANCER :
                       ZombieType::ZOMBIE_GARGANTUAR;

    if (theBoard->mPlantRow[theRow] == PlantRowType::PLANTROW_POOL)
    {
        // only swimmers in the water, closest in worth
        aType = aCost <= 100 ? ZombieType::ZOMBIE_NORMAL : aCost <= 150 ? ZombieType::ZOMBIE_TRAFFIC_CONE : ZombieType::ZOMBIE_PAIL;
    }
    else if (theBoard->StageHasRoof() && aType == ZombieType::ZOMBIE_DANCER)
    {
        aType = ZombieType::ZOMBIE_FOOTBALL;   // no dancing on the roof
    }

    theBoard->AddZombieInRow(aType, theRow, theBoard->mCurrentWave);
}

bool Cheats_PlantColumn()
{
    return (gSandbox.mActive && gSandbox.mPlantStatus[PSTATUS_COLUMN]) ||
        CustomMaps_Rule(GameMode::GAMEMODE_CHALLENGE_COLUMN);   // v2.69: a Column Like You See 'Em custom map
}

static bool CanShootPlants(SeedType theSeedType)
{
    switch (theSeedType)
    {
    case SeedType::SEED_PEASHOOTER:
    case SeedType::SEED_SKYSHOOTER:
    case SeedType::SEED_SNOWPEA:
    case SeedType::SEED_REPEATER:
    case SeedType::SEED_SPLITPEA:
    case SeedType::SEED_GATLINGPEA:
    case SeedType::SEED_LEFTPEATER:
    case SeedType::SEED_PUFFSHROOM:
    case SeedType::SEED_SCAREDYSHROOM:
    case SeedType::SEED_SEASHROOM:
    case SeedType::SEED_CACTUS:
    case SeedType::SEED_CABBAGEPULT:
    case SeedType::SEED_ICEBERG_LETTUCE:
    case SeedType::SEED_KERNELPULT:
    case SeedType::SEED_MELONPULT:
    case SeedType::SEED_WINTERMELON:
        return true;
    default:
        return false;
    }
}

static Plant* FindEnemyPlantInRect(Board* theBoard, int theRow, const Rect& theRect, bool theAttackerHypno, int theMinOverlap)
{
    Plant* aBest = nullptr;
    for (Plant* aPlant : theBoard->mPlants)
    {
        if (aPlant->mDead || aPlant->mSquished || aPlant->mRow != theRow)
            continue;
        if (aPlant->mSandboxHypno == theAttackerHypno || IsNeutralPlant(aPlant) || aPlant->NotOnGround())
            continue;
        if (GetRectOverlap(theRect, aPlant->GetPlantRect()) >= theMinOverlap)
        {
            aBest = aPlant;
            break;
        }
    }
    return aBest;
}

bool Cheats_ShovelGridItem(Board* theBoard, int x, int y)
{
    if (!gSandbox.mActive)
        return false;
    int aCol = theBoard->PixelToGridX(x, y);
    int aRow = theBoard->PixelToGridY(x, y);
    if (aCol < 0 || aRow < 0)
        return false;

    bool aDug = false;
    for (GridItem* aGridItem : theBoard->mGridItems)
    {
        if (aGridItem->mDead || aGridItem->mGridX != aCol || aGridItem->mGridY != aRow)
            continue;
        if (aGridItem->mGridItemType == GridItemType::GRIDITEM_GRAVESTONE || aGridItem->mGridItemType == GridItemType::GRIDITEM_CRATER ||
            aGridItem->mGridItemType == GridItemType::GRIDITEM_LADDER || aGridItem->mGridItemType == GridItemType::GRIDITEM_RAKE)
        {
            aGridItem->GridItemDie();
            aDug = true;
        }
    }
    return aDug;
}

Plant* Cheats_ChomperEnemyPlant(Plant* theChomper)
{
    if (!PvpActive())
        return nullptr;
    Rect aRect = theChomper->GetPlantAttackRect(PlantWeapon::WEAPON_PRIMARY);
    return FindEnemyPlantInRect(theChomper->mBoard, theChomper->mRow, aRect, theChomper->mSandboxHypno, 0);
}

bool Cheats_HasEnemyPlantTarget(Plant* thePlant, int theRow, PlantWeapon thePlantWeapon)
{
    if (!PvpActive() || !CanShootPlants(thePlant->mSeedType))
        return false;
    Rect aRect = thePlant->GetPlantAttackRect(thePlantWeapon);
    if (FindEnemyPlantInRect(thePlant->mBoard, theRow, aRect, thePlant->mSandboxHypno, 0) != nullptr)
        return true;
    if (gChallenge.mType == CHALLENGE_REBELLION)
    {
        // Nothing of theirs in this lane: shoot straight at their side
        for (Plant* aPlant : thePlant->mBoard->mPlants)
        {
            if (!aPlant->mDead && aPlant->mRow == theRow && aPlant->mSandboxHypno != thePlant->mSandboxHypno && !IsNeutralPlant(aPlant))
                return false;
        }
        return true;
    }
    return false;
}

void Cheats_OnFire(Plant* thePlant, Projectile* theProjectile)
{
    if (theProjectile)
        theProjectile->mShooterCol = thePlant->mPlantCol;   // Friendly Fire: don't hit the plant that fired
    if (!PvpActive() || theProjectile == nullptr || thePlant->mSeedType == SeedType::SEED_COBCANNON)
        return;

    bool aLobbed = theProjectile->mMotionType == ProjectileMotion::MOTION_LOBBED;
    if (thePlant->mSandboxBackward)
    {
        theProjectile->mPosX = 2.0f * thePlant->mX + 80.0f - theProjectile->mPosX - theProjectile->mWidth;
        if (!aLobbed && theProjectile->mMotionType != ProjectileMotion::MOTION_HOMING)
            theProjectile->mCheatReversed = true;
    }

    if (aLobbed)
    {
        Zombie* aZombie = thePlant->FindTargetZombie(theProjectile->mRow, PlantWeapon::WEAPON_PRIMARY);
        Plant* aEnemy = nullptr;
        if (aZombie == nullptr)
        {
            aEnemy = FindEnemyPlantInRect(thePlant->mBoard, theProjectile->mRow, thePlant->GetPlantAttackRect(PlantWeapon::WEAPON_PRIMARY), thePlant->mSandboxHypno, 0);
        }

        if (!thePlant->mSandboxBackward && aEnemy == nullptr)
            return;  // the normal lob already aimed at the zombie

        float aTargetX;
        if (aZombie)
            aTargetX = aZombie->ZombieTargetLeadX(50.0f);
        else if (aEnemy)
            aTargetX = aEnemy->mX + 40.0f;
        else
            aTargetX = thePlant->mSandboxBackward ? 40.0f : 740.0f;

        float aRangeX = aTargetX - theProjectile->mPosX - 30.0f;
        if (thePlant->mSandboxBackward)
            aRangeX = std::min(aRangeX, -40.0f);
        else
            aRangeX = std::max(aRangeX, 40.0f);
        theProjectile->mVelX = aRangeX / 120.0f;
    }
}

static bool BlocksShots(Plant* thePlant)
{
    switch (thePlant->mSeedType)
    {
    // low plants that shots fly over, and Torchwood (shots are meant to go through it)
    case SeedType::SEED_PUFFSHROOM:
    case SeedType::SEED_SUNSHROOM:
    case SeedType::SEED_POTATOMINE:
    case SeedType::SEED_SPIKEWEED:
    case SeedType::SEED_SPIKEROCK:
    case SeedType::SEED_LILYPAD:
    case SeedType::SEED_FLOWERPOT:
    case SeedType::SEED_GRAVEBUSTER:
    case SeedType::SEED_TANGLEKELP:
    case SeedType::SEED_SEASHROOM:
    case SeedType::SEED_TORCHWOOD:
        return false;
    default:
        return !thePlant->NotOnGround();
    }
}

static Plant* FriendlyFireTarget(Projectile* theProjectile)
{
    if (theProjectile->mShooterCol < 0 || theProjectile->mMotionType == ProjectileMotion::MOTION_LOBBED || theProjectile->mMotionType == ProjectileMotion::MOTION_HOMING)
        return nullptr;

    bool aGoingLeft = (theProjectile->mMotionType == ProjectileMotion::MOTION_BACKWARDS) != theProjectile->mCheatReversed;
    Rect aRect = theProjectile->GetProjectileRect();
    for (Plant* aPlant : theProjectile->mBoard->mPlants)
    {
        if (aPlant->mDead || aPlant->mSquished || aPlant->mRow != theProjectile->mRow || !BlocksShots(aPlant))
            continue;
        if (aGoingLeft ? aPlant->mPlantCol >= theProjectile->mShooterCol : aPlant->mPlantCol <= theProjectile->mShooterCol)
            continue;   // only plants in front of the shooter
        if (GetRectOverlap(aRect, aPlant->GetPlantRect()) > 8)
            return aPlant;
    }
    return nullptr;
}

Plant* Cheats_ProjectileEnemyPlant(Projectile* theProjectile)
{
    if (theProjectile->mProjectileType == ProjectileType::PROJECTILE_ZOMBIE_PEA ||
        theProjectile->mProjectileType == ProjectileType::PROJECTILE_BASKETBALL ||
        theProjectile->mProjectileType == ProjectileType::PROJECTILE_COBBIG)
        return nullptr;
    if (gChallenge.mType == CHALLENGE_FRIENDLY_FIRE)
        return FriendlyFireTarget(theProjectile);
    if (!PvpActive())
        return nullptr;
    if (theProjectile->mProjectileType == ProjectileType::PROJECTILE_ZOMBIE_PEA ||
        theProjectile->mProjectileType == ProjectileType::PROJECTILE_BASKETBALL ||
        theProjectile->mProjectileType == ProjectileType::PROJECTILE_COBBIG)
        return nullptr;

    bool aHypnoShot = (theProjectile->mDamageRangeFlags & (1 << static_cast<int>(DamageRangeFlags::DAMAGES_ONLY_MINDCONTROLLED))) != 0;
    return FindEnemyPlantInRect(theProjectile->mBoard, theProjectile->mRow, theProjectile->GetProjectileRect(), aHypnoShot, 8);
}

// PvZ 1.5: a knockback pea shoves an enemy (hypnotized or not) plant one tile back, with everything on its tile.
// With no room behind it (another plant, or the edge of the lawn) it's knocked right off the map.
static void KnockBackPlant(Projectile* theProjectile, Plant* thePlant)
{
    Board* aBoard = thePlant->mBoard;
    int aRow = thePlant->mRow, aCol = thePlant->mPlantCol;
    bool aGoingLeft = (theProjectile->mMotionType == ProjectileMotion::MOTION_BACKWARDS) != theProjectile->mCheatReversed;
    int aTo = aCol + (aGoingLeft ? -1 : 1);
    bool aRoom = aTo >= 0 && aTo < MAX_GRID_SIZE_X;
    if (aRoom)
    {
        for (Plant* aPlant : aBoard->mPlants)
            if (!aPlant->mDead && aPlant->mRow == aRow && aPlant->mPlantCol == aTo)
                aRoom = false;
    }
    if (aRoom && aBoard->GetGridItemAt(GridItemType::GRIDITEM_GRAVESTONE, aTo, aRow) != nullptr)
        aRoom = false;
    for (Plant* aPlant : aBoard->mPlants)
    {
        if (aPlant->mDead || aPlant->mRow != aRow || aPlant->mPlantCol != aCol)
            continue;
        if (!aRoom)
        {
            aBoard->mApp->AddPvzpParticle(aPlant->mX + 40, aPlant->mY + 60, static_cast<int>(RenderLayer::RENDER_LAYER_TOP), ParticleEffect::PARTICLE_PLANTING);
            aPlant->Die();
            continue;
        }
        aPlant->mPlantCol = aTo;
        aPlant->mX += aGoingLeft ? -80 : 80;
        aPlant->mRenderOrder = aPlant->CalcRenderOrder();
    }
    aBoard->mApp->PlayFoley(FoleyType::FOLEY_THUMP);
}

void Cheats_HitPlant(Projectile* theProjectile, Plant* thePlant)
{
    thePlant->mPlantHealth -= theProjectile->GetProjectileDef().mDamage;
    thePlant->mEatenFlashCountdown = std::max(thePlant->mEatenFlashCountdown, 25);
    theProjectile->mApp->PlayFoley(FoleyType::FOLEY_SPLAT);
    if (theProjectile->mProjectileType == ProjectileType::PROJECTILE_SNOWPEA || theProjectile->mProjectileType == ProjectileType::PROJECTILE_WINTERMELON)
        Blizzard_SlowPlant(thePlant, 1000);   // v2.20: an enemy plant's frozen pea slows plants like zombies
    if (theProjectile->mKnockback && gChallenge.mType != CHALLENGE_FRIENDLY_FIRE && thePlant->mPlantHealth > 0 && !IsNeutralPlant(thePlant))
        KnockBackPlant(theProjectile, thePlant);
    theProjectile->Die();
}

void Cheats_AfterSpecial(Plant* thePlant)
{
    if (!PvpActive())
        return;

    // Like the Zomboss fight: Jalapeno melts ice balls in its lane, Ice-shroom puts out fire balls
    if (thePlant->mSeedType == SeedType::SEED_JALAPENO || thePlant->mSeedType == SeedType::SEED_ICESHROOM)
    {
        bool aFire = thePlant->mSeedType == SeedType::SEED_ICESHROOM;
        for (size_t i = 0; i < gBalls.size();)
        {
            if (gBalls[i].mFire == aFire && (aFire || gBalls[i].mRow == thePlant->mRow))
            {
                Reanimation* aReanim = thePlant->mApp->ReanimationTryToGet(gBalls[i].mReanimID);
                if (aReanim)
                    aReanim->ReanimationDie();
                gBalls.erase(gBalls.begin() + i);
                continue;
            }
            i++;
        }
    }

    // Instant kills also hit the other side's plants
    int aRadius = 0;
    bool aWholeRow = false;
    switch (thePlant->mSeedType)
    {
    case SeedType::SEED_CHERRYBOMB:  aRadius = 115; break;
    case SeedType::SEED_DOOMSHROOM:  aRadius = 250; break;
    case SeedType::SEED_POTATOMINE:  aRadius = 60;  break;
    case SeedType::SEED_JALAPENO:    aWholeRow = true; break;
    default:                         return;
    }

    int aCenterX = thePlant->mX + 40;
    int aCenterY = thePlant->mY + 40;
    for (Plant* aPlant : thePlant->mBoard->mPlants)
    {
        if (aPlant->mDead || aPlant == thePlant || aPlant->mSandboxHypno == thePlant->mSandboxHypno || IsNeutralPlant(aPlant))
            continue;

        bool aHit;
        if (aWholeRow)
        {
            aHit = aPlant->mRow == thePlant->mRow;
        }
        else
        {
            int aDX = aPlant->mX + 40 - aCenterX;
            int aDY = aPlant->mY + 40 - aCenterY;
            aHit = aDX * aDX + aDY * aDY <= aRadius * aRadius;
        }
        if (aHit)
            aPlant->Die();
    }
}

// =====================================================================================
//  Last loadout per Adventure level (stored next to the save, one file per profile)
// =====================================================================================

struct LoadoutSeed
{
    SeedType mSeed;
    SeedType mImitater;
};

static std::string LoadoutFileName(LawnApp* theApp)
{
    return GetAppDataPath(std::format("userdata/pvz15_loadouts{}.txt", theApp->mPlayerInfo->mId));
}

// File format, one line per level:  <level> <seed>:<imitater> <seed>:<imitater> ...
static std::map<int, std::vector<LoadoutSeed>> ReadLoadouts(LawnApp* theApp)
{
    std::map<int, std::vector<LoadoutSeed>> aLoadouts;
    Buffer aBuffer;
    if (theApp->mPlayerInfo == nullptr || !theApp->ReadBufferFromFile(LoadoutFileName(theApp), &aBuffer, true))
        return aLoadouts;

    std::string aText(reinterpret_cast<const char*>(aBuffer.GetDataPtr()), aBuffer.GetDataLen());
    std::istringstream aLines(aText);
    std::string aLine;
    while (std::getline(aLines, aLine))
    {
        std::istringstream aFields(aLine);
        int aLevel = 0;
        if (!(aFields >> aLevel) || aLevel < 1 || aLevel > 50)
            continue;
        std::vector<LoadoutSeed> aSeeds;
        std::string aPair;
        while (aFields >> aPair)
        {
            int aSeed = -1, aImitater = -1;
            if (std::sscanf(aPair.c_str(), "%d:%d", &aSeed, &aImitater) == 2 && aSeed >= 0 && aSeed < static_cast<int>(SeedType::NUM_SEEDS_IN_CHOOSER))
                aSeeds.push_back({ static_cast<SeedType>(aSeed), static_cast<SeedType>(aImitater) });
        }
        if (!aSeeds.empty())
            aLoadouts[aLevel] = aSeeds;
    }
    return aLoadouts;
}

static void WriteLoadouts(LawnApp* theApp, const std::map<int, std::vector<LoadoutSeed>>& theLoadouts)
{
    std::string aText;
    for (const auto& [aLevel, aSeeds] : theLoadouts)
    {
        aText += std::to_string(aLevel);
        for (const LoadoutSeed& aSeed : aSeeds)
            aText += std::format(" {}:{}", static_cast<int>(aSeed.mSeed), static_cast<int>(aSeed.mImitater));
        aText += "\n";
    }
    MkDir(GetAppDataPath("userdata"));
    theApp->WriteBytesToFile(LoadoutFileName(theApp), aText.data(), aText.size());
}

static int LoadoutLevel(LawnApp* theApp)
{
    if (theApp->mPlayerInfo == nullptr || theApp->mBoard == nullptr || !theApp->IsAdventureMode())
        return 0;
    int aLevel = theApp->mBoard->mLevel;
    return (aLevel >= 1 && aLevel <= 50) ? aLevel : 0;
}

void Cheats_SaveLoadout(SeedChooserScreen* theChooser)
{
    LawnApp* aApp = theChooser->mApp;
    int aLevel = LoadoutLevel(aApp);
    if (aLevel == 0)
        return;

    std::vector<LoadoutSeed> aSeeds;
    for (int i = 0; i < theChooser->mBoard->mSeedBank->mNumPackets; i++)
    {
        SeedType aSeed = theChooser->FindSeedInBank(i);
        if (aSeed == SeedType::SEED_NONE)
            continue;
        aSeeds.push_back({ aSeed, theChooser->mChosenSeeds[aSeed].mImitaterType });
    }
    if (aSeeds.empty())
        return;

    auto aLoadouts = ReadLoadouts(aApp);
    aLoadouts[aLevel] = aSeeds;
    WriteLoadouts(aApp, aLoadouts);
}

void Cheats_SetupLoadoutButton(SeedChooserScreen* theChooser)
{
    LawnApp* aApp = theChooser->mApp;
    int aLevel = LoadoutLevel(aApp);
    if (aLevel == 0 || aApp->mCheatKeys)
        return;

    auto aLoadouts = ReadLoadouts(aApp);
    if (aLoadouts.find(aLevel) == aLoadouts.end())
        return;

    // The hidden debug button becomes "Last Loadout"
    GameButton* aButton = theChooser->mRandomButton.get();
    aButton->SetLabel("Last Loadout");
    aButton->SetFont(FONT_DWARVENTODCRAFT15);
    aButton->mBtnNoDraw = false;
    aButton->mDisabled = false;
    aButton->Resize(318, 549, 130, 34);
}

bool Cheats_ApplyLoadout(SeedChooserScreen* theChooser)
{
    LawnApp* aApp = theChooser->mApp;
    int aLevel = LoadoutLevel(aApp);
    if (aLevel == 0 || theChooser->mRandomButton->mBtnNoDraw)
        return false;

    auto aLoadouts = ReadLoadouts(aApp);
    auto aFound = aLoadouts.find(aLevel);
    if (aFound == aLoadouts.end())
        return false;

    int aNumPackets = theChooser->mBoard->mSeedBank->mNumPackets;
    for (const LoadoutSeed& aSaved : aFound->second)
    {
        if (theChooser->mSeedsInBank >= aNumPackets)
            break;
        if (!aApp->HasSeedType(aSaved.mSeed) || theChooser->SeedNotAllowedToPick(aSaved.mSeed))
            continue;

        ChosenSeed& aChosen = theChooser->mChosenSeeds[aSaved.mSeed];
        if (aChosen.mSeedState != ChosenSeedState::SEED_IN_CHOOSER)
            continue;

        if (aSaved.mSeed == SeedType::SEED_IMITATER)
            aChosen.mImitaterType = aSaved.mImitater;
        theChooser->ClickedSeedInChooser(aChosen);   // same as clicking it: the packet flies up into the bank
    }
    return true;
}

// =====================================================================================
//  PvZ 1.5 holiday special (v2.22): Blizzard. Dr. Zomboss (Adventure 5-10) in the Blizzard
//  weather, on the snowy night roof picture. Playing the game in December unlocks it for good.
// =====================================================================================

static void CheckHolidayUnlock(LawnApp* theApp)
{
    if (theApp->mPlayerInfo == nullptr)
        return;
    std::time_t aNow = std::time(nullptr);
    std::tm* aLocal = std::localtime(&aNow);
    if (aLocal == nullptr)
        return;
    for (int i = 0; i < NUM_HOLIDAYS; i++)
    {
        if (kHolidays[i].mMonth != aLocal->tm_mon || HolidayUnlocked(theApp, i))
            continue;
        theApp->mPlayerInfo->mPurchases[kHolidays[i].mSlot] |= kHolidays[i].mBit;   // played in its month: open for good
        theApp->mPlayerInfo->SaveDetails();
    }
}

static const int HOLIDAY_IMAGE_X = -BOARD_OFFSET;   // tools/pvz15/gen_holiday.py: 1400 x 600, like a lawn background
static std::unique_ptr<Image> gHolidayImage;
static bool gHolidayImageTried = false;

static const int PLANTOWEEN_IMAGE_X = -634;   // tools/pvz15/gen_plantoween.py: puts its first checkered tile on column 0, row 0
static const int PLANTOWEEN_IMAGE_Y = -326;
static std::unique_ptr<Image> gPlantoweenImage;
static bool gPlantoweenImageTried = false;

static const int FOOD_FIGHT_IMAGE_X = -478;   // tools/pvz15/gen_foodfight.py: puts its first checkered tile on column 0, row 0
static const int FOOD_FIGHT_IMAGE_Y = -116;
static std::unique_ptr<Image> gFoodFightImage;
static bool gFoodFightImageTried = false;

bool Cheats_DrawHolidayBackdrop(Board* theBoard, Graphics* g)
{
    if (gChallenge.mType == CHALLENGE_HOLIDAY_FOOD_FIGHT)
    {
        // v2.31: Danny's autumn lawn, scaled so its 9x5 grid is the lawn grid
        if (!gFoodFightImageTried)
        {
            gFoodFightImageTried = true;
            MkDir(GetAppDataPath("userdata"));
            std::string aPath = GetAppDataPath("userdata/pvz15_food_fight.jpg");
            {
                std::ofstream aFile(aPath, std::ios::binary | std::ios::trunc);
                aFile.write(reinterpret_cast<const char*>(kFoodFightJpg), static_cast<std::streamsize>(kFoodFightJpgSize));
            }
            InvalidateFileCache();
            gFoodFightImage.reset(theBoard->mApp->GetImage(aPath));
        }
        if (gFoodFightImage == nullptr)
            return false;   // fall back to the day lawn
        g->DrawImage(gFoodFightImage.get(), FOOD_FIGHT_IMAGE_X, FOOD_FIGHT_IMAGE_Y);
        return true;
    }
    if (gChallenge.mType == CHALLENGE_HOLIDAY_PLANTOWEEN)
    {
        if (!gPlantoweenImageTried)
        {
            gPlantoweenImageTried = true;
            MkDir(GetAppDataPath("userdata"));
            std::string aPath = GetAppDataPath("userdata/pvz15_plantoween.jpg");
            {
                std::ofstream aFile(aPath, std::ios::binary | std::ios::trunc);
                aFile.write(reinterpret_cast<const char*>(kPlantoweenJpg), static_cast<std::streamsize>(kPlantoweenJpgSize));
            }
            InvalidateFileCache();
            gPlantoweenImage.reset(theBoard->mApp->GetImage(aPath));
        }
        if (gPlantoweenImage == nullptr)
            return false;   // fall back to the night lawn
        g->SetColor(Color(40, 20, 60));
        g->FillRect(-BOARD_OFFSET, 0, 1400 + BOARD_OFFSET, 600);
        g->DrawImage(gPlantoweenImage.get(), PLANTOWEEN_IMAGE_X, PLANTOWEEN_IMAGE_Y);
        return true;
    }
    if (gChallenge.mType != CHALLENGE_HOLIDAY_BLIZZARD && !Cheats_IsSnowRoofMap() && !Cheats_BlizzardSurvival())   // v2.36: and the Snow Roof map
        return false;
    if (!gHolidayImageTried)
    {
        gHolidayImageTried = true;
        MkDir(GetAppDataPath("userdata"));
        std::string aPath = GetAppDataPath("userdata/pvz15_holiday_blizzard.jpg");
        {
            std::ofstream aFile(aPath, std::ios::binary | std::ios::trunc);
            aFile.write(reinterpret_cast<const char*>(kHolidayJpg), static_cast<std::streamsize>(kHolidayJpgSize));
        }
        InvalidateFileCache();
        gHolidayImage.reset(theBoard->mApp->GetImage(aPath));
    }
    if (gHolidayImage == nullptr)
        return false;   // fall back to the Moon roof
    g->DrawImage(gHolidayImage.get(), HOLIDAY_IMAGE_X, 0);
    return true;
}

// =====================================================================================
//  PvZ 1.5 Great Wall: the map picture, the Ox-Demon King, the Flower Pot skin
// =====================================================================================

static const int GREAT_WALL_IMAGE_X = -196;   // tools/pvz15/gen_greatwall.py: puts its first stone tile on column 0, row 0
static const int GREAT_WALL_IMAGE_Y = -127;
static std::unique_ptr<Image> gGreatWallImage;
static bool gGreatWallImageTried = false;

bool Cheats_DrawGreatWallBackdrop(Board* theBoard, Graphics* g)
{
    if (!Cheats_IsGreatWall())
        return false;
    if (!gGreatWallImageTried)
    {
        gGreatWallImageTried = true;
        MkDir(GetAppDataPath("userdata"));
        std::string aPath = GetAppDataPath("userdata/pvz15_greatwall.jpg");
        {
            std::ofstream aFile(aPath, std::ios::binary | std::ios::trunc);
            aFile.write(reinterpret_cast<const char*>(kGreatWallJpg), static_cast<std::streamsize>(kGreatWallJpgSize));
        }
        InvalidateFileCache();
        gGreatWallImage.reset(theBoard->mApp->GetImage(aPath));
    }
    g->SetColor(Color(200, 190, 160));
    g->FillRect(-BOARD_OFFSET, 0, 1400 + BOARD_OFFSET, 600);
    if (gGreatWallImage)
        g->DrawImage(gGreatWallImage.get(), GREAT_WALL_IMAGE_X, GREAT_WALL_IMAGE_Y);
    return true;
}

void Cheats_GreatWallBossLook(Zombie* theBoss)
{
    if (theBoss == nullptr || theBoss->mZombieType != ZombieType::ZOMBIE_BOSS || (!Cheats_IsGreatWall() && !theBoss->mJurassicBully))
        return;
    Reanimation* aBodyReanim = theBoss->mApp->ReanimationTryToGet(theBoss->mBodyReanimID);
    Image* aHead = ModArt_Get("gw_ox_head");
    Image* aBlank = ModArt_Get("gw_blank");
    if (aBodyReanim == nullptr || aHead == nullptr || aBlank == nullptr)
        return;
    // Danny's Ox-Demon King head (horns, crown and fangs) on the Zombot, in place of its skull, jaw and cockpit
    aBodyReanim->SetImageOverride("Boss_head", aHead);
    aBodyReanim->SetImageOverride("Boss_jaw", aBlank);
    aBodyReanim->SetImageOverride("Boss_innerjaw", aBlank);
    aBodyReanim->SetImageOverride("Boss_head2", aBlank);
    aBodyReanim->SetImageOverride("boss_antenna", aBlank);
    aBodyReanim->SetImageOverride("boss_antenna2", aBlank);
    if (Reanimation* aDriver = theBoss->mApp->ReanimationTryToGet(theBoss->mSpecialHeadReanimID))
        aDriver->mColorOverride = Color(255, 255, 255, 0);   // no Dr. Zomboss in a cockpit: the Ox-Demon King is the robot
}

void Cheats_GreatWallBossDied(Board* theBoard)
{
    if (theBoard == nullptr || Cheats_GreatWallLevel() != 5)
        return;
    Cheats_SetDragonDefeated();          // no more zombies: the level ends once the last one is gone
    theBoard->mCurrentWave = theBoard->mNumWaves;
}

void Cheats_SkinFlowerPot(Plant* thePlant)
{
    if (thePlant == nullptr || thePlant->mSeedType != SeedType::SEED_FLOWERPOT)
        return;
    if (!Cheats_IsGreatWall() && !Cheats_PotSkinOn(thePlant->mApp))
        return;
    Reanimation* aBodyReanim = thePlant->mApp->ReanimationTryToGet(thePlant->mBodyReanimID);
    Image* aPot = ModArt_Get("gw_pot");
    Image* aBlank = ModArt_Get("gw_blank");
    if (aBodyReanim == nullptr || aPot == nullptr || aBlank == nullptr)
        return;
    aBodyReanim->SetImageOverride("Pot_top", aPot);       // Danny's blue and white Great Wall pot, all in one picture
    aBodyReanim->SetImageOverride("Pot_bottom", aBlank);
}

// ---- PvZ 1.5 hotkeys (v2.17): 1-9 and 0 pick seed slots 1-10, S the shovel, F Plant Food ----
bool Cheats_HotKey(Board* theBoard, KeyCode theKey)
{
    LawnApp* aApp = theBoard->mApp;
    if (aApp->mGameScene != GameScenes::SCENE_PLAYING || theBoard->mPaused || aApp->GetDialogCount() > 0 ||
        aApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN || aApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM)
        return false;
    if (aApp->mWidgetManager->mKeyDown[KeyCode::KEYCODE_SHIFT] || aApp->mWidgetManager->mKeyDown[KeyCode::KEYCODE_CONTROL])
        return false;   // Shift+keys are the Sandbox's
    CursorObject* aCursor = theBoard->mCursorObject.get();

    int aDigit = -1;
    if (theKey >= KeyCode::KEYCODE_ASCIIBEGIN && theKey <= static_cast<KeyCode>(0x39))
        aDigit = theKey - KeyCode::KEYCODE_ASCIIBEGIN;
    else if (theKey >= KeyCode::KEYCODE_NUMPAD0 && theKey <= static_cast<KeyCode>(0x69))
        aDigit = theKey - KeyCode::KEYCODE_NUMPAD0;
    if (aDigit >= 0)
    {
        int aSlot = aDigit == 0 ? 9 : aDigit - 1;
        SeedBank* aBank = theBoard->mSeedBank.get();
        if (aBank == nullptr || aSlot >= aBank->mNumPackets)
            return true;
        bool aHeldThis = theBoard->IsPlantInCursor() && aCursor->mSeedBankIndex == aSlot;
        if (aCursor->mCursorType != CursorType::CURSOR_TYPE_NORMAL)
        {
            theBoard->RefreshSeedPacketFromCursor();   // put back what was held
            theBoard->ClearCursor();
        }
        if (gSandbox.mActive && gSandbox.mHeldZombie >= 0 && IsTileObject(gSandbox.mHeldZombie))
            gSandbox.mHeldZombie = -1;
        if (aHeldThis)
        {
            aApp->PlayFoley(FoleyType::FOLEY_DROP);
            return true;   // the same key again puts it down
        }
        // the same as clicking the packet (so Sandbox items and conveyor packets work too)
        SeedPacket& aPacket = aBank->mSeedPackets[aSlot];
        int x = aBank->mX + aPacket.mX + aPacket.mOffsetX + aPacket.mWidth / 2;
        int y = aBank->mY + aPacket.mY + aPacket.mHeight / 2;
        theBoard->MouseDown(x, y, 1);
        return true;
    }
    if (theKey == static_cast<KeyCode>('S'))
    {
        if (aCursor->mCursorType == CursorType::CURSOR_TYPE_SHOVEL)
        {
            theBoard->ClearCursor();
            aApp->PlayFoley(FoleyType::FOLEY_DROP);
            return true;
        }
        if (!theBoard->mShowShovel || !theBoard->CanInteractWithBoardButtons())
            return false;
        if (aCursor->mCursorType != CursorType::CURSOR_TYPE_NORMAL)
        {
            theBoard->RefreshSeedPacketFromCursor();
            theBoard->ClearCursor();
        }
        theBoard->PickUpTool(GameObjectType::OBJECT_TYPE_SHOVEL);
        return true;
    }
    if (theKey == static_cast<KeyCode>('F'))
        return PlantFood_HotKey(theBoard);
    return false;
}