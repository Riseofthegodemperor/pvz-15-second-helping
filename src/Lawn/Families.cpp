#include "Board.h"
#include "Plant.h"
#include "Zombie.h"
#include "Families.h"
#include "Projectile.h"
#include "../LawnApp.h"
#include "../Resources.h"
#include "../GameConstants.h"
#include "../PvzpLib/PvzpCommon.h"
#include "../PvzpLib/PvzpFoley.h"
#include "graphics/Graphics.h"
#include <algorithm>
#include <string>
#include <vector>
#include "ModArt.h"
#include "Primal.h"   // PvZ 1.5

using namespace Sexy;

// ---- Families ------------------------------------------------------------------------

PlantFamily Family_Of(SeedType theSeedType)
{
    switch (theSeedType)
    {
    case SeedType::SEED_PEASHOOTER:
    case SeedType::SEED_APPLEJACK_SHOOTER:   // PvZ 1.5 (v2.64)
    case SeedType::SEED_REPEATER:
    case SeedType::SEED_THREEPEATER:
    case SeedType::SEED_SPLITPEA:
    case SeedType::SEED_GATLINGPEA:
    case SeedType::SEED_LEFTPEATER:
    case SeedType::SEED_STARFRUIT:
    case SeedType::SEED_TORCHWOOD:
    case SeedType::SEED_SKYSHOOTER:
    case SeedType::SEED_MEGA_GATLING:
    case SeedType::SEED_MEGA_THREEPEATER:
    case SeedType::SEED_PRIMAL_PEASHOOTER:
        return FAMILY_APPEASE;
    case SeedType::SEED_PRIMAL_SUNFLOWER:
    case SeedType::SEED_SUNFLOWER:
    case SeedType::SEED_TWINSUNFLOWER:
    case SeedType::SEED_SUNSHROOM:
    case SeedType::SEED_MOON_BEAN:
        return FAMILY_ENLIGHTEN;
    case SeedType::SEED_CHERRYBOMB:
    case SeedType::SEED_POTATOMINE:
    case SeedType::SEED_DOOMSHROOM:
    case SeedType::SEED_MEGA_DOOM:
    case SeedType::SEED_PRIMAL_POTATOMINE:
        return FAMILY_BOMBARD;
    case SeedType::SEED_WALLNUT:
    case SeedType::SEED_TALLNUT:
    case SeedType::SEED_PUMPKINSHELL:
    case SeedType::SEED_GARLIC:
    case SeedType::SEED_MACADAMIA:
    case SeedType::SEED_SPINAPPLE:
        return FAMILY_REINFORCE;
    case SeedType::SEED_SNOWPEA:
    case SeedType::SEED_ICESHROOM:
    case SeedType::SEED_WINTERMELON:
    case SeedType::SEED_ICEBERG_LETTUCE:
    case SeedType::SEED_HURRIKALE:
        return FAMILY_WINTER;
    case SeedType::SEED_CHOMPER:
    case SeedType::SEED_MEGA_CHOMPER:
    case SeedType::SEED_SQUASH:
    case SeedType::SEED_TANGLEKELP:
        return FAMILY_ENFORCE;
    case SeedType::SEED_PUFFSHROOM:
    case SeedType::SEED_FUMESHROOM:
    case SeedType::SEED_SCAREDYSHROOM:
    case SeedType::SEED_SEASHROOM:
    case SeedType::SEED_GLOOMSHROOM:
        return FAMILY_AIL;
    case SeedType::SEED_GRAVEBUSTER:
    case SeedType::SEED_LILYPAD:
    case SeedType::SEED_BLOVER:
    case SeedType::SEED_MAGNETSHROOM:
        return FAMILY_CONTAIN;
    case SeedType::SEED_HYPNOSHROOM:
    case SeedType::SEED_PERFUME_SHROOM:
    case SeedType::SEED_IMITATER:
        return FAMILY_ENCHANT;
    case SeedType::SEED_SPIKEWEED:
    case SeedType::SEED_SPIKEROCK:
    case SeedType::SEED_CACTUS:
    case SeedType::SEED_CATTAIL:
        return FAMILY_SPEAR;
    case SeedType::SEED_JALAPENO:
    case SeedType::SEED_GHOST_PEPPER:   // PvZ 1.5 (v2.28)
        return FAMILY_PEPPER;
    case SeedType::SEED_CABBAGEPULT:
    case SeedType::SEED_KERNELPULT:
    case SeedType::SEED_CORNUCOPIA_PULT:   // PvZ 1.5 (v2.32)
    case SeedType::SEED_MELONPULT:
    case SeedType::SEED_COBCANNON:
        return FAMILY_ARMA;
    default:
        return FAMILY_NONE;   // Plantern, Flower Pot, Coffee Bean, Umbrella Leaf, Marigold, Gold Magnet
    }
}

bool Family_IsMint(SeedType theSeedType)
{
    return theSeedType >= SeedType::SEED_MINT_APPEASE && theSeedType <= SeedType::SEED_MINT_ARMA;
}

PlantFamily Family_OfMint(SeedType theMint)
{
    if (!Family_IsMint(theMint))
        return FAMILY_NONE;
    return static_cast<PlantFamily>(FAMILY_APPEASE + (theMint - SeedType::SEED_MINT_APPEASE));
}

const char* Family_Name(PlantFamily theFamily)
{
    static const char* kNames[NUM_FAMILIES] = {
        "", "Appease-mint", "Enlighten-mint", "Bombard-mint", "Reinforce-mint", "Winter-mint", "Enforce-mint",
        "Ail-mint", "Contain-mint", "Enchant-mint", "Spear-mint", "Pepper-mint", "Arma-mint"
    };
    return theFamily > FAMILY_NONE && theFamily < NUM_FAMILIES ? kNames[theFamily] : "";
}

Color Family_Color(PlantFamily theFamily)
{
    switch (theFamily)
    {
    case FAMILY_APPEASE:    return Color(120, 230, 90);
    case FAMILY_ENLIGHTEN:  return Color(255, 225, 60);
    case FAMILY_BOMBARD:    return Color(255, 110, 70);
    case FAMILY_REINFORCE:  return Color(200, 150, 90);
    case FAMILY_WINTER:     return Color(120, 200, 255);
    case FAMILY_ENFORCE:    return Color(90, 190, 90);
    case FAMILY_AIL:        return Color(200, 130, 255);
    case FAMILY_CONTAIN:    return Color(110, 220, 200);
    case FAMILY_ENCHANT:    return Color(255, 130, 220);
    case FAMILY_SPEAR:      return Color(170, 255, 160);
    case FAMILY_PEPPER:     return Color(255, 80, 40);
    case FAMILY_ARMA:       return Color(180, 220, 80);
    default:                return Color(255, 255, 255);
    }
}

