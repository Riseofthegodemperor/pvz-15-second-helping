// PvZ 1.5: Sky City lawn picture and the crates ("boxes") you plant on in the sky
#include "Board.h"
#include <vector>
#include <algorithm>
#include "Plant.h"
#include "Cheats.h"
#include "Zombie.h"
#include "Projectile.h"
#include "ModArt.h"
#include "DinoMarsh.h"   // PvZ 1.5: the Jurassic Marsh 5 Zombot
#include "SandboxTiles.h"   // PvZ 1.5: Sandbox Air tiles
#include "../Resources.h"
#include "../PvzpLib/PvzpFoley.h"
#include "../PvzpLib/PvzpCommon.h"
#include "graphics/Font.h"
#include <algorithm>
#include "SkyCityImage.h"
#include "FileSystem.h"
#include "../LawnApp.h"
#include "System/PlayerInfo.h"
#include "../GameConstants.h"
#include "graphics/Graphics.h"
#include "graphics/GLImage.h"
#include <fstream>
#include <memory>

using namespace Sexy;

// The picture is scaled so its metal deck tiles are exactly one lawn tile (80 x 100):
// the first metal column lands on grid column 0 and the top row on grid row 0.
static const int SKY_CLOAK_HP = 500;     // a Cloak Zombie's cloak takes about 25 pea hits
static const int SKY_IMAGE_X = 40 - 513;
static const int SKY_IMAGE_Y = 80 - 207;

static std::unique_ptr<Image> gSkyImage;
static bool gSkyImageTried = false;

static Image* SkyImage(LawnApp* theApp)
{
    if (!gSkyImageTried)
    {
        gSkyImageTried = true;
        MkDir(GetAppDataPath("userdata"));
        std::string aPath = GetAppDataPath("userdata/pvz15_skycity.jpg");
        {
            std::ofstream aFile(aPath, std::ios::binary | std::ios::trunc);
            aFile.write(reinterpret_cast<const char*>(kSkyCityJpg), static_cast<std::streamsize>(kSkyCityJpgSize));
        }
        InvalidateFileCache();   // the game remembers which files a folder had; tell it this one is new
        gSkyImage.reset(theApp->GetImage(aPath));
    }
    return gSkyImage.get();
}

// PvZ 1.5: the Sandbox Air tiles borrow open sky from this picture (SandboxTiles.cpp)
Image* SkyCity_GetSkyImage(LawnApp* theApp, int& theImageX, int& theImageY)
{
    theImageX = SKY_IMAGE_X;
    theImageY = SKY_IMAGE_Y;
    return SkyImage(theApp);
}

bool SkyCity_DrawBackdrop(Board* theBoard, Graphics* g)
{
    if (!Cheats_IsSkyMap())
        return false;
    Image* aImage = SkyImage(theBoard->mApp);
    if (aImage == nullptr)
    {
        // couldn't load the picture: plain sky so the level still works
        g->SetColor(Color(70, 190, 230));
        g->FillRect(-BOARD_OFFSET, 0, 1400, 600);
        g->SetColor(Color(150, 150, 160));
        g->FillRect(40, 80, 240, 500);
        return true;
    }
    g->DrawImage(aImage, SKY_IMAGE_X, SKY_IMAGE_Y);
    return true;
}

// ---- Jetpack zombies --------------------------------------------------------------------
//  Every Sky City zombie flies in on a jetpack (Balloon zombies already fly) and carries a
//  flamethrower. Once it reaches the deck, it torches the ship a little at a time.

static const int SKY_DECK_RIGHT = 40 + 3 * 80;   // right edge of the metal deck

static const int SKY_PARK_GAP = 4;                // they stop just short of the deck

bool SkyCity_HasJetpack(Zombie* theZombie)
{
    return theZombie->mSandboxJetpack && theZombie->mBoard && !theZombie->mDead && !theZombie->mInPool &&
        theZombie->mZombieHeight == ZombieHeight::HEIGHT_ZOMBIE_NORMAL;
}

// PvZ 1.5: mPurchases[71] remembers which air zombies you've met (they show up in Sandbox)
void SkyCity_MarkSeen(LawnApp* theApp, int theBit)
{
    if (theApp == nullptr || theApp->mPlayerInfo == nullptr || Cheats_IsSandbox())
        return;
    uint32_t& aSeen = theApp->mPlayerInfo->mPurchases[PURCHASE_AIR_ZOMBIES_SEEN];
    if ((aSeen & theBit) == 0)
    {
        aSeen |= theBit;
        theApp->mPlayerInfo->SaveDetails();
    }
}

void SkyCity_MakeCloak(Zombie* theZombie)
{
    theZombie->mSandboxJetpack = true;
    theZombie->mSkyCloakHP = SKY_CLOAK_HP;
}

void SkyCity_MakeAttacker(Zombie* theZombie)
{
    theZombie->mSandboxJetpack = true;
    theZombie->mSkyAttacker = true;
    theZombie->mSkyShotTimer = 120;
}

void SkyCity_OnZombieInit(Zombie* theZombie)
{
    // Every Sky City zombie flies in on a jetpack, except the ones that already fly
    if (!Cheats_IsSkyCity() || theZombie->mBoard == nullptr || theZombie->mFromWave == Zombie::ZOMBIE_WAVE_UI)
        return;
    ZombieType aType = theZombie->mZombieType;
    if (aType == ZombieType::ZOMBIE_BALLOON || aType == ZombieType::ZOMBIE_BUNGEE || aType == ZombieType::ZOMBIE_BOSS)
        return;
    theZombie->mSandboxJetpack = true;
    // From Sky 2 on, some plain zombies wear a cloak over their jetpack
    if (Cheats_ExtraLevel() >= 2 && aType == ZombieType::ZOMBIE_NORMAL && Sexy::Rand(100) < 35)
    {
        theZombie->mSkyCloakHP = SKY_CLOAK_HP;
        SkyCity_MarkSeen(theZombie->mApp, AIR_SEEN_CLOAK);
    }
    // From Sky 3 on, imps come in as Imp Attackers: they hover and shoot at your plants
    if (Cheats_ExtraLevel() >= 3 && aType == ZombieType::ZOMBIE_IMP)
    {
        theZombie->mSkyAttacker = true;
        theZombie->mSkyShotTimer = 120;
        SkyCity_MarkSeen(theZombie->mApp, AIR_SEEN_ATTACKER);
    }
}

static const float SKY_IMP_HOLD_X = 600.0f;   // where Imp Attackers stop to shoot
static const int SKY_IMP_SHOTS = 6;           // then they fly on to the ship

static bool ImpIsHolding(Zombie* theZombie)
{
    return theZombie->mSkyAttacker && theZombie->mSkyShots < SKY_IMP_SHOTS && SkyCity_HasJetpack(theZombie) &&
        !theZombie->mMindControlled && !theZombie->IsWalkingBackwards();
}

// ---- Imp Carrier: Bubba's flying cannon (no zombie on it). It hovers up top where the zombies come in
// and fires 3 imps onto the back two tiles of any lane; they walk right, eating your plants from behind.
// PvZ 1.5 (Danny): it can't be attacked and doesn't move. After its 3 imps it flies away.
// An Umbrella Leaf near where an imp would land bounces it away. ----
static const float SKY_CARRIER_HOLD_X = 720.0f;   // right where the zombies come in
static const float SKY_CARRIER_RAISE = 45.0f;     // drawn this far above the top lane
static const int SKY_CARRIER_SHOTS = 3;
static const int SKY_CARRIER_HP = 1100;           // as tough as a Buckethead
static const float CARRIER_CANNON_X = 0.0f, CARRIER_CANNON_Y = 22.0f;   // where the cannon sits on the zombie

static bool CarrierIsHolding(Zombie* theZombie)
{
    return theZombie->mSkyCarrier && theZombie->mSkyShots < SKY_CARRIER_SHOTS && SkyCity_HasJetpack(theZombie) &&
        !theZombie->mMindControlled && !theZombie->IsWalkingBackwards();
}

