#include "MegaDoom.h"
#include "Board.h"
#include "Plant.h"
#include "GridItem.h"
#include "Families.h"
#include "ModArt.h"
#include "../LawnApp.h"
#include "../Resources.h"
#include "../PvzpLib/PvzpFoley.h"
#include "../PvzpLib/PvzpParticle.h"
#include "graphics/Graphics.h"
#include <algorithm>
#include <cmath>

using namespace Sexy;

// How long he takes to grow: 10 seconds a stage, so 40 seconds from small to full size
static const int MEGA_DOOM_STAGE_TICKS = 1000;
static const int MEGA_DOOM_GROW_TICKS = MEGA_DOOM_STAGE_TICKS * 4;
static const int MEGA_DOOM_READY_TICKS = 200;       // he shakes at full size for 2 seconds, then blows
static const int MEGA_DOOM_RADIUS = 250;            // same blast as a Doom-shroom
static const int MEGA_DOOM_LAVA_TICKS = 36000;      // 6 minutes; a Doom-shroom crater lasts 3

static const char* kStageArt[5] = { "mega_doom_1", "mega_doom_2", "mega_doom_3", "mega_doom_4", "mega_doom_5" };

// mLaunchCounter counts up while he grows (it's saved with the level).
// mStateCountdown counts down at full size until he explodes (Plant::UpdateAbilities ticks it).

void MegaDoom_Init(Plant* thePlant)
{
    thePlant->mLaunchCounter = 0;
    thePlant->mStateCountdown = 0;
}

int MegaDoom_Stage(Plant* thePlant)
{
    if (!thePlant->IsOnBoard())
        return 4;   // seed packet, Almanac: show him grown up
    return 1 + std::clamp(thePlant->mLaunchCounter / MEGA_DOOM_STAGE_TICKS, 0, 4);
}

bool MegaDoom_IsLava(GridItem* theGridItem)
{
    return theGridItem && !theGridItem->mDead && theGridItem->mGridItemType == GridItemType::GRIDITEM_CRATER &&
        theGridItem->mSeedType == SeedType::SEED_MEGA_DOOM;
}

bool MegaDoom_IsLavaAt(Board* theBoard, int theGridX, int theGridY)
{
    if (theBoard == nullptr || theGridX < 0 || theGridX >= MAX_GRID_SIZE_X || theGridY < 0 || theGridY >= MAX_GRID_SIZE_Y)
        return false;
    return MegaDoom_IsLava(theBoard->GetCraterAt(theGridX, theGridY));
}

static void MakeLava(Board* theBoard, int theGridX, int theGridY)
{
    GridItem* aLava = theBoard->GetCraterAt(theGridX, theGridY);
    if (aLava == nullptr)
    {
        aLava = theBoard->AddACrater(theGridX, theGridY);
        aLava->mGridItemCounter = 0;
    }
    aLava->mSeedType = SeedType::SEED_MEGA_DOOM;   // marks the crater as lava
    aLava->mGridItemCounter = std::max(aLava->mGridItemCounter, MEGA_DOOM_LAVA_TICKS);
}

static void Explode(Plant* thePlant)
{
    Board* aBoard = thePlant->mBoard;
    LawnApp* aApp = thePlant->mApp;
    int aPosX = thePlant->mX + thePlant->mWidth / 2;
    int aPosY = thePlant->mY + thePlant->mHeight / 2;

    aApp->PlaySample(SOUND_DOOMSHROOM);
    aBoard->KillAllZombiesInRadius(thePlant->mRow, aPosX, aPosY, MEGA_DOOM_RADIUS, 3, true,
        thePlant->GetDamageRangeFlags(PlantWeapon::WEAPON_PRIMARY));
    aApp->AddPvzpParticle(aPosX, aPosY, static_cast<int>(RenderLayer::RENDER_LAYER_TOP), ParticleEffect::PARTICLE_DOOM);
    aBoard->ShakeBoard(3, -4);
    MakeLava(aBoard, thePlant->mPlantCol, thePlant->mRow);

    // he doesn't die: back to small, and he starts growing again
    thePlant->mLaunchCounter = 0;
    thePlant->mStateCountdown = 0;
}