// ---- New plants ------------------------------------------------------------------------

bool Family_IsNewPlant(SeedType theSeedType)
{
    return theSeedType >= SeedType::SEED_ICEBERG_LETTUCE && theSeedType <= SeedType::SEED_APPLEJACK_SHOOTER;
}

const char* Family_NewPlantName(SeedType theSeedType)
{
    if (theSeedType == SeedType::SEED_ICEBERG_LETTUCE)
        return "Iceberg Lettuce";
    if (theSeedType == SeedType::SEED_MACADAMIA)
        return "Macadamia Nut";
    if (theSeedType == SeedType::SEED_HURRIKALE)
        return "Hurrikale";
    if (theSeedType == SeedType::SEED_SKYSHOOTER)
        return "Skyshooter";
    if (theSeedType == SeedType::SEED_SPINAPPLE)
        return "Spinapple";
    if (theSeedType == SeedType::SEED_MOON_BEAN)
        return "Moon Bean";
    if (theSeedType == SeedType::SEED_SKY_POT)
        return "Sky Pot";
    if (theSeedType == SeedType::SEED_MEGA_GATLING)
        return "Mega Gatling Pea";
    if (theSeedType == SeedType::SEED_MEGA_DOOM)
        return "Mega Doom-shroom";
    if (theSeedType == SeedType::SEED_MEGA_THREEPEATER)
        return "Mega Threepeater";
    if (theSeedType == SeedType::SEED_PRIMAL_SUNFLOWER)
        return "Primal Sunflower";
    if (theSeedType == SeedType::SEED_PRIMAL_PEASHOOTER)
        return "Primal Peashooter";
    if (theSeedType == SeedType::SEED_PRIMAL_POTATOMINE)
        return "Primal Potato Mine";
    if (theSeedType == SeedType::SEED_PERFUME_SHROOM)
        return "Perfume-shroom";
    if (theSeedType == SeedType::SEED_MEGA_CHOMPER)
        return "Mega Chomper";
    if (theSeedType == SeedType::SEED_GHOST_PEPPER)
        return "Ghost Pepper";
    if (theSeedType == SeedType::SEED_CORNUCOPIA_PULT)
        return "Cornucopia-pult";
    if (theSeedType == SeedType::SEED_APPLEJACK_SHOOTER)
        return "Applejack Shooter";
    if (Family_IsMint(theSeedType))
        return Family_Name(Family_OfMint(theSeedType));
    return nullptr;
}

StoreItem Family_StoreItemForSeed(SeedType theSeedType)
{
    if (theSeedType == SeedType::SEED_ICEBERG_LETTUCE)
        return StoreItem::STORE_ITEM_PLANT_ICEBERG_LETTUCE;
    if (theSeedType == SeedType::SEED_MACADAMIA)
        return StoreItem::STORE_ITEM_PLANT_MACADAMIA;
    if (theSeedType == SeedType::SEED_HURRIKALE)
        return StoreItem::STORE_ITEM_PLANT_HURRIKALE;
    if (theSeedType == SeedType::SEED_SKYSHOOTER)
        return StoreItem::STORE_ITEM_PLANT_SKYSHOOTER;   // won, not bought
    if (theSeedType == SeedType::SEED_SPINAPPLE)
        return StoreItem::STORE_ITEM_PLANT_SPINAPPLE;    // won, not bought
    if (theSeedType == SeedType::SEED_MOON_BEAN)
        return StoreItem::STORE_ITEM_PLANT_MOON_BEAN;    // won, not bought
    if (theSeedType == SeedType::SEED_SKY_POT)
        return StoreItem::STORE_ITEM_PLANT_SKY_POT;      // won, not bought
    if (theSeedType == SeedType::SEED_MEGA_GATLING)
        return StoreItem::STORE_ITEM_PLANT_MEGA_GATLING;
    if (theSeedType == SeedType::SEED_MEGA_DOOM)
        return StoreItem::STORE_ITEM_PLANT_MEGA_DOOM;
    if (theSeedType == SeedType::SEED_MEGA_THREEPEATER)
        return StoreItem::STORE_ITEM_PLANT_MEGA_THREEPEATER;
    if (theSeedType == SeedType::SEED_MEGA_CHOMPER)
        return StoreItem::STORE_ITEM_PLANT_MEGA_CHOMPER;
    if (Family_IsMint(theSeedType))
        return static_cast<StoreItem>(StoreItem::STORE_ITEM_MINT_APPEASE + (theSeedType - SeedType::SEED_MINT_APPEASE));
    return StoreItem::STORE_ITEM_INVALID;
}

SeedType Family_SeedForStoreItem(StoreItem theItem)
{
    if (theItem == StoreItem::STORE_ITEM_PLANT_ICEBERG_LETTUCE)
        return SeedType::SEED_ICEBERG_LETTUCE;
    if (theItem == StoreItem::STORE_ITEM_PLANT_MACADAMIA)
        return SeedType::SEED_MACADAMIA;
    if (theItem == StoreItem::STORE_ITEM_PLANT_HURRIKALE)
        return SeedType::SEED_HURRIKALE;
    if (theItem == StoreItem::STORE_ITEM_PLANT_MEGA_GATLING)
        return SeedType::SEED_MEGA_GATLING;
    if (theItem == StoreItem::STORE_ITEM_PLANT_MEGA_DOOM)
        return SeedType::SEED_MEGA_DOOM;
    if (theItem == StoreItem::STORE_ITEM_PLANT_MEGA_THREEPEATER)
        return SeedType::SEED_MEGA_THREEPEATER;
    if (theItem == StoreItem::STORE_ITEM_PLANT_MEGA_CHOMPER)
        return SeedType::SEED_MEGA_CHOMPER;
    if (theItem >= StoreItem::STORE_ITEM_MINT_APPEASE && theItem <= StoreItem::STORE_ITEM_MINT_ARMA)
        return static_cast<SeedType>(SeedType::SEED_MINT_APPEASE + (theItem - StoreItem::STORE_ITEM_MINT_APPEASE));
    return SeedType::SEED_NONE;
}