void SkyCity_MakeCarrier(Zombie* theZombie)
{
    theZombie->mSkyCarrier = true;
    theZombie->mSkyCloakHP = 0;
    theZombie->mSandboxJetpack = true;
    theZombie->mSkyShotTimer = 100;
    theZombie->mDragonHP = SKY_CARRIER_HP;   // its own health (see SkyCity_CarrierTakeDamage)
    theZombie->mHelmHealth = 0;
    theZombie->mShieldHealth = 0;
    theZombie->mVelX = 0.0f;
    if (theZombie->mPosX > SKY_CARRIER_HOLD_X)
        theZombie->mPosX = SKY_CARRIER_HOLD_X;   // appears right where it hovers (a Sandbox one stays where it was put)
    theZombie->mX = static_cast<int>(theZombie->mPosX);
    // always up top: the top lane, drawn above it, and its hit box reaches down into the lane
    theZombie->SetRow(0);
    theZombie->mPosY = theZombie->GetPosYBasedOnRow(0);
    theZombie->mY = static_cast<int>(theZombie->mPosY);
    theZombie->mZombieRect.mY -= static_cast<int>(SKY_CARRIER_RAISE);
    theZombie->mZombieRect.mHeight += static_cast<int>(SKY_CARRIER_RAISE);
    SkyCity_MarkSeen(theZombie->mApp, AIR_SEEN_CARRIER);
}

static void FireImp(Zombie* theCarrier)
{
    Board* aBoard = theCarrier->mBoard;
    Zombie* aImp = aBoard->AddZombie(ZombieType::ZOMBIE_IMP, theCarrier->mFromWave);
    if (aImp == nullptr)
        return;
    // it lands on the back two tiles of any lane, then walks right, toward the zombie side
    float aLandX = 40.0f + 80.0f * Sexy::Rand(2) - 20.0f;
    int aRow = Sexy::Rand(5);
    aImp->mSandboxJetpack = false;   // it's going to walk
    aImp->mSkyAttacker = false;
    aImp->mSkyCloakHP = 0;
    aImp->mSkyCarrierImp = true;
    aImp->mPosX = theCarrier->mPosX - 20.0f;
    aImp->SetRow(aRow);
    aImp->mPosY = aImp->GetPosYBasedOnRow(aRow);
    aImp->mVariant = false;
    // starts at the cannon, up top: that's higher above lower lanes
    aImp->mAltitude = 70.0f + SKY_CARRIER_RAISE + (aImp->mPosY - theCarrier->mPosY);
    aImp->mRenderOrder = theCarrier->mRenderOrder + 1;
    aImp->mZombiePhase = ZombiePhase::PHASE_IMP_GETTING_THROWN;
    aImp->mVelX = 4.0f;
    float aDistance = std::max(40.0f, aImp->mPosX - aLandX);
    float aGravity = 0.05f;   // the same as a Gargantuar's throw (THOWN_ZOMBIE_GRAVITY)
    // starts 70 up: aim so it comes down on the tile, not past it
    float aTicks = aDistance / aImp->mVelX;
    aImp->mVelZ = 0.5f * aTicks * aGravity - aImp->mAltitude / aTicks;
    aImp->PlayZombieReanim("anim_thrown", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, 18.0f);
    aImp->UpdateReanim();
    theCarrier->mApp->PlayFoley(FoleyType::FOLEY_CHERRYBOMB);
    theCarrier->mApp->PlayFoley(FoleyType::FOLEY_IMP);
}

void SkyCity_CarrierTakeDamage(Zombie* theZombie, int theDamage)
{
    theZombie->mDragonHP -= theDamage;
    theZombie->mJustGotShotCounter = 25;
    if (theZombie->mDragonHP > 0)
        return;
    theZombie->mDragonHP = 0;
    theZombie->mApp->PlayFoley(FoleyType::FOLEY_EXPLOSION);
    theZombie->mApp->AddPvzpParticle(theZombie->mPosX + 60.0f, theZombie->mPosY + 40.0f - SKY_CARRIER_RAISE,
        theZombie->mRenderOrder + 1, ParticleEffect::PARTICLE_POWIE);
    theZombie->DieWithLoot();
}

void SkyCity_DrawCarrier(Zombie* theZombie, Graphics* g)
{
    if (theZombie->IsDeadOrDying() || theZombie->mDead)
        return;
    ZombieDrawPosition aDrawPos;
    theZombie->GetDrawPos(aDrawPos);
    float x = aDrawPos.mImageOffsetX, y = aDrawPos.mImageOffsetY + aDrawPos.mBodyY - SKY_CARRIER_RAISE;
    int aCounter = theZombie->mBoard ? theZombie->mBoard->mMainCounter : theZombie->mApp->mAppCounter;
    y += sinf(aCounter * 0.06f) * 3.0f;   // bobs a little
    // jet flames under the cannon
    ModArt_Draw(g, (aCounter / 4) % 2 == 0 ? "jetpack_flame_1" : "jetpack_flame_2", x + CARRIER_CANNON_X + 30.0f, y + CARRIER_CANNON_Y + 60.0f);
    ModArt_Draw(g, "imp_carrier_cannon", x + CARRIER_CANNON_X, y + CARRIER_CANNON_Y);
    if (theZombie->mJustGotShotCounter > 0)
    {
        // flash white when hit
        g->SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
        g->SetColorizeImages(true);
        g->SetColor(Color(255, 255, 255, theZombie->mJustGotShotCounter * 6));
        if (Image* aImage = ModArt_Get("imp_carrier_cannon"))
            g->DrawImageF(aImage, x + CARRIER_CANNON_X, y + CARRIER_CANNON_Y);
        g->SetColorizeImages(false);
        g->SetDrawMode(Graphics::DRAWMODE_NORMAL);
    }
}

static void UpdateImpCarrier(Zombie* theZombie)
{
    if (!CarrierIsHolding(theZombie) || theZombie->IsDeadOrDying() || theZombie->mPosX > SKY_CARRIER_HOLD_X + 1.0f ||
        theZombie->mIceTrapCounter > 0 || theZombie->mButteredCounter > 0)
        return;
    if (--theZombie->mSkyShotTimer > 0)
        return;
    theZombie->mSkyShotTimer = 250;
    theZombie->mSkyShots++;
    FireImp(theZombie);
    if (theZombie->mSkyShots >= SKY_CARRIER_SHOTS)
        theZombie->mSkyShotTimer = 150;   // a moment after the last imp, it flies off
}

// Umbrella Leaf: an imp coming down near one bounces off and is gone
static bool CarrierImpHitUmbrella(Zombie* theZombie)
{
    if (theZombie->mZombiePhase != ZombiePhase::PHASE_IMP_GETTING_THROWN || theZombie->mAltitude > 40.0f || theZombie->mBoard == nullptr)
        return false;
    int aCol = std::clamp(static_cast<int>((theZombie->mPosX + 40.0f - 40.0f) / 80.0f), 0, 8);
    Plant* aUmbrella = theZombie->mBoard->FindUmbrellaPlant(aCol, theZombie->mRow);
    if (aUmbrella == nullptr)
        return false;
    theZombie->mApp->PlaySample(SOUND_BOING);
    theZombie->mApp->PlayFoley(FoleyType::FOLEY_UMBRELLA);
    aUmbrella->DoSpecial();
    theZombie->mApp->AddPvzpParticle(theZombie->mPosX + 50.0f, theZombie->mPosY + 60.0f - theZombie->mAltitude,
        theZombie->mRenderOrder + 1, ParticleEffect::PARTICLE_POWIE);
    theZombie->DieNoLoot();
    return true;
}

static const float IMP_SHIP_X = 22.0f, IMP_SHIP_Y = 76.0f;      // where the Imp Attacker's ship goes on the imp
static const float IMP_CANNON_X = 4.0f, IMP_CANNON_Y = 30.0f;   // the cannon's mouth, in the ship picture

static void UpdateImpAttacker(Zombie* theZombie)
{
    if (!ImpIsHolding(theZombie) || theZombie->IsDeadOrDying() || theZombie->mPosX > SKY_IMP_HOLD_X + 1.0f ||
        theZombie->mIceTrapCounter > 0 || theZombie->mButteredCounter > 0)
        return;
    if (--theZombie->mSkyShotTimer > 0)
        return;
    theZombie->mSkyShotTimer = 180;
    theZombie->mSkyShots++;
    theZombie->mApp->PlayFoley(FoleyType::FOLEY_THROW);
    // fired from the cannon in the ship's nose (the shot picture is centred 14 pixels into the projectile)
    ZombieDrawPosition aDrawPos;
    theZombie->GetDrawPos(aDrawPos);
    float aCannonX = theZombie->mPosX + aDrawPos.mImageOffsetX + IMP_SHIP_X + IMP_CANNON_X - 14.0f;
    float aCannonY = theZombie->mPosY + aDrawPos.mImageOffsetY + aDrawPos.mBodyY + IMP_SHIP_Y + IMP_CANNON_Y - 14.0f;
    Projectile* aShot = theZombie->mBoard->AddProjectile(static_cast<int>(aCannonX), static_cast<int>(aCannonY),
        theZombie->mRenderOrder, theZombie->mRow, ProjectileType::PROJECTILE_ZOMBIE_PEA);
    aShot->mMotionType = ProjectileMotion::MOTION_BACKWARDS;
    aShot->mImpShot = true;   // drawn as Bubba's blaster shot
}