void MegaDoom_Update(Plant* thePlant)
{
    if (thePlant->mBoard == nullptr || thePlant->mDead)
        return;

    if (thePlant->mLaunchCounter < MEGA_DOOM_GROW_TICKS)
    {
        int aOldStage = MegaDoom_Stage(thePlant);
        thePlant->mLaunchCounter += Family_IsBoosted(thePlant) ? 2 : 1;   // a Bombard-mint makes him grow twice as fast
        if (thePlant->mLaunchCounter >= MEGA_DOOM_GROW_TICKS)
        {
            thePlant->mLaunchCounter = MEGA_DOOM_GROW_TICKS;
            thePlant->mStateCountdown = MEGA_DOOM_READY_TICKS;
            thePlant->mApp->PlayFoley(FoleyType::FOLEY_REVERSE_EXPLOSION);   // the Doom-shroom wind-up
        }
        else if (MegaDoom_Stage(thePlant) != aOldStage)
        {
            thePlant->mApp->PlaySample(SOUND_PLANTGROW);
        }
        return;
    }

    if (thePlant->mStateCountdown <= 0)
        Explode(thePlant);
}

void MegaDoom_GrowNow(Plant* thePlant)
{
    if (thePlant->mLaunchCounter >= MEGA_DOOM_GROW_TICKS)
    {
        thePlant->mStateCountdown = std::min(thePlant->mStateCountdown, 50);   // already full size: blow sooner
        return;
    }
    thePlant->mLaunchCounter = MEGA_DOOM_GROW_TICKS;
    thePlant->mStateCountdown = 100;   // a second at full size so you can see him, then boom
    thePlant->mApp->PlayFoley(FoleyType::FOLEY_REVERSE_EXPLOSION);
}

// Bubba's picture for this stage, standing on the ground in the middle of the lawn square
static Image* DrawPicture(Graphics* g, float theX, float theY, int theStage, float theShakeX, float theShakeY)
{
    Image* aImage = ModArt_Get(kStageArt[std::clamp(theStage, 1, 5) - 1]);
    if (aImage == nullptr)
        return nullptr;
    float aLeft = theX + 40.0f - aImage->GetWidth() / 2.0f + theShakeX;
    float aTop = theY + 80.0f - aImage->GetHeight() + theShakeY;
    g->DrawImageF(aImage, aLeft, aTop);
    return aImage;
}

bool MegaDoom_DrawStage(Graphics* g, float theX, float theY, int theStage)
{
    Graphics aG(*g);
    aG.SetColorizeImages(false);
    return DrawPicture(&aG, theX, theY, theStage, 0.0f, 0.0f) != nullptr;
}

bool MegaDoom_DrawArt(Plant* thePlant, Graphics* g, float theX, float theY)
{
    int aStage = MegaDoom_Stage(thePlant);
    float aShakeX = 0.0f, aShakeY = 0.0f;
    if (aStage == 5 && thePlant->IsOnBoard() && !thePlant->mIsAsleep)
    {
        // full size and about to blow: he trembles
        aShakeX = static_cast<float>(Sexy::Rand(5) - 2);
        aShakeY = static_cast<float>(Sexy::Rand(3) - 1);
    }

    Graphics aG(*g);
    aG.SetColorizeImages(thePlant->mIsAsleep);
    if (thePlant->mIsAsleep)
        aG.SetColor(Color(150, 150, 170));   // asleep: a bit darker
    Image* aImage = DrawPicture(&aG, theX, theY, aStage, aShakeX, aShakeY);
    if (aImage == nullptr)
        return false;

    float aLeft = theX + 40.0f - aImage->GetWidth() / 2.0f + aShakeX;
    float aTop = theY + 80.0f - aImage->GetHeight() + aShakeY;
    int aFlash = 0;
    if (thePlant->mHighlighted)
        aFlash = 196;
    else if (thePlant->mEatenFlashCountdown > 0)
        aFlash = std::clamp(thePlant->mEatenFlashCountdown * 3, 0, 255);
    else if (aStage == 5 && thePlant->IsOnBoard() && thePlant->mBoard)
        aFlash = 60 + static_cast<int>(50.0f * sinf(thePlant->mBoard->mMainCounter * 0.3f));   // his cracks pulse
    if (aFlash > 0)
    {
        Graphics aFlashG(*g);
        aFlashG.SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
        aFlashG.SetColorizeImages(true);
        aFlashG.SetColor(aStage == 5 && !thePlant->mHighlighted && thePlant->mEatenFlashCountdown <= 0 ?
            Color(255, 60, 20, aFlash) : Color(255, 255, 255, aFlash));
        aFlashG.DrawImageF(aImage, aLeft, aTop);
    }
    return true;
}