std::string Family_StoreDaveText(StoreItem theItem)
{
    SeedType aSeed = Family_SeedForStoreItem(theItem);
    if (aSeed == SeedType::SEED_ICEBERG_LETTUCE)
        return "ICEBERG LETTUCE! Plant it on a Cabbage-pult. It lobs frozen lettuce that SLOWS zombies and hits harder than cabbage!";
    if (aSeed == SeedType::SEED_MACADAMIA)
        return "MACADAMIA NUT! Plant it on a Puff-shroom. It's tiny and cheap, but give it Plant Food and it gets a GIANT shield!";
    if (aSeed == SeedType::SEED_HURRIKALE)
        return "HURRIKALE! It blows the zombies in its lane WAY back and freezes them solid. Brrr!";
    if (aSeed == SeedType::SEED_MEGA_GATLING)
        return "MEGA GATLING PEA! No Repeater needed. Sometimes he eats his OWN Plant Food! Plant a Snow Pea, Repeater, Threepeater, "
               "Split Pea, Gatling Pea or Skyshooter on him to FUSE them!";
    if (aSeed == SeedType::SEED_MEGA_DOOM)
        return "MEGA DOOM-SHROOM! He grows and grows until he goes KABOOM, then he shrinks and does it AGAIN! "
               "He leaves LAVA behind, and Puff-shroom spores catch fire over it!";
    if (aSeed == SeedType::SEED_MEGA_CHOMPER)
        return "MEGA CHOMPER! He chews FOUR times as fast, and zombies too big to swallow, like Gargantuars, "
               "get bitten for TEN times the damage! CHOMP CHOMP!";
    if (aSeed == SeedType::SEED_MEGA_THREEPEATER)
        return "MEGA THREEPEATER! Three heads, three kinds of peas! The top one KNOCKS zombies back, the middle one FREEZES them "
               "and the bottom one sets them on FIRE!";

    static const char* kFamilyPlants[NUM_FAMILIES] = {
        "",
        "Peashooter, Repeater, Threepeater, Split Pea, Gatling Pea, Starfruit and Torchwood",
        "Sunflower, Twin Sunflower and Sun-shroom",
        "Cherry Bomb, Potato Mine and Doom-shroom",
        "Wall-nut, Tall-nut, Pumpkin, Garlic and Macadamia Nut",
        "Snow Pea, Ice-shroom, Winter Melon, Iceberg Lettuce and Hurrikale",
        "Chomper, Squash and Tangle Kelp",
        "Puff-shroom, Fume-shroom, Scaredy-shroom, Sea-shroom and Gloom-shroom",
        "Grave Buster, Lily Pad, Blover and Magnet-shroom",
        "Hypno-shroom and Imitater",
        "Spikeweed, Spikerock, Cactus and Cattail",
        "Jalapeno and Ghost Pepper",
        "Cabbage-pult, Kernel-pult, Melon-pult and Cob Cannon",
    };
    PlantFamily aFamily = Family_OfMint(aSeed);
    if (aFamily == FAMILY_NONE)
        return "";
    return std::string(Family_Name(aFamily)) + "! Plant it and your " + kFamilyPlants[aFamily] +
        " get SUPER STRONG for 20 seconds!";
}