int SkyCity_CloakDamage(Zombie* theZombie, int theDamage)
{
    int aAbsorbed = std::min(theDamage, theZombie->mSkyCloakHP);
    theZombie->mSkyCloakHP -= aAbsorbed;
    theZombie->mApp->PlayFoley(FoleyType::FOLEY_SHIELD_HIT);
    if (theZombie->mSkyCloakHP <= 0)
    {
        theZombie->mSkyCloakHP = 0;
        theZombie->mApp->PlayFoley(FoleyType::FOLEY_SPLAT);   // the cloak tears away
    }
    return theDamage - aAbsorbed;
}

bool SkyCity_MagnetCanSteal(Zombie* theZombie)
{
    return SkyCity_HasJetpack(theZombie) && theZombie->mSkyCloakHP <= 0 && !theZombie->mSkyCarrier;
}

// Draws scaled rectangles relative to an origin (for the small Almanac pictures)
struct ScaledPen
{
    Graphics* g; float ox, oy, s;
    void Rect(float x, float y, float w, float h) const
    {
        g->FillRect(static_cast<int>(ox + x * s), static_cast<int>(oy + y * s), std::max(1, static_cast<int>(w * s + 0.5f)), std::max(1, static_cast<int>(h * s + 0.5f)));
    }
};

static void DrawCloakAt(Graphics* g, float theX, float theY, float theScale, int theCounter, int theRow, bool theTorn)
{
    // Bubba's cloak: hooked over the shoulders, hanging down the back. Torn, it's shorter.
    if (ModArt_DrawScaled(g, "zombie_cloak", theX + 52.0f * theScale, theY + 30.0f * theScale, theScale, theTorn ? 0.72f : 1.0f))
        return;
    ScaledPen p{ g, theX, theY, theScale };
    float x = 66.0f, y = 38.0f;
    int aWave = static_cast<int>(sinf((theCounter + theRow * 30) * 0.12f) * 3.0f);
    int aLength = theTorn ? 52 : 70;
    // a dark purple cape draped over the jetpack, flapping at the bottom
    for (int i = 0; i < aLength; i += 4)
    {
        float aWidth = 30.0f + i / 4;
        float aShift = static_cast<float>((i * aWave) / aLength);
        g->SetColor(Color(70, 30, 95));
        p.Rect(x + aShift, y + i, aWidth, 4);
        g->SetColor(Color(110, 55, 145));
        p.Rect(x + aShift + 3, y + i, 4, 4);   // a fold catching the light
    }
    if (theTorn)
    {
        g->SetColor(Color(70, 30, 95));
        for (int i = 0; i < 4; i++)
            p.Rect(x + 4 + i * 11, y + aLength, 5, 6.0f + (i % 2) * 5);   // ragged edge
    }
    g->SetColor(Color(200, 170, 60));
    p.Rect(x - 2, y - 2, 34, 4);   // the collar
}

static void DrawCloak(Zombie* theZombie, Graphics* g, float theX, float theY)
{
    if (theZombie->mSkyCloakHP <= 0)
        return;
    DrawCloakAt(g, theX, theY, 1.0f, theZombie->mBoard ? theZombie->mBoard->mMainCounter : theZombie->mApp->mAppCounter, theZombie->mRow,
        theZombie->mSkyCloakHP < SKY_CLOAK_HP / 2);
}

// Out over the open sky (past the deck)?
static bool IsOverSky(Zombie* theZombie)
{
    if (SandboxTiles_ZombieOverAir(theZombie))   // PvZ 1.5: a Sandbox Air tile
        return true;
    if (SandboxTiles_ZombieOverGrass(theZombie))   // PvZ 1.5: a Sandbox Grass tile is solid ground, even on the Sky map
        return false;
    if (!Cheats_IsSkyMap())
        return false;
    float aCenter = theZombie->mPosX + theZombie->mZombieRect.mX + theZombie->mZombieRect.mWidth / 2.0f;
    return aCenter > SKY_DECK_RIGHT;
}

static const int SKY_CONFUSED_TIME = 100;   // one second hanging in the air
static const int SKY_FALL_TIME = 110;
static const int SKY_PARACHUTE_TIME = 260;

static void StartFalling(Zombie* theZombie)
{
    theZombie->mSkyFall = 1;
    theZombie->mSkyFallScale = theZombie->mScaleZombie;
    theZombie->mIsEating = false;
    theZombie->mApp->PlayFoley(FoleyType::FOLEY_BUNGEE_SCREAM);
}

bool SkyCity_StealJetpack(Zombie* theZombie)
{
    if (!SkyCity_MagnetCanSteal(theZombie))
        return false;   // no jetpack, or it's hidden under a cloak
    theZombie->mSandboxJetpack = false;
    theZombie->mApp->PlayFoley(FoleyType::FOLEY_YUCK);   // "huh?!"
    if (IsOverSky(theZombie))
        theZombie->mSkyConfused = SKY_CONFUSED_TIME;
    else
        theZombie->StartWalkAnim(20);   // over solid ground: it just lands and walks
    return true;
}

// ---- Sky 5 boss: the Zombot Dark Dragon --------------------------------------------------
// It flies in, hovers over the far sky and takes hits from every lane (like Dr. Zomboss).
// Now and then it marks a few tiles, then calls lightning down on them, hurting the plants there.
// The whole level is a rain storm (mushrooms stay awake, see Cheats_MushroomsAwake).
// It also calls in jetpack zombies. When it goes down, every zombie goes with it and you win.
static const int DRAGON_HP = 6000;
static const float DRAGON_X = 390.0f, DRAGON_Y = 140.0f;   // where it hovers (top-left of the picture)
static const int DRAGON_WARN_TIME = 150, DRAGON_BOLT_TIME = 45;
static const int DRAGON_BOLT_DAMAGE = 300;
static const int DRAGON_BOLT_TIMER = 1800, DRAGON_BOLT_TIMER_ANGRY = 1400;   // ticks between strikes
static const int DRAGON_BOLTS = 2, DRAGON_BOLTS_ANGRY = 3;
// Calling zombies: it dives down over the first 3 tiles (the right side) and drops them there
static const int DRAGON_SUMMON_TIMER = 1000, DRAGON_SUMMON_TIMER_ANGRY = 800;
static const int DRAGON_SWOOP_TIME = 240;          // dive, hover while dropping, climb back
static const float DRAGON_SWOOP_DX = 40.0f;
static const float DRAGON_CENTER_Y = 154.0f;      // middle of the picture, from its top
static const int DRAGON_DYING_TIME = 150;

// ---- PvZ 1.5 Jurassic Marsh 5 boss: the Zombot Dinotronic Mechasaur (Danny's picture) ----------
// The same fight as the dragon (hit from every lane, its own health), but it stands on the right
// of the marsh instead of flying. Its attack: it calls a Brontosaurus, whose giant foot stomps a
// 3x3 area, killing every plant and zombie there and leaving a footprint you can't plant on for
// about 7 seconds (DinoMarsh_AddFootprint). Now and then it also calls in zombies (Bullies too)
// or a herd of dinosaurs.
static bool IsMech(const Zombie* theZombie) { return theZombie && theZombie->mJurassicBully; }   // (the boss's own flag: Bully means nothing on it)
static const float MECH_X = 590.0f, MECH_Y = 175.0f;   // top-left of the picture (288 x 288)
static const int MECH_STOMP_WARN = 170;                // the shadow grows...
static const int MECH_STOMP_FALL = 40;                 // ...then the foot comes down
static const int MECH_STOMP_TIMER = 1300, MECH_STOMP_TIMER_ANGRY = 950;
static float HomeX(const Zombie* theZombie) { return IsMech(theZombie) ? MECH_X : DRAGON_X; }
static float HomeY(const Zombie* theZombie) { return IsMech(theZombie) ? MECH_Y : DRAGON_Y; }

