#include "Primal.h"
#include "Board.h"
#include "Plant.h"
#include "Projectile.h"
#include "../LawnApp.h"
#include "graphics/Graphics.h"
#include <algorithm>

using namespace Sexy;

SeedType Primal_BaseSeed(SeedType theSeedType)
{
    switch (theSeedType)
    {
    case SeedType::SEED_PRIMAL_SUNFLOWER:   return SeedType::SEED_SUNFLOWER;
    case SeedType::SEED_PRIMAL_PEASHOOTER:  return SeedType::SEED_PEASHOOTER;
    case SeedType::SEED_PRIMAL_POTATOMINE:  return SeedType::SEED_POTATOMINE;
    case SeedType::SEED_PRIMAL_WALLNUT:     return SeedType::SEED_WALLNUT;
    case SeedType::SEED_MEGA_CHOMPER:       return SeedType::SEED_CHOMPER;
    default:                                return SeedType::SEED_NONE;
    }
}

bool Primal_Is(const Plant* thePlant, SeedType theSpecial)
{
    return thePlant && thePlant->mMegaFusion == theSpecial && thePlant->mSeedType == Primal_BaseSeed(theSpecial);
}

void Primal_Setup(Plant* thePlant)
{
    if (Primal_Is(thePlant, SeedType::SEED_PRIMAL_WALLNUT))
        thePlant->mPlantHealth = 8000;
    else if (Primal_Is(thePlant, SeedType::SEED_PRIMAL_POTATOMINE) && thePlant->IsInPlay())
        thePlant->mStateCountdown = 500;   // 5 seconds instead of 15
}

bool Primal_SeedTint(SeedType theSeedType, Color& theColor)
{
    if (theSeedType == SeedType::SEED_MEGA_CHOMPER)
    {
        theColor = Color(150, 110, 200);   // dark purple
        return true;
    }
    if (Primal_BaseSeed(theSeedType) != SeedType::SEED_NONE)
    {
        theColor = Color(225, 165, 105);  // old, sun-baked amber
        return true;
    }
    return false;
}

bool Primal_Tint(const Plant* thePlant, Color& theColor)
{
    if (thePlant == nullptr || Primal_BaseSeed(thePlant->mMegaFusion) != thePlant->mSeedType)
        return false;
    return Primal_SeedTint(thePlant->mMegaFusion, theColor);
}

void Primal_OnFire(Plant* thePlant, Projectile* theProjectile)
{
    if (theProjectile == nullptr || !Primal_Is(thePlant, SeedType::SEED_PRIMAL_PEASHOOTER))
        return;
    theProjectile->mKnockback = true;
    theProjectile->mDamageMult = std::max(theProjectile->mDamageMult, 1) * 2;
}

bool Primal_BigSun(const Plant* thePlant)
{
    return Primal_Is(thePlant, SeedType::SEED_PRIMAL_SUNFLOWER);
}

int Primal_ChomperDigestTime(const Plant* thePlant, int theNormal)
{
    return Primal_Is(thePlant, SeedType::SEED_MEGA_CHOMPER) ? theNormal / 4 : theNormal;
}

int Primal_ChomperBiteDamage(const Plant* thePlant, int theNormal)
{
    return Primal_Is(thePlant, SeedType::SEED_MEGA_CHOMPER) ? theNormal * 10 : theNormal;
}

int Primal_PotatoRadius(const Plant* thePlant, int theNormal)
{
    return Primal_Is(thePlant, SeedType::SEED_PRIMAL_POTATOMINE) ? theNormal * 3 / 2 : theNormal;
}

void Primal_PotatoBlown(Plant* thePlant)
{
    if (!Primal_Is(thePlant, SeedType::SEED_PRIMAL_POTATOMINE) || thePlant->mBoard == nullptr || !thePlant->IsOnBoard())
        return;
    Board* aBoard = thePlant->mBoard;
    if (aBoard->CanPlantAt(thePlant->mPlantCol, thePlant->mRow, SeedType::SEED_POTATOMINE) == PlantingReason::PLANTING_OK)
        aBoard->AddPlant(thePlant->mPlantCol, thePlant->mRow, SeedType::SEED_POTATOMINE);
}

const char* Primal_ToolTip(SeedType theSeedType)
{
    switch (theSeedType)
    {
    case SeedType::SEED_PRIMAL_SUNFLOWER:   return "Makes big suns worth 50";
    case SeedType::SEED_PRIMAL_PEASHOOTER:  return "Heavy peas that do double damage\nand knock zombies back";
    case SeedType::SEED_PRIMAL_POTATOMINE:  return "Arms fast, blows up bigger, and a new\nPotato Mine pops up where it blew";
    case SeedType::SEED_PRIMAL_WALLNUT:     return "Twice as tough as a Wall-nut";
    case SeedType::SEED_MEGA_CHOMPER:       return "Chews 4 times as fast, and bites\nGargantuars for huge damage";
    default:                                return nullptr;
    }
}