std::string Family_AlmanacDescription(SeedType theSeedType)
{
    // PvZ 1.5: the Jurassic Marsh plants
    if (theSeedType == SeedType::SEED_PRIMAL_SUNFLOWER)
        return "Primal Sunflowers make big suns worth 50.\n{SHORTLINE}\n"
               "{KEYWORD}Sun production:{STAT} 50 sun at a time\n"
               "{KEYWORD}Won:{STAT} beat Jurassic Marsh 1\n{SHORTLINE}\n"
               "{FLAVOR}She's been soaking up sunshine for 65 million years. She's not about to stop now.";
    if (theSeedType == SeedType::SEED_PRIMAL_PEASHOOTER)
        return "Primal Peashooters fire heavy peas that knock zombies back.\n{SHORTLINE}\n"
               "{KEYWORD}Damage:{STAT} double\n"
               "{KEYWORD}Special:{STAT} every pea knocks zombies back\n"
               "{KEYWORD}Won:{STAT} beat Jurassic Marsh 2\n{SHORTLINE}\n"
               "{FLAVOR}His peas are made of solid rock. \"Prehistoric rock,\" he says. Nobody knows if that's different.";
    if (theSeedType == SeedType::SEED_PRIMAL_POTATOMINE)
        return "Primal Potato Mines arm fast and blow up bigger.\n{SHORTLINE}\n"
               "{KEYWORD}Damage:{STAT} massive\n"
               "{KEYWORD}Range:{STAT} a bigger blast that reaches the lanes next to it\n"
               "{KEYWORD}Usage:{STAT} arms in about 5 seconds\n"
               "{KEYWORD}Special:{STAT} a new Potato Mine pops up where it blew\n"
               "{KEYWORD}Won:{STAT} beat Jurassic Marsh 3\n{SHORTLINE}\n"
               "{FLAVOR}Spudow's great-great-great (and so on) grandpa. He taught the family everything.";
    if (theSeedType == SeedType::SEED_PERFUME_SHROOM)
        return "Perfume-shrooms hypnotize everything in their lane.\n{SHORTLINE}\n"
               "{KEYWORD}Usage:{STAT} single use, goes off as soon as it's planted\n"
               "{KEYWORD}Range:{STAT} every zombie and dinosaur in its lane\n"
               "{KEYWORD}Special:{STAT} hypnotized dinosaurs stampede down the lane, trampling zombies\n"
               "{KEYWORD}Won:{STAT} beat Jurassic Marsh 4\n{SHORTLINE}\n"
               "{FLAVOR}\"It's called Eau de Swamp,\" says Perfume-shroom. \"The dinosaurs LOVE it.\"";
    if (theSeedType == SeedType::SEED_GHOST_PEPPER)
        return "Ghost Peppers haunt zombies near them, then blow up.\n{SHORTLINE}\n"
               "{KEYWORD}Damage:{STAT} about 40 a second, then 300 in the blast\n"
               "{KEYWORD}Range:{STAT} 5 tiles of its lane, then a 3x3 blast\n"
               "{KEYWORD}Usage:{STAT} blows up 10 seconds after it's planted\n"
               "{KEYWORD}Special:{STAT} floats, so zombies can't eat it, and it goes on water or the roof without a Lily Pad or Flower Pot\n"
               "{KEYWORD}Won:{STAT} beat Plant-o-ween\n{SHORTLINE}\n"
               "{FLAVOR}Ghost Pepper used to be a Jalapeno. She doesn't like to talk about it. BOO!";
    if (theSeedType == SeedType::SEED_APPLEJACK_SHOOTER)
        return "Applejack Shooters shoot cereal at zombies.\n{SHORTLINE}\n"
               "{KEYWORD}Damage:{STAT} normal, just like a pea\n"
               "{KEYWORD}Cost:{STAT} 999 sun\n"
               "{KEYWORD}Special:{STAT} none. He's just a Peashooter\n"
               "{KEYWORD}Won:{STAT} beat April Fools\n{SHORTLINE}\n"
               "{FLAVOR}Applejack Shooter says his cereal is part of a balanced breakfast. Nobody has ever seen the rest of the breakfast.";
    if (theSeedType == SeedType::SEED_CORNUCOPIA_PULT)
        return "Cornucopia-pults lob a whole feast at zombies.\n{SHORTLINE}\n"
               "{KEYWORD}Damage:{STAT} depends on the food\n"
               "{KEYWORD}Range:{STAT} lobbed\n"
               "{KEYWORD}Special:{STAT} lobs 2 foods at a time, sometimes 3: kernels, cabbages, butter, iceberg lettuce, melons and winter melons (commonest first)\n"
               "{KEYWORD}Won:{STAT} beat Food Fight\n{SHORTLINE}\n"
               "{FLAVOR}Cornucopia-pult always brings enough for everyone. The zombies never say thank you.";
    if (theSeedType == SeedType::SEED_MEGA_CHOMPER)
        return "Mega Chompers chew four times as fast.\n{SHORTLINE}\n"
               "{KEYWORD}Damage:{STAT} massive\n"
               "{KEYWORD}Range:{STAT} very short\n"
               "{KEYWORD}Special:{STAT} chews 4 times as fast as a Chomper\n"
               "{KEYWORD}Special:{STAT} bites zombies he can't swallow (like Gargantuars) for 10 times the damage\n"
               "{KEYWORD}Sold:{STAT} in the shop once all of Jurassic Marsh is beaten\n{SHORTLINE}\n"
               "{FLAVOR}\"Dinner was a long time ago,\" says Mega Chomper. It was four seconds ago.";
    if (theSeedType == SeedType::SEED_MEGA_THREEPEATER)
    {
        return "Mega Threepeaters shoot a different pea from each head.\n{SHORTLINE}\n"
               "{KEYWORD}Damage:{STAT} normal, fire on the bottom lane\n"
               "{KEYWORD}Range:{STAT} three lanes\n"
               "{KEYWORD}Top:{STAT} peas that knock zombies back\n"
               "{KEYWORD}Middle:{STAT} snow peas that slow zombies\n"
               "{KEYWORD}Bottom:{STAT} fire peas that splash\n"
               "{KEYWORD}Plant Food:{STAT} rapid-fires in three lanes\n{SHORTLINE}\n"
               "{FLAVOR}The three heads never agree on anything. \"That's the point,\" says the middle one, shivering.";
    }
    if (theSeedType == SeedType::SEED_MEGA_DOOM)
    {
        return "Mega Doom-shrooms grow bigger and bigger until they explode, then shrink back and start over.\n{SHORTLINE}\n"
               "{KEYWORD}Damage:{STAT} massive, every 40 seconds\n"
               "{KEYWORD}Range:{STAT} all zombies in a very large area\n"
               "{KEYWORD}Special:{STAT} leaves lava that only Mega Doom-shrooms can be planted on\n"
               "{KEYWORD}Special:{STAT} Puff-shroom spores catch fire over lava\n"
               "{KEYWORD}Plant Food:{STAT} grows him to full size at once\n"
               "{KEYWORD}Sleeps during the day\n{SHORTLINE}\n"
               "{FLAVOR}\"I'm not angry,\" says Mega Doom-shroom. \"I'm just growing.\" Then he explodes. Then he says it again.";
    }
    if (theSeedType == SeedType::SEED_MEGA_GATLING)
    {
        return "Mega Gatling Peas shoot four peas at a time, and fuse with other peashooters.\n{SHORTLINE}\n"
               "{KEYWORD}Damage:{STAT} normal (4 peas at a time)\n"
               "{KEYWORD}Special:{STAT} planted on his own, no Repeater needed\n"
               "{KEYWORD}Special:{STAT} now and then uses Plant Food by himself\n"
               "{KEYWORD}Fusion:{STAT} plant one peashooter on him (Snow Pea, Repeater, Threepeater, Split Pea, Gatling Pea or Skyshooter). "
               "One at a time; a new one replaces the old. His Plant Food storm changes with it\n{SHORTLINE}\n"
               "{FLAVOR}The black helmet isn't for protection. \"It's for intimidation,\" he says. Nobody has the heart to tell him it isn't working.";
    }
    if (theSeedType == SeedType::SEED_ICEBERG_LETTUCE)
    {
        return "Iceberg Lettuce lobs frozen heads of lettuce that slow zombies down.\n{SHORTLINE}\n"
               "{KEYWORD}Damage:{STAT} medium\n"
               "{KEYWORD}Range:{STAT} lobbed\n"
               "{KEYWORD}Special:{STAT} slows zombies\n"
               "{KEYWORD}Must be planted on cabbage-pults\n"
               "{KEYWORD}Plant Food:{STAT} freezes every zombie\n{SHORTLINE}\n"
               "{FLAVOR}\"Everybody says I'm cold,\" says Iceberg Lettuce. \"I'm not cold. I'm just crisp. There's a difference.\"";
    }
    if (theSeedType == SeedType::SEED_MACADAMIA)
    {
        return "Macadamia Nuts are small walls that go on top of Puff-shrooms.\n{SHORTLINE}\n"
               "{KEYWORD}Toughness:{STAT} low\n"
               "{KEYWORD}Must be planted on puff-shrooms\n"
               "{KEYWORD}Plant Food:{STAT} a huge health shield\n"
               "{KEYWORD}Reinforce-mint:{STAT} a huge health shield\n{SHORTLINE}\n"
               "{FLAVOR}\"Small? Me?\" says Macadamia Nut. \"I'm fun-sized. Look it up.\"";
    }
    if (theSeedType == SeedType::SEED_SKY_POT)
    {
        return "Sky Pots are Flower Pots that grew wings. Put one anywhere, even out on open sky, and plant on top of it.\n{SHORTLINE}\n"
               "{KEYWORD}Special:{STAT} goes on grass, water, roof or open sky\n"
               "{KEYWORD}Special:{STAT} any plant can be planted in it\n{SHORTLINE}\n"
               "{FLAVOR}Sky Pot isn't scared of heights. It's scared of being dropped. Which is different, it insists.";
    }
    if (theSeedType == SeedType::SEED_MOON_BEAN)
    {
        return "Moon Beans glow with moonlight that stings every zombie next to them. When one gets eaten, it leaves sun behind.\n{SHORTLINE}\n"
               "{KEYWORD}Damage:{STAT} light, all around it (3x3)\n"
               "{KEYWORD}Special:{STAT} gives 15 sun when a zombie eats it\n"
               "{KEYWORD}Plant Food:{STAT} a moonburst that hits hard and drops sun\n{SHORTLINE}\n"
               "{FLAVOR}Moon Bean is not a real moon. He knows. He just doesn't like to talk about it.";
    }
    if (theSeedType == SeedType::SEED_SPINAPPLE)
    {
        return "Spinapples spin so fast they can fly. Zombies have to chew through them, and shots bounce right off.\n{SHORTLINE}\n"
               "{KEYWORD}Toughness:{STAT} high\n"
               "{KEYWORD}Special:{STAT} bats Imp Attacker shots back at them\n"
               "{KEYWORD}Special:{STAT} flies, so it can be planted on air and water\n"
               "{KEYWORD}Plant Food:{STAT} armor that doubles its health\n{SHORTLINE}\n"
               "{FLAVOR}Spinapple used to guard the airship's orchard. An apple a day keeps the zombies away, he says. Nobody has the heart to tell him that's not how it goes.";
    }
    if (theSeedType == SeedType::SEED_SKYSHOOTER)
    {
        return "Skyshooters fly over the battlefield, shooting peas twice as fast as a Peashooter.\n{SHORTLINE}\n"
               "{KEYWORD}Damage:{STAT} normal\n"
               "{KEYWORD}Firing speed:{STAT} 2x\n"
               "{KEYWORD}Special:{STAT} sometimes knocks zombies back\n"
               "{KEYWORD}Special:{STAT} flies, so it can be planted on air and water\n"
               "{KEYWORD}Plant Food:{STAT} rapid-fires peas\n{SHORTLINE}\n"
               "{FLAVOR}Skyshooter won his wings in the clouds over Sky City. He hasn't touched the ground since, and he says he never will.";
    }
    if (theSeedType == SeedType::SEED_HURRIKALE)
    {
        return "Hurrikale blows zombies in its lane back and freezes them.\n{SHORTLINE}\n"
               "{KEYWORD}Usage:{STAT} single use, instant\n"
               "{KEYWORD}Special:{STAT} pushes zombies back and freezes them\n"
               "{KEYWORD}Plant Food:{STAT} blows back every lane\n{SHORTLINE}\n"
               "{FLAVOR}Hurrikale has never once had a bad hair day. It says the secret is to just keep spinning.";
    }
    static const char* kFlavor[NUM_FAMILIES] = {
        "",
        "Appease-mint smells like fresh peas. Peashooters say it's the best thing that ever happened to them, after sunlight.",
        "Enlighten-mint glows like a tiny sun. Sunflowers have started a fan club. It meets every morning.",
        "Bombard-mint is very excited all the time. Nobody knows why. Nobody wants to ask.",
        "Reinforce-mint does a hundred push-ups a day. It says Wall-nuts could do it too if they had arms.",
        "Winter-mint is always cold to the touch. It keeps a scarf on, just in case.",
        "Enforce-mint takes its job very seriously. Too seriously, some say. It once gave a Chomper a parking ticket.",
        "Ail-mint smells terrible, and it's proud of it. The mushrooms love it.",
        "Contain-mint likes everything in its place. Its leaves are always perfectly organized.",
        "Enchant-mint stares at you. Keep looking. Keep looking. You feel like buying more mints.",
        "Spear-mint is sharp, in every sense of the word. It does crossword puzzles in pen.",
        "Pepper-mint is spicy and cool at the same time. It can't decide which, so it's both.",
        "Arma-mint once lobbed a watermelon over a house. It still talks about it.",
    };
    static const char* kFamilyPlants[NUM_FAMILIES] = {
        "", "pea plants, Starfruit and Torchwood", "sun plants", "Cherry Bomb, Potato Mine and Doom-shroom",
        "Wall-nut, Tall-nut, Pumpkin and Garlic", "Snow Pea, Ice-shroom, Winter Melon and Iceberg Lettuce",
        "Chomper, Squash and Tangle Kelp", "the shooting mushrooms", "Grave Buster, Lily Pad, Blover and Magnet-shroom",
        "Hypno-shroom and Imitater", "Spikeweed, Spikerock, Cactus and Cattail", "Jalapeno",
        "the pults and Cob Cannon",
    };
    static const char* kBonus[NUM_FAMILIES] = {
        "", "", "drops 3 big suns", "", "", "chills every zombie", "", "", "", "hypnotizes the closest zombie", "", "burns its lane", "",
    };
    PlantFamily aFamily = Family_OfMint(theSeedType);
    if (aFamily == FAMILY_NONE)
        return "";
    std::string aText = std::string(Family_Name(aFamily)) + " powers up its whole family for 20 seconds.\n{SHORTLINE}\n"
        "{KEYWORD}Family:{STAT} " + kFamilyPlants[aFamily] + "\n"
        "{KEYWORD}Boost:{STAT} twice as fast, twice the damage\n";
    if (kBonus[aFamily][0] != '\0')
        aText += std::string("{KEYWORD}When planted:{STAT} ") + kBonus[aFamily] + "\n";
    aText += "{KEYWORD}Plant Food:{STAT} the whole family gets Plant Food\n{SHORTLINE}\n{FLAVOR}";
    aText += kFlavor[aFamily];
    return aText;
}

