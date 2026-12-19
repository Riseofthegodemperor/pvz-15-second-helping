#include "Primal.h"
#include "Board.h"
#include "Plant.h"
#include "Projectile.h"
#include "Zombie.h"
#include "DinoMarsh.h"
#include "../LawnApp.h"
#include "../Resources.h"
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
    case SeedType::SEED_PERFUME_SHROOM:     return SeedType::SEED_HYPNOSHROOM;
    case SeedType::SEED_MEGA_CHOMPER:       return SeedType::SEED_CHOMPER;
    case SeedType::SEED_CORNUCOPIA_PULT:    return SeedType::SEED_CABBAGEPULT;
    case SeedType::SEED_APPLEJACK_SHOOTER:  return SeedType::SEED_PEASHOOTER;   // v2.64: just a Peashooter   // v2.32: not Jurassic, but built the same way
    default:                                return SeedType::SEED_NONE;
    }
}

bool Primal_Is(const Plant* thePlant, SeedType theSpecial)
{
    return thePlant && thePlant->mMegaFusion == theSpecial && thePlant->mSeedType == Primal_BaseSeed(theSpecial);
}

void Primal_Setup(Plant* thePlant)
{
    if (Primal_Is(thePlant, SeedType::SEED_PRIMAL_POTATOMINE) && thePlant->IsInPlay())
        thePlant->mStateCountdown = 500;   // 5 seconds instead of 15
}

// Danny: the Perfume-shroom hypnotizes every zombie and dinosaur in its lane, then it's used up
void Primal_Planted(Plant* thePlant)
{
    if (!Primal_Is(thePlant, SeedType::SEED_PERFUME_SHROOM) || thePlant->mBoard == nullptr || !thePlant->IsOnBoard())
        return;
    Board* aBoard = thePlant->mBoard;
    for (Zombie* aZombie : aBoard->mZombies)
    {
        if (aZombie->mDead || aZombie->IsDeadOrDying() || aZombie->mMindControlled || aZombie->mRow != thePlant->mRow)
            continue;
        if (aZombie->mZombieType == ZombieType::ZOMBIE_BOSS || aZombie->mSkyDragon)
            continue;
        aZombie->StartMindControlled();
    }
    DinoMarsh_HypnoLane(aBoard, thePlant->mRow);
    thePlant->mApp->PlaySample(SOUND_MINDCONTROLLED);
    thePlant->mApp->AddPvzpParticle(thePlant->mX + 40, thePlant->mY + 40, thePlant->mRenderOrder + 1, ParticleEffect::PARTICLE_FUMECLOUD);
    thePlant->Die();
}

bool Primal_SeedTint(SeedType theSeedType, Color& theColor)
{
    if (theSeedType == SeedType::SEED_CORNUCOPIA_PULT || theSeedType == SeedType::SEED_APPLEJACK_SHOOTER)
        return false;   // v2.32: drawn as Bubba's picture, no tint
    if (theSeedType == SeedType::SEED_PERFUME_SHROOM)
    {
        theColor = Color(255, 150, 225);   // perfume pink
        return true;
    }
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

// v2.32: what the Cornucopia-pult lobs, commonest first: kernel, cabbage, butter, iceberg lettuce, melon, winter melon
ProjectileType Cornucopia_PickShot(bool& theLettuce)
{
    theLettuce = false;
    int aRoll = Sexy::Rand(100);
    if (aRoll < 30) return ProjectileType::PROJECTILE_KERNEL;
    if (aRoll < 55) return ProjectileType::PROJECTILE_CABBAGE;
    if (aRoll < 70) return ProjectileType::PROJECTILE_BUTTER;
    if (aRoll < 82) { theLettuce = true; return ProjectileType::PROJECTILE_CABBAGE; }   // the Iceberg Lettuce's icy cabbage
    if (aRoll < 92) return ProjectileType::PROJECTILE_MELON;
    return ProjectileType::PROJECTILE_WINTERMELON;
}

void Primal_OnFire(Plant* thePlant, Projectile* theProjectile)
{
    if (theProjectile != nullptr && Primal_Is(thePlant, SeedType::SEED_APPLEJACK_SHOOTER) && theProjectile->mProjectileType == ProjectileType::PROJECTILE_PEA)
    {
        theProjectile->mCereal = Sexy::Rand(2) + 1;   // v2.64: an orange or a green ring, otherwise a normal pea
        return;
    }
    if (theProjectile == nullptr || !Primal_Is(thePlant, SeedType::SEED_PRIMAL_PEASHOOTER))
        return;
    theProjectile->mKnockback = true;
    theProjectile->mShortKnockback = true;   // PvZ 1.5 v1.96: every pea, but only a small push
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
    case SeedType::SEED_PRIMAL_PEASHOOTER:  return "Heavy peas that do double damage\nand nudge zombies back";
    case SeedType::SEED_PRIMAL_POTATOMINE:  return "Arms fast, blows up bigger, and a new\nPotato Mine pops up where it blew";
    case SeedType::SEED_PERFUME_SHROOM:     return "Hypnotizes every zombie and\ndinosaur in its lane";
    case SeedType::SEED_MEGA_CHOMPER:       return "Chews 4 times as fast, and bites\nGargantuars for huge damage";
    default:                                return nullptr;
    }
}