void SkyCity_MakeDragon(Zombie* theZombie)
{
    if (Cheats_JurassicLevel() == 5)
        theZombie->mJurassicBully = true;   // PvZ 1.5: on Jurassic Marsh 5 it's the Zombot Dinotronic Mechasaur
    theZombie->mSkyDragon = true;
    theZombie->mSandboxJetpack = false;
    theZombie->mSkyCloakHP = 0;
    theZombie->mSkyAttacker = false;
    theZombie->mSkyCarrier = false;
    theZombie->mDragonHP = DRAGON_HP;
    theZombie->mBodyHealth = 2000;      // never changes: big enough that bombs hurt it instead of burning it to ash
    theZombie->mBodyMaxHealth = 2000;
    theZombie->mHelmHealth = 0;
    theZombie->mShieldHealth = 0;
    theZombie->SetRow(2);
    theZombie->mPosX = 820.0f;          // flies in from the right
    theZombie->mPosY = DRAGON_Y;
    theZombie->mX = static_cast<int>(theZombie->mPosX);
    theZombie->mY = static_cast<int>(theZombie->mPosY);
    // hit box: the whole height of the lawn, so every lane's shots reach it
    theZombie->mZombieRect = Rect(25, 80 - static_cast<int>(DRAGON_Y), 395, 500);
    if (IsMech(theZombie))
    {
        theZombie->mScaleZombie = 1.0f;
        theZombie->mPosY = MECH_Y;
        theZombie->mY = static_cast<int>(MECH_Y);
        theZombie->mZombieRect = Rect(10, 80 - static_cast<int>(MECH_Y), 270, 500);
    }
    theZombie->mZombieAttackRect = Rect(0, 0, 0, 0);
    theZombie->mDragonFireTimer = 900;
    theZombie->mDragonBoltCount = 0;
    theZombie->mDragonSummonTimer = 300;   // first group soon after it arrives
    theZombie->mDragonFireRow = 0;         // swoop timer (0 = not swooping)
    theZombie->mSkyShotTimer = 0;
    theZombie->mVelX = 0.0f;
    theZombie->mSkyShots = 0;
}

// ---- the storm: rain, a dark sky and lightning flashes ----
static int sStormFlash = 0, sStormFlashMax = 1, sStormFlashAlpha = 0, sStormNext = 0;

void SkyCity_ResetStorm()
{
    sStormFlash = 0;
    sStormNext = 400;
}

static void StormFlash(int theTime, int theAlpha)
{
    sStormFlash = sStormFlashMax = theTime;
    sStormFlashAlpha = theAlpha;
}

void SkyCity_UpdateStorm(Board* theBoard)
{
    if (sStormFlash > 0)
        sStormFlash--;
    if (--sStormNext <= 0)
    {
        sStormNext = 500 + Sexy::Rand(600);
        StormFlash(30, 110);
        theBoard->mApp->PlayFoley(FoleyType::FOLEY_THUNDER);
    }
}

// drawn with the weather (above the zombies, under the seed bank)
void SkyCity_DrawStorm(Board* theBoard, Graphics* g)
{
    g->SetColor(Color(15, 20, 45, 80));
    g->FillRect(-1000, -1000, 2800, 2600);
    if (sStormFlash > 0)
    {
        g->SetColor(Color(230, 235, 255, sStormFlashAlpha * sStormFlash / sStormFlashMax));
        g->FillRect(-1000, -1000, 2800, 2600);
    }
}

static void DragonPickBolts(Zombie* theDragon, int theCount)
{
    Board* aBoard = theDragon->mBoard;
    std::vector<std::pair<int, int>> aCells;
    for (Plant* aPlant : aBoard->mPlants)
    {
        if (aPlant->mDead || aPlant->NotOnGround() || aPlant->mPlantCol < 0 || aPlant->mPlantCol >= 9 || aPlant->mRow < 0 || aPlant->mRow >= 5)
            continue;
        std::pair<int, int> aCell(aPlant->mPlantCol, aPlant->mRow);
        if (std::find(aCells.begin(), aCells.end(), aCell) == aCells.end())
            aCells.push_back(aCell);
    }
    theDragon->mDragonBoltCount = 0;
    // mostly aim at plants, but not always
    while (theDragon->mDragonBoltCount < theCount)
    {
        std::pair<int, int> aCell;
        if (!aCells.empty() && Sexy::Rand(4) != 0)
        {
            int aPick = Sexy::Rand(static_cast<int>(aCells.size()));
            aCell = aCells[aPick];
            aCells.erase(aCells.begin() + aPick);
        }
        else
            aCell = std::pair<int, int>(Sexy::Rand(9), Sexy::Rand(5));
        bool aTaken = false;
        for (int i = 0; i < theDragon->mDragonBoltCount; i++)
            if (theDragon->mDragonBoltCol[i] == aCell.first && theDragon->mDragonBoltRow[i] == aCell.second)
                aTaken = true;
        if (aTaken)
            continue;
        theDragon->mDragonBoltCol[theDragon->mDragonBoltCount] = aCell.first;
        theDragon->mDragonBoltRow[theDragon->mDragonBoltCount] = aCell.second;
        theDragon->mDragonBoltCount++;
    }
}

static void DragonStrike(Zombie* theDragon)
{
    Board* aBoard = theDragon->mBoard;
    theDragon->mApp->PlayFoley(FoleyType::FOLEY_THUNDER);
    theDragon->mApp->PlayFoley(FoleyType::FOLEY_EXPLOSION);
    aBoard->ShakeBoard(3, 3);
    StormFlash(35, 170);
    for (int i = 0; i < theDragon->mDragonBoltCount; i++)
    {
        // hits the plant a zombie would eat first (a Pumpkin before the plant inside it)
        Plant* aPlant = aBoard->GetTopPlantAt(theDragon->mDragonBoltCol[i], theDragon->mDragonBoltRow[i], PlantPriority::TOPPLANT_EATING_ORDER);
        if (aPlant == nullptr || aPlant->mDead || aPlant->NotOnGround())
            continue;
        aPlant->mPlantHealth -= DRAGON_BOLT_DAMAGE;
        aPlant->mEatenFlashCountdown = std::max(aPlant->mEatenFlashCountdown, 25);
        if (aPlant->mPlantHealth <= 0)
            aPlant->Die();
    }
}

// In Sky 5 no waves come: every zombie in the fight is called in by the dragon.
// Plain zombies may come cloaked and imps come as Imp Attackers (see SkyCity_OnZombieInit).
// Drops one zombie onto one of the first 3 tiles (columns 6 to 8) of a random lane.
// Plain zombies may come cloaked and imps come as Imp Attackers (see SkyCity_OnZombieInit).
static void DragonDropZombie(Zombie* theDragon)
{
    static const ZombieType kTypes[] = { ZombieType::ZOMBIE_NORMAL, ZombieType::ZOMBIE_NORMAL, ZombieType::ZOMBIE_TRAFFIC_CONE,
        ZombieType::ZOMBIE_TRAFFIC_CONE, ZombieType::ZOMBIE_PAIL, ZombieType::ZOMBIE_IMP };
    const int kNumTypes = sizeof(kTypes) / sizeof(kTypes[0]);
    Board* aBoard = theDragon->mBoard;
    Zombie* aZombie = aBoard->AddZombie(kTypes[Sexy::Rand(kNumTypes)], 0);
    if (aZombie == nullptr)
        return;
    if (IsMech(theDragon))
    {
        theDragon->mDragonDiveRow = Sexy::Rand(5);   // the Zombot calls them into any lane
        if (aZombie->mZombieType == ZombieType::ZOMBIE_NORMAL && !aZombie->mJurassicBully && Sexy::Rand(2) == 0)
            DinoMarsh_MakeBully(aZombie);
    }
    int aRow = theDragon->mDragonDiveRow, aCol = 6 + Sexy::Rand(3);
    aZombie->SetRow(aRow);
    aZombie->mPosX = static_cast<float>(aBoard->GridToPixelX(aCol, aRow)) - 10.0f;
    aZombie->mPosY = aZombie->GetPosYBasedOnRow(aRow);
    aZombie->mX = static_cast<int>(aZombie->mPosX);
    aZombie->mY = static_cast<int>(aZombie->mPosY);
    theDragon->mApp->PlayFoley(FoleyType::FOLEY_THUMP);
}

// how far into the dive it is, 0 to 1
static float DragonSwoopAmount(Zombie* theDragon)
{
    int t = theDragon->mDragonFireRow;
    if (t <= 0 || IsMech(theDragon))   // the Zombot doesn't fly
        return 0.0f;
    float aIn = std::min(1.0f, t / 70.0f);
    float aOut = std::min(1.0f, (DRAGON_SWOOP_TIME - t) / 70.0f);
    float f = std::min(aIn, aOut);
    return f * f * (3.0f - 2.0f * f);
}