bool Family_GetPlantTint(SeedType theSeedType, Color& theColor)
{
    if (Primal_SeedTint(theSeedType, theColor))
        return true;   // PvZ 1.5: Primal plants and the Mega Chomper on seed packets
    if (theSeedType == SeedType::SEED_ICEBERG_LETTUCE)
    {
        theColor = Color(70, 150, 255);   // multiplied, plus a blue glow on top (Family_LettuceGlow)
        return true;
    }
    if (theSeedType == SeedType::SEED_HURRIKALE && !ModArt_Known("hurrikale_head"))
    {
        theColor = Color(150, 215, 255);  // an icy Blover (only if Bubba's Hurrikale art is missing)
        return true;
    }
    if (theSeedType == SeedType::SEED_SKYSHOOTER)
    {
        theColor = Color(170, 225, 255);  // a sky-blue Peashooter
        return true;
    }
    if (theSeedType == SeedType::SEED_MOON_BEAN && !ModArt_Known("moon_bean"))
    {
        theColor = Color(255, 250, 170);  // a pale moonlit Sunflower (only if Bubba's art is missing)
        return true;
    }
    if (theSeedType == SeedType::SEED_SPINAPPLE && !ModArt_Known("spinapple"))
    {
        theColor = Color(255, 90, 80);    // an apple-red Wall-nut (only if Bubba's art is missing)
        return true;
    }
    if (Family_IsMint(theSeedType))
    {
        theColor = Family_Color(Family_OfMint(theSeedType));
        return true;
    }
    return false;
}

