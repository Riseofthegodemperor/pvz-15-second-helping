#include "Badges.h"   // PvZ 1.5 (v2.24)
#include "MegaGatling.h"
#include "Board.h"
#include "Plant.h"
#include "Projectile.h"
#include "PlantFood.h"
#include "../LawnApp.h"
#include "../PvzpLib/Reanimator.h"
#include "../PvzpLib/ReanimAtlas.h"
#include "../PvzpLib/PvzpFoley.h"
#include "../Resources.h"
#include "System/ReanimationLawn.h"
#include "ModArt.h"

void Skyshooter_DrawScarf(Sexy::Graphics* g, float theX, float theY, int theCounter);   // Plant.cpp
#include "graphics/Graphics.h"
#include <algorithm>
#include <cmath>
#include <cctype>
#include <string>

using namespace Sexy;

bool gMegaGatlingTintCachedFrame = false;

static const int MEGA_PLANT_FOOD_CHANCE = 4000;   // 1 in this many ticks: about every 40 seconds

bool MegaGatling_CanFuse(SeedType theSeedType)
{
    // every peashooter except Peashooter itself and the Mega Gatling (no Starfruit, no Torchwood)
    switch (theSeedType)
    {
    case SeedType::SEED_SNOWPEA:
    case SeedType::SEED_REPEATER:
    case SeedType::SEED_THREEPEATER:
    case SeedType::SEED_SPLITPEA:
    case SeedType::SEED_GATLINGPEA:
    case SeedType::SEED_SKYSHOOTER:
        return true;
    default:
        return false;
    }
}

Plant* MegaGatling_FusionTarget(Board* theBoard, int theGridX, int theGridY, SeedType theSeedType)
{
    if (theBoard == nullptr || !MegaGatling_CanFuse(theSeedType))
        return nullptr;
    Plant* aPlant = theBoard->GetTopPlantAt(theGridX, theGridY, PlantPriority::TOPPLANT_ONLY_NORMAL_POSITION);
    if (aPlant == nullptr || aPlant->mDead || !aPlant->mMegaGatling ||
        aPlant->mOnBungeeState == PlantOnBungeeState::GETTING_GRABBED_BY_BUNGEE)
        return nullptr;
    return aPlant;
}