// the Zombot picks the 3x3 square with the most plants in it (now and then just anywhere)
static void MechPickStomp(Zombie* theMech)
{
    Board* aBoard = theMech->mBoard;
    int aBestCol = 1 + Sexy::Rand(7), aBestRow = 1 + Sexy::Rand(3), aBestCount = -1;
    if (Sexy::Rand(5) != 0)
    {
        for (int c = 1; c <= 7; c++)
        {
            for (int r = 1; r <= 3; r++)
            {
                int aCount = 0;
                for (Plant* aPlant : aBoard->mPlants)
                {
                    if (!aPlant->mDead && std::abs(aPlant->mPlantCol - c) <= 1 && std::abs(aPlant->mRow - r) <= 1)
                        aCount++;
                }
                aCount = aCount * 4 + Sexy::Rand(4);   // ties broken at random
                if (aCount > aBestCount)
                {
                    aBestCount = aCount;
                    aBestCol = c;
                    aBestRow = r;
                }
            }
        }
    }
    theMech->mDragonBoltCount = 1;
    theMech->mDragonBoltCol[0] = aBestCol;
    theMech->mDragonBoltRow[0] = aBestRow;
}

// the Brontosaurus's foot lands: every plant and zombie in the 3x3 is squashed (not the Zombot)
static void MechStomp(Zombie* theMech)
{
    if (theMech->mDragonBoltCount >= 1)
        DinoMarsh_StompSquash(theMech->mBoard, theMech->mDragonBoltCol[0], theMech->mDragonBoltRow[0]);
}

static void UpdateDragon(Zombie* theDragon)
{
    Board* aBoard = theDragon->mBoard;
    if (theDragon->mJustGotShotCounter > 0)
        theDragon->mJustGotShotCounter--;
    if (theDragon->mDragonDying > 0)
    {
        // falling out of the sky
        theDragon->mDragonDying++;
        if (theDragon->mDragonDying % 12 == 0)
        {
            theDragon->mApp->PlayFoley(FoleyType::FOLEY_BOSS_EXPLOSION_SMALL);
            aBoard->ShakeBoard(3, -3);
        }
        if (theDragon->mDragonDying >= DRAGON_DYING_TIME)
        {
            if (Cheats_IsSandbox())
                theDragon->DieNoLoot();
            else
                theDragon->DieWithLoot();   // the last zombie: this drops the level award
        }
        return;
    }
    // fly in (mSkyShots marks that it has arrived)
    if (theDragon->mSkyShots == 0)
    {
        theDragon->mPosX = std::max(HomeX(theDragon), theDragon->mPosX - (IsMech(theDragon) ? 0.8f : 1.5f));
        theDragon->mX = static_cast<int>(theDragon->mPosX);
        if (IsMech(theDragon) && aBoard->mMainCounter % 60 == 0)
        {
            theDragon->mApp->PlayFoley(FoleyType::FOLEY_THUMP);   // stomping in
            aBoard->ShakeBoard(2, -2);
        }
        if (theDragon->mPosX <= HomeX(theDragon))
            theDragon->mSkyShots = 1;
        return;
    }
    // nothing pushes it around (Blover, Hurrikale, knockback...): it's always at its spot or in its dive
    float aSwoop = DragonSwoopAmount(theDragon);
    // it lines its middle up with the lane it's dropping zombies into
    float aDiveY = static_cast<float>(aBoard->GridToPixelY(7, theDragon->mDragonDiveRow)) + 50.0f - DRAGON_CENTER_Y;
    theDragon->mPosX = HomeX(theDragon) + DRAGON_SWOOP_DX * aSwoop;
    theDragon->mPosY = HomeY(theDragon) + (aDiveY - HomeY(theDragon)) * aSwoop;
    theDragon->mX = static_cast<int>(theDragon->mPosX);
    theDragon->mY = static_cast<int>(theDragon->mPosY);
    theDragon->mZombieRect.mY = 80 - theDragon->mY;   // hit box: every lane, even mid-dive
    // Ice-shroom freezes it, butter stuns it, chill slows it
    if (theDragon->mIceTrapCounter > 0)
    {
        theDragon->mIceTrapCounter--;
        return;
    }
    if (theDragon->mButteredCounter > 0)
    {
        theDragon->mButteredCounter--;
        return;
    }
    int aStep = 1;
    if (theDragon->mChilledCounter > 0)
    {
        theDragon->mChilledCounter--;
        if (aBoard->mMainCounter % 2 == 0)
            aStep = 0;
    }
    bool aAngry = theDragon->mDragonHP < DRAGON_HP / 2;

    // calling zombies: the dive is the only way zombies come in Sky 5
    if (theDragon->mDragonFireRow > 0)
    {
        int aBefore = theDragon->mDragonFireRow;
        theDragon->mDragonFireRow += aStep;
        int aCount = aAngry ? 3 : 2;
        for (int i = 0; i < aCount; i++)
        {
            int aDropAt = 90 + 30 * i;
            if (aBefore < aDropAt && theDragon->mDragonFireRow >= aDropAt)
            {
                if (IsMech(theDragon) && i == 0 && Sexy::Rand(3) == 0)
                    DinoMarsh_CallHerd(aBoard);   // the Zombot sometimes calls a herd as well
                DragonDropZombie(theDragon);
            }
        }
        if (theDragon->mDragonFireRow >= DRAGON_SWOOP_TIME)
        {
            theDragon->mDragonFireRow = 0;
            theDragon->mDragonSummonTimer = aAngry ? DRAGON_SUMMON_TIMER_ANGRY : DRAGON_SUMMON_TIMER;
        }
        return;   // no lightning while it dives
    }

    // lightning: mark some tiles, then strike them
    if (theDragon->mDragonFirePhase > 0)
    {
        theDragon->mDragonFirePhase -= aStep;
        if (theDragon->mDragonFirePhase <= 0)
        {
            theDragon->mDragonFirePhase = -(IsMech(theDragon) ? MECH_STOMP_FALL : DRAGON_BOLT_TIME);
            if (!IsMech(theDragon))
                DragonStrike(theDragon);   // (the Zombot's stomp lands near the end of the fall)
        }
    }
    else if (theDragon->mDragonFirePhase < 0)
    {
        int aBeforeFall = theDragon->mDragonFirePhase;
        theDragon->mDragonFirePhase += aStep;
        if (IsMech(theDragon) && aBeforeFall < -MECH_STOMP_FALL / 4 && theDragon->mDragonFirePhase >= -MECH_STOMP_FALL / 4)
            MechStomp(theDragon);   // the foot hits the ground
        if (theDragon->mDragonFirePhase >= 0)
        {
            theDragon->mDragonFirePhase = 0;
            theDragon->mDragonFireTimer = IsMech(theDragon) ? (aAngry ? MECH_STOMP_TIMER_ANGRY : MECH_STOMP_TIMER) :
                (aAngry ? DRAGON_BOLT_TIMER_ANGRY : DRAGON_BOLT_TIMER);
        }
    }
    else if ((theDragon->mDragonFireTimer -= aStep) <= 0)
    {
        if (IsMech(theDragon))
        {
            MechPickStomp(theDragon);
            theDragon->mDragonFirePhase = MECH_STOMP_WARN;
            theDragon->mApp->PlaySample(SOUND_LOWGROAN);   // the Brontosaurus is coming
        }
        else
        {
            DragonPickBolts(theDragon, aAngry ? DRAGON_BOLTS_ANGRY : DRAGON_BOLTS);
            theDragon->mDragonFirePhase = DRAGON_WARN_TIME;
        }
        theDragon->mApp->PlayFoley(FoleyType::FOLEY_BOSS_BOULDER_ATTACK);
    }

    // start a dive, but not in the middle of a lightning strike
    if ((theDragon->mDragonSummonTimer -= aStep) <= 0 && theDragon->mDragonFirePhase == 0)
    {
        theDragon->mDragonFireRow = 1;
        theDragon->mDragonDiveRow = Sexy::Rand(5);
        theDragon->mApp->PlayFoley(FoleyType::FOLEY_BOSS_BOULDER_ATTACK);
    }
}

// PvZ 1.5 Sandbox: the Jurassic Marsh 5 Zombot, anywhere
void SkyCity_MakeMechasaur(Zombie* theZombie)
{
    theZombie->mJurassicBully = true;
    SkyCity_MakeDragon(theZombie);
}

void SkyCity_DragonTakeDamage(Zombie* theZombie, int theDamage)
{
    if (theZombie->mDragonDying > 0 || theZombie->mSkyShots == 0)
        return;   // still flying in, or already going down
    theZombie->mDragonHP -= theDamage;
    theZombie->mJustGotShotCounter = 20;
    if (theZombie->mDragonHP > 0)
        return;
    theZombie->mDragonBoltCount = 0;   // (a Brontosaurus foot on its way stops too)
    // defeated! everything else falls with it, and no more zombies come
    theZombie->mDragonHP = 0;
    theZombie->mDragonDying = 1;
    theZombie->mDragonFirePhase = 0;
    theZombie->mApp->PlayFoley(FoleyType::FOLEY_BOSS_EXPLOSION_SMALL);
    if (Cheats_IsSandbox())
        return;   // Sandbox: it just falls
    Cheats_SetDragonDefeated();
    Board* aBoard = theZombie->mBoard;
    aBoard->mCurrentWave = aBoard->mNumWaves;
    for (Zombie* aZombie : aBoard->mZombies)
    {
        if (aZombie != theZombie && !aZombie->mDead && !aZombie->IsDeadOrDying())
            aZombie->DieNoLoot();
    }
}