// ---- Seed chooser pages ---------------------------------------------------------------------

static const std::vector<SeedType>& ChooserOrder(bool theCompact)
{
    // Original chooser layout (each plant in its usual spot). The PvZ 1.5 plants
    // (Iceberg Lettuce and the mints) get the second tab.
    static std::vector<SeedType> sOrder[2];
    std::vector<SeedType>& aOrder = sOrder[theCompact ? 1 : 0];
    if (aOrder.empty())
    {
        int aLast = theCompact ? static_cast<int>(SeedType::SEED_GATLINGPEA) : static_cast<int>(SeedType::SEED_IMITATER);
        for (int i = 0; i < aLast; i++)
            aOrder.push_back(static_cast<SeedType>(i));
        if (!theCompact)
        {
            for (int i = SeedType::SEED_ICEBERG_LETTUCE; i <= SeedType::SEED_APPLEJACK_SHOOTER; i++)
                aOrder.push_back(static_cast<SeedType>(i));
        }
    }
    return aOrder;
}

static int PageSize(bool theCompact)
{
    return theCompact ? 40 : CHOOSER_SLOTS_PER_PAGE;
}

static int ChooserIndexOf(SeedType theSeedType, bool theCompact)
{
    const auto& aOrder = ChooserOrder(theCompact);
    auto aFound = std::find(aOrder.begin(), aOrder.end(), theSeedType);
    return aFound == aOrder.end() ? -1 : static_cast<int>(aFound - aOrder.begin());
}

int Family_ChooserPageOf(SeedType theSeedType, bool theCompact)
{
    int aIndex = ChooserIndexOf(theSeedType, theCompact);
    return aIndex < 0 ? -1 : aIndex / PageSize(theCompact);
}

int Family_ChooserSlotOf(SeedType theSeedType, bool theCompact)
{
    int aIndex = ChooserIndexOf(theSeedType, theCompact);
    return aIndex < 0 ? 0 : aIndex % PageSize(theCompact);
}

SeedType Family_SeedAtSlot(int thePage, int theSlot, bool theCompact)
{
    const auto& aOrder = ChooserOrder(theCompact);
    size_t aIndex = static_cast<size_t>(thePage * PageSize(theCompact) + theSlot);
    return aIndex < aOrder.size() ? aOrder[aIndex] : SeedType::SEED_NONE;
}

static int gChooserPage = 0;

int Family_ChooserPage()
{
    return gChooserPage;
}

void Family_SetChooserPage(int thePage, bool theCompact)
{
    gChooserPage = std::clamp(thePage, 0, Family_NumChooserPages(theCompact) - 1);
}

int Family_NumChooserPages(bool theCompact)
{
    int aSize = PageSize(theCompact);
    return (static_cast<int>(ChooserOrder(theCompact).size()) + aSize - 1) / aSize;
}

bool Family_OnChooserPage(SeedType theSeedType, bool theCompact)
{
    if (theSeedType == SeedType::SEED_IMITATER)
        return true;
    if (Family_ChooserPage() >= Family_NumChooserPages(theCompact))
        gChooserPage = 0;
    return Family_ChooserPageOf(theSeedType, theCompact) == Family_ChooserPage();
}

// ---- Mints ---------------------------------------------------------------------------------

static const int MINT_BOOST_TICKS = 2000;   // 20 seconds
static const int MINT_LIFETIME = 1200;      // counted down twice a tick: the mint itself stays 6 seconds

static Board* gBoostBoard = nullptr;
static int gBoost[NUM_FAMILIES] = {};

static void SyncBoostBoard(Board* theBoard)
{
    if (gBoostBoard != theBoard)
    {
        gBoostBoard = theBoard;
        std::fill(std::begin(gBoost), std::end(gBoost), 0);
    }
}

void Family_ResetBoard(Board* theBoard)
{
    gBoostBoard = theBoard;
    std::fill(std::begin(gBoost), std::end(gBoost), 0);
}

void Family_ExtendBoost(Board* theBoard, PlantFamily theFamily, int theTicks)
{
    SyncBoostBoard(theBoard);
    if (theFamily > FAMILY_NONE && theFamily < NUM_FAMILIES)
        gBoost[theFamily] = std::max(gBoost[theFamily], theTicks);
}