static bool NameHasHelmet(const char* theName)
{
    if (theName == nullptr)
        return false;
    std::string aName(theName);
    std::transform(aName.begin(), aName.end(), aName.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return aName.find("helmet") != std::string::npos;
}

void MegaGatling_TintHelmet(Reanimation* theReanim)
{
    if (theReanim == nullptr || theReanim->mDefinition == nullptr || theReanim->mTrackInstances == nullptr)
        return;
    const ReanimatorTrackArray& aTracks = theReanim->mDefinition->mTracks;
    for (int i = 0; i < aTracks.count; i++)
    {
        const ReanimatorTrack& aTrack = aTracks.tracks[i];
        bool aHelmet = NameHasHelmet(aTrack.mName);
        // or a track that draws the helmet picture
        for (int f = 0; !aHelmet && f < aTrack.mTransforms.count; f++)
        {
            Image* aImage = aTrack.mTransforms.mTransforms[f].mImage;
            if (aImage == nullptr)
                continue;
            // once a reanim is packed into an atlas, its image pointers are small atlas numbers, not real images
            if (reinterpret_cast<uintptr_t>(aImage) <= 1000)
            {
                ReanimAtlas* aAtlas = theReanim->mDefinition->mReanimAtlas;
                ReanimAtlasImage* aAtlasImage = aAtlas ? aAtlas->GetEncodedReanimAtlas(aImage) : nullptr;
                aImage = aAtlasImage ? aAtlasImage->mOriginalImage : nullptr;
                if (aImage == nullptr)
                    continue;
            }
            if (NameHasHelmet(aImage->mFilePath.c_str()))
                aHelmet = true;
        }
        if (aHelmet)
            theReanim->mTrackInstances[i].mTrackColor = Color(45, 45, 50);
    }
}

void MegaGatling_Setup(Plant* thePlant)
{
    thePlant->mMegaGatling = true;
    LawnApp* aApp = thePlant->mApp;
    MegaGatling_TintHelmet(aApp->ReanimationTryToGet(thePlant->mBodyReanimID));
    MegaGatling_TintHelmet(aApp->ReanimationTryToGet(thePlant->mHeadReanimID));
}

void MegaGatling_Fuse(Plant* thePlant, SeedType theSeedType)
{
    thePlant->mMegaFusion = theSeedType;   // one at a time: replaces any earlier fusion
    if (!Cheats_IsSandbox())
        Badges_Give(thePlant->mApp, BADGE_FUSION);   // PvZ 1.5 (v2.24)
    thePlant->mEatenFlashCountdown = std::max(thePlant->mEatenFlashCountdown, 40);
    thePlant->mApp->PlaySample(SOUND_PLANTGROW);
    thePlant->mApp->AddPvzpParticle(thePlant->mX + 40, thePlant->mY + 40, static_cast<int>(RenderLayer::RENDER_LAYER_TOP),
        ParticleEffect::PARTICLE_PRESENT_PICKUP);
}

void MegaGatling_Update(Plant* thePlant)
{
    if (!thePlant->mMegaGatling || thePlant->mBoard == nullptr || thePlant->mDead ||
        thePlant->mApp->mGameScene != GameScenes::SCENE_PLAYING)
        return;
    if (Sexy::Rand(MEGA_PLANT_FOOD_CHANCE) == 0 && PlantFood_CanApply(thePlant))
        PlantFood_Apply(thePlant, true);   // he helps himself
}

static void FireInRow(Plant* thePlant, int theRow)
{
    if (theRow < 0 || theRow >= MAX_GRID_SIZE_Y || !thePlant->mBoard->RowCanHaveZombies(theRow))
        return;
    thePlant->Fire(nullptr, theRow, PlantWeapon::WEAPON_PRIMARY);
}

static bool OnPlantFood(Plant* thePlant)
{
    return thePlant->mPlantFoodCountdown > 0;
}

// PvZ 1.5 (Danny): his Plant Food storm changes with his fusion
//   Snow Pea: freezes his lane first, and the storm is frozen peas
//   Repeater: twice as many peas      Gatling Pea: three times as many
//   Threepeater: the storm also goes into the lanes above and below
//   Split Pea: every shot also fires one backwards
//   Skyshooter: lots of the peas knock zombies back
bool MegaGatling_PlantFoodTick(Plant* thePlant, int theTick)
{
    if (!thePlant->mMegaGatling)
        return false;
    SeedType aFusion = thePlant->mMegaFusion;
    bool aMain = theTick % 3 == 0;
    bool aShoot = aMain;
    if (aFusion == SeedType::SEED_REPEATER)
        aShoot = theTick % 3 != 2;   // 2 of every 3 ticks
    else if (aFusion == SeedType::SEED_GATLINGPEA)
        aShoot = true;               // every tick
    if (!aShoot)
        return true;
    thePlant->Fire(nullptr, thePlant->mRow, PlantWeapon::WEAPON_PRIMARY);
    if (aMain && aFusion == SeedType::SEED_THREEPEATER)
    {
        FireInRow(thePlant, thePlant->mRow - 1);
        FireInRow(thePlant, thePlant->mRow + 1);
    }
    if (aMain && aFusion == SeedType::SEED_SPLITPEA)
        thePlant->Fire(nullptr, thePlant->mRow, PlantWeapon::WEAPON_SECONDARY);
    return true;
}

// called every tick of a Gatling Pea's volley, after its own 4 shots (not on Plant Food: see above)

void MegaGatling_VolleyTick(Plant* thePlant)
{
    if (!thePlant->mMegaGatling || OnPlantFood(thePlant))
        return;
    int aCounter = thePlant->mShootingCounter;
    bool aMainShot = aCounter == 18 || aCounter == 35 || aCounter == 51 || aCounter == 68;
    switch (thePlant->mMegaFusion)
    {
    case SeedType::SEED_REPEATER:
        if (aCounter == 26 || aCounter == 60)
            thePlant->Fire(nullptr, thePlant->mRow, PlantWeapon::WEAPON_PRIMARY);   // 6 peas a volley
        break;
    case SeedType::SEED_GATLINGPEA:
        if (aCounter == 10 || aCounter == 26 || aCounter == 43 || aCounter == 60)
            thePlant->Fire(nullptr, thePlant->mRow, PlantWeapon::WEAPON_PRIMARY);   // 8 peas a volley
        break;
    case SeedType::SEED_THREEPEATER:
        if (aMainShot)
        {
            FireInRow(thePlant, thePlant->mRow - 1);
            FireInRow(thePlant, thePlant->mRow + 1);
        }
        break;
    case SeedType::SEED_SPLITPEA:
        if (aMainShot)
            thePlant->Fire(nullptr, thePlant->mRow, PlantWeapon::WEAPON_SECONDARY);   // one backwards with each
        break;
    default:
        break;
    }
}

ProjectileType MegaGatling_ProjectileType(Plant* thePlant, ProjectileType theType)
{
    if (thePlant->mMegaGatling && thePlant->mMegaFusion == SeedType::SEED_SNOWPEA && theType == ProjectileType::PROJECTILE_PEA)
        return ProjectileType::PROJECTILE_SNOWPEA;
    return theType;
}

void MegaGatling_OnFire(Plant* thePlant, Projectile* theProjectile, int theRow, PlantWeapon theWeapon)
{
    if (!thePlant->mMegaGatling || theProjectile == nullptr)
        return;
    if (thePlant->mMegaFusion == SeedType::SEED_SNOWPEA)
        thePlant->mApp->PlayFoley(FoleyType::FOLEY_SNOW_PEA_SPARKLES);
    if (theRow < thePlant->mRow)
    {
        theProjectile->mMotionType = ProjectileMotion::MOTION_THREEPEATER;
        theProjectile->mVelY = -3.0f;
        theProjectile->mShadowY += 80.0f;
    }
    else if (theRow > thePlant->mRow)
    {
        theProjectile->mMotionType = ProjectileMotion::MOTION_THREEPEATER;
        theProjectile->mVelY = 3.0f;
        theProjectile->mShadowY -= 80.0f;
    }
    if (theWeapon == PlantWeapon::WEAPON_SECONDARY)
    {
        theProjectile->mMotionType = ProjectileMotion::MOTION_BACKWARDS;
        theProjectile->mDamageRangeFlags = thePlant->GetDamageRangeFlags(PlantWeapon::WEAPON_PRIMARY);
    }
    if (thePlant->mMegaFusion == SeedType::SEED_SKYSHOOTER && Sexy::Rand(100) < (OnPlantFood(thePlant) ? 40 : 12))
        theProjectile->mKnockback = true;
}

// a filled five-point star, one row at a time
static void DrawStar(Graphics* g, float theCX, float theCY, float theRadius, const Color& theColor)
{
    float aPtX[10], aPtY[10];
    for (int i = 0; i < 10; i++)
    {
        float aAngle = -1.5707964f + i * 0.62831855f;
        float aR = (i % 2 == 0) ? theRadius : theRadius * 0.45f;
        aPtX[i] = theCX + cosf(aAngle) * aR;
        aPtY[i] = theCY + sinf(aAngle) * aR;
    }
    g->SetColor(theColor);
    int aTop = static_cast<int>(floorf(theCY - theRadius)), aBottom = static_cast<int>(ceilf(theCY + theRadius));
    for (int y = aTop; y <= aBottom; y++)
    {
        float aScan = y + 0.5f;
        float aHits[10];
        int aCount = 0;
        for (int i = 0; i < 10; i++)
        {
            int j = (i + 1) % 10;
            float y1 = aPtY[i], y2 = aPtY[j];
            if ((aScan >= y1 && aScan < y2) || (aScan >= y2 && aScan < y1))
                aHits[aCount++] = aPtX[i] + (aScan - y1) * (aPtX[j] - aPtX[i]) / (y2 - y1);
        }
        std::sort(aHits, aHits + aCount);
        for (int k = 0; k + 1 < aCount; k += 2)
            g->FillRect(static_cast<int>(aHits[k]), y, std::max(1, static_cast<int>(aHits[k + 1] - aHits[k] + 0.5f)), 1);
    }
}

// where the helmet is, from the stem's current position (it sways with the plant)
static const float MEGA_HELMET_X = 18.0f, MEGA_HELMET_Y = -34.0f;
static const float MEGA_STAR_GAP = 13.0f;
// Threepeater fusion: where his two extra heads go, from his real one
static const float MEGA_EXTRA_HEAD_X[2] = { -6.0f, -6.0f };
static const float MEGA_EXTRA_HEAD_Y[2] = { -28.0f, 22.0f };

static void DrawHelmetStars(Plant* thePlant, Graphics* g, float theX, float theY, int theCount)
{
    int aHeadX = 0, aHeadY = 0;
    if (thePlant->mApp->ReanimationTryToGet(thePlant->mBodyReanimID))
        thePlant->GetPeaHeadOffset(aHeadX, aHeadY);
    float aCX = theX + aHeadX + MEGA_HELMET_X, aCY = theY + aHeadY + MEGA_HELMET_Y;
    float aStart = aCX - MEGA_STAR_GAP * (theCount - 1) / 2.0f;
    for (int i = 0; i < theCount; i++)
    {
        DrawStar(g, aStart + i * MEGA_STAR_GAP, aCY, 6.5f, Color(120, 80, 0));       // dark edge
        DrawStar(g, aStart + i * MEGA_STAR_GAP, aCY, 5.0f, Color(255, 220, 40));     // gold
    }
}

void MegaGatling_DrawBadge(Plant* thePlant, Graphics* g, float theX, float theY)
{
    if (!thePlant->mMegaGatling || thePlant->mMegaFusion == SeedType::SEED_NONE)
        return;
    switch (thePlant->mMegaFusion)
    {
    case SeedType::SEED_SNOWPEA:
        return;   // he looks like a Snow Pea instead (MegaGatling_Tint)
    case SeedType::SEED_REPEATER:
        DrawHelmetStars(thePlant, g, theX, theY, 2);
        return;
    case SeedType::SEED_SKYSHOOTER:
    {
        // looks like a Skyshooter: his scarf
        int aCounter = thePlant->mBoard ? thePlant->mBoard->mMainCounter : thePlant->mApp->mAppCounter;
        Skyshooter_DrawScarf(g, theX, theY, aCounter + thePlant->mPlantCol * 7);
        return;
    }
    case SeedType::SEED_THREEPEATER:
    {
        // three heads: two more copies of his own head (they move and shoot with it), one up, one down
        Reanimation* aHead = thePlant->mApp->ReanimationTryToGet(thePlant->mHeadReanimID);
        if (aHead == nullptr)
            return;
        for (int i = 0; i < 2; i++)
        {
            Graphics aG(*g);
            aG.TranslateF(MEGA_EXTRA_HEAD_X[i], MEGA_EXTRA_HEAD_Y[i]);
            aHead->Draw(&aG);
        }
        return;
    }
    case SeedType::SEED_SPLITPEA:
    {
        // a second head on his back, facing backwards (the Split Pea's back head), and 3 stars
        thePlant->mApp->mReanimatorCache->DrawReanimatorFrame(g, theX, theY, ReanimationType::REANIM_SPLITPEA, "anim_splitpea_idle",
            DrawVariation::VARIATION_NORMAL);
        DrawHelmetStars(thePlant, g, theX, theY, 3);
        return;
    }
    default:
    {
        // a little picture of the plant it's fused with, by its shoulder
        Graphics aG(*g);
        aG.mScaleX = aG.mScaleY = 0.33f;
        thePlant->mApp->mReanimatorCache->DrawCachedPlant(&aG, theX + 50.0f, theY + 44.0f, thePlant->mMegaFusion, DrawVariation::VARIATION_NORMAL);
        return;
    }
    }
}

bool MegaGatling_Tint(Plant* thePlant, Color& theColor, Color& theAdditive)
{
    if (!thePlant->mMegaGatling || thePlant->mMegaFusion != SeedType::SEED_SNOWPEA)
        return false;
    theColor = Color(150, 215, 255);   // icy blue, like a Snow Pea
    theAdditive = Color(0, 35, 90);
    return true;
}

// ---- PvZ 1.5: Mega Threepeater ---------------------------------------------------------

bool MegaThreepeater_Is(Plant* thePlant)
{
    return thePlant && (thePlant->mSeedType == SeedType::SEED_MEGA_THREEPEATER ||
        (thePlant->mSeedType == SeedType::SEED_THREEPEATER && thePlant->mMegaFusion == SeedType::SEED_MEGA_THREEPEATER));
}

void MegaThreepeater_Setup(Plant* thePlant)
{
    thePlant->mMegaFusion = SeedType::SEED_MEGA_THREEPEATER;   // marks this Threepeater as the Mega one
}

// top lane: knockback peas, middle: snow peas, bottom: fire peas
ProjectileType MegaThreepeater_ProjectileType(Plant* thePlant, ProjectileType theType, int theRow)
{
    if (!MegaThreepeater_Is(thePlant) || theType != ProjectileType::PROJECTILE_PEA)
        return theType;
    if (theRow == thePlant->mRow)
        return ProjectileType::PROJECTILE_SNOWPEA;
    return theType;
}

void MegaThreepeater_OnFire(Plant* thePlant, Projectile* theProjectile, int theRow)
{
    if (!MegaThreepeater_Is(thePlant) || theProjectile == nullptr)
        return;
    if (theRow < thePlant->mRow)
    {
        theProjectile->mKnockback = true;
        theProjectile->mShortKnockback = true;   // PvZ 1.5 v1.96: every pea, but only a small push
    }
    else if (theRow > thePlant->mRow && theProjectile->mProjectileType == ProjectileType::PROJECTILE_PEA)
        theProjectile->ConvertToFireball(thePlant->mPlantCol);
    else if (theRow == thePlant->mRow && theProjectile->mProjectileType == ProjectileType::PROJECTILE_SNOWPEA)
        thePlant->mApp->PlayFoley(FoleyType::FOLEY_SNOW_PEA_SPARKLES);
}

static const char* MEGA_THREEPEATER_ART = "mega_threepeater";

bool MegaThreepeater_DrawPicture(Graphics* g, float theX, float theY)
{
    Image* aImage = ModArt_Get(MEGA_THREEPEATER_ART);
    if (aImage == nullptr)
        return false;
    // standing on the ground in the middle of the lawn square, leaning right like the Threepeater
    g->DrawImageF(aImage, theX + 44.0f - aImage->GetWidth() / 2.0f, theY + 84.0f - aImage->GetHeight());
    return true;
}

bool MegaThreepeater_DrawArt(Plant* thePlant, Graphics* g, float theX, float theY)
{
    return MegaGatling_DrawPlantPicture(thePlant, g, theX, theY, MEGA_THREEPEATER_ART);
}

// A plant drawn as one still picture (Mega Threepeater, the ice Snow Pea skin): a sway, a kick when it shoots, the usual flashes
// PvZ 1.5 (v2.61): a plant picture drawn at the plant's own size: on Crazy Dave's Street a plant is shrunk
// to its tile (Plant::mStreetScale), so the picture has to shrink with it
static void PictureDraw(Graphics& g, Image* theImage, float theLeft, float theTop, float theScale)
{
    if (theScale == 1.0f)
        g.DrawImageF(theImage, theLeft, theTop);
    else
        g.DrawImage(theImage, static_cast<int>(theLeft * theScale), static_cast<int>(theTop * theScale),
            std::max(1, static_cast<int>(theImage->GetWidth() * theScale)), std::max(1, static_cast<int>(theImage->GetHeight() * theScale)));
}

bool MegaGatling_DrawPlantPicture(Plant* thePlant, Graphics* g, float theX, float theY, const char* theArt)
{
    Image* aImage = ModArt_Get(theArt);
    if (aImage == nullptr)
        return false;

    // a gentle sway, and a little kick back when he shoots
    int aCounter = (thePlant->mBoard ? thePlant->mBoard->mMainCounter : thePlant->mApp->mAppCounter) + thePlant->mPlantCol * 23 + thePlant->mRow * 41;
    float aSway = sinf(aCounter * 0.045f) * 1.5f;
    float aKick = thePlant->mShootingCounter > 0 ? -2.0f : 0.0f;
    float aLeft = theX + 44.0f - aImage->GetWidth() / 2.0f + aSway + aKick;
    float aTop = theY + 84.0f - aImage->GetHeight();

    Graphics aG(*g);
    if (thePlant->mIsAsleep)
    {
        aG.SetColorizeImages(true);
        aG.SetColor(Color(150, 150, 170));
    }
    else if (thePlant->mSandboxHypno)
    {
        aG.SetColorizeImages(true);
        aG.SetColor(Color(235, 120, 255));   // hypnotized, like the reanim tint
    }
    PictureDraw(aG, aImage, aLeft, aTop, thePlant->mStreetScale);

    int aFlash = 0;
    if (thePlant->mHighlighted)
        aFlash = 196;
    else if (thePlant->mEatenFlashCountdown > 0)
        aFlash = std::clamp(thePlant->mEatenFlashCountdown * 3, 0, 255);
    if (aFlash > 0)
    {
        Graphics aFlashG(*g);
        aFlashG.SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
        aFlashG.SetColorizeImages(true);
        aFlashG.SetColor(Color(255, 255, 255, aFlash));
        PictureDraw(aFlashG, aImage, aLeft, aTop, thePlant->mStreetScale);
    }
    return true;
}

int MegaGatling_Count(Board* theBoard)
{
    int aCount = 0;
    for (Plant* aPlant : theBoard->mPlants)
    {
        if (!aPlant->mDead && aPlant->mMegaGatling)
            aCount++;
    }
    return aCount;
}