void SkyCity_DrawDragon(Zombie* theZombie, Graphics* g)
{
    Image* aImage = ModArt_Get(IsMech(theZombie) ? "jurassic_zombot" : "sky_dragon");
    if (aImage == nullptr)
        return;
    int aCounter = theZombie->mBoard ? theZombie->mBoard->mMainCounter : theZombie->mApp->mAppCounter;
    float aBob = sinf(aCounter * 0.03f) * (IsMech(theZombie) ? 2.0f : 6.0f);
    float aDrop = theZombie->mDragonDying * theZombie->mDragonDying * 0.02f;   // speeds up as it falls
    float x = 0.0f, y = aBob + aDrop;
    Graphics aG(*g);
    if (theZombie->mDragonDying > 0)
    {
        aG.SetColorizeImages(true);
        aG.SetColor(Color(255, 255, 255, std::max(0, 255 - theZombie->mDragonDying * 2)));
        aG.DrawImageF(aImage, x + ((aCounter / 2) % 2 == 0 ? -3.0f : 3.0f), y);
        return;
    }
    if (theZombie->mIceTrapCounter > 0)
    {
        aG.SetColorizeImages(true);
        aG.SetColor(Color(150, 200, 255));
    }
    aG.DrawImageF(aImage, x, y);
    if (theZombie->mJustGotShotCounter > 0)
    {
        aG.SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
        aG.SetColorizeImages(true);
        aG.SetColor(Color(255, 255, 255, theZombie->mJustGotShotCounter * 5));
        aG.DrawImageF(aImage, x, y);
    }
}

static Zombie* FindDragon(Board* theBoard)
{
    for (Zombie* aZombie : theBoard->mZombies)
        if (!aZombie->mDead && aZombie->mSkyDragon)
            return aZombie;
    return nullptr;
}

static void DrawBossBar(Graphics* g, Zombie* theBoss, const char* theName)
{
    int aBarX = 250, aBarY = 8, aBarW = 300;
    g->SetColor(Color(0, 0, 0, 200));
    g->FillRect(aBarX - 2, aBarY - 2, aBarW + 4, 18);
    g->SetColor(Color(70, 20, 20));
    g->FillRect(aBarX, aBarY, aBarW, 14);
    g->SetColor(Color(200, 40, 40));
    g->FillRect(aBarX, aBarY, aBarW * std::max(0, theBoss->mDragonHP) / DRAGON_HP, 14);
    PvzpDrawString(g, theName, 400, aBarY + 30, FONT_BRIANNETOD16, Color(255, 230, 200), DS_ALIGN_CENTER);
}

static void FillOval(Graphics* g, float theCX, float theCY, float theRX, float theRY, const Color& theColor)
{
    g->SetColor(theColor);
    int aTop = static_cast<int>(theCY - theRY), aBottom = static_cast<int>(theCY + theRY);
    for (int y = aTop; y <= aBottom; y++)
    {
        float t = (y - theCY) / theRY;
        float aHalf = theRX * sqrtf(std::max(0.0f, 1.0f - t * t));
        g->FillRect(static_cast<int>(theCX - aHalf), y, static_cast<int>(aHalf * 2.0f) + 1, 1);
    }
}

// the Brontosaurus's foot: a shadow that grows over the 3x3 square, then the leg comes down
static void DrawMechStomp(Board* theBoard, Graphics* g, Zombie* theMech)
{
    int aPhase = theMech->mDragonFirePhase;
    if (aPhase == 0 || theMech->mDragonBoltCount < 1)
        return;
    int aCol = theMech->mDragonBoltCol[0], aRow = theMech->mDragonBoltRow[0];
    float cx = static_cast<float>(theBoard->GridToPixelX(aCol, aRow)) + 40.0f;
    float cy = static_cast<float>(theBoard->GridToPixelY(aCol, aRow)) + 55.0f;
    float aDrop;   // 0: foot up in the sky, 1: on the ground
    if (aPhase > 0)
    {
        float aGrow = 1.0f - static_cast<float>(aPhase) / MECH_STOMP_WARN;   // 0 -> 1
        FillOval(g, cx + 10.0f, cy + 15.0f, 40.0f + 75.0f * aGrow, 50.0f + 90.0f * aGrow, Color(0, 0, 0, 60 + static_cast<int>(70 * aGrow)));
        if ((aPhase / 10) % 2 == 0)
            PvzpDrawString(g, "!", static_cast<int>(cx), static_cast<int>(cy + 14), FONT_HOUSEOFTERROR28, Color(255, 120, 80), DS_ALIGN_CENTER);
        aDrop = aPhase < 30 ? (30 - aPhase) / 30.0f * 0.25f : 0.0f;   // the foot starts to show at the top
    }
    else
    {
        float aFall = static_cast<float>(MECH_STOMP_FALL + aPhase) / MECH_STOMP_FALL;   // 0 -> 1 over the fall
        aDrop = 0.25f + 0.75f * std::min(1.0f, aFall * 1.35f);
        FillOval(g, cx + 10.0f, cy + 15.0f, 115.0f, 140.0f, Color(0, 0, 0, 130));
    }
    // the leg and foot: grey-green, like a Brontosaurus
    float aFootY = -200.0f + (cy + 20.0f + 200.0f) * aDrop;   // where the sole is
    Color aSkin(120, 140, 105), aShade(85, 100, 75), aNail(230, 220, 190);
    g->SetColor(aShade);
    g->FillRect(static_cast<int>(cx - 60), -60, 150, static_cast<int>(aFootY + 60.0f - 60.0f));
    g->SetColor(aSkin);
    g->FillRect(static_cast<int>(cx - 50), -60, 130, static_cast<int>(aFootY + 60.0f - 60.0f));
    FillOval(g, cx + 10.0f, aFootY - 30.0f, 110.0f, 50.0f, aSkin);
    for (int t = 0; t < 4; t++)
        FillOval(g, cx - 75.0f + t * 50.0f, aFootY - 5.0f, 16.0f, 10.0f, aNail);
}

void SkyCity_DrawBossOverlay(Board* theBoard, Graphics* g)
{
    Zombie* aDragon = FindDragon(theBoard);
    if (aDragon == nullptr || aDragon->mDragonDying > 0)
        return;
    if (IsMech(aDragon))
    {
        DrawMechStomp(theBoard, g, aDragon);
        DrawBossBar(g, aDragon, "ZOMBOT DINOTRONIC MECHASAUR");
        return;
    }
    // the tiles it's about to strike, then the lightning bolts
    for (int i = 0; aDragon->mDragonFirePhase != 0 && i < aDragon->mDragonBoltCount; i++)
    {
        int aCol = aDragon->mDragonBoltCol[i], aRow = aDragon->mDragonBoltRow[i];
        int aX = theBoard->GridToPixelX(aCol, aRow), aY = theBoard->GridToPixelY(aCol, aRow);
        int aCX = aX + 40, aCY = aY + 50;
        if (aDragon->mDragonFirePhase > 0)
        {
            int aAlpha = (aDragon->mDragonFirePhase / 8) % 2 == 0 ? 110 : 50;
            g->SetColor(Color(255, 240, 60, aAlpha));
            g->FillRect(aX + 4, aY + 8, 72, 80);
            PvzpDrawString(g, "!", aCX, aCY + 14, FONT_HOUSEOFTERROR28, Color(255, 250, 120), DS_ALIGN_CENTER);
        }
        else
        {
            // a jagged bolt from the top of the screen down to the tile; it flickers every few frames
            uint32_t aSeed = static_cast<uint32_t>(i * 7919 + (aDragon->mDragonFirePhase / 3) * 104729);
            auto aRand = [&aSeed](int theRange) {
                aSeed = aSeed * 1664525u + 1013904223u;
                return static_cast<int>((aSeed >> 16) % static_cast<uint32_t>(theRange));
            };
            int aAlpha = std::min(255, -aDragon->mDragonFirePhase * 8);
            const int kSegments = 8;
            int aPrevX = aCX + aRand(60) - 30, aPrevY = -20;
            for (int s = 1; s <= kSegments; s++)
            {
                int aNextY = -20 + (aCY + 20) * s / kSegments;
                int aNextX = (s == kSegments) ? aCX : aCX + aRand(50) - 25;
                g->SetColor(Color(150, 170, 255, aAlpha / 2));
                for (int d = -3; d <= 3; d++)
                    g->DrawLine(aPrevX + d, aPrevY, aNextX + d, aNextY);
                g->SetColor(Color(255, 255, 255, aAlpha));
                for (int d = -1; d <= 1; d++)
                    g->DrawLine(aPrevX + d, aPrevY, aNextX + d, aNextY);
                aPrevX = aNextX;
                aPrevY = aNextY;
            }
            g->SetColor(Color(220, 230, 255, aAlpha / 2));
            g->FillRect(aCX - 30, aCY - 8, 60, 16);
        }
    }
    DrawBossBar(g, aDragon, "ZOMBOT DARK DRAGON");
}