void Family_OnPlantAdded(Board* theBoard, Plant* thePlant)
{
    if (thePlant == nullptr || !Family_IsMint(thePlant->mSeedType) || !thePlant->IsInPlay())
        return;

    SyncBoostBoard(theBoard);
    PlantFamily aFamily = Family_OfMint(thePlant->mSeedType);
    gBoost[aFamily] = MINT_BOOST_TICKS;
    thePlant->mStateCountdown = MINT_LIFETIME;
    LawnApp* aApp = theBoard->mApp;
    aApp->PlaySample(SOUND_PLANTGROW);

    // Each mint's special effect as it comes up
    switch (aFamily)
    {
    case FAMILY_ENLIGHTEN:
        for (int i = 0; i < 3; i++)
            theBoard->AddCoin(thePlant->mX + 10 + i * 15, thePlant->mY, CoinType::COIN_LARGESUN, CoinMotion::COIN_MOTION_FROM_PLANT);
        break;
    case FAMILY_WINTER:
        for (Zombie* aZombie : theBoard->mZombies)
        {
            if (!aZombie->mDead && !aZombie->mMindControlled && !aZombie->IsDeadOrDying())
                aZombie->ApplyChill(false);
        }
        break;
    case FAMILY_PEPPER:
        for (Zombie* aZombie : theBoard->mZombies)
        {
            if (!aZombie->mDead && !aZombie->mMindControlled && !aZombie->IsDeadOrDying() && aZombie->mRow == thePlant->mRow)
                aZombie->TakeDamage(300, 0U);
        }
        aApp->PlayFoley(FoleyType::FOLEY_JUICY);
        break;
    case FAMILY_REINFORCE:
        // Macadamia Nuts get a huge health shield
        for (Plant* aPlant : theBoard->mPlants)
        {
            if (!aPlant->mDead && aPlant->mSeedType == SeedType::SEED_MACADAMIA)
                aPlant->mPlantHealth = std::max(aPlant->mPlantHealth, aPlant->mPlantMaxHealth + 8000);
        }
        break;
    case FAMILY_ENCHANT:
    {
        // Hypnotizes the closest zombie
        Zombie* aClosest = nullptr;
        for (Zombie* aZombie : theBoard->mZombies)
        {
            if (aZombie->mDead || aZombie->mMindControlled || aZombie->IsDeadOrDying() || aZombie->mZombieType == ZombieType::ZOMBIE_BOSS)
                continue;
            if (aClosest == nullptr || aZombie->mPosX < aClosest->mPosX)
                aClosest = aZombie;
        }
        if (aClosest)
            aClosest->StartMindControlled();
        break;
    }
    default:
        break;
    }
}

bool Family_IsBoosted(Plant* thePlant)
{
    if (thePlant->mBoard == nullptr || thePlant->mBoard != gBoostBoard)
        return false;
    PlantFamily aFamily = Family_Of(thePlant->mSeedType);
    return aFamily != FAMILY_NONE && gBoost[aFamily] > 0;
}

static const int MOON_BEAN_DAMAGE = 20;   // a Peashooter pea's worth, every 1.5 seconds

// Hits every zombie in the 3x3 around the Moon Bean: its row and the rows next to it, one lawn square either side.
void MoonBean_Pulse(Plant* thePlant, int theDamage)
{
    Board* aBoard = thePlant->mBoard;
    if (aBoard == nullptr)
        return;
    int aCenterX = thePlant->mX + 40;
    for (Zombie* aZombie : aBoard->mZombies)
    {
        if (aZombie->mDead || aZombie->IsDeadOrDying() || aZombie->mMindControlled || !aZombie->EffectedByDamage(1U))
            continue;
        if (std::abs(aZombie->mRow - thePlant->mRow) > 1)
            continue;
        Rect aZombieRect = aZombie->GetZombieRect();
        int aZombieCenterX = aZombieRect.mX + aZombieRect.mWidth / 2;
        if (std::abs(aZombieCenterX - aCenterX) > 120)
            continue;
        aZombie->TakeDamage(theDamage, 0U);
    }
}

// ---- PvZ 1.5 (v2.28) Ghost Pepper ----------------------------------------------------------
static const int GHOST_PEPPER_HAUNT_DAMAGE = 20;    // every half second: about 40 a second, like the wiki says
static const int GHOST_PEPPER_HAUNT_REACH = 200;    // 2 tiles and a half either side: the 1x5 around it in its lane
static const int GHOST_PEPPER_BLAST_DAMAGE = 300;

// Zombies on the Ghost Pepper's side are left alone (a hypnotized one in Sandbox haunts the other side)
static bool GhostPepper_Targets(Plant* thePlant, Zombie* theZombie)
{
    return !theZombie->mDead && !theZombie->IsDeadOrDying() && theZombie->EffectedByDamage(1U) &&
        theZombie->mMindControlled == thePlant->mSandboxHypno;
}

static void GhostPepper_Haunt(Plant* thePlant, int theDamage)
{
    int aCenterX = thePlant->mX + 40;
    for (Zombie* aZombie : thePlant->mBoard->mZombies)
    {
        if (!GhostPepper_Targets(thePlant, aZombie) || aZombie->mRow != thePlant->mRow)
            continue;
        Rect aZombieRect = aZombie->GetZombieRect();
        if (std::abs(aZombieRect.mX + aZombieRect.mWidth / 2 - aCenterX) <= GHOST_PEPPER_HAUNT_REACH)
            aZombie->TakeDamage(theDamage, 0U);
    }
}

void GhostPepper_Blast(Plant* thePlant, int theDamage)
{
    Board* aBoard = thePlant->mBoard;
    if (aBoard == nullptr || thePlant->mDead)
        return;
    int aCenterX = thePlant->mX + 40;
    for (Zombie* aZombie : aBoard->mZombies)
    {
        if (!GhostPepper_Targets(thePlant, aZombie) || std::abs(aZombie->mRow - thePlant->mRow) > 1)
            continue;
        Rect aZombieRect = aZombie->GetZombieRect();
        if (std::abs(aZombieRect.mX + aZombieRect.mWidth / 2 - aCenterX) <= 120)
            aZombie->TakeDamage(theDamage, 0U);
    }
    thePlant->mApp->PlayFoley(FoleyType::FOLEY_CHERRYBOMB);
    thePlant->mApp->PlayFoley(FoleyType::FOLEY_JUICY);
    thePlant->mApp->AddPvzpParticle(thePlant->mX + 40, thePlant->mY + 40, static_cast<int>(RenderLayer::RENDER_LAYER_TOP), ParticleEffect::PARTICLE_POWIE);
    aBoard->ShakeBoard(3, -4);
    thePlant->Die();
}

void Family_UpdatePlant(Plant* thePlant)
{
    Board* aBoard = thePlant->mBoard;
    if (aBoard == nullptr || !thePlant->IsInPlay() || thePlant->mApp->mGameScene != GameScenes::SCENE_PLAYING)
        return;

    if (thePlant->mSeedType == SeedType::SEED_GHOST_PEPPER)
    {
        // PvZ 1.5 (v2.28) Ghost Pepper: haunts the 5 tiles around it in its lane, then blows up the 3x3 after 10 seconds
        thePlant->mLaunchCounter--;
        if (thePlant->mLaunchCounter > 0 && thePlant->mLaunchCounter % GHOST_PEPPER_HAUNT_TICKS == 0)
            GhostPepper_Haunt(thePlant, Family_IsBoosted(thePlant) ? GHOST_PEPPER_HAUNT_DAMAGE * 2 : GHOST_PEPPER_HAUNT_DAMAGE);
        if (thePlant->mLaunchCounter <= 0)
            GhostPepper_Blast(thePlant, GHOST_PEPPER_BLAST_DAMAGE);
        return;
    }

    if (thePlant->mSeedType == SeedType::SEED_MOON_BEAN)
    {
        // PvZ 1.5 Moon Bean: a little moonlight pulse that hits every zombie in the 3x3 around it
        if (--thePlant->mLaunchCounter <= 0)
        {
            thePlant->mLaunchCounter = MOON_BEAN_PULSE_TICKS;
            MoonBean_Pulse(thePlant, MOON_BEAN_DAMAGE);
        }
        if (Family_IsBoosted(thePlant) && thePlant->mLaunchCounter > 1)
            thePlant->mLaunchCounter--;   // its mint makes it pulse twice as fast
        return;
    }
    if (thePlant->mSeedType == SeedType::SEED_HURRIKALE)
    {
        // PvZ2 Hurrikale: icy wind blows zombies back toward the right and freezes them, then it's gone
        if (thePlant->mLaunchCounter == 259)
            thePlant->mApp->PlayFoley(FoleyType::FOLEY_FROZEN);
        if (thePlant->mLaunchCounter < 230)
        {
            for (Zombie* aZombie : aBoard->mZombies)
            {
                if (aZombie->mDead || aZombie->IsDeadOrDying() || aZombie->mMindControlled || aZombie->mZombieType == ZombieType::ZOMBIE_BOSS ||
                    aZombie->mSkyDragon)
                    continue;
                if (!thePlant->mPlantFoodPowered && aZombie->mRow != thePlant->mRow)
                    continue;   // Plant Food: every lane
                if (aZombie->mZombieHeight != ZombieHeight::HEIGHT_ZOMBIE_NORMAL || aZombie->mPosX > 800.0f)
                    continue;
                if (!aZombie->mJurassicBully)   // PvZ 1.5: Bully Zombies can't be blown back
                    aZombie->mPosX = std::min(aZombie->mPosX + 4.0f, 800.0f);
                if (thePlant->mLaunchCounter == 1)
                    aZombie->HitIceTrap();   // frozen once the wind stops
                else
                    aZombie->ApplyChill(false);
            }
        }
        if (--thePlant->mLaunchCounter <= 0)
            thePlant->Die();
        return;
    }

    if (Family_IsMint(thePlant->mSeedType))
    {
        // The board's boost timers tick on the mint that started them
        SyncBoostBoard(aBoard);
        if (--thePlant->mStateCountdown <= 0)
            thePlant->Die();
        return;
    }

    if (aBoard != gBoostBoard)
        return;

    // Count the boost down once per tick, on whichever plant updates first
    static int sLastCounter = -1;
    if (aBoard->mMainCounter != sLastCounter)
    {
        sLastCounter = aBoard->mMainCounter;
        for (int& aTicks : gBoost)
        {
            if (aTicks > 0)
                aTicks--;
        }
    }

    if (!Family_IsBoosted(thePlant) || thePlant->mIsAsleep)
        return;

    // Twice as fast: shooters, sun makers and anything else on a launch timer
    if (thePlant->mLaunchRate > 0 && thePlant->mLaunchCounter > 1)
        thePlant->mLaunchCounter--;

    switch (Family_Of(thePlant->mSeedType))
    {
    case FAMILY_REINFORCE:
        // Walls heal while boosted
        if (thePlant->mPlantHealth < thePlant->mPlantMaxHealth)
            thePlant->mPlantHealth = std::min(thePlant->mPlantHealth + 4, thePlant->mPlantMaxHealth);
        break;
    case FAMILY_ENFORCE:
        // Chompers chew twice as fast
        if (thePlant->mState == PlantState::STATE_CHOMPER_DIGESTING && thePlant->mStateCountdown > 1)
            thePlant->mStateCountdown--;
        break;
    case FAMILY_BOMBARD:
        // Potato Mines arm right away
        if (thePlant->mSeedType == SeedType::SEED_POTATOMINE && thePlant->mState == PlantState::STATE_NOTREADY && thePlant->mStateCountdown > 1)
            thePlant->mStateCountdown = 1;
        break;
    case FAMILY_CONTAIN:
        // Magnet-shrooms recharge twice as fast
        if (thePlant->mSeedType == SeedType::SEED_MAGNETSHROOM && thePlant->mStateCountdown > 1)
            thePlant->mStateCountdown--;
        break;
    default:
        break;
    }
}

void Family_OnFire(Plant* thePlant, Projectile* theProjectile)
{
    if (theProjectile && Family_IsBoosted(thePlant))
        theProjectile->mDamageMult = std::max(theProjectile->mDamageMult, 1) * 2;   // twice as hard
}

bool Family_GetBoostGlow(Plant* thePlant, Color& theColor)
{
    if (!Family_IsBoosted(thePlant))
        return false;
    Color aColor = Family_Color(Family_Of(thePlant->mSeedType));
    int aPulse = PvzpAnimateCurve(0, 39, thePlant->mBoard->mMainCounter % 40, 40, 110, PvzpCurves::CURVE_BOUNCE);
    theColor = Color(aColor.mRed * aPulse / 255, aColor.mGreen * aPulse / 255, aColor.mBlue * aPulse / 255, 255);
    return true;
}