bool SkyCity_UpdateZombie(Zombie* theZombie)
{
    if (theZombie->mSkyDragon)
    {
        if (theZombie->mBoard && theZombie->mApp->mGameScene == GameScenes::SCENE_PLAYING)
            UpdateDragon(theZombie);
        return true;   // the dragon moves itself
    }
    if (theZombie->mSkyParachute)
    {
        // floats gently down and away, swaying under its parachute
        theZombie->mSkyFall++;
        float t = std::min(theZombie->mSkyFall / static_cast<float>(SKY_PARACHUTE_TIME), 1.0f);
        theZombie->mScaleZombie = theZombie->mSkyFallScale * (1.0f - 0.35f * t);
        theZombie->mPosY += 0.6f;
        theZombie->mPosX += 0.25f + sinf(theZombie->mSkyFall * 0.05f) * 0.6f;
        theZombie->mX = static_cast<int>(theZombie->mPosX);
        theZombie->mY = static_cast<int>(theZombie->mPosY);
        if (theZombie->mSkyFall >= SKY_PARACHUTE_TIME)
            theZombie->DieNoLoot();
        return true;
    }
    if (theZombie->mSkyFall > 0)
    {
        theZombie->mSkyFall++;
        float t = std::min(theZombie->mSkyFall / static_cast<float>(SKY_FALL_TIME), 1.0f);
        theZombie->mScaleZombie = theZombie->mSkyFallScale * (1.0f - 0.85f * t);
        if (theZombie->mSkyFall >= SKY_FALL_TIME)
            theZombie->DieNoLoot();
        return true;
    }
    if (theZombie->mSkyConfused > 0)
    {
        if (--theZombie->mSkyConfused <= 0)
            StartFalling(theZombie);
        return true;
    }

    if (theZombie->mSkyAttacker && theZombie->mBoard && theZombie->mApp->mGameScene == GameScenes::SCENE_PLAYING)
        UpdateImpAttacker(theZombie);
    if (theZombie->mSkyCarrier && theZombie->mBoard && theZombie->mApp->mGameScene == GameScenes::SCENE_PLAYING &&
        !theZombie->IsDeadOrDying())
    {
        if (theZombie->mJustGotShotCounter > 0)
            theZombie->mJustGotShotCounter--;
        theZombie->mRow = 0;   // stays up top
        if (theZombie->mSkyShots < SKY_CARRIER_SHOTS)
            UpdateImpCarrier(theZombie);   // hovers in place
        else if (--theZombie->mSkyShotTimer <= 0)
        {
            theZombie->mPosX += 3.0f;      // out of imps: flies away to the right
            if (theZombie->mPosX > 900.0f)
            {
                theZombie->DieNoLoot();
                return true;
            }
        }
        theZombie->mX = static_cast<int>(theZombie->mPosX);
        return true;                       // it moves itself (it doesn't walk)
    }
    if (theZombie->mSkyCarrierImp)
    {
        if (CarrierImpHitUmbrella(theZombie))
            return true;
        if (theZombie->mZombiePhase == ZombiePhase::PHASE_ZOMBIE_NORMAL && !theZombie->mSandboxFlip)
            theZombie->mSandboxFlip = true;   // landed: turn around and head for the zombie side
        // walked off the deck into open air: out comes the parachute
        if (theZombie->mSandboxFlip && IsOverSky(theZombie) && !theZombie->IsDeadOrDying() &&
            theZombie->mZombiePhase == ZombiePhase::PHASE_ZOMBIE_NORMAL && theZombie->mBoard &&
            theZombie->mApp->mGameScene == GameScenes::SCENE_PLAYING)
        {
            theZombie->mSkyParachute = true;
            theZombie->mSkyFall = 1;
            theZombie->mSkyFallScale = theZombie->mScaleZombie;
            theZombie->mIsEating = false;
            theZombie->mApp->PlayFoley(FoleyType::FOLEY_THROW);
            return true;
        }
        return false;
    }

    // Anything out over the sky without a jetpack falls (popped Balloon zombies, Sandbox zombies)
    if (!IsOverSky(theZombie) || SkyCity_HasJetpack(theZombie) || theZombie->mBoard == nullptr ||
        theZombie->mApp->mGameScene != GameScenes::SCENE_PLAYING || theZombie->IsDeadOrDying() || theZombie->mInPool)
        return false;
    if (theZombie->mZombieHeight != ZombieHeight::HEIGHT_ZOMBIE_NORMAL)
        return false;
    ZombiePhase aPhase = theZombie->mZombiePhase;
    if (aPhase == ZombiePhase::PHASE_IMP_GETTING_THROWN || aPhase == ZombiePhase::PHASE_IMP_LANDING ||   // fired from a cannon
        aPhase == ZombiePhase::PHASE_BALLOON_FLYING || aPhase == ZombiePhase::PHASE_BALLOON_POPPING ||
        aPhase == ZombiePhase::PHASE_POLEVAULTER_IN_VAULT || aPhase == ZombiePhase::PHASE_RISING_FROM_GRAVE)
        return false;
    ZombieType aType = theZombie->mZombieType;
    if (aType == ZombieType::ZOMBIE_BUNGEE || aType == ZombieType::ZOMBIE_BOSS)
        return false;
    StartFalling(theZombie);
    return true;
}

static bool HasShipToAttack(Zombie* theZombie)
{
    return Cheats_IsSkyCity() && SkyCity_HasJetpack(theZombie) && !theZombie->mMindControlled && !theZombie->IsWalkingBackwards();
}

void SkyCity_StopAtShip(Zombie* theZombie)
{
    if (ImpIsHolding(theZombie) && theZombie->mPosX < SKY_IMP_HOLD_X)
        theZombie->mPosX = SKY_IMP_HOLD_X;   // Imp Attacker: hover here and shoot
    if (CarrierIsHolding(theZombie) && theZombie->mPosX < SKY_CARRIER_HOLD_X)
        theZombie->mPosX = SKY_CARRIER_HOLD_X;   // Imp Carrier: hover here and fire imps
    if (!HasShipToAttack(theZombie))
        return;
    float aStop = static_cast<float>(SKY_DECK_RIGHT + SKY_PARK_GAP - theZombie->mZombieRect.mX);
    if (theZombie->mPosX < aStop)
        theZombie->mPosX = aStop;
}

bool SkyCity_IsFlaming(Zombie* theZombie)
{
    return HasShipToAttack(theZombie) && !theZombie->IsDeadOrDying() && theZombie->mIceTrapCounter == 0 &&
        theZombie->mPosX + theZombie->mZombieRect.mX <= SKY_DECK_RIGHT + SKY_PARK_GAP + 1;
}

static void DrawJetpackAt(Graphics* g, float theX, float theY, float theScale, int theFlicker)
{
    // Bubba's jetpack: the tank on the zombie's back, two flame drawings taking turns underneath
    if (ModArt_Get("jetpack") != nullptr)
    {
        ModArt_DrawScaled(g, theFlicker % 2 == 0 ? "jetpack_flame_1" : "jetpack_flame_2", theX + 76.0f * theScale, theY + 70.0f * theScale, theScale);
        ModArt_DrawScaled(g, "jetpack", theX + 72.0f * theScale, theY + 42.0f * theScale, theScale);
        return;
    }
    ScaledPen p{ g, theX, theY, theScale };
    float x = 76.0f, y = 44.0f;
    for (int aTank = 0; aTank < 2; aTank++)   // exhaust flames, flickering
    {
        float tx = x + aTank * 10;
        g->SetColor(Color(255, 140, 30, 220));
        p.Rect(tx + 1, y + 34, 6, 10.0f + theFlicker * 3);
        g->SetColor(Color(255, 230, 90, 230));
        p.Rect(tx + 2, y + 34, 4, 5.0f + theFlicker * 2);
    }
    for (int aTank = 0; aTank < 2; aTank++)   // two tanks
    {
        float tx = x + aTank * 10;
        g->SetColor(Color(70, 75, 85));
        p.Rect(tx, y, 9, 34);
        g->SetColor(Color(150, 160, 175));
        p.Rect(tx + 1, y + 1, 7, 32);
        g->SetColor(Color(200, 60, 40));
        p.Rect(tx + 1, y + 4, 7, 4);
        g->SetColor(Color(90, 95, 105));
        p.Rect(tx + 2, y + 30, 5, 5);   // nozzle
    }
}

// Imp Attacker's pea blaster, held out in front
static void DrawBlasterAt(Graphics* g, float theX, float theY, float theScale)
{
    if (ModArt_DrawScaled(g, "imp_blaster", theX - 4.0f * theScale, theY + 48.0f * theScale, theScale))   // Bubba's blaster
        return;
    ScaledPen p{ g, theX, theY, theScale };
    g->SetColor(Color(60, 60, 70));
    p.Rect(4, 58, 26, 8);
    g->SetColor(Color(90, 160, 60));
    p.Rect(0, 57, 8, 10);
    g->SetColor(Color(40, 40, 45));
    p.Rect(22, 64, 6, 10);
}

// Imp Attacker: rides a little gold ship (Bubba's) with a cannon in its nose, instead of a jetpack.
// Drawn in front of the imp, so it sits down inside it.

static bool DrawImpShipAt(Graphics* g, float theX, float theY, float theScale)
{
    return ModArt_DrawScaled(g, "imp_ship", theX + IMP_SHIP_X * theScale, theY + IMP_SHIP_Y * theScale, theScale);
}

void SkyCity_DrawJetpack(Zombie* theZombie, Graphics* g, float theX, float theY)
{
    if (!SkyCity_HasJetpack(theZombie))
        return;
    if (theZombie->mSkyAttacker && ModArt_Get("imp_ship") != nullptr)
        return;   // its ship is drawn in front of it instead (SkyCity_DrawFlame)
    DrawJetpackAt(g, theX, theY, 1.0f, (theZombie->mBoard->mMainCounter / 3 + theZombie->mRow) % 3);
    DrawCloak(theZombie, g, theX, theY);
    if (theZombie->mSkyAttacker)
        DrawBlasterAt(g, theX + 10.0f, theY + 10.0f, 1.0f);
}

void SkyCity_DrawAlmanacExtras(Graphics* g, Zombie* theZombie, int theKind)
{
    ZombieDrawPosition aDrawPos;
    theZombie->GetDrawPos(aDrawPos);
    float x = aDrawPos.mImageOffsetX, y = aDrawPos.mImageOffsetY + aDrawPos.mBodyY;
    int aCounter = theZombie->mApp->mAppCounter;
    if (theKind == 1)
    {
        DrawJetpackAt(g, x, y, 1.0f, (aCounter / 3) % 3);
        DrawCloakAt(g, x, y, 1.0f, aCounter, 0, false);
    }
    else if (theKind == 3)
    {
        ModArt_Draw(g, (aCounter / 4) % 2 == 0 ? "jetpack_flame_1" : "jetpack_flame_2", x + CARRIER_CANNON_X + 30.0f, y + CARRIER_CANNON_Y + 60.0f);
        ModArt_Draw(g, "imp_carrier_cannon", x + CARRIER_CANNON_X, y + CARRIER_CANNON_Y);
    }
    else if (theKind == 2)
    {
        if (!DrawImpShipAt(g, x, y, 1.0f))
        {
            DrawJetpackAt(g, x, y, 1.0f, (aCounter / 3) % 3);
            DrawBlasterAt(g, x + 10.0f, y + 10.0f, 1.0f);
        }
    }
}

void SkyCity_DrawAlmanacIcon(Graphics* g, int theX, int theY, int theKind)
{
    // the small Almanac pictures are drawn at half size
    if (theKind == 1)
    {
        DrawJetpackAt(g, static_cast<float>(theX), static_cast<float>(theY), 0.5f, 0);
        DrawCloakAt(g, static_cast<float>(theX), static_cast<float>(theY), 0.5f, 0, 0, false);
    }
    else if (theKind == 3)
    {
        ModArt_DrawScaled(g, "imp_carrier_cannon", theX + CARRIER_CANNON_X * 0.5f, theY + CARRIER_CANNON_Y * 0.5f, 0.5f);
    }
    else if (theKind == 2)
    {
        if (!DrawImpShipAt(g, static_cast<float>(theX), static_cast<float>(theY), 0.5f))
        {
            DrawJetpackAt(g, static_cast<float>(theX), static_cast<float>(theY), 0.5f, 0);
            DrawBlasterAt(g, theX + 5.0f, theY + 5.0f, 0.5f);
        }
    }
}

static void DrawParachute(Zombie* theZombie, Graphics* g, float theX, float theY)
{
    // opens over the first few frames; red and white panels with strings to the imp
    float aOpen = std::min(1.0f, theZombie->mSkyFall / 12.0f);
    float s = theZombie->mSkyFallScale > 0.0f ? theZombie->mScaleZombie / theZombie->mSkyFallScale : 1.0f;   // shrinks with the imp
    float aCX = theX + 70.0f * s, aTop = theY - 25.0f * s;
    float aRadius = 42.0f * aOpen * s;
    float aHeight = 30.0f * aOpen * s;
    float aHandX1 = theX + 58.0f * s, aHandX2 = theX + 84.0f * s, aHandY = theY + 50.0f * s;
    g->SetColor(Color(60, 60, 60));
    g->DrawLine(static_cast<int>(aCX - aRadius), static_cast<int>(aTop + aHeight), static_cast<int>(aHandX1), static_cast<int>(aHandY));
    g->DrawLine(static_cast<int>(aCX), static_cast<int>(aTop + aHeight), static_cast<int>(aHandX1 + 6), static_cast<int>(aHandY));
    g->DrawLine(static_cast<int>(aCX), static_cast<int>(aTop + aHeight), static_cast<int>(aHandX2 - 6), static_cast<int>(aHandY));
    g->DrawLine(static_cast<int>(aCX + aRadius), static_cast<int>(aTop + aHeight), static_cast<int>(aHandX2), static_cast<int>(aHandY));
    // the canopy: a half dome, one row at a time
    for (int i = 0; i < static_cast<int>(aHeight); i++)
    {
        float aRowT = 1.0f - static_cast<float>(i) / std::max(aHeight, 1.0f);   // 1 at the top
        float aHalf = aRadius * sqrtf(std::max(0.0f, 1.0f - aRowT * aRowT));
        int aPanels = 6;
        float aPanelW = aHalf * 2.0f / aPanels;
        for (int p = 0; p < aPanels; p++)
        {
            g->SetColor(p % 2 == 0 ? Color(220, 40, 40) : Color(245, 245, 245));
            g->FillRect(static_cast<int>(aCX - aHalf + p * aPanelW), static_cast<int>(aTop + i), static_cast<int>(aPanelW + 1.0f), 1);
        }
    }
}

void SkyCity_DrawFlame(Zombie* theZombie, Graphics* g, float theX, float theY)
{
    if (theZombie->mSkyParachute)
    {
        DrawParachute(theZombie, g, theX, theY);
        return;
    }
    if (theZombie->mSkyAttacker && SkyCity_HasJetpack(theZombie))
        DrawImpShipAt(g, theX, theY, 1.0f);   // the imp sits in its ship
    if (theZombie->mSkyConfused > 0)
    {
        // a "?" over its head while it realizes the jetpack is gone
        PvzpDrawString(g, "?", static_cast<int>(theX) + 70, static_cast<int>(theY) + 4, FONT_HOUSEOFTERROR28, Color(255, 255, 255), DS_ALIGN_CENTER);
        return;
    }
    if (!SkyCity_IsFlaming(theZombie))
        return;
    int x = static_cast<int>(theX) + 34, y = static_cast<int>(theY) + 62;
    int aCounter = theZombie->mBoard->mMainCounter + theZombie->mRow * 7;
    // the gun
    g->SetColor(Color(60, 60, 65));
    g->FillRect(x, y - 2, 16, 6);
    // a short, flickering flame toward the ship
    for (int i = 0; i < 7; i++)
    {
        int aLen = 6 + ((aCounter / 2 + i * 5) % 7);
        int aSpread = i * 2;
        int fx = x - 4 - i * 6;
        g->SetColor(i < 2 ? Color(255, 245, 160, 230) : i < 4 ? Color(255, 190, 60, 210) : Color(240, 90, 30, 170));
        g->FillRect(fx - aLen / 2, y - aSpread / 2 - 2, aLen, 5 + aSpread);
    }
}

