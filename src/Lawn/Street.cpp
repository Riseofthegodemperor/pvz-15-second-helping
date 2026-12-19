// PvZ 1.5 (v2.48): Crazy Dave's Street. See Street.h.
#include "Street.h"
#include "Plant.h"
#include "Zombie.h"   // v2.59: Zombie::SetupReanimLayers
#include "Cheats.h"
#include "../LawnApp.h"
#include "../Resources.h"
#include "../GameConstants.h"
#include "../PvzpLib/PvzpCommon.h"
#include "../PvzpLib/PvzpFoley.h"
#include "../PvzpLib/PvzpStringFile.h"   // v2.60: zombie names
#include "../PvzpLib/Reanimator.h"
#include "System/ReanimationLawn.h"
#include "System/PlayerInfo.h"
#include "System/Music.h"
#include "Widget/StoreScreen.h"
#include "graphics/Graphics.h"
#include "graphics/Font.h"
#include "widget/Widget.h"
#include "widget/WidgetManager.h"
#include "FileSystem.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <array>
#include <map>
#include <memory>
#include <format>
#include <sstream>
#include <string>
#include <ctime>
#include <queue>
#include <functional>
#include <vector>

using namespace Sexy;

// ---- The shop's STREET page ------------------------------------------------------------------

static const int PATH_PACK = 10;    // stone paths and grass come 10 at a time

// How many of a street thing the profile has. mPurchases[33..38] are plain counts, but there are
// no free slots left, so some share: v2.53 farmland / water in 39 (low / high 16 bits), v2.55 roads
// in the high 16 bits of 33 (paths keep the low 16) and cars in the high 16 bits of 34 (grass).
static bool StreetPacked(StoreItem theItem, int& theSlot, bool& theHigh)
{
    switch (theItem)
    {
    case STORE_ITEM_STREET_PATH:  theSlot = 33; theHigh = false; return true;
    case STORE_ITEM_STREET_ROAD:  theSlot = 33; theHigh = true;  return true;
    case STORE_ITEM_STREET_GRASS: theSlot = 34; theHigh = false; return true;
    case STORE_ITEM_STREET_CAR:   theSlot = 34; theHigh = true;  return true;
    case STORE_ITEM_STREET_GIFT:  theSlot = 35; theHigh = false; return true;   // v2.59
    case STORE_ITEM_STREET_ZOMBIE_GIFT: theSlot = 35; theHigh = true; return true;
    case STORE_ITEM_STREET_HOUSE: theSlot = 36; theHigh = false; return true;   // v2.60
    case STORE_ITEM_STREET_CAVE:  theSlot = 36; theHigh = true;  return true;
    case STORE_ITEM_STREET_WORK:  theSlot = 37; theHigh = false; return true;   // v2.62
    case STORE_ITEM_STREET_TENT:  theSlot = 37; theHigh = true;  return true;
    case STORE_ITEM_STREET_FARM:  theSlot = 39; theHigh = false; return true;
    case STORE_ITEM_STREET_WATER: theSlot = 39; theHigh = true;  return true;
    default:                      theSlot = theItem; theHigh = false; return false;
    }
}

static int StreetCountIn(const uint32_t* thePurchases, StoreItem theItem)
{
    int aSlot;
    bool aHigh;
    if (!StreetPacked(theItem, aSlot, aHigh))
        return static_cast<int>(thePurchases[aSlot]);
    return static_cast<int>(aHigh ? thePurchases[aSlot] >> 16 : thePurchases[aSlot] & 0xFFFF);
}

static void StreetSetIn(uint32_t* thePurchases, StoreItem theItem, int theCount)
{
    int aSlot;
    bool aHigh;
    theCount = std::max(0, theCount);
    if (!StreetPacked(theItem, aSlot, aHigh))
        thePurchases[aSlot] = static_cast<uint32_t>(theCount);
    else if (aHigh)
        thePurchases[aSlot] = (thePurchases[aSlot] & 0xFFFFu) | (static_cast<uint32_t>(std::min(theCount, 0xFFFF)) << 16);
    else
        thePurchases[aSlot] = (thePurchases[aSlot] & 0xFFFF0000u) | static_cast<uint32_t>(std::min(theCount, 0xFFFF));
}

static int StreetCount(LawnApp* theApp, StoreItem theItem)
{
    return StreetCountIn(theApp->mPlayerInfo->mPurchases, theItem);
}

static void StreetAdd(LawnApp* theApp, StoreItem theItem, int theDelta)
{
    StreetSetIn(theApp->mPlayerInfo->mPurchases, theItem, StreetCount(theApp, theItem) + theDelta);
}

// v2.54/2.55: Full Unlock tops every street thing up to 999 (ApplyFullUnlockMod)
void Street_FullUnlock(uint32_t* thePurchases)
{
    for (StoreItem aItem : { STORE_ITEM_STREET_PATH, STORE_ITEM_STREET_GRASS, STORE_ITEM_STREET_GIFT, STORE_ITEM_STREET_HOUSE,
                             STORE_ITEM_STREET_WORK, STORE_ITEM_STREET_SHOP, STORE_ITEM_STREET_FARM, STORE_ITEM_STREET_WATER,
                             STORE_ITEM_STREET_ROAD, STORE_ITEM_STREET_CAR, STORE_ITEM_STREET_ZOMBIE_GIFT, STORE_ITEM_STREET_CAVE, STORE_ITEM_STREET_TENT })
        StreetSetIn(thePurchases, aItem, std::max(StreetCountIn(thePurchases, aItem), 999));
}
static const int GRASS_PACK = 10;

bool Street_IsStoreItem(StoreItem theItem)
{
    return theItem == STORE_ITEM_STREET_PATH || theItem == STORE_ITEM_STREET_GRASS ||
        theItem == STORE_ITEM_STREET_GIFT || theItem == STORE_ITEM_STREET_HOUSE || theItem == STORE_ITEM_STREET_WORK || theItem == STORE_ITEM_STREET_SHOP ||
        theItem == STORE_ITEM_STREET_FARM || theItem == STORE_ITEM_STREET_WATER || theItem == STORE_ITEM_STREET_ROAD || theItem == STORE_ITEM_STREET_CAR || theItem == STORE_ITEM_STREET_ZOMBIE_GIFT || theItem == STORE_ITEM_STREET_CAVE || theItem == STORE_ITEM_STREET_TENT;
}

int Street_StoreCost(StoreItem theItem)
{
    switch (theItem)
    {
    case STORE_ITEM_STREET_PATH:  return 50;    // $500 for 10
    case STORE_ITEM_STREET_GRASS: return 25;    // $250 for 10
    case STORE_ITEM_STREET_GIFT:  return 100;   // $1,000
    case STORE_ITEM_STREET_HOUSE: return 500;   // $5,000
    case STORE_ITEM_STREET_TENT:  return 750;   // $7,500 (v2.62)
    case STORE_ITEM_STREET_WORK:  return 300;   // $3,000 (v2.51)
    case STORE_ITEM_STREET_SHOP:  return 300;   // $3,000 (v2.52)
    case STORE_ITEM_STREET_FARM:  return 50;    // $500 for 10 (v2.53)
    case STORE_ITEM_STREET_WATER: return 100;   // $1,000 for 10 (v2.53)
    case STORE_ITEM_STREET_ROAD:  return 75;    // $750 for 10 (v2.55)
    case STORE_ITEM_STREET_CAR:   return 200;   // $2,000 (v2.55)
    case STORE_ITEM_STREET_ZOMBIE_GIFT: return 100;   // $1,000 (v2.59)
    case STORE_ITEM_STREET_CAVE:  return 400;   // $4,000 (v2.60)
    default:                      return 0;
    }
}

void Street_StoreBought(LawnApp* theApp, StoreItem theItem)
{
    StreetAdd(theApp, theItem, theItem == STORE_ITEM_STREET_PATH || theItem == STORE_ITEM_STREET_FARM || theItem == STORE_ITEM_STREET_WATER || theItem == STORE_ITEM_STREET_ROAD ? PATH_PACK :
        theItem == STORE_ITEM_STREET_GRASS ? GRASS_PACK : 1);
}

const char* Street_StoreDaveText(StoreItem theItem)
{
    switch (theItem)
    {
    case STORE_ITEM_STREET_PATH:  return "STONE PATHS! 10 of them! For your STREET! My house loves a good path to walk on!";
    case STORE_ITEM_STREET_GRASS: return "GRASS! 10 patches of it, for where you dug the street up. Smells like a lawn!";
    case STORE_ITEM_STREET_GIFT:  return "A MYSTERY GIFT BOX! Put it on your street and a plant pops out! Which one? Even I don't know!";
    case STORE_ITEM_STREET_FARM:  return "FARMLAND! 10 of it! I plant what I buy on it, and I can walk on it too!";
    case STORE_ITEM_STREET_WATER: return "WATER! 10 of it! Plants on farmland next to water get worth more and more, FOREVER! Sell them when they're worth a LOT!";
    case STORE_ITEM_STREET_ROAD:  return "ROADS! 10 of them! I can walk on them, and DRIVE on them if there's a car!";
    case STORE_ITEM_STREET_CAVE:  return "A MINING CAVE! I earn DOUBLE money digging in there! But sometimes... a ZOMBIE digs its way out!";
    case STORE_ITEM_STREET_ZOMBIE_GIFT: return "A ZOMBIE GIFT BOX! Out pops a ZOMBIE! Your plants better be ready. I'll be hiding in my house!";
    case STORE_ITEM_STREET_CAR:   return "A CAR! Put it on a road. When I have far to go, I'll drive it! VROOM!";
    case STORE_ITEM_STREET_SHOP:  return "A SHOP! When I've saved up enough at work, I go in and buy a plant! Then I plant it somewhere!";
    case STORE_ITEM_STREET_WORK:  return "A JOB! Put it next to a stone path and I'll go to work there and earn MONEY! Hover over me to see how much!";
    case STORE_ITEM_STREET_TENT:  return "A TENT! EVIL Dave lives in there. He works and shops like me, but when a zombie shows up he doesn't hide. He FIGHTS it! Wabby wabbo!";
    case STORE_ITEM_STREET_HOUSE: return "A HOUSE for your street! With a ME inside! I'll walk around on any stone path next to it!";
    default:                      return "";
    }
}

// A gift box: a red box with a gold ribbon and bow, in a box of theSize
static void DrawGiftBox(Graphics* g, int x, int y, int theSize, bool theZombie = false)   // v2.59: theZombie = grey-green with a hand
{
    float s = theSize / 40.0f;
    auto aBox = [&](float bx, float by, float bw, float bh) {
        g->FillRect(x + static_cast<int>(bx * s), y + static_cast<int>(by * s), std::max(1, static_cast<int>(bw * s)), std::max(1, static_cast<int>(bh * s)));
    };
    g->SetColor(theZombie ? Color(95, 110, 80) : Color(200, 40, 50));   aBox(6, 16, 28, 22);   // box
    g->SetColor(theZombie ? Color(120, 140, 100) : Color(225, 60, 70));   aBox(4, 11, 32, 7);    // lid
    g->SetColor(Color(250, 210, 60));  aBox(18, 11, 5, 27);   // ribbon
    aBox(4, 13, 32, 3);
    aBox(11, 4, 8, 7); aBox(21, 4, 8, 7);                     // bow
    g->SetColor(Color(200, 160, 30));  aBox(18, 7, 5, 5);
    if (theZombie)
    {
        g->SetColor(Color(150, 175, 120));   // a zombie hand poking out of the lid
        aBox(28, 0, 6, 12);
        aBox(26, 0, 2, 5); aBox(30, -2, 2, 4); aBox(34, 1, 2, 4);
    }
}

// v2.62: Evil Dave's tent, theOpen = flap open
static void DrawTent(Graphics* g, int x, int y, int theSize, bool theOpen)
{
    float s = theSize / 80.0f;
    auto aBox = [&](float bx, float by, float bw, float bh) {
        g->FillRect(x + static_cast<int>(bx * s), y + static_cast<int>(by * s), std::max(1, static_cast<int>(bw * s)), std::max(1, static_cast<int>(bh * s)));
    };
    g->SetColor(Color(90, 70, 50)); aBox(39, 8, 3, 8);   // the pole
    for (int i = 0; i < 58; i++)                          // the canvas
    {
        float aHalf = 2.0f + i * 0.62f;
        g->SetColor(i % 12 < 6 ? Color(120, 40, 60) : Color(95, 30, 50));
        aBox(40 - aHalf, 16 + i, aHalf * 2, 1.2f);
    }
    g->SetColor(theOpen ? Color(20, 10, 15) : Color(70, 20, 35));   // the flap
    for (int i = 0; i < 30; i++)
    {
        float aHalf = 1.0f + i * 0.33f;
        aBox(40 - aHalf, 44 + i, aHalf * 2, 1.2f);
    }
    g->SetColor(Color(60, 60, 60)); aBox(32, 6, 10, 5); g->SetColor(Color(230, 40, 40)); aBox(34, 7, 2, 2); aBox(38, 7, 2, 2);   // a little skull flag
}

// A little house, theOpen = door open
static void DrawHouse(Graphics* g, int x, int y, int theSize, bool theOpen)
{
    float s = theSize / 80.0f;
    auto aBox = [&](float bx, float by, float bw, float bh) {
        g->FillRect(x + static_cast<int>(bx * s), y + static_cast<int>(by * s), std::max(1, static_cast<int>(bw * s)), std::max(1, static_cast<int>(bh * s)));
    };
    g->SetColor(Color(150, 60, 50));   aBox(54, 12, 8, 22);              // chimney
    g->SetColor(Color(230, 210, 170)); aBox(12, 36, 56, 38);             // walls
    g->SetColor(Color(170, 50, 40));
    for (int i = 0; i < 26; i++)                                          // roof
    {
        float aHalf = 4.0f + i * 1.3f;
        aBox(40 - aHalf, 10 + i, aHalf * 2, 1.2f);
    }
    g->SetColor(theOpen ? Color(40, 25, 15) : Color(110, 70, 35)); aBox(33, 52, 14, 22);   // door
    g->SetColor(Color(150, 200, 240)); aBox(17, 44, 11, 10); aBox(52, 44, 11, 10);          // windows
}

// v2.51: Crazy Dave's work, a grey office with a $ sign; lit windows while someone's working
// v2.60: a mining cave: a rocky hill with a dark mouth, a lamp when someone's digging
static void DrawCave(Graphics* g, int x, int y, int theSize, bool theBusy)
{
    float s = theSize / 80.0f;
    auto aBox = [&](float bx, float by, float bw, float bh) {
        g->FillRect(x + static_cast<int>(bx * s), y + static_cast<int>(by * s), std::max(1, static_cast<int>(bw * s)), std::max(1, static_cast<int>(bh * s)));
    };
    g->SetColor(Color(110, 100, 90)); aBox(6, 30, 68, 46); aBox(16, 18, 48, 14); aBox(28, 10, 24, 10);   // the hill
    g->SetColor(Color(140, 128, 115)); aBox(12, 34, 14, 8); aBox(52, 26, 12, 8); aBox(30, 14, 10, 6);    // light rocks
    g->SetColor(Color(25, 20, 18));   aBox(26, 44, 28, 32); aBox(30, 38, 20, 6);                         // the mouth
    g->SetColor(Color(120, 80, 40));  aBox(22, 40, 4, 36); aBox(54, 40, 4, 36); aBox(22, 36, 36, 4);    // beams
    g->SetColor(Color(160, 160, 170)); aBox(10, 72, 60, 2);                                               // rails
    if (theBusy)
    {
        g->SetColor(Color(255, 220, 90)); aBox(37, 50, 6, 6);   // a lamp inside
    }
}

static void DrawWork(Graphics* g, int x, int y, int theSize, bool theBusy)
{
    float s = theSize / 80.0f;
    auto aBox = [&](float bx, float by, float bw, float bh) {
        g->FillRect(x + static_cast<int>(bx * s), y + static_cast<int>(by * s), std::max(1, static_cast<int>(bw * s)), std::max(1, static_cast<int>(bh * s)));
    };
    g->SetColor(Color(80, 85, 95));    aBox(10, 10, 60, 6);
    g->SetColor(Color(120, 125, 135)); aBox(13, 15, 54, 59);
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++)
        {
            g->SetColor(theBusy && (r + c) % 2 == 0 ? Color(255, 230, 120) : Color(150, 200, 240));
            aBox(19 + c * 16, 21 + r * 13, 10, 8);
        }
    g->SetColor(Color(60, 45, 35));    aBox(34, 60, 12, 14);
    g->SetColor(Color(90, 230, 90));   aBox(53, 60, 4, 12); aBox(50, 62, 10, 2); aBox(50, 69, 10, 2);   // a little $
}

// v2.53: farmland, rows of tilled soil (darker and wet when watered)
static void DrawFarm(Graphics* g, int x, int y, int theSize, bool theWet)
{
    g->SetColor(theWet ? Color(80, 52, 30) : Color(128, 88, 50));
    g->FillRect(x, y, theSize, theSize);
    if (theSize < 8)
        return;
    g->SetColor(theWet ? Color(55, 35, 20) : Color(95, 62, 34));
    for (int i = 0; i < 4; i++)
        g->FillRect(x, y + theSize * (2 * i + 1) / 8, theSize, std::max(1, theSize / 12));
    if (theWet)
    {
        g->SetColor(Color(110, 170, 230, 150));
        g->FillRect(x + theSize / 5, y + theSize / 3, std::max(1, theSize / 10), std::max(1, theSize / 14));
        g->FillRect(x + theSize * 3 / 5, y + theSize * 2 / 3, std::max(1, theSize / 10), std::max(1, theSize / 14));
    }
}

// v2.55: a road, asphalt with a dashed yellow line along it
static void DrawRoad(Graphics* g, int x, int y, int theSize, bool theAcross, bool theDown)
{
    g->SetColor(Color(62, 62, 68));
    g->FillRect(x, y, theSize, theSize);
    if (theSize < 10)
        return;
    g->SetColor(Color(240, 200, 50));
    int aDash = std::max(2, theSize / 4), aThick = std::max(1, theSize / 16);
    if (theAcross)
        for (int i = 0; i < 2; i++)
            g->FillRect(x + theSize / 8 + i * theSize / 2, y + theSize / 2 - aThick / 2, aDash, aThick);
    if (theDown)
        for (int i = 0; i < 2; i++)
            g->FillRect(x + theSize / 2 - aThick / 2, y + theSize / 8 + i * theSize / 2, aThick, aDash);
}

// v2.55: a little car, its bottom middle at (theX, theY), theWidth across
static void DrawCar(Graphics* g, int theX, int theY, int theWidth, int theColor, bool theLeft)
{
    static const Color kColors[7] = { Color(200, 40, 40), Color(200, 40, 40), Color(40, 90, 210), Color(240, 200, 40),
                                      Color(40, 160, 60), Color(240, 240, 240), Color(150, 60, 190) };
    float s = theWidth / 64.0f;
    auto aBox = [&](float bx, float by, float bw, float bh) {   // bx from the car's middle, by up from its bottom
        float aX = theLeft ? -bx - bw : bx;
        g->FillRect(theX + static_cast<int>(aX * s), theY - static_cast<int>((by + bh) * s), std::max(1, static_cast<int>(bw * s)), std::max(1, static_cast<int>(bh * s)));
    };
    g->SetColor(kColors[std::clamp(theColor, 0, 6)]);
    aBox(-26, 6, 52, 12);   // body
    aBox(-14, 17, 24, 10);  // cabin
    g->SetColor(Color(170, 215, 245));
    aBox(-11, 19, 9, 7);
    aBox(0, 19, 8, 7);      // windows
    g->SetColor(Color(255, 240, 150));
    aBox(22, 11, 4, 4);     // headlight (the front is on the right, or the left when theLeft)
    g->SetColor(Color(25, 25, 25));
    aBox(-20, 0, 11, 10);
    aBox(9, 0, 11, 10);     // wheels
}

// v2.53: water, blue with moving ripples
static void DrawWater(Graphics* g, int x, int y, int theSize, int theCounter)
{
    g->SetColor(Color(50, 120, 200));
    g->FillRect(x, y, theSize, theSize);
    if (theSize < 8)
        return;
    g->SetColor(Color(120, 185, 245));
    for (int i = 0; i < 3; i++)
    {
        int aShift = (theCounter / 8 + i * 7) % std::max(1, theSize / 2);
        g->FillRect(x + aShift + theSize / 8, y + theSize * (2 * i + 1) / 6, theSize / 3, std::max(1, theSize / 16));
    }
}

// v2.52: the shop, a little store with a striped awning and a plant sign
static void DrawShop(Graphics* g, int x, int y, int theSize, bool theBusy)
{
    float s = theSize / 80.0f;
    auto aBox = [&](float bx, float by, float bw, float bh) {
        g->FillRect(x + static_cast<int>(bx * s), y + static_cast<int>(by * s), std::max(1, static_cast<int>(bw * s)), std::max(1, static_cast<int>(bh * s)));
    };
    g->SetColor(Color(225, 200, 150)); aBox(12, 26, 56, 48);                    // walls
    g->SetColor(Color(150, 90, 50));   aBox(10, 20, 60, 7);                     // roof edge
    for (int i = 0; i < 6; i++)                                                  // awning
    {
        g->SetColor(i % 2 ? Color(255, 255, 255) : Color(210, 50, 50));
        aBox(10 + i * 10, 34, 10, 9);
    }
    g->SetColor(theBusy ? Color(255, 230, 120) : Color(150, 200, 240)); aBox(16, 48, 22, 16);   // window
    g->SetColor(Color(110, 70, 35));   aBox(46, 48, 14, 26);                    // door
    g->SetColor(Color(60, 160, 50));   aBox(36, 6, 8, 14); aBox(28, 10, 8, 5); aBox(44, 8, 8, 5);   // plant sign
}

void Street_DrawStoreIcon(Graphics* g, StoreItem theItem, int x, int y)
{
    // the shop's item boxes are about 74 wide, a little higher than a seed packet
    switch (theItem)
    {
    case STORE_ITEM_STREET_PATH:
        g->SetColor(Color(85, 82, 78));
        g->FillRect(x + 4, y + 8, 56, 56);
        g->SetColor(Color(165, 162, 155));
        for (int r = 0; r < 4; r++)
            for (int c = 0; c < 3; c++)
                g->FillRect(x + 6 + c * 18 + (r % 2) * 6 - 3 * (r % 2), y + 10 + r * 13, 15, 10);
        break;
    case STORE_ITEM_STREET_GRASS:
        g->SetColor(Color(60, 140, 40));
        g->FillRect(x + 4, y + 8, 56, 56);
        for (int i = 0; i < 14; i++)
        {
            g->SetColor(i % 2 ? Color(90, 180, 55) : Color(45, 115, 30));
            g->FillRect(x + 6 + i * 4, y + 40 - (i * 7) % 18, 2, 22 + (i * 7) % 18);
        }
        break;
    case STORE_ITEM_STREET_GIFT:
        DrawGiftBox(g, x + 6, y + 8, 54);
        break;
    case STORE_ITEM_STREET_ZOMBIE_GIFT:
        DrawGiftBox(g, x + 6, y + 8, 54, true);
        break;
    case STORE_ITEM_STREET_CAVE:
        g->SetColor(Color(75, 140, 45));
        g->FillRect(x + 2, y + 6, 62, 60);
        DrawCave(g, x + 2, y + 2, 62, false);
        break;
    case STORE_ITEM_STREET_HOUSE:
        g->SetColor(Color(75, 140, 45));
        g->FillRect(x + 2, y + 6, 62, 60);
        DrawHouse(g, x + 2, y + 2, 62, false);
        break;
    case STORE_ITEM_STREET_TENT:
        g->SetColor(Color(75, 140, 45));
        g->FillRect(x + 2, y + 6, 62, 60);
        DrawTent(g, x + 2, y + 2, 62, false);
        break;
    case STORE_ITEM_STREET_WORK:
        g->SetColor(Color(75, 140, 45));
        g->FillRect(x + 2, y + 6, 62, 60);
        DrawWork(g, x + 2, y + 2, 62, true);
        break;
    case STORE_ITEM_STREET_FARM:
        DrawFarm(g, x + 4, y + 8, 56, false);
        break;
    case STORE_ITEM_STREET_ROAD:
        DrawRoad(g, x + 4, y + 8, 56, true, false);
        break;
    case STORE_ITEM_STREET_CAR:
        g->SetColor(Color(60, 60, 66));
        g->FillRect(x + 4, y + 8, 56, 56);
        DrawCar(g, x + 32, y + 52, 56, 1, false);
        break;
    case STORE_ITEM_STREET_WATER:
        DrawWater(g, x + 4, y + 8, 56, 0);
        break;
    case STORE_ITEM_STREET_SHOP:
        g->SetColor(Color(75, 140, 45));
        g->FillRect(x + 2, y + 6, 62, 60);
        DrawShop(g, x + 2, y + 2, 62, true);
        break;
    default:
        break;
    }
    if (theItem == STORE_ITEM_STREET_PATH || theItem == STORE_ITEM_STREET_GRASS || theItem == STORE_ITEM_STREET_FARM || theItem == STORE_ITEM_STREET_WATER || theItem == STORE_ITEM_STREET_ROAD)
        PvzpDrawString(g, "x10", x + 50, y + 62, FONT_HOUSEOFTERROR16, Color(255, 255, 255), DS_ALIGN_CENTER);
}

// ---- Street files ----------------------------------------------------------------------------

static const int STREET_W = 64;
static const int STREET_H = 40;
static const int TILE = 64;   // world pixels per tile at zoom 1
enum StreetGround : uint8_t { SG_GRASS, SG_DIRT, SG_PATH, SG_HOUSE, SG_WORK, SG_SHOP, SG_FARM, SG_WATER, SG_ROAD, SG_CAVE, SG_TENT };   // TENT: v2.62   // CAVE: v2.60   // WORK: v2.51, SHOP: v2.52, FARM / WATER: v2.53, ROAD: v2.55

static std::filesystem::path ToPath(const std::string& theUtf8)
{
    return std::filesystem::path(std::u8string(theUtf8.begin(), theUtf8.end()));
}

static std::string StreetsFolder()
{
    return GetAppDataPath("userdata/pvz15_streets");
}

static std::vector<std::string> ListStreets()
{
    std::vector<std::string> aNames;
    std::error_code aError;
    std::filesystem::path aDir = ToPath(StreetsFolder());
    if (!std::filesystem::is_directory(aDir, aError))
        return aNames;
    for (const auto& aEntry : std::filesystem::directory_iterator(aDir, aError))
    {
        if (!aEntry.is_regular_file(aError) || aEntry.path().extension() != ".txt")
            continue;
        std::u8string aStem = aEntry.path().stem().u8string();
        aNames.emplace_back(aStem.begin(), aStem.end());
    }
    std::sort(aNames.begin(), aNames.end());
    return aNames;
}

// ---- The street screen -------------------------------------------------------------------------

enum StreetTool { TOOL_DELETE, TOOL_SELL, TOOL_PATH, TOOL_ROAD, TOOL_CAR, TOOL_GRASS, TOOL_FARM, TOOL_WATER, TOOL_GIFT, TOOL_HOUSE, TOOL_TENT, TOOL_WORK, TOOL_CAVE, TOOL_SHOP, TOOL_PLANTS, TOOL_ZOMBIE_GIFT, TOOL_PETS, NUM_TOOLS };   // CAVE: v2.60   // ZOMBIE_GIFT / PETS: v2.59   // ROAD / CAR: v2.55   // SHOP: v2.52, SELL / FARM / WATER: v2.53   // WORK: v2.51   // PLANTS: v2.50

// v2.50: plants picked up with DELETE, the profile's, in userdata/pvz15_street_plants/<profile>.txt
static const int LIVE_PLANT_MAX = 120;     // moving plants at once (the game has room for 1024 animations in all)
static const float LIVE_PLANT_MIN_TILE = 24.0f;   // zoomed out further than this, plants are still pictures

static const float DAVE_SPEED = 0.6f;          // world pixels a tick
static const float DAVE_SCALE = 0.08f;         // at zoom 1 (Sandbox: 0.12 on a 100 tall tile)
static const float DAVE_FEET_X = 120.0f;       // where his feet are in his reanimation (from the Sandbox's House tile)
static const float DAVE_FEET_Y = 875.0f;

// v2.52: what a Dave is off to do
enum DaveErrand { ERRAND_NONE, ERRAND_WORK, ERRAND_SHOP, ERRAND_PLANT };

struct StreetDave
{
    int             mHouseX = 0, mHouseY = 0;
    bool            mOut = false;
    bool            mHoming = false;
    bool            mLeft = false;
    float           mX = 0.0f, mY = 0.0f;   // his feet, world pixels
    int             mCol = 0, mRow = 0, mPrevCol = -1, mPrevRow = -1, mToCol = 0, mToRow = 0;
    int             mWait = 100;
    ReanimationID   mReanim = ReanimationID::REANIMATIONID_NULL;
    int             mMoney = 0;            // v2.51: earned at work, saved with the street
    int             mInside = 0;           // v2.52: ticks left inside work or the shop
    int             mErrand = ERRAND_NONE;
    int             mGoCol = -1, mGoRow = -1;          // the building, or the tile he plants from
    int             mPlantCol = -1, mPlantRow = -1;    // where he'll plant what he bought
    int             mWant = -1;            // v2.52: the plant he's working for
    int             mCarry = -1;           // v2.52: the plant he bought and is taking to plant
    bool            mDriving = false;      // v2.55: in a car
    int             mCarColor = 1;
    bool            mToCar = false;        // v2.55: walking to a car first, for a long trip
    int             mCarCol = -1, mCarRow = -1;
    std::string     mName = "Crazy Dave";  // v2.58: his name, stats and what he planted
    int64_t         mEarned = 0;
    int             mPlanted = 0;
    std::map<int, int> mKinds;
    bool            mEvil = false;         // v2.62: Evil Dave, from a tent: fights zombies
    bool            mFighting = false;
    int             mHitCool = 0;
};

// v2.59: a zombie on the street (out of a zombie gift box), maybe hypnotized
struct StreetZombie
{
    int             mId = 0;
    int             mKind = 0;             // v2.60: its ZombieType (v2.59: 0 plain, 1 cone, 2 bucket)
    std::shared_ptr<Zombie> mBody;         // v2.60: an off-board Zombie (like the Almanac's) for its looks; only its body reanim is used
    int             mHP = 270, mArmor = 0;
    float           mX = 0.0f, mY = 0.0f;  // feet, world pixels
    int             mCol = 0, mRow = 0, mToCol = 0, mToRow = 0;
    bool            mHypno = false;
    bool            mEating = false;
    int             mSlow = 0, mFrozen = 0, mDying = 0, mWait = 0, mGroan = 0;
    bool            mLeft = true;
    ReanimationID   mReanim = ReanimationID::REANIMATIONID_NULL;
    int             mAnim = -1;            // 0 walk, 1 eat, 2 death, 3 idle
};
struct StreetShot   // v2.59: a pea (or spore, cabbage...) flying at a zombie
{
    float           mX = 0.0f, mY = 0.0f;
    int             mTarget = 0;
    int             mDamage = 20;
    int             mEffect = 0;           // 1 slow, 2 butter
    int             mLook = 0;
};

struct StreetDaveInfo   // v2.58: a Dave's name and stats, from the file
{
    std::string     mName = "Crazy Dave";
    int64_t         mEarned = 0;
    int             mPlanted = 0;
    std::map<int, int> mKinds;
};

static const int CAR_TRIP = 5;             // v2.56: farther than this many tiles, he takes a car if it saves time
static const float CAR_SPEED = 3.0f;       // v2.55: world pixels a tick on roads (walking is 0.6)

static const int DAVE_WORK_TICKS = 1500;   // v2.51: 15 seconds inside
static const int DAVE_SHOP_TICKS = 300;    // v2.52: 3 seconds in the shop
static const float EVIL_SPEED = 1.4f;      // v2.62: Evil Dave runs at zombies
static const float EVIL_REACH = 40.0f;     // world pixels: close enough to punch
static const int EVIL_HIT_TICKS = 40;
static const int EVIL_HIT_DAMAGE = 60;
static const int DAVE_PAY_TICKS = 15;      // $1 each, so $100 a visit

class StreetWidget : public Widget
{
public:
    LawnApp*    mApp;
    bool        mOnMap = false;
    // the list of saves
    std::vector<std::string> mSaves;
    int         mScroll = 0;
    int         mConfirmDelete = -1;
    int         mRenaming = -1;      // v2.57: the save being renamed
    std::string mRenameText;
    mutable int mListBlink = 0;
    // the street being built
    std::string mName;
    uint8_t     mGround[STREET_W][STREET_H];
    uint8_t     mUnder[STREET_W][STREET_H];    // v2.49: the grass or dirt under a path or a house, given back when it's deleted
    int16_t     mPlant[STREET_W][STREET_H];
    uint8_t     mCar[STREET_W][STREET_H];      // v2.55: a parked car's color (0 = none), only on roads
    bool        mDirty = false;
    int         mSaveTimer = 0;
    std::vector<StreetDave> mDaves;
    std::map<int, StreetDaveInfo> mLoadedInfo;   // v2.58
    std::vector<struct StreetZombie> mZombies;   // v2.59
    std::vector<struct StreetShot> mShots;
    std::vector<std::array<int, 4>> mBooms;      // x, y (screen-free world px), radius, ticks left
    std::vector<int> mPlantCool = std::vector<int>(STREET_W * STREET_H, 0), mPlantDmg = std::vector<int>(STREET_W * STREET_H, 0), mPlantDmgSeed = std::vector<int>(STREET_W * STREET_H, -1);
    std::map<int, int> mPets;            // v2.60: hypno zombies you kept, by ZombieType
    int         mPickPet = -1;
    int         mNextZombieId = 1;
    int         mPanelHouse = -1;    // v2.58: the Dave whose panel is open (house col * STREET_H + row)
    bool        mNamingDave = false;
    std::map<int, std::array<int, 3>> mLoadedMoney;   // v2.51: Daves' money (v2.52: and wanted / carried plant) from the file, by house col * STREET_H + row
    // view
    float       mCamX = 0.0f, mCamY = 0.0f;   // world point at the view's top-left
    float       mZoom = 0.5f;
    int         mTool = TOOL_DELETE;
    int         mMouseX = -1, mMouseY = -1;
    bool        mPainting = false;
    int         mToolScroll = 0;     // v2.55: first tool shown in the bar
    bool        mBoxing = false;     // v2.54: Shift-drag box
    int         mBoxCol = 0, mBoxRow = 0;
    bool        mQuiet = false;
    bool        mPanning = false;
    int         mPanX = 0, mPanY = 0;
    int         mLastCol = -1, mLastRow = -1;
    std::string mMessage;
    int         mMessageTime = 0;
    int         mCounter = 0;
    std::vector<int> mBag = std::vector<int>(SeedType::NUM_SEEDS_IN_CHOOSER, 0);   // v2.50: plants picked up
    std::vector<int64_t> mGrow = std::vector<int64_t>(STREET_W * STREET_H, 0);   // v2.53: seconds a plant has grown on watered farmland
    int         mPickSeed = -1;                     // the plant the PLANTS tool puts down
    std::map<int, std::unique_ptr<Plant>> mLive;    // moving plants near the screen, by col * STREET_H + row

    static constexpr int kRows = 7;

    explicit StreetWidget(LawnApp* theApp) : mApp(theApp)
    {
        mSaves = ListStreets();
        Clear();
        LoadBag();
        FullUnlockBag();   // v2.54
        LoadPets();        // v2.59
    }

    // ---- layout
    static Rect ViewRect()          { return Rect(0, 44, 800, 470); }
    static Rect BackRect()          { return Rect(690, 6, 100, 32); }
    static Rect ShopRect()          { return Rect(580, 6, 100, 32); }
    static constexpr int kToolsShown = 8;   // v2.55: the bar scrolls (mouse wheel over it, or the arrows)
    Rect ToolRect(int i) const
    {
        int k = i - mToolScroll;
        if (k < 0 || k >= kToolsShown)
            return Rect(-1000, -1000, 0, 0);
        return Rect(34 + k * 79, 520, 75, 74);
    }
    static Rect ToolLeftRect()      { return Rect(4, 530, 26, 54); }
    static Rect ToolRightRect()     { return Rect(666, 530, 26, 54); }
    void ScrollTools(int theBy)
    {
        mToolScroll = std::clamp(mToolScroll + theBy, 0, NUM_TOOLS - kToolsShown);
    }
    static Rect PanelRect()         { return Rect(10, 394, 780, 120); }   // v2.52: 3 rows, and SELL
    static Rect PickRect(int k)     { return Rect(18 + (k % 18) * 38, 398 + (k / 18) * 38, 36, 36); }
    static Rect SellRect()          { return Rect(706, 400, 78, 56); }
    static Rect ZoomInRect()        { return Rect(700, 524, 40, 32); }
    static Rect ZoomOutRect()       { return Rect(746, 524, 40, 32); }
    static Rect NewRect()           { return Rect(250, 110, 300, 46); }
    static Rect RowRect(int i)      { return Rect(220, 170 + i * 44, 280, 38); }
    static Rect RowRename(int i)    { return Rect(506, 170 + i * 44, 46, 38); }   // v2.57
    static Rect RowDelete(int i)    { return Rect(558, 170 + i * 44, 38, 38); }
    static Rect ListBackRect()      { return Rect(300, 500, 200, 46); }
    static Rect ScrollUpRect()      { return Rect(600, 170, 44, 38); }
    static Rect ScrollDownRect()    { return Rect(600, 434, 44, 38); }
    static Rect YesRect()           { return Rect(290, 320, 100, 40); }
    static Rect NoRect()            { return Rect(410, 320, 100, 40); }

    bool Over(const Rect& r) const { return r.Contains(mMouseX, mMouseY); }

    // ---- inventory (the profile's, bought in the shop)
    static StoreItem ToolItem(int theTool)
    {
        return theTool == TOOL_PATH ? STORE_ITEM_STREET_PATH : theTool == TOOL_GRASS ? STORE_ITEM_STREET_GRASS :
            theTool == TOOL_GIFT ? STORE_ITEM_STREET_GIFT : theTool == TOOL_HOUSE ? STORE_ITEM_STREET_HOUSE : theTool == TOOL_TENT ? STORE_ITEM_STREET_TENT : theTool == TOOL_WORK ? STORE_ITEM_STREET_WORK : theTool == TOOL_SHOP ? STORE_ITEM_STREET_SHOP :
            theTool == TOOL_FARM ? STORE_ITEM_STREET_FARM : theTool == TOOL_WATER ? STORE_ITEM_STREET_WATER :
            theTool == TOOL_ROAD ? STORE_ITEM_STREET_ROAD : theTool == TOOL_CAR ? STORE_ITEM_STREET_CAR :
            theTool == TOOL_ZOMBIE_GIFT ? STORE_ITEM_STREET_ZOMBIE_GIFT : theTool == TOOL_CAVE ? STORE_ITEM_STREET_CAVE : STORE_ITEM_INVALID;
    }
    int Count(int theTool) const
    {
        if (theTool == TOOL_PETS)   // v2.59: hypno zombies you kept
        {
            int aTotal = 0;
            for (const auto& [aType, aCount] : mPets)
                aTotal += aCount;
            return aTotal;
        }
        if (theTool == TOOL_PLANTS)
        {
            int aTotal = 0;
            for (int n : mBag)
                aTotal += n;
            return aTotal;
        }
        StoreItem aItem = ToolItem(theTool);
        return aItem == STORE_ITEM_INVALID ? 0 : StreetCount(mApp, aItem);
    }
    void GiveBack(int theTool)   // v2.49: delete gives things back
    {
        StoreItem aItem = ToolItem(theTool);
        if (aItem != STORE_ITEM_INVALID)
            StreetAdd(mApp, aItem, 1);
    }
    void UseOne(int theTool)
    {
        StoreItem aItem = ToolItem(theTool);
        if (aItem != STORE_ITEM_INVALID)
            StreetAdd(mApp, aItem, -1);
    }

    static std::string BagFolder()
    {
        return GetAppDataPath("userdata/pvz15_street_plants");
    }
    std::string BagFile() const
    {
        std::string aName;
        for (char c : mApp->mPlayerInfo->mName)
            aName += (isalnum(static_cast<unsigned char>(c)) || c == ' ') ? c : '_';
        return BagFolder() + "/" + (aName.empty() ? std::string("player") : aName) + ".txt";
    }
    void LoadBag()
    {
        std::fill(mBag.begin(), mBag.end(), 0);
        FILE* aFP = OpenDiskFile(ToPath(BagFile()), "rb");
        if (aFP == nullptr)
            return;
        int aSeed, aCount;
        while (fscanf(aFP, "%d %d", &aSeed, &aCount) == 2)
            if (aSeed >= 0 && aSeed < static_cast<int>(mBag.size()) && aCount > 0)
                mBag[aSeed] = aCount;
        fclose(aFP);
    }
    // v2.59: hypno zombies you picked up, by kind (plain, cone, bucket), in <bag>_zombies.txt
    std::string PetsFile() const   // v2.60: "type count" lines (v2.59's <bag>_zombies.txt had kinds 0-2)
    {
        std::string aBag = BagFile();
        return aBag.substr(0, aBag.size() - 4) + "_pets.txt";
    }
    void LoadPets()
    {
        mPets.clear();
        std::string aBag = BagFile();
        FILE* aFP = OpenDiskFile(ToPath(PetsFile()), "rb");
        bool aOld = false;
        if (aFP == nullptr)
        {
            aFP = OpenDiskFile(ToPath(aBag.substr(0, aBag.size() - 4) + "_zombies.txt"), "rb");
            aOld = true;
        }
        if (aFP == nullptr)
            return;
        int aType, aCount;
        while (fscanf(aFP, "%d %d", &aType, &aCount) == 2)
        {
            if (aOld)
                aType = OldKind(aType);
            if (aType >= 0 && aType < static_cast<int>(ZombieType::NUM_ZOMBIE_TYPES) && aCount > 0)
                mPets[aType] += aCount;
        }
        fclose(aFP);
        if (mPickPet < 0 || !mPets.count(mPickPet))
            mPickPet = mPets.empty() ? -1 : mPets.begin()->first;
    }
    void SavePets()
    {
        std::string aText;
        for (const auto& [aType, aCount] : mPets)
            if (aCount > 0)
                aText += std::format("{} {}\n", aType, aCount);
        MkDir(BagFolder());
        WriteDiskFile(ToPath(PetsFile()), aText.data(), aText.size());
    }
    static int OldKind(int theKind)   // v2.59's kinds
    {
        return theKind == 2 ? ZombieType::ZOMBIE_PAIL : theKind == 1 ? ZombieType::ZOMBIE_TRAFFIC_CONE : ZombieType::ZOMBIE_NORMAL;
    }
    void FullUnlockBag()   // v2.54: a Full Unlock profile has 999 of each plant
    {
        if (!Cheats_IsFullUnlockProfile(mApp->mPlayerInfo))
            return;
        bool aChanged = false;
        for (int s = SeedType::SEED_PEASHOOTER; s <= SeedType::SEED_MELONPULT; s++)
            if (mBag[s] < 999)   // v2.56: sea plants too
            {
                mBag[s] = 999;
                aChanged = true;
            }
        if (aChanged)
            SaveBag();
    }
    void SaveBag()
    {
        std::string aText;
        for (size_t s = 0; s < mBag.size(); s++)
            if (mBag[s] > 0)
                aText += std::format("{} {}\n", s, mBag[s]);
        MkDir(BagFolder());
        WriteDiskFile(ToPath(BagFile()), aText.data(), aText.size());
    }
    std::vector<int> OwnedSeeds() const
    {
        std::vector<int> aSeeds;
        for (size_t s = 0; s < mBag.size(); s++)
            if (mBag[s] > 0)
                aSeeds.push_back(static_cast<int>(s));
        return aSeeds;
    }
    void PickFirstSeed()
    {
        if (mPickSeed >= 0 && mPickSeed < static_cast<int>(mBag.size()) && mBag[mPickSeed] > 0)
            return;
        std::vector<int> aSeeds = OwnedSeeds();
        mPickSeed = aSeeds.empty() ? -1 : aSeeds[0];
    }

    // ---- moving plants (v2.50), made like the Almanac's: a Plant that isn't on a board
    void KillLive()
    {
        for (auto& [aKey, aPlant] : mLive)
            aPlant->Die();
        mLive.clear();
    }
    void UpdateLive()
    {
        Rect v = ViewRect();
        float aTile = TILE * mZoom;
        if (aTile < LIVE_PLANT_MIN_TILE)
        {
            KillLive();
            return;
        }
        int aFirstCol = std::max(0, static_cast<int>(mCamX / TILE) - 1), aFirstRow = std::max(0, static_cast<int>(mCamY / TILE) - 1);
        int aLastCol = std::min(STREET_W - 1, static_cast<int>((mCamX + v.mWidth / mZoom) / TILE) + 1);
        int aLastRow = std::min(STREET_H - 1, static_cast<int>((mCamY + v.mHeight / mZoom) / TILE) + 1);
        for (auto it = mLive.begin(); it != mLive.end();)
        {
            int aCol = it->first / STREET_H, aRow = it->first % STREET_H;
            if (aCol < aFirstCol || aCol > aLastCol || aRow < aFirstRow || aRow > aLastRow || mPlant[aCol][aRow] != it->second->mSeedType)
            {
                it->second->Die();
                it = mLive.erase(it);
            }
            else
                ++it;
        }
        for (int y = aFirstRow; y <= aLastRow; y++)
            for (int x = aFirstCol; x <= aLastCol; x++)
            {
                if (mPlant[x][y] < 0 || mLive.count(x * STREET_H + y) || static_cast<int>(mLive.size()) >= LIVE_PLANT_MAX)
                    continue;
                auto aPlant = std::make_unique<Plant>();
                aPlant->mBoard = nullptr;
                aPlant->mIsOnBoard = false;
                aPlant->PlantInitialize(0, 0, static_cast<SeedType>(mPlant[x][y]), SeedType::SEED_NONE);
                mLive[x * STREET_H + y] = std::move(aPlant);
            }
        float aScale = aTile / 80.0f * 0.95f;
        for (auto& [aKey, aPlant] : mLive)
        {
            aPlant->mStreetScale = aScale;
            aPlant->Update();
        }
    }

    // ---- v2.53: farmland and water
    bool IsWatered(int theCol, int theRow) const   // farmland with water beside it (diagonals count)
    {
        if (mGround[theCol][theRow] != SG_FARM)
            return false;
        for (int dx = -1; dx <= 1; dx++)
            for (int dy = -1; dy <= 1; dy++)
            {
                int x = theCol + dx, y = theRow + dy;
                if (x >= 0 && x < STREET_W && y >= 0 && y < STREET_H && mGround[x][y] == SG_WATER)
                    return true;
            }
        return false;
    }
    // what a plant on the street sells for, in coins ($10 each): its sun cost in $, plus that much again
    // for every minute it grew on watered farmland, forever (an hour makes it worth 61 times as much)
    int64_t PlantValueCoins(int theCol, int theRow) const
    {
        if (mPlant[theCol][theRow] < 0)
            return 0;
        int64_t aBase = SellCoins(mPlant[theCol][theRow]);
        return std::min<int64_t>(aBase * (1 + mGrow[theCol * STREET_H + theRow] / 60), 100000000);
    }
    void UpdateGrowth()   // once a second
    {
        for (int x = 0; x < STREET_W; x++)
            for (int y = 0; y < STREET_H; y++)
            {
                int64_t& aGrow = mGrow[x * STREET_H + y];
                if (mPlant[x][y] < 0)
                    aGrow = 0;
                else if (IsWatered(x, y))
                    aGrow++;
            }
    }

    void Say(const std::string& theText)
    {
        mMessage = theText;
        mMessageTime = 250;
    }

    // ---- the map
    void Clear()
    {
        for (int x = 0; x < STREET_W; x++)
            for (int y = 0; y < STREET_H; y++)
            {
                mGround[x][y] = SG_GRASS;
                mCar[x][y] = 0;
                mUnder[x][y] = SG_GRASS;
                mPlant[x][y] = -1;
                mGrow[x * STREET_H + y] = 0;
            }
        KillDaves();
        mLoadedMoney.clear();
        mLoadedInfo.clear();
        KillZombieReanims();   // v2.59
        mZombies.clear();
        mShots.clear();
        mBooms.clear();
        mPlantCool.assign(STREET_W * STREET_H, 0);
        mPlantDmg.assign(STREET_W * STREET_H, 0);
        mPlantDmgSeed.assign(STREET_W * STREET_H, -1);
        mPanelHouse = -1;
        mNamingDave = false;
    }

    void KillDaves()
    {
        KillLive();   // v2.50: the moving plants too
        for (StreetDave& aDave : mDaves)
            if (Reanimation* aReanim = mApp->ReanimationTryToGet(aDave.mReanim))
                aReanim->ReanimationDie();
        mDaves.clear();
        KillZombieReanims();   // v2.59 (v2.60: they come back when drawn again)
    }

    bool LoadStreet(const std::string& theName)
    {
        Clear();
        mName = theName;
        FILE* aFP = OpenDiskFile(ToPath(StreetsFolder() + "/" + theName + ".txt"), "rb");
        if (aFP == nullptr)
            return false;
        std::string aText;
        char aBuf[4096];
        size_t aRead;
        while ((aRead = fread(aBuf, 1, sizeof(aBuf), aFP)) > 0)
            aText.append(aBuf, aRead);
        fclose(aFP);
        std::istringstream aIn(aText);
        std::string aLine;
        int aRow = 0;
        long long aSavedAt = 0;
        while (std::getline(aIn, aLine))
        {
            if (!aLine.empty() && aLine.back() == '\r')
                aLine.pop_back();
            if (aLine.rfind("G ", 0) == 0 && aRow < STREET_H)
            {
                for (int x = 0; x < STREET_W && x + 2 < static_cast<int>(aLine.size()); x++)
                {
                    char c = aLine[x + 2];
                    mGround[x][aRow] = c == 'd' ? SG_DIRT : c == 'p' || c == 'q' ? SG_PATH : c == 'h' || c == 'H' ? SG_HOUSE : c == 'w' || c == 'W' ? SG_WORK : c == 's' || c == 'S' ? SG_SHOP : c == 'f' || c == 'F' ? SG_FARM : c == '~' || c == '=' ? SG_WATER : c == 'r' || c == 'R' ? SG_ROAD : c == 'k' || c == 'K' ? SG_CAVE : c == 't' || c == 'T' ? SG_TENT : SG_GRASS;
                    mUnder[x][aRow] = c == 'q' || c == 'H' || c == 'W' || c == 'S' || c == 'F' || c == '=' || c == 'R' || c == 'K' || c == 'T' ? SG_DIRT : SG_GRASS;   // v2.49: q / H are on dirt
                }
                aRow++;
            }
            else if (aLine.rfind("P ", 0) == 0)
            {
                int x = -1, y = -1, s = -1;
                if (sscanf(aLine.c_str() + 2, "%d %d %d", &x, &y, &s) == 3 && x >= 0 && x < STREET_W && y >= 0 && y < STREET_H &&
                    s >= 0 && s < static_cast<int>(SeedType::NUM_SEEDS_IN_CHOOSER))
                    mPlant[x][y] = static_cast<int16_t>(s);
            }
            else if (aLine.rfind("V ", 0) == 0)   // v2.53: a plant's growth on watered farmland
            {
                int x = -1, y = -1;
                long long aSecs = 0;
                if (sscanf(aLine.c_str() + 2, "%d %d %lld", &x, &y, &aSecs) == 3 && x >= 0 && x < STREET_W && y >= 0 && y < STREET_H)
                    mGrow[x * STREET_H + y] = std::max(0LL, aSecs);
            }
            else if (aLine.rfind("Z ", 0) == 0 || aLine.rfind("Y ", 0) == 0)   // v2.59: Z kind hp armor x y hypno (v2.60: Y with a ZombieType)
            {
                int k = 0, hp = 270, ar = 0, hy = 0;
                float zx = 0.0f, zy = 0.0f;
                if (aLine[0] == 'Z')
                    k = -1 - k;   // remembered as an old kind, turned into a type below
                if (sscanf(aLine.c_str() + 2, "%d %d %d %f %f %d", &k, &hp, &ar, &zx, &zy, &hy) == 6 && hp > 0)
                {
                    int aCol = std::clamp(static_cast<int>(zx / TILE), 0, STREET_W - 1), aRow = std::clamp(static_cast<int>((zy - 1.0f) / TILE), 0, STREET_H - 1);
                    if (aLine[0] == 'Z')
                        k = OldKind(k);
                    if (k < 0 || k >= static_cast<int>(ZombieType::NUM_ZOMBIE_TYPES))
                        continue;
                    SpawnZombie(aCol, aRow, k, hy != 0);
                    mZombies.back().mHP = hp;
                    mZombies.back().mArmor = std::max(0, ar);
                }
            }
            else if (aLine.rfind("C ", 0) == 0)   // v2.55: a parked car
            {
                int x = -1, y = -1, c = 1;
                if (sscanf(aLine.c_str() + 2, "%d %d %d", &x, &y, &c) == 3 && x >= 0 && x < STREET_W && y >= 0 && y < STREET_H)
                    mCar[x][y] = static_cast<uint8_t>(std::clamp(c, 1, 6));
            }
            else if (aLine.rfind("T ", 0) == 0)   // v2.53: when it was saved
                sscanf(aLine.c_str() + 2, "%lld", &aSavedAt);
            else if (aLine.rfind("N ", 0) == 0)   // v2.58: a Dave's name and stats: N hx hy earned planted name...
            {
                int x = -1, y = -1, aPlanted = 0, aUsed = 0;
                long long aEarned = 0;
                if (sscanf(aLine.c_str() + 2, "%d %d %lld %d %n", &x, &y, &aEarned, &aPlanted, &aUsed) >= 4 && x >= 0 && x < STREET_W && y >= 0 && y < STREET_H)
                {
                    StreetDaveInfo& aInfo = mLoadedInfo[x * STREET_H + y];
                    aInfo.mEarned = aEarned;
                    aInfo.mPlanted = aPlanted;
                    std::string aName = aUsed > 0 ? aLine.substr(2 + aUsed) : "";
                    while (!aName.empty() && (aName.back() == '\r' || aName.back() == ' '))
                        aName.pop_back();
                    if (!aName.empty())
                        aInfo.mName = aName.substr(0, 24);
                }
            }
            else if (aLine.rfind("K ", 0) == 0)   // v2.58: what a Dave planted: K hx hy seed count
            {
                int x = -1, y = -1, s = -1, n = 0;
                if (sscanf(aLine.c_str() + 2, "%d %d %d %d", &x, &y, &s, &n) == 4 && x >= 0 && x < STREET_W && y >= 0 && y < STREET_H &&
                    s >= 0 && s < static_cast<int>(SeedType::NUM_SEEDS_IN_CHOOSER) && n > 0)
                    mLoadedInfo[x * STREET_H + y].mKinds[s] = n;
            }
            else if (aLine.rfind("M ", 0) == 0)   // v2.51: a Dave's money
            {
                int x = -1, y = -1, m = 0, w = -1, c = -1;
                if (sscanf(aLine.c_str() + 2, "%d %d %d %d %d", &x, &y, &m, &w, &c) >= 3 && x >= 0 && x < STREET_W && y >= 0 && y < STREET_H)
                {
                    if (w >= static_cast<int>(SeedType::NUM_SEEDS_IN_CHOOSER) || w < -1) w = -1;
                    if (c >= static_cast<int>(SeedType::NUM_SEEDS_IN_CHOOSER) || c < -1) c = -1;
                    mLoadedMoney[x * STREET_H + y] = { m, w, c };
                }
            }
            else if (aLine.rfind("VIEW ", 0) == 0)
            {
                float cx, cy, z;
                if (sscanf(aLine.c_str() + 5, "%f %f %f", &cx, &cy, &z) == 3)
                {
                    mCamX = cx;
                    mCamY = cy;
                    mZoom = z;
                }
            }
        }
        if (aSavedAt > 0)   // v2.53: watered plants kept growing while the street was closed
        {
            long long aAway = static_cast<long long>(time(nullptr)) - aSavedAt;
            if (aAway > 0)
                for (int x = 0; x < STREET_W; x++)
                    for (int y = 0; y < STREET_H; y++)
                        if (mPlant[x][y] >= 0 && IsWatered(x, y))
                            mGrow[x * STREET_H + y] += aAway;
        }
        return true;
    }

    void SaveStreet()
    {
        if (mName.empty())
            return;
        std::string aText = "STREET 1\n";
        aText += std::format("VIEW {:.1f} {:.1f} {:.3f}\n", mCamX, mCamY, mZoom);
        aText += std::format("T {}\n", static_cast<long long>(time(nullptr)));   // v2.53
        for (int y = 0; y < STREET_H; y++)
        {
            aText += "G ";
            for (int x = 0; x < STREET_W; x++)
            {
                bool aOnDirt = mUnder[x][y] == SG_DIRT;
                aText += mGround[x][y] == SG_DIRT ? 'd' : mGround[x][y] == SG_PATH ? (aOnDirt ? 'q' : 'p') : mGround[x][y] == SG_HOUSE ? (aOnDirt ? 'H' : 'h') : mGround[x][y] == SG_WORK ? (aOnDirt ? 'W' : 'w') : mGround[x][y] == SG_SHOP ? (aOnDirt ? 'S' : 's') :
                    mGround[x][y] == SG_FARM ? (aOnDirt ? 'F' : 'f') : mGround[x][y] == SG_WATER ? (aOnDirt ? '=' : '~') : mGround[x][y] == SG_ROAD ? (aOnDirt ? 'R' : 'r') : mGround[x][y] == SG_CAVE ? (aOnDirt ? 'K' : 'k') : mGround[x][y] == SG_TENT ? (aOnDirt ? 'T' : 't') : 'g';
            }
            aText += "\n";
        }
        for (int y = 0; y < STREET_H; y++)
            for (int x = 0; x < STREET_W; x++)
                if (mPlant[x][y] >= 0)
                    aText += std::format("P {} {} {}\n", x, y, mPlant[x][y]);
        for (int y = 0; y < STREET_H; y++)   // v2.53
            for (int x = 0; x < STREET_W; x++)
                if (mPlant[x][y] >= 0 && mGrow[x * STREET_H + y] > 0)
                    aText += std::format("V {} {} {}\n", x, y, static_cast<long long>(mGrow[x * STREET_H + y]));
        for (const StreetZombie& z : mZombies)   // v2.59: zombies (not the fallen ones)
            if (z.mDying == 0)
                aText += std::format("Y {} {} {} {} {} {}\n", z.mKind, z.mHP, z.mArmor, static_cast<int>(z.mX), static_cast<int>(z.mY), z.mHypno ? 1 : 0);
        for (int y = 0; y < STREET_H; y++)   // v2.55: parked cars
            for (int x = 0; x < STREET_W; x++)
                if (mCar[x][y])
                    aText += std::format("C {} {} {}\n", x, y, mCar[x][y]);
        for (const StreetDave& aDave : mDaves)   // a car someone's driving is saved parked where he is
            if (aDave.mDriving && !mCar[aDave.mCol][aDave.mRow])
                aText += std::format("C {} {} {}\n", aDave.mCol, aDave.mRow, aDave.mCarColor);
        for (const StreetDave& aDave : mDaves)
        {
            aText += std::format("M {} {} {} {} {}\n", aDave.mHouseX, aDave.mHouseY, aDave.mMoney, aDave.mWant, aDave.mCarry);
            aText += std::format("N {} {} {} {} {}\n", aDave.mHouseX, aDave.mHouseY, aDave.mEarned, aDave.mPlanted, aDave.mName);   // v2.58
            for (const auto& [aSeed, aCount] : aDave.mKinds)
                aText += std::format("K {} {} {} {}\n", aDave.mHouseX, aDave.mHouseY, aSeed, aCount);
        }
        MkDir(StreetsFolder());
        WriteDiskFile(ToPath(StreetsFolder() + "/" + mName + ".txt"), aText.data(), aText.size());
        mDirty = false;
    }

    void OpenStreet(const std::string& theName, bool theNew)
    {
        mCamX = (STREET_W * TILE) / 2.0f - 400.0f / 0.5f;
        mCamY = (STREET_H * TILE) / 2.0f - 235.0f / 0.5f;
        mZoom = 0.5f;
        if (theNew)
        {
            Clear();
            mName = theName;
            SaveStreet();
        }
        else
            LoadStreet(theName);
        ClampCamera();
        mOnMap = true;
        mTool = TOOL_DELETE;
        mSaveTimer = 0;
        mApp->mMusic->MakeSureMusicIsPlaying(MusicTune::MUSIC_TUNE_ZEN_GARDEN);   // v2.60: the street plays the Zen Garden music
        mApp->PlaySample(SOUND_TAP);
    }

    void LeaveStreet()
    {
        SaveStreet();
        KillDaves();
        mApp->mPlayerInfo->SaveDetails();   // what was used up
        mOnMap = false;
        mApp->mMusic->MakeSureMusicIsPlaying(MusicTune::MUSIC_TUNE_TITLE_CRAZY_DAVE_MAIN_THEME);   // v2.60: back to the menu's
        mSaves = ListStreets();
    }

    std::string FreeName() const
    {
        for (int n = 1; n < 1000; n++)
        {
            std::string aName = std::format("Street {}", n);
            if (std::find(mSaves.begin(), mSaves.end(), aName) == mSaves.end())
                return aName;
        }
        return "Street";
    }

    // ---- camera
    float MinZoom() const
    {
        Rect v = ViewRect();
        return std::min(v.mWidth / static_cast<float>(STREET_W * TILE), v.mHeight / static_cast<float>(STREET_H * TILE));
    }
    void ClampCamera()
    {
        Rect v = ViewRect();
        mZoom = std::clamp(mZoom, MinZoom(), 2.0f);
        float aViewW = v.mWidth / mZoom, aViewH = v.mHeight / mZoom;
        float aMapW = STREET_W * TILE, aMapH = STREET_H * TILE;
        mCamX = aViewW >= aMapW ? (aMapW - aViewW) / 2.0f : std::clamp(mCamX, 0.0f, aMapW - aViewW);
        mCamY = aViewH >= aMapH ? (aMapH - aViewH) / 2.0f : std::clamp(mCamY, 0.0f, aMapH - aViewH);
    }
    void ZoomAt(float theFactor, int theScreenX, int theScreenY)
    {
        Rect v = ViewRect();
        float aWX = mCamX + (theScreenX - v.mX) / mZoom, aWY = mCamY + (theScreenY - v.mY) / mZoom;
        mZoom = std::clamp(mZoom * theFactor, MinZoom(), 2.0f);
        mCamX = aWX - (theScreenX - v.mX) / mZoom;
        mCamY = aWY - (theScreenY - v.mY) / mZoom;
        ClampCamera();
    }
    float ScreenX(float theWorldX) const { return (theWorldX - mCamX) * mZoom + ViewRect().mX; }
    float ScreenY(float theWorldY) const { return (theWorldY - mCamY) * mZoom + ViewRect().mY; }
    bool TileAt(int theScreenX, int theScreenY, int& theCol, int& theRow) const
    {
        Rect v = ViewRect();
        if (!v.Contains(theScreenX, theScreenY))
            return false;
        float aWX = mCamX + (theScreenX - v.mX) / mZoom, aWY = mCamY + (theScreenY - v.mY) / mZoom;
        if (aWX < 0 || aWY < 0)
            return false;
        theCol = static_cast<int>(aWX / TILE);
        theRow = static_cast<int>(aWY / TILE);
        return theCol >= 0 && theCol < STREET_W && theRow >= 0 && theRow < STREET_H;
    }

    // ---- tools
    static int CoverTool(uint8_t theGround)   // v2.55: the tool for a ground that covers grass or dirt
    {
        return theGround == SG_PATH ? TOOL_PATH : theGround == SG_FARM ? TOOL_FARM : theGround == SG_ROAD ? TOOL_ROAD : TOOL_WATER;
    }

    void Foley(FoleyType theFoley)   // v2.54: no sound per tile while a box fills
    {
        if (!mQuiet)
            mApp->PlayFoley(theFoley);
    }

    // ---- v2.54: hold Shift and drag to fill a box of tiles
    bool BoxTool() const
    {
        return mTool == TOOL_PATH || mTool == TOOL_ROAD || mTool == TOOL_GRASS || mTool == TOOL_FARM || mTool == TOOL_WATER ||
            mTool == TOOL_DELETE || mTool == TOOL_PLANTS || mTool == TOOL_SELL;
    }
    // how many of the tool a tile in the box would use up (0 or 1)
    int BoxNeeds(int theCol, int theRow) const
    {
        uint8_t aGround = mGround[theCol][theRow];
        int16_t aPlant = mPlant[theCol][theRow];
        switch (mTool)
        {
        case TOOL_PATH:
        case TOOL_ROAD:
        case TOOL_GRASS:
        case TOOL_FARM:
        case TOOL_WATER:
        {
            uint8_t aWant = mTool == TOOL_PATH ? SG_PATH : mTool == TOOL_ROAD ? SG_ROAD : mTool == TOOL_FARM ? SG_FARM : mTool == TOOL_WATER ? SG_WATER : SG_GRASS;
            bool aNeedsBare = mTool == TOOL_PATH || mTool == TOOL_WATER || mTool == TOOL_ROAD;
            if (aGround == aWant || aGround == SG_HOUSE || aGround == SG_TENT || aGround == SG_WORK || aGround == SG_CAVE || aGround == SG_SHOP || (aNeedsBare && aPlant >= 0) || mCar[theCol][theRow] ||
                (aPlant >= 0 && Plant::IsAquatic(static_cast<SeedType>(aPlant))))
                return 0;
            if (mTool == TOOL_GRASS && aGround == SG_GRASS)
                return 0;
            return 1;
        }
        case TOOL_PLANTS:
            return mPickSeed >= 0 && PlantFits(mPickSeed, theCol, theRow) ? 1 : 0;   // v2.56
        default:
            return 0;
        }
    }
    void BoxRange(int& theCol1, int& theRow1, int& theCol2, int& theRow2) const
    {
        theCol1 = std::min(mBoxCol, mLastCol);
        theCol2 = std::max(mBoxCol, mLastCol);
        theRow1 = std::min(mBoxRow, mLastRow);
        theRow2 = std::max(mBoxRow, mLastRow);
    }
    int BoxTotal() const
    {
        int c1, r1, c2, r2, aTotal = 0;
        BoxRange(c1, r1, c2, r2);
        for (int x = c1; x <= c2; x++)
            for (int y = r1; y <= r2; y++)
                aTotal += BoxNeeds(x, y);
        return aTotal;
    }
    int BoxHave() const
    {
        if (mTool == TOOL_PLANTS)
            return mPickSeed >= 0 ? mBag[mPickSeed] : 0;
        return Count(mTool);
    }
    void FillBox()
    {
        int c1, r1, c2, r2;
        BoxRange(c1, r1, c2, r2);
        if (mTool == TOOL_PLANTS)
            PickFirstSeed();
        int aNeeds = BoxTotal(), aHave = BoxHave();
        if (mTool != TOOL_DELETE && mTool != TOOL_SELL && aNeeds > aHave)
        {
            Say(std::format("That box needs {}, you only have {}!", aNeeds, aHave));
            return;
        }
        int aPick = mPickSeed;
        mQuiet = true;
        int64_t aCoinsBefore = mApp->mPlayerInfo->mCoins;
        for (int x = c1; x <= c2; x++)
            for (int y = r1; y <= r2; y++)
            {
                if (mTool == TOOL_PLANTS)
                {
                    if (aPick < 0 || mBag[aPick] <= 0)
                        continue;
                    mPickSeed = aPick;   // keep putting down the same plant
                }
                UseTool(x, y, mTool != TOOL_SELL);
            }
        mQuiet = false;
        if (mTool == TOOL_SELL)
            Say(std::format("Sold the box for ${}!", (static_cast<int64_t>(mApp->mPlayerInfo->mCoins) - aCoinsBefore) * 10));
        mApp->PlayFoley(mTool == TOOL_SELL ? FoleyType::FOLEY_COIN : mTool == TOOL_DELETE ? FoleyType::FOLEY_USE_SHOVEL : FoleyType::FOLEY_PLANT);
    }

    void UseTool(int theCol, int theRow, bool theDrag)
    {
        uint8_t& aGround = mGround[theCol][theRow];
        int16_t& aPlant = mPlant[theCol][theRow];
        switch (mTool)
        {
        case TOOL_DELETE:
            // v2.49: everything comes back: a plant (v2.50: as itself), a house or path (with the ground that was under it), grass
            if (aPlant >= 0)
            {
                // v2.50: the plant itself goes in the PLANTS bag
                Say(std::format("You picked up the {}!", Plant::GetNameString(static_cast<SeedType>(aPlant), SeedType::SEED_NONE)));
                mBag[aPlant]++;
                SaveBag();
                aPlant = -1;
                mGrow[theCol * STREET_H + theRow] = 0;   // v2.53: picking it up loses what it grew (SELL keeps it)
            }
            else if (mCar[theCol][theRow])
            {
                mCar[theCol][theRow] = 0;   // v2.55: the car comes back
                GiveBack(TOOL_CAR);
            }
            else if (aGround == SG_HOUSE || aGround == SG_TENT || aGround == SG_PATH || aGround == SG_WORK || aGround == SG_CAVE || aGround == SG_SHOP || aGround == SG_FARM || aGround == SG_WATER || aGround == SG_ROAD)
            {
                GiveBack(aGround == SG_HOUSE ? TOOL_HOUSE : aGround == SG_TENT ? TOOL_TENT : aGround == SG_WORK ? TOOL_WORK : aGround == SG_CAVE ? TOOL_CAVE : aGround == SG_SHOP ? TOOL_SHOP :
                    aGround == SG_FARM ? TOOL_FARM : aGround == SG_WATER ? TOOL_WATER : aGround == SG_ROAD ? TOOL_ROAD : TOOL_PATH);
                aGround = mUnder[theCol][theRow];
            }
            else if (aGround == SG_GRASS)
            {
                GiveBack(TOOL_GRASS);
                aGround = SG_DIRT;
            }
            else
                return;
            Foley(FoleyType::FOLEY_USE_SHOVEL);
            break;
        case TOOL_PATH:
        case TOOL_ROAD:    // v2.55
        case TOOL_GRASS:
        case TOOL_FARM:    // v2.53
        case TOOL_WATER:   // v2.53
        {
            uint8_t aWant = mTool == TOOL_PATH ? SG_PATH : mTool == TOOL_ROAD ? SG_ROAD : mTool == TOOL_FARM ? SG_FARM : mTool == TOOL_WATER ? SG_WATER : SG_GRASS;
            bool aNeedsBare = mTool == TOOL_PATH || mTool == TOOL_WATER || mTool == TOOL_ROAD;   // nothing can stand on a path, a road or in water
            if (aGround == aWant || aGround == SG_HOUSE || aGround == SG_TENT || aGround == SG_WORK || aGround == SG_CAVE || aGround == SG_SHOP || (aNeedsBare && aPlant >= 0) || mCar[theCol][theRow] ||
                (aPlant >= 0 && Plant::IsAquatic(static_cast<SeedType>(aPlant))))
                return;
            if (Count(mTool) <= 0)
            {
                if (!theDrag)
                    Say(mTool == TOOL_PATH ? "No stone paths left! Buy more in Crazy Dave's shop." : mTool == TOOL_ROAD ? "No roads left! Buy more in Crazy Dave's shop." : mTool == TOOL_FARM ? "No farmland left! Buy more in Crazy Dave's shop." :
                        mTool == TOOL_WATER ? "No water left! Buy more in Crazy Dave's shop." : "No grass left! Buy more in Crazy Dave's shop.");
                return;
            }
            UseOne(mTool);
            if (aGround == SG_PATH || aGround == SG_FARM || aGround == SG_WATER || aGround == SG_ROAD)
            {
                // v2.49: painting over a path (v2.53: farmland, water) gives it back
                GiveBack(CoverTool(aGround));
                aGround = mUnder[theCol][theRow];
            }
            if (mTool == TOOL_GRASS)
            {
                if (aGround == SG_DIRT)
                    aGround = SG_GRASS;
                else
                    GiveBack(TOOL_GRASS);   // it was on grass already: nothing to cover
            }
            else
            {
                mUnder[theCol][theRow] = aGround == SG_DIRT ? SG_DIRT : SG_GRASS;
                aGround = aWant;
            }
            Foley(FoleyType::FOLEY_PLANT);
            break;
        }
        case TOOL_CAR:   // v2.55: a car on an empty road tile
        {
            if (!IsGround(theCol, theRow, SG_ROAD) || mCar[theCol][theRow])
            {
                if (!theDrag)
                    Say("Cars only go on an empty road tile!");
                return;
            }
            if (Count(TOOL_CAR) <= 0)
            {
                if (!theDrag)
                    Say("No cars left! Buy one in Crazy Dave's shop.");
                return;
            }
            UseOne(TOOL_CAR);
            mCar[theCol][theRow] = static_cast<uint8_t>(1 + Rand(6));
            Foley(FoleyType::FOLEY_PLANT);
            break;
        }
        case TOOL_ZOMBIE_GIFT:   // v2.59: out comes a zombie
        case TOOL_PETS:          // v2.59: put a hypno zombie back
        {
            if (theDrag)
                return;
            if (!ZombieWalkable(theCol, theRow) || aPlant >= 0 || mCar[theCol][theRow])
            {
                Say("Zombies go on an empty tile they can walk on.");
                return;
            }
            int aKind;
            if (mTool == TOOL_ZOMBIE_GIFT)
            {
                if (Count(TOOL_ZOMBIE_GIFT) <= 0)
                {
                    Say("No zombie gift boxes left! Buy one in Crazy Dave's shop.");
                    return;
                }
                UseOne(TOOL_ZOMBIE_GIFT);
                aKind = RandomZombieType();   // v2.60: any zombie but Gargantuars and Dr. Zomboss
                mApp->PlaySample(SOUND_GROAN);
                Say(std::format("A {} came out! The Daves are hiding!", ZombieName(aKind)));
            }
            else
            {
                aKind = mPickPet >= 0 && mPets.count(mPickPet) && mPets[mPickPet] > 0 ? mPickPet : -1;   // v2.60: the one picked in the PETS panel
                if (aKind < 0)
                {
                    Say("No pet zombies! Feed a zombie a Hypno-shroom, then pick it up with DELETE.");
                    return;
                }
                if (--mPets[aKind] <= 0)
                {
                    mPets.erase(aKind);
                    mPickPet = mPets.empty() ? -1 : mPets.begin()->first;
                }
                SavePets();
                mApp->PlaySample(SOUND_MINDCONTROLLED);
            }
            SpawnZombie(theCol, theRow, aKind, mTool == TOOL_PETS);
            break;
        }
        case TOOL_SELL:   // v2.53: sell a plant on the street for what it's worth now
        {
            if (theDrag || aPlant < 0)
                return;
            int64_t aCoins = PlantValueCoins(theCol, theRow);
            mApp->mPlayerInfo->mCoins = static_cast<int>(std::min<int64_t>(static_cast<int64_t>(mApp->mPlayerInfo->mCoins) + aCoins, 199999999));
            mApp->mPlayerInfo->SaveDetails();
            Say(std::format("Sold a {} for ${}!", Plant::GetNameString(static_cast<SeedType>(aPlant), SeedType::SEED_NONE), aCoins * 10));
            aPlant = -1;
            mGrow[theCol * STREET_H + theRow] = 0;
            Foley(FoleyType::FOLEY_COIN);
            break;
        }
        case TOOL_GIFT:
            if (theDrag)
                return;
            if (aPlant >= 0 || aGround == SG_PATH || aGround == SG_HOUSE || aGround == SG_TENT || aGround == SG_WORK || aGround == SG_CAVE || aGround == SG_SHOP || aGround == SG_ROAD)
            {
                Say("Gift boxes go on grass, dirt, farmland or water with nothing on it.");
                return;
            }
            if (Count(TOOL_GIFT) <= 0)
            {
                Say("No gift boxes left! Buy one in Crazy Dave's shop.");
                return;
            }
            UseOne(TOOL_GIFT);
            aPlant = static_cast<int16_t>(aGround == SG_WATER ? RandomSeaPlant() : RandomPlant());   // v2.56: water gives a sea plant
            mGrow[theCol * STREET_H + theRow] = 0;
            Foley(FoleyType::FOLEY_PLANT);
            if (!mQuiet) mApp->PlaySample(SOUND_SEEDLIFT);
            Say(std::format("The gift box had a {} in it!", Plant::GetNameString(static_cast<SeedType>(aPlant), SeedType::SEED_NONE)));
            break;
        case TOOL_PLANTS:   // v2.50
            PickFirstSeed();
            if (mPickSeed < 0)
            {
                if (!theDrag)
                    Say("No plants! Pick one up with DELETE, or open a gift box.");
                return;
            }
            if (!PlantFits(mPickSeed, theCol, theRow))   // v2.56: sea plants in water, the rest on land
            {
                if (!theDrag)
                    Say(Plant::IsAquatic(static_cast<SeedType>(mPickSeed)) ? "Sea plants go in water with nothing in it." :
                        "Plants go on grass, dirt or farmland with nothing on it.");
                return;
            }
            mBag[mPickSeed]--;
            SaveBag();
            aPlant = static_cast<int16_t>(mPickSeed);
            mGrow[theCol * STREET_H + theRow] = 0;
            Foley(FoleyType::FOLEY_PLANT);
            PickFirstSeed();
            break;
        case TOOL_HOUSE:
        case TOOL_TENT:   // v2.62: Evil Dave's
        {
            if (theDrag)
                return;
            bool aTent = mTool == TOOL_TENT;
            if (aPlant >= 0 || aGround == SG_HOUSE || aGround == SG_TENT || aGround == SG_WORK || aGround == SG_CAVE || aGround == SG_SHOP || mCar[theCol][theRow])
            {
                Say(aTent ? "Tents need an empty tile." : "Houses need an empty tile.");
                return;
            }
            if (Count(mTool) <= 0)
            {
                Say(aTent ? "No tents left! Buy one in Crazy Dave's shop." : "No houses left! Buy one in Crazy Dave's shop.");
                return;
            }
            UseOne(mTool);
            if (aGround == SG_PATH || aGround == SG_FARM || aGround == SG_WATER || aGround == SG_ROAD)
            {
                GiveBack(CoverTool(aGround));   // v2.49: a house on a path gives the path back
            }
            else
                mUnder[theCol][theRow] = aGround == SG_DIRT ? SG_DIRT : SG_GRASS;
            aGround = aTent ? SG_TENT : SG_HOUSE;
            Foley(FoleyType::FOLEY_PLANT);
            Say(aTent ? "Evil Dave moved in! He works like Crazy Dave, and fights any zombie that shows up." :
                "Crazy Dave moved in! He walks on stone paths next to his house.");
            break;
        }
        case TOOL_WORK:   // v2.51
        case TOOL_CAVE:   // v2.60
        case TOOL_SHOP:   // v2.52
        {
            if (theDrag)
                return;
            bool aShop = mTool == TOOL_SHOP, aCave = mTool == TOOL_CAVE;
            if (aPlant >= 0 || aGround == SG_HOUSE || aGround == SG_TENT || aGround == SG_WORK || aGround == SG_CAVE || aGround == SG_SHOP || mCar[theCol][theRow])
            {
                Say(aShop ? "The shop needs an empty tile." : "Work needs an empty tile.");
                return;
            }
            if (Count(mTool) <= 0)
            {
                Say(aShop ? "No shops left! Buy one in Crazy Dave's shop." : aCave ? "No mining caves left! Buy one in Crazy Dave's shop." :
                    "No work buildings left! Buy one in Crazy Dave's shop.");
                return;
            }
            UseOne(mTool);
            if (aGround == SG_PATH || aGround == SG_FARM || aGround == SG_WATER || aGround == SG_ROAD)
                GiveBack(CoverTool(aGround));
            else
                mUnder[theCol][theRow] = aGround == SG_DIRT ? SG_DIRT : SG_GRASS;
            aGround = aShop ? SG_SHOP : aCave ? SG_CAVE : SG_WORK;
            Foley(FoleyType::FOLEY_PLANT);
            Say(aShop ? "A shop! Daves buy their plants here once they've saved up." : aCave ? "A mining cave! Double money... and maybe zombies." :
                "Work! Daves go here on stone paths to earn money.");
            break;
        }
        }
        mDirty = true;
    }

    static int RandomSeaPlant()   // v2.56: Lily Pad, Tangle Kelp, Sea-shroom or Cattail
    {
        static const int kSea[4] = { SeedType::SEED_LILYPAD, SeedType::SEED_TANGLEKELP, SeedType::SEED_SEASHROOM, SeedType::SEED_CATTAIL };
        return kSea[Rand(4)];
    }
    // v2.56: sea plants go only in water with nothing in it, the others only on grass, dirt or farmland
    bool PlantFits(int theSeed, int theCol, int theRow) const
    {
        if (theCol < 0 || theCol >= STREET_W || theRow < 0 || theRow >= STREET_H || mPlant[theCol][theRow] >= 0)
            return false;
        if (Plant::IsAquatic(static_cast<SeedType>(theSeed)))
            return mGround[theCol][theRow] == SG_WATER;
        return EmptySpot(theCol, theRow);
    }
    bool AnyWater() const
    {
        for (int x = 0; x < STREET_W; x++)
            for (int y = 0; y < STREET_H; y++)
                if (mGround[x][y] == SG_WATER)
                    return true;
        return false;
    }

    static int RandomPlant()
    {
        // one of the 40 plants of the normal game, not the water ones
        std::vector<int> aSeeds;
        for (int s = SeedType::SEED_PEASHOOTER; s <= SeedType::SEED_MELONPULT; s++)
            if (!Plant::IsAquatic(static_cast<SeedType>(s)))
                aSeeds.push_back(s);
        return aSeeds[Rand(static_cast<int>(aSeeds.size()))];
    }

    bool IsHome(int theCol, int theRow) const   // v2.62: a house or Evil Dave's tent
    {
        return theCol >= 0 && theCol < STREET_W && theRow >= 0 && theRow < STREET_H && (mGround[theCol][theRow] == SG_HOUSE || mGround[theCol][theRow] == SG_TENT);
    }

    // ---- Crazy Dave
    void SyncDaves()
    {
        for (size_t i = 0; i < mDaves.size();)
        {
            if (!IsHome(mDaves[i].mHouseX, mDaves[i].mHouseY) || mDaves[i].mEvil != (mGround[mDaves[i].mHouseX][mDaves[i].mHouseY] == SG_TENT))
            {
                if (mDaves[i].mDriving)
                    GiveBack(TOOL_CAR);   // v2.55
                if (Reanimation* aReanim = mApp->ReanimationTryToGet(mDaves[i].mReanim))
                    aReanim->ReanimationDie();
                mDaves.erase(mDaves.begin() + i);
            }
            else
                i++;
        }
        for (int x = 0; x < STREET_W; x++)
            for (int y = 0; y < STREET_H; y++)
            {
                if (!IsHome(x, y))
                    continue;
                bool aHas = false;
                for (const StreetDave& aDave : mDaves)
                    aHas |= aDave.mHouseX == x && aDave.mHouseY == y;
                if (aHas)
                    continue;
                StreetDave aDave;
                aDave.mHouseX = x;
                aDave.mHouseY = y;
                aDave.mWait = RandRangeInt(50, 300);
                aDave.mEvil = mGround[x][y] == SG_TENT;   // v2.62
                if (aDave.mEvil)
                    aDave.mName = "Evil Dave";
                if (auto aMoney = mLoadedMoney.find(x * STREET_H + y); aMoney != mLoadedMoney.end())
                {
                    aDave.mMoney = aMoney->second[0];   // v2.51
                    aDave.mWant = aMoney->second[1];    // v2.52
                    aDave.mCarry = aMoney->second[2];
                }
                if (auto aInfo = mLoadedInfo.find(x * STREET_H + y); aInfo != mLoadedInfo.end())
                {
                    aDave.mName = aInfo->second.mName;   // v2.58
                    aDave.mEarned = aInfo->second.mEarned;
                    aDave.mPlanted = aInfo->second.mPlanted;
                    aDave.mKinds = aInfo->second.mKinds;
                }
                ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_CRAZY_DAVE, true);
                if (Reanimation* aReanim = mApp->AddReanimation(0.0f, 0.0f, 0, ReanimationType::REANIM_CRAZY_DAVE))
                {
                    aReanim->mIsAttachment = true;   // drawn and updated here
                    aReanim->PlayReanim("anim_idle", ReanimLoopType::REANIM_LOOP, 0, 12.0f);
                    aDave.mReanim = mApp->ReanimationGetID(aReanim);
                }
                mDaves.push_back(aDave);
            }
    }

    static void Feet(int theCol, int theRow, float& theX, float& theY)
    {
        theX = theCol * TILE + TILE / 2.0f;
        theY = theRow * TILE + TILE - 6.0f;
    }

    bool OnPath(int theCol, int theRow, const StreetDave& theDave, const std::vector<uint8_t>& theJoined) const
    {
        if (theCol == theDave.mHouseX && theRow == theDave.mHouseY)
            return true;
        return theCol >= 0 && theCol < STREET_W && theRow >= 0 && theRow < STREET_H && theJoined[theCol * STREET_H + theRow];
    }

    // the stone paths joined to a house, side by side
    void Joined(const StreetDave& theDave, std::vector<uint8_t>& theJoined) const
    {
        theJoined.assign(STREET_W * STREET_H, 0);
        std::vector<int> aQueue = { theDave.mHouseX * STREET_H + theDave.mHouseY };
        static const int kDX[4] = { 1, -1, 0, 0 }, kDY[4] = { 0, 0, 1, -1 };
        for (size_t i = 0; i < aQueue.size(); i++)
        {
            int aCol = aQueue[i] / STREET_H, aRow = aQueue[i] % STREET_H;
            for (int d = 0; d < 4; d++)
            {
                int x = aCol + kDX[d], y = aRow + kDY[d];
                if (x < 0 || x >= STREET_W || y < 0 || y >= STREET_H || theJoined[x * STREET_H + y] || (mGround[x][y] != SG_PATH && mGround[x][y] != SG_FARM && mGround[x][y] != SG_ROAD))
                    continue;
                theJoined[x * STREET_H + y] = 1;
                aQueue.push_back(x * STREET_H + y);
            }
        }
    }

    bool NextStep(const StreetDave& theDave, const std::vector<uint8_t>& theJoined, int& theToCol, int& theToRow) const
    {
        static const int kDX[4] = { 1, -1, 0, 0 }, kDY[4] = { 0, 0, 1, -1 };
        int aCols[4], aRows[4], aNum = 0, aBack = -1;
        for (int d = 0; d < 4; d++)
        {
            int x = theDave.mCol + kDX[d], y = theDave.mRow + kDY[d];
            if (!OnPath(x, y, theDave, theJoined))
                continue;
            if (x == theDave.mPrevCol && y == theDave.mPrevRow)
                aBack = aNum;
            aCols[aNum] = x;
            aRows[aNum] = y;
            aNum++;
        }
        if (aNum == 0)
            return false;
        int aPick = Rand(aNum);
        if (aNum > 1 && aPick == aBack)   // don't turn back unless it's a dead end
            aPick = (aPick + 1 + Rand(aNum - 1)) % aNum;
        theToCol = aCols[aPick];
        theToRow = aRows[aPick];
        return true;
    }

    // ---- v2.52: a Dave picks a plant, works for it, buys it at the shop and plants it
    bool IsGround(int theCol, int theRow, uint8_t theGround) const
    {
        return theCol >= 0 && theCol < STREET_W && theRow >= 0 && theRow < STREET_H && mGround[theCol][theRow] == theGround;
    }
    bool IsBuilding(int theCol, int theRow) const
    {
        return IsGround(theCol, theRow, SG_WORK) || IsGround(theCol, theRow, SG_CAVE) || IsGround(theCol, theRow, SG_SHOP);
    }
    bool EmptySpot(int theCol, int theRow) const
    {
        return (IsGround(theCol, theRow, SG_GRASS) || IsGround(theCol, theRow, SG_DIRT) || IsGround(theCol, theRow, SG_FARM)) && mPlant[theCol][theRow] < 0;
    }
    static int Price(int theSeed)
    {
        return std::max(25, Plant::GetCost(static_cast<SeedType>(theSeed), SeedType::SEED_NONE));
    }

    // the next tile on the shortest walk to a tile, over his paths and house
    bool StepTo(const StreetDave& theDave, const std::vector<uint8_t>& theJoined, int theGoCol, int theGoRow,
        int theCol, int theRow, int& theToCol, int& theToRow) const
    {
        std::vector<int> aDist(STREET_W * STREET_H, -1);
        std::vector<int> aQueue = { theGoCol * STREET_H + theGoRow };
        aDist[aQueue[0]] = 0;
        static const int kDX[4] = { 1, -1, 0, 0 }, kDY[4] = { 0, 0, 1, -1 };
        for (size_t i = 0; i < aQueue.size(); i++)
        {
            int aCol = aQueue[i] / STREET_H, aRow = aQueue[i] % STREET_H;
            for (int d = 0; d < 4; d++)
            {
                int x = aCol + kDX[d], y = aRow + kDY[d];
                if (!OnPath(x, y, theDave, theJoined) || aDist[x * STREET_H + y] >= 0)
                    continue;
                aDist[x * STREET_H + y] = aDist[aQueue[i]] + 1;
                aQueue.push_back(x * STREET_H + y);
            }
        }
        int aHere = aDist[theCol * STREET_H + theRow];
        if (aHere <= 0)
            return false;
        for (int d = 0; d < 4; d++)
        {
            int x = theCol + kDX[d], y = theRow + kDY[d];
            if (x >= 0 && x < STREET_W && y >= 0 && y < STREET_H && aDist[x * STREET_H + y] == aHere - 1)
            {
                theToCol = x;
                theToRow = y;
                return true;
            }
        }
        return false;
    }

    // a work or shop building touching his house or one of his paths
    bool PickBuilding(const StreetDave& theDave, const std::vector<uint8_t>& theJoined, uint8_t theKind, int& theCol, int& theRow) const
    {
        std::vector<int> aFound;
        static const int kDX[4] = { 1, -1, 0, 0 }, kDY[4] = { 0, 0, 1, -1 };
        for (int x = 0; x < STREET_W; x++)
            for (int y = 0; y < STREET_H; y++)
            {
                if (mGround[x][y] != theKind)
                    continue;
                for (int d = 0; d < 4; d++)
                    if (OnPath(x + kDX[d], y + kDY[d], theDave, theJoined))
                    {
                        aFound.push_back(x * STREET_H + y);
                        break;
                    }
            }
        if (aFound.empty())
            return false;
        int k = aFound[Rand(static_cast<int>(aFound.size()))];
        theCol = k / STREET_H;
        theRow = k % STREET_H;
        return true;
    }

    // a random empty grass or dirt tile next to his paths, and the tile he stands on to plant it
    bool PickPlantSpot(const StreetDave& theDave, const std::vector<uint8_t>& theJoined, int& theSpotCol, int& theSpotRow, int& theStandCol, int& theStandRow) const
    {
        std::vector<std::array<int, 4>> aFound;
        static const int kDX[4] = { 1, -1, 0, 0 }, kDY[4] = { 0, 0, 1, -1 };
        for (int x = 0; x < STREET_W; x++)
            for (int y = 0; y < STREET_H; y++)
            {
                if (!OnPath(x, y, theDave, theJoined))
                    continue;
                for (int d = 0; d < 4; d++)
                    if (PlantFits(theDave.mCarry >= 0 ? theDave.mCarry : SeedType::SEED_PEASHOOTER, x + kDX[d], y + kDY[d]))   // v2.56
                        aFound.push_back({ x + kDX[d], y + kDY[d], x, y });
            }
        if (aFound.empty())
            return false;
        std::vector<std::array<int, 4>> aFarm;   // v2.53: farmland first
        for (const std::array<int, 4>& aSpot : aFound)
            if (mGround[aSpot[0]][aSpot[1]] == SG_FARM)
                aFarm.push_back(aSpot);
        if (!aFarm.empty())
            aFound = aFarm;
        const std::array<int, 4>& aPick = aFound[Rand(static_cast<int>(aFound.size()))];
        theSpotCol = aPick[0];
        theSpotRow = aPick[1];
        theStandCol = aPick[2];
        theStandRow = aPick[3];
        return true;
    }

    // what he sets out to do next
    bool ChooseErrand(StreetDave& theDave, const std::vector<uint8_t>& theJoined)
    {
        if (theDave.mWant < 0 && theDave.mCarry < 0)
        {
            theDave.mWant = AnyWater() && Rand(4) == 0 ? RandomSeaPlant() : RandomPlant();   // v2.56: sea plants when there's water
            mDirty = true;
        }
        theDave.mErrand = ERRAND_NONE;
        int c, r;
        if (theDave.mCarry >= 0)
        {
            int sc, sr;
            if (PickPlantSpot(theDave, theJoined, sc, sr, c, r))
            {
                theDave.mErrand = ERRAND_PLANT;
                theDave.mPlantCol = sc;
                theDave.mPlantRow = sr;
            }
        }
        else if (theDave.mMoney >= Price(theDave.mWant))
        {
            if (PickBuilding(theDave, theJoined, SG_SHOP, c, r))
                theDave.mErrand = ERRAND_SHOP;
        }
        else
        {
            // v2.60: work or a mining cave, whichever he finds (a cave half the time when there are both)
            int wc, wr, cc, cr;
            bool aWork = PickBuilding(theDave, theJoined, SG_WORK, wc, wr), aCave = PickBuilding(theDave, theJoined, SG_CAVE, cc, cr);
            if (aWork || aCave)
            {
                bool aUseCave = aCave && (!aWork || Rand(2) == 0);
                c = aUseCave ? cc : wc;
                r = aUseCave ? cr : wr;
                theDave.mErrand = ERRAND_WORK;
            }
        }
        if (theDave.mErrand != ERRAND_NONE)
        {
            theDave.mGoCol = c;
            theDave.mGoRow = r;
        }
        return theDave.mErrand != ERRAND_NONE;
    }

    bool ErrandStillOk(const StreetDave& theDave, const std::vector<uint8_t>& theJoined) const
    {
        switch (theDave.mErrand)
        {
        case ERRAND_WORK:  return IsGround(theDave.mGoCol, theDave.mGoRow, SG_WORK) || IsGround(theDave.mGoCol, theDave.mGoRow, SG_CAVE);
        case ERRAND_SHOP:  return IsGround(theDave.mGoCol, theDave.mGoRow, SG_SHOP);
        case ERRAND_PLANT: return theDave.mCarry >= 0 && OnPath(theDave.mGoCol, theDave.mGoRow, theDave, theJoined) && PlantFits(theDave.mCarry, theDave.mPlantCol, theDave.mPlantRow);
        default:           return false;
        }
    }

    void DoPlant(StreetDave& theDave)
    {
        if (theDave.mCarry >= 0 && PlantFits(theDave.mCarry, theDave.mPlantCol, theDave.mPlantRow))
        {
            mPlant[theDave.mPlantCol][theDave.mPlantRow] = static_cast<int16_t>(theDave.mCarry);
            mGrow[theDave.mPlantCol * STREET_H + theDave.mPlantRow] = 0;
            theDave.mPlanted++;   // v2.58
            theDave.mKinds[theDave.mCarry]++;
            theDave.mCarry = -1;
            mApp->PlayFoley(FoleyType::FOLEY_PLANT);
            mDirty = true;
            theDave.mWait = 80;
        }
        theDave.mErrand = ERRAND_NONE;
    }

    // v2.55: walking distances from a tile over his paths and roads (-1: can't get there)
    void Distances(const StreetDave& theDave, const std::vector<uint8_t>& theJoined, int theCol, int theRow, std::vector<int>& theDist) const
    {
        theDist.assign(STREET_W * STREET_H, -1);
        std::vector<int> aQueue = { theCol * STREET_H + theRow };
        theDist[aQueue[0]] = 0;
        static const int kDX[4] = { 1, -1, 0, 0 }, kDY[4] = { 0, 0, 1, -1 };
        for (size_t i = 0; i < aQueue.size(); i++)
        {
            int aCol = aQueue[i] / STREET_H, aRow = aQueue[i] % STREET_H;
            for (int d = 0; d < 4; d++)
            {
                int x = aCol + kDX[d], y = aRow + kDY[d];
                if (!OnPath(x, y, theDave, theJoined) || theDist[x * STREET_H + y] >= 0)
                    continue;
                theDist[x * STREET_H + y] = theDist[aQueue[i]] + 1;
                aQueue.push_back(x * STREET_H + y);
            }
        }
    }

    // v2.55: a long trip and a car he can walk to first: he goes to the car
    // v2.56: driving costs: from every tile, what it costs to get to the goal in a car (a road tile
    // costs 1, anything else 5, the same as walking: he parks where the road ends and walks the rest)
    void DriveCosts(const StreetDave& theDave, const std::vector<uint8_t>& theJoined, int theGoCol, int theGoRow, std::vector<int>& theCost) const
    {
        theCost.assign(STREET_W * STREET_H, -1);
        std::priority_queue<std::pair<int, int>, std::vector<std::pair<int, int>>, std::greater<std::pair<int, int>>> aOpen;
        int aStart = theGoCol * STREET_H + theGoRow;
        theCost[aStart] = 0;
        aOpen.push({ 0, aStart });
        static const int kDX[4] = { 1, -1, 0, 0 }, kDY[4] = { 0, 0, 1, -1 };
        while (!aOpen.empty())
        {
            std::pair<int, int> aTop = aOpen.top();
            aOpen.pop();
            if (aTop.first != theCost[aTop.second])
                continue;
            int aCol = aTop.second / STREET_H, aRow = aTop.second % STREET_H;
            // moving between this tile and the one before it: 1 if both are road
            for (int d = 0; d < 4; d++)
            {
                int x = aCol + kDX[d], y = aRow + kDY[d];
                if (!OnPath(x, y, theDave, theJoined))
                    continue;
                int aStep = IsGround(x, y, SG_ROAD) && IsGround(aCol, aRow, SG_ROAD) ? 1 : 5;
                int aNew = aTop.first + aStep, aIdx = x * STREET_H + y;
                if (theCost[aIdx] < 0 || aNew < theCost[aIdx])
                {
                    theCost[aIdx] = aNew;
                    aOpen.push({ aNew, aIdx });
                }
            }
        }
    }

    // v2.56: a car he can reach that gets him there sooner than walking: he walks to it first
    void MaybeTakeCar(StreetDave& theDave, const std::vector<uint8_t>& theJoined)
    {
        theDave.mToCar = false;
        if (theDave.mDriving)
            return;
        std::vector<int> aFromHim, aDrive;
        Distances(theDave, theJoined, theDave.mCol, theDave.mRow, aFromHim);
        DriveCosts(theDave, theJoined, theDave.mGoCol, theDave.mGoRow, aDrive);
        int aWalk;
        {
            // walking all the way, in the same units (5 a tile)
            std::vector<int> aFromGoal;
            Distances(theDave, theJoined, theDave.mGoCol, theDave.mGoRow, aFromGoal);
            int aHere = aFromGoal[theDave.mCol * STREET_H + theDave.mRow];
            if (aHere < 0)
            {
                static const int kDX[4] = { 1, -1, 0, 0 }, kDY[4] = { 0, 0, 1, -1 };
                for (int d = 0; d < 4; d++)   // the goal is a building: Distances from it can't start on it
                {
                    int x = theDave.mGoCol + kDX[d], y = theDave.mGoRow + kDY[d];
                    if (x >= 0 && x < STREET_W && y >= 0 && y < STREET_H && aFromHim[x * STREET_H + y] >= 0)
                        aHere = aHere < 0 ? aFromHim[x * STREET_H + y] + 1 : std::min(aHere, aFromHim[x * STREET_H + y] + 1);
                }
            }
            aWalk = aHere * 5;
        }
        if (aWalk < CAR_TRIP * 5)
            return;   // close by: he walks
        int aBest = -1, aBestCost = aWalk * 4 / 5;   // a car has to save him a fifth of the trip
        for (int x = 0; x < STREET_W; x++)
            for (int y = 0; y < STREET_H; y++)
            {
                int i = x * STREET_H + y;
                if (!mCar[x][y] || aFromHim[i] < 0 || aDrive[i] < 0)
                    continue;
                int aCost = aFromHim[i] * 5 + aDrive[i];
                if (aCost < aBestCost)
                {
                    aBest = i;
                    aBestCost = aCost;
                }
            }
        if (aBest < 0)
            return;
        theDave.mToCar = true;
        theDave.mCarCol = aBest / STREET_H;
        theDave.mCarRow = aBest % STREET_H;
    }

    // v2.56: the next tile on the cheapest drive to the goal (keeps to roads)
    bool DriveStep(const StreetDave& theDave, const std::vector<uint8_t>& theJoined, int& theToCol, int& theToRow) const
    {
        std::vector<int> aCost;
        DriveCosts(theDave, theJoined, theDave.mGoCol, theDave.mGoRow, aCost);
        int aHere = aCost[theDave.mCol * STREET_H + theDave.mRow];
        if (aHere <= 0)
            return false;
        static const int kDX[4] = { 1, -1, 0, 0 }, kDY[4] = { 0, 0, 1, -1 };
        int aBest = -1;
        for (int d = 0; d < 4; d++)
        {
            int x = theDave.mCol + kDX[d], y = theDave.mRow + kDY[d];
            if (x < 0 || x >= STREET_W || y < 0 || y >= STREET_H || aCost[x * STREET_H + y] < 0)
                continue;
            int aStep = IsGround(x, y, SG_ROAD) && IsGround(theDave.mCol, theDave.mRow, SG_ROAD) ? 1 : 5;
            if (aCost[x * STREET_H + y] + aStep == aHere && (aBest < 0 || IsGround(x, y, SG_ROAD)))
            {
                aBest = d;
                theToCol = x;
                theToRow = y;
            }
        }
        return aBest >= 0;
    }

    // where his errand walk heads next: the car first if he's going for one
    bool ErrandStep(const StreetDave& theDave, const std::vector<uint8_t>& theJoined, int& theToCol, int& theToRow) const
    {
        if (theDave.mToCar)
            return StepTo(theDave, theJoined, theDave.mCarCol, theDave.mCarRow, theDave.mCol, theDave.mRow, theToCol, theToRow);
        if (theDave.mDriving)
            return DriveStep(theDave, theJoined, theToCol, theToRow);   // v2.56
        return StepTo(theDave, theJoined, theDave.mGoCol, theDave.mGoRow, theDave.mCol, theDave.mRow, theToCol, theToRow);
    }

    // v2.55: leaving the road: he parks the car where he is (if that spot is taken, it goes back to you)
    void ParkCar(StreetDave& theDave)
    {
        if (!theDave.mDriving)
            return;
        theDave.mDriving = false;
        if (IsGround(theDave.mCol, theDave.mRow, SG_ROAD) && !mCar[theDave.mCol][theDave.mRow])
            mCar[theDave.mCol][theDave.mRow] = static_cast<uint8_t>(theDave.mCarColor);
        else
            GiveBack(TOOL_CAR);
        mDirty = true;
    }

    // picks an errand and sets his first step toward it; false if there's none he can do from here
    bool StartErrand(StreetDave& theDave, const std::vector<uint8_t>& theJoined)
    {
        if (!ChooseErrand(theDave, theJoined))
            return false;
        if (theDave.mCol == theDave.mGoCol && theDave.mRow == theDave.mGoRow)
        {
            if (theDave.mErrand == ERRAND_PLANT)
                DoPlant(theDave);   // he's already standing next to the spot
            theDave.mErrand = ERRAND_NONE;
            return false;
        }
        MaybeTakeCar(theDave, theJoined);   // v2.55
        int c, r;
        if (!ErrandStep(theDave, theJoined, c, r) && !(theDave.mToCar = false) &&
            !StepTo(theDave, theJoined, theDave.mGoCol, theDave.mGoRow, theDave.mCol, theDave.mRow, c, r))
        {
            theDave.mErrand = ERRAND_NONE;
            return false;
        }
        theDave.mToCol = c;
        theDave.mToRow = r;
        return true;
    }

    // v2.62: Evil Dave doesn't hide from zombies: he goes after the nearest one and punches it. Returns true while fighting.
    bool EvilDaveFight(StreetDave& theDave)
    {
        if (!AnyHostileZombie())
        {
            if (theDave.mFighting)
            {
                theDave.mFighting = false;   // all beaten: he walks straight home
                theDave.mOut = true;
                theDave.mInside = 0;
                theDave.mHoming = true;
                theDave.mErrand = ERRAND_NONE;
                theDave.mWait = 0;
                theDave.mToCol = theDave.mHouseX;
                theDave.mToRow = theDave.mHouseY;
            }
            return false;
        }
        if (!theDave.mFighting)
        {
            theDave.mFighting = true;
            ParkCar(theDave);
            theDave.mErrand = ERRAND_NONE;
            theDave.mToCar = false;
            theDave.mHoming = false;
            theDave.mWait = 0;
            if (!theDave.mOut || theDave.mInside > 0)
            {
                if (!theDave.mOut)
                    Feet(theDave.mHouseX, theDave.mHouseY, theDave.mX, theDave.mY);
                theDave.mOut = true;   // out he storms
                theDave.mInside = 0;
            }
            mApp->PlayFoley(FoleyType::FOLEY_CRAZY_DAVE_EXTRA_LONG);
        }
        StreetZombie* aTarget = nullptr;
        float aBest = 1e9f;
        for (StreetZombie& z : mZombies)
        {
            if (z.mHypno || z.mDying > 0)
                continue;
            float d = std::hypot(z.mX - theDave.mX, z.mY - theDave.mY);
            if (d < aBest)
            {
                aBest = d;
                aTarget = &z;
            }
        }
        if (aTarget == nullptr)
            return true;
        if (theDave.mHitCool > 0)
            theDave.mHitCool--;
        float aDX = aTarget->mX - theDave.mX, aDY = aTarget->mY - theDave.mY;
        if (std::fabs(aDX) > 0.5f)
            theDave.mLeft = aDX < 0.0f;
        if (aBest <= EVIL_REACH)
        {
            if (theDave.mHitCool == 0)
            {
                theDave.mHitCool = EVIL_HIT_TICKS;   // POW
                HurtZombie(*aTarget, EVIL_HIT_DAMAGE);
                mApp->PlaySample(SOUND_BONK);
            }
            return true;
        }
        float aStep = std::min(EVIL_SPEED, aBest - EVIL_REACH + 1.0f);
        theDave.mX += aDX / aBest * aStep;
        theDave.mY += aDY / aBest * aStep;
        theDave.mCol = std::clamp(static_cast<int>(theDave.mX / TILE), 0, STREET_W - 1);
        theDave.mRow = std::clamp(static_cast<int>((theDave.mY - 1.0f) / TILE), 0, STREET_H - 1);
        theDave.mToCol = theDave.mCol;
        theDave.mToRow = theDave.mRow;
        theDave.mPrevCol = theDave.mPrevRow = -1;
        return true;
    }

    void UpdateDave(StreetDave& theDave)
    {
        if (Reanimation* aReanim = mApp->ReanimationTryToGet(theDave.mReanim))
            aReanim->Update();
        std::vector<uint8_t> aJoined;
        Joined(theDave, aJoined);
        if (theDave.mEvil && EvilDaveFight(theDave))
            return;   // v2.62
        if (theDave.mOut && theDave.mInside > 0)
        {
            // inside work (earning $1 every DAVE_PAY_TICKS) or the shop
            bool aInCave = IsGround(theDave.mCol, theDave.mRow, SG_CAVE);   // v2.60
            bool aThere = theDave.mErrand == ERRAND_SHOP ? IsGround(theDave.mCol, theDave.mRow, SG_SHOP) : IsGround(theDave.mCol, theDave.mRow, SG_WORK) || aInCave;
            if (!aThere)
                theDave.mInside = 1;   // the building was deleted: out he comes
            else if (theDave.mErrand == ERRAND_WORK && theDave.mInside % DAVE_PAY_TICKS == 0)
            {
                int aPay = aInCave ? 2 : 1;   // v2.60: a mining cave pays double
                theDave.mMoney += aPay;
                theDave.mEarned += aPay;   // v2.58
                mDirty = true;
            }
            if (aThere && theDave.mInside == 1 && AnyHostileZombie())
                return;   // v2.60: a zombie's out: he stays in until it's gone
            if (aInCave && theDave.mErrand == ERRAND_WORK && theDave.mInside == 1 && Rand(4) == 0)
                CaveZombie(theDave.mCol, theDave.mRow);   // v2.60: 1 shift in 4, a zombie digs its way out after him
            if (--theDave.mInside > 0)
                return;
            if (theDave.mErrand == ERRAND_SHOP && IsGround(theDave.mCol, theDave.mRow, SG_SHOP) && theDave.mWant >= 0 &&
                theDave.mMoney >= Price(theDave.mWant))
            {
                theDave.mMoney -= Price(theDave.mWant);   // he buys his plant
                theDave.mCarry = theDave.mWant;
                theDave.mWant = -1;
                mApp->PlayFoley(FoleyType::FOLEY_COIN);
                mDirty = true;
            }
            theDave.mErrand = ERRAND_NONE;
            theDave.mPrevCol = theDave.mPrevRow = -1;
            if (StartErrand(theDave, aJoined))
                return;
            int aToCol, aToRow;
            if (NextStep(theDave, aJoined, aToCol, aToRow))
            {
                theDave.mToCol = aToCol;
                theDave.mToRow = aToRow;
            }
            else
            {
                theDave.mHoming = true;
                theDave.mToCol = theDave.mHouseX;
                theDave.mToRow = theDave.mHouseY;
            }
            return;
        }
        if (!theDave.mOut)
        {
            if (theDave.mWait > 0)
            {
                theDave.mWait--;
                return;
            }
            if (AnyHostileZombie())
            {
                theDave.mWait = 100;   // v2.59: a zombie's out there: he stays in
                return;
            }
            theDave.mCol = theDave.mHouseX;
            theDave.mRow = theDave.mHouseY;
            theDave.mPrevCol = theDave.mPrevRow = -1;
            int aToCol, aToRow;
            if (StartErrand(theDave, aJoined))   // v2.52: he always sets out on an errand if he has one
            {
                aToCol = theDave.mToCol;
                aToRow = theDave.mToRow;
            }
            else if (!NextStep(theDave, aJoined, aToCol, aToRow) || (aToCol == theDave.mHouseX && aToRow == theDave.mHouseY))
            {
                theDave.mWait = 100;   // no path: he stays in
                return;
            }
            theDave.mOut = true;
            theDave.mHoming = false;
            theDave.mToCol = aToCol;
            theDave.mToRow = aToRow;
            Feet(theDave.mHouseX, theDave.mHouseY, theDave.mX, theDave.mY);
            return;
        }
        if (theDave.mWait > 0)
        {
            theDave.mWait--;
            return;
        }
        if (!theDave.mHoming && AnyHostileZombie())
        {
            ParkCar(theDave);   // v2.59: a zombie! he runs home and hides
            theDave.mHoming = true;
            theDave.mErrand = ERRAND_NONE;
            theDave.mToCar = false;
            int aToCol, aToRow;
            if (StepTo(theDave, aJoined, theDave.mHouseX, theDave.mHouseY, theDave.mCol, theDave.mRow, aToCol, aToRow))
            {
                theDave.mToCol = aToCol;
                theDave.mToRow = aToRow;
            }
        }
        bool aToHouse = theDave.mToCol == theDave.mHouseX && theDave.mToRow == theDave.mHouseY;
        if (theDave.mErrand != ERRAND_NONE && !ErrandStillOk(theDave, aJoined))
            theDave.mErrand = ERRAND_NONE;   // the building or the spot is gone
        // the path he's on or walking to was taken away: straight home
        if (!theDave.mHoming && ((!OnPath(theDave.mToCol, theDave.mToRow, theDave, aJoined) && !IsBuilding(theDave.mToCol, theDave.mToRow)) ||
            (!OnPath(theDave.mCol, theDave.mRow, theDave, aJoined) && !IsBuilding(theDave.mCol, theDave.mRow))))
        {
            ParkCar(theDave);   // v2.55
            theDave.mHoming = true;
            theDave.mErrand = ERRAND_NONE;
            theDave.mToCar = false;
            theDave.mToCol = theDave.mHouseX;
            theDave.mToRow = theDave.mHouseY;
            aToHouse = true;
        }
        float aDestX, aDestY;
        Feet(theDave.mToCol, theDave.mToRow, aDestX, aDestY);
        float aDX = aDestX - theDave.mX, aDY = aDestY - theDave.mY;
        float aDist = sqrtf(aDX * aDX + aDY * aDY);
        float aSpeed = theDave.mDriving && IsGround(theDave.mCol, theDave.mRow, SG_ROAD) && IsGround(theDave.mToCol, theDave.mToRow, SG_ROAD) ?
            CAR_SPEED : DAVE_SPEED;   // v2.55: driving on the road
        if (aDist > aSpeed)
        {
            theDave.mX += aDX / aDist * aSpeed;
            theDave.mY += aDY / aDist * aSpeed;
            if (std::fabs(aDX) > 0.5f)
                theDave.mLeft = aDX < 0.0f;
            return;
        }
        theDave.mX = aDestX;
        theDave.mY = aDestY;
        theDave.mPrevCol = theDave.mCol;
        theDave.mPrevRow = theDave.mRow;
        theDave.mCol = theDave.mToCol;
        theDave.mRow = theDave.mToRow;
        if (theDave.mToCar && theDave.mCol == theDave.mCarCol && theDave.mRow == theDave.mCarRow)
        {
            theDave.mToCar = false;
            if (mCar[theDave.mCol][theDave.mRow] && !theDave.mDriving)
            {
                theDave.mDriving = true;   // v2.55: in he gets
                theDave.mCarColor = mCar[theDave.mCol][theDave.mRow];
                mCar[theDave.mCol][theDave.mRow] = 0;
                mApp->PlayFoley(FoleyType::FOLEY_CRAZY_DAVE_SHORT);
                mDirty = true;
            }
        }
        if (theDave.mErrand != ERRAND_NONE && !theDave.mHoming && theDave.mCol == theDave.mGoCol && theDave.mRow == theDave.mGoRow)
        {
            if (theDave.mErrand == ERRAND_PLANT)
                DoPlant(theDave);
            else
            {
                theDave.mInside = theDave.mErrand == ERRAND_WORK ? DAVE_WORK_TICKS : DAVE_SHOP_TICKS;   // in he goes
                theDave.mWait = 0;
                return;
            }
        }
        int aToCol, aToRow;
        bool aCanGo = false;
        if (theDave.mToCar && !mCar[theDave.mCarCol][theDave.mCarRow])
            theDave.mToCar = false;   // v2.55: someone took that car
        if (theDave.mErrand != ERRAND_NONE && !theDave.mHoming)
        {
            aCanGo = ErrandStep(theDave, aJoined, aToCol, aToRow);
            if (!aCanGo && theDave.mToCar)
            {
                theDave.mToCar = false;
                aCanGo = ErrandStep(theDave, aJoined, aToCol, aToRow);
            }
            if (!aCanGo)
                theDave.mErrand = ERRAND_NONE;   // can't get there any more
        }
        else if (!theDave.mHoming && theDave.mWait == 0 && Rand(3) == 0 && StartErrand(theDave, aJoined))
        {
            aCanGo = true;   // while wandering he remembers his errand
            aToCol = theDave.mToCol;
            aToRow = theDave.mToRow;
        }
        if (!aCanGo)
            aCanGo = NextStep(theDave, aJoined, aToCol, aToRow);
        if (aToHouse && (theDave.mHoming || !aCanGo || (theDave.mErrand == ERRAND_NONE && Rand(3) == 0)))
        {
            ParkCar(theDave);   // v2.55 (he only gets here off the road, but just in case)
            theDave.mOut = false;   // back inside for a while
            theDave.mHoming = false;
            theDave.mErrand = ERRAND_NONE;
            theDave.mWait = RandRangeInt(300, 900);
            return;
        }
        if (!aCanGo)
        {
            theDave.mHoming = true;
            aToCol = theDave.mHouseX;
            aToRow = theDave.mHouseY;
        }
        if (theDave.mDriving && !IsGround(aToCol, aToRow, SG_ROAD))
            ParkCar(theDave);   // v2.55: the road ends here
        theDave.mToCol = aToCol;
        theDave.mToRow = aToRow;
        if (theDave.mErrand == ERRAND_NONE && !theDave.mDriving && Rand(4) == 0)
            theDave.mWait = RandRangeInt(60, 200);   // stops to look around
    }

    bool DaveInside(int theCol, int theRow) const   // v2.51
    {
        for (const StreetDave& aDave : mDaves)
            if (aDave.mOut && aDave.mInside > 0 && aDave.mCol == theCol && aDave.mRow == theRow)
                return true;
        return false;
    }

    // v2.52: the mouse is on a Dave who's out walking
    bool MouseOnDave(const StreetDave& theDave, int theX, int theY) const
    {
        if (!theDave.mOut || theDave.mInside > 0)
            return false;
        float aX = ScreenX(theDave.mX), aY = ScreenY(theDave.mY), z = std::max(mZoom, 0.6f);
        return std::fabs(theX - aX) < 16.0f * z && theY > aY - 70.0f * z && theY < aY + 6.0f;
    }

    // v2.51: hovering a Dave, his house, or the building he's in shows his money (v2.52: and what he's up to)
    void DrawDaveMoney(Graphics* g)
    {
        int aCol = -1, aRow = -1;
        bool aOnTile = !mPanning && TileAt(mMouseX, mMouseY, aCol, aRow);
        for (const StreetDave& aDave : mDaves)
        {
            bool aWalking = aDave.mOut && aDave.mInside == 0;
            float aX = ScreenX(aDave.mX), aY = ScreenY(aDave.mY);
            bool aOver = aOnTile && aCol == aDave.mHouseX && aRow == aDave.mHouseY;
            if (aDave.mOut && aDave.mInside > 0)
                aOver |= aOnTile && aCol == aDave.mCol && aRow == aDave.mRow;
            else if (aWalking)
                aOver |= MouseOnDave(aDave, mMouseX, mMouseY);
            if (!aOver)
                continue;
            if (!aWalking)
            {
                int aTileX = aDave.mOut ? aDave.mCol : aDave.mHouseX, aTileY = aDave.mOut ? aDave.mRow : aDave.mHouseY;
                aX = ScreenX(aTileX * TILE + TILE / 2.0f);
                aY = ScreenY(aTileY * TILE) + 4.0f;
            }
            else
                aY -= 66.0f * mZoom + 4.0f + (aDave.mCarry >= 0 ? 30.0f * mZoom : 0.0f);
            std::string aMoney = std::format("{}: ${}", aDave.mName, aDave.mMoney);   // v2.58: and his name
            std::string aDoing;
            if (aDave.mCarry >= 0)
                aDoing = std::format("Has a {}! Click him!", Plant::GetNameString(static_cast<SeedType>(aDave.mCarry), SeedType::SEED_NONE));
            else if (aDave.mWant >= 0)
                aDoing = std::format("Saving for a {} (${})", Plant::GetNameString(static_cast<SeedType>(aDave.mWant), SeedType::SEED_NONE), Price(aDave.mWant));
            if (aDave.mFighting)
                aDoing = "FIGHTING ZOMBIES!";
            else if (aDave.mInside > 0)
                aDoing += aDave.mErrand == ERRAND_SHOP ? " - shopping" : IsGround(aDave.mCol, aDave.mRow, SG_CAVE) ? " - mining" : " - at work";
            int aWidth = std::max(18 + static_cast<int>(aMoney.size()) * 9, 10 + static_cast<int>(aDoing.size()) * 6);
            int aTall = aDoing.empty() ? 26 : 42;
            g->SetColor(Color(0, 0, 0, 170));
            g->FillRect(static_cast<int>(aX) - aWidth / 2, static_cast<int>(aY) - 20, aWidth, aTall);
            PvzpDrawString(g, aMoney, static_cast<int>(aX), static_cast<int>(aY), FONT_HOUSEOFTERROR16, Color(140, 255, 120), DS_ALIGN_CENTER);
            if (!aDoing.empty())
                PvzpDrawString(g, aDoing, static_cast<int>(aX), static_cast<int>(aY) + 16, FONT_BRIANNETOD12,
                    aDave.mCarry >= 0 ? Color(255, 230, 120) : Color(230, 230, 230), DS_ALIGN_CENTER);
        }
    }

    bool DaveOutOf(int theCol, int theRow) const
    {
        for (const StreetDave& aDave : mDaves)
            if (aDave.mHouseX == theCol && aDave.mHouseY == theRow)
                return aDave.mOut;
        return false;
    }


    // =====================================================================================
    // v2.59: zombies on the street. A zombie gift box lets one out; it walks to the nearest
    // house (the Daves hide inside) eating any plant in its way, and the plants fight back.
    // Eating a Hypno-shroom makes it yours: it wanders, fights other zombies, and can be
    // picked up with DELETE (into PETS) or sold with SELL.
    static constexpr float ZOMBIE_SPEED = 0.2f;     // world px a tick (a Dave walks 0.6)
    static constexpr float ZOMBIE_SCALE = 0.5f;     // a guess until a screenshot
    static constexpr float ZOMBIE_FEET_X = 60.0f;   // the feet in the zombie reanim (a guess)
    static constexpr float ZOMBIE_FEET_Y = 128.0f;
    // v2.60: zombie gift boxes give any zombie but Gargantuars and Dr. Zomboss (and the ones that need
    // water, a sled team or the sky)
    static int RandomZombieType()
    {
        static const int kTypes[] = { ZombieType::ZOMBIE_NORMAL, ZombieType::ZOMBIE_FLAG, ZombieType::ZOMBIE_TRAFFIC_CONE, ZombieType::ZOMBIE_POLEVAULTER,
            ZombieType::ZOMBIE_PAIL, ZombieType::ZOMBIE_NEWSPAPER, ZombieType::ZOMBIE_DOOR, ZombieType::ZOMBIE_FOOTBALL, ZombieType::ZOMBIE_DANCER,
            ZombieType::ZOMBIE_BACKUP_DANCER, ZombieType::ZOMBIE_ZAMBONI, ZombieType::ZOMBIE_JACK_IN_THE_BOX, ZombieType::ZOMBIE_BALLOON,
            ZombieType::ZOMBIE_DIGGER, ZombieType::ZOMBIE_POGO, ZombieType::ZOMBIE_YETI, ZombieType::ZOMBIE_LADDER, ZombieType::ZOMBIE_CATAPULT,
            ZombieType::ZOMBIE_IMP };
        return kTypes[Rand(static_cast<int>(sizeof(kTypes) / sizeof(kTypes[0])))];
    }
    static int PetCoins(int theType)   // $250 + $250 a point of the zombie's value: plain $500, cone $750, bucket $1,250
    {
        return 25 + 25 * GetZombieDefinition(static_cast<ZombieType>(theType)).mZombieValue;
    }
    static std::string ZombieName(int theType)
    {
        return std::string(PvzpStringTranslate(std::format("[{}]", GetZombieDefinition(static_cast<ZombieType>(theType)).mZombieName)));
    }
    static bool MetalArmor(int theType)
    {
        return theType == ZombieType::ZOMBIE_PAIL || theType == ZombieType::ZOMBIE_FOOTBALL || theType == ZombieType::ZOMBIE_DOOR ||
            theType == ZombieType::ZOMBIE_LADDER;
    }
    static float ZombieSpeedScale(int theType)
    {
        switch (theType)
        {
        case ZombieType::ZOMBIE_FOOTBALL:
        case ZombieType::ZOMBIE_POLEVAULTER:
        case ZombieType::ZOMBIE_POGO:
        case ZombieType::ZOMBIE_DIGGER:
        case ZombieType::ZOMBIE_JACK_IN_THE_BOX:
            return 1.8f;
        case ZombieType::ZOMBIE_ZAMBONI:
        case ZombieType::ZOMBIE_CATAPULT:
            return 0.7f;
        default:
            return 1.0f;
        }
    }
    // makes the off-board Zombie that the street zombie looks like (and gets its health from)
    Zombie* ZombieBody(StreetZombie& z)
    {
        if (!z.mBody)
        {
            z.mBody = std::make_shared<Zombie>();
            z.mBody->mBoard = nullptr;
            z.mBody->ZombieInitialize(0, static_cast<ZombieType>(z.mKind), false, nullptr, Zombie::ZOMBIE_WAVE_UI);
            if (Reanimation* aReanim = mApp->ReanimationTryToGet(z.mBody->mBodyReanimID))
                aReanim->mIsAttachment = true;   // drawn and updated here
            z.mReanim = z.mBody->mBodyReanimID;
            z.mAnim = -1;
        }
        return z.mBody.get();
    }
    void FreeZombie(StreetZombie& z)
    {
        if (z.mBody)
        {
            z.mBody->DieNoLoot();
            z.mBody.reset();
        }
        z.mReanim = ReanimationID::REANIMATIONID_NULL;
    }

    bool AnyHostileZombie() const
    {
        for (const StreetZombie& z : mZombies)
            if (!z.mHypno && z.mDying == 0)
                return true;
        return false;
    }
    StreetZombie* ZombieById(int theId)
    {
        for (StreetZombie& z : mZombies)
            if (z.mId == theId)
                return &z;
        return nullptr;
    }
    bool ZombieWalkable(int theCol, int theRow) const
    {
        if (theCol < 0 || theCol >= STREET_W || theRow < 0 || theRow >= STREET_H)
            return false;
        uint8_t g = mGround[theCol][theRow];
        return g == SG_GRASS || g == SG_DIRT || g == SG_PATH || g == SG_ROAD || g == SG_FARM;
    }
    // a plant zombies stop to eat (they walk over spikes)
    bool Edible(int theCol, int theRow) const
    {
        int16_t p = mPlant[theCol][theRow];
        return p >= 0 && p != SeedType::SEED_SPIKEWEED && p != SeedType::SEED_SPIKEROCK;
    }
    static int PlantToughness(int theSeed)
    {
        switch (theSeed)
        {
        case SeedType::SEED_WALLNUT:  return 4000;
        case SeedType::SEED_TALLNUT:  return 8000;
        case SeedType::SEED_PUMPKINSHELL: return 4000;
        case SeedType::SEED_GARLIC:   return 400;
        default:                      return 300;
        }
    }
    void ResetPlantState(int theCol, int theRow)
    {
        int i = theCol * STREET_H + theRow;
        mPlantDmg[i] = 0;
        mPlantDmgSeed[i] = mPlant[theCol][theRow];
        mPlantCool[i] = 0;
    }
    void RemovePlant(int theCol, int theRow)   // eaten or used up
    {
        mPlant[theCol][theRow] = -1;
        mGrow[theCol * STREET_H + theRow] = 0;
        ResetPlantState(theCol, theRow);
        mDirty = true;
    }

    // v2.60: a zombie comes out of a mining cave, onto a free tile beside it
    void CaveZombie(int theCol, int theRow)
    {
        static const int kDX[4] = { 0, 1, -1, 0 }, kDY[4] = { 1, 0, 0, -1 };
        for (int d = 0; d < 4; d++)
        {
            int x = theCol + kDX[d], y = theRow + kDY[d];
            if (ZombieWalkable(x, y) && mPlant[x][y] < 0)
            {
                int aType = RandomZombieType();
                SpawnZombie(x, y, aType, false);
                mApp->PlaySample(SOUND_GROAN);
                Say(std::format("A {} dug its way out of the mining cave!", ZombieName(aType)));
                return;
            }
        }
    }

    void SpawnZombie(int theCol, int theRow, int theKind, bool theHypno)
    {
        StreetZombie z;
        z.mId = mNextZombieId++;
        z.mKind = theKind;
        Zombie* aBody = ZombieBody(z);   // v2.60: its health is the real zombie's
        z.mHP = std::max(1, static_cast<int>(aBody->mBodyHealth));
        z.mArmor = std::max(0, static_cast<int>(aBody->mHelmHealth + aBody->mShieldHealth));
        z.mCol = z.mToCol = theCol;
        z.mRow = z.mToRow = theRow;
        Feet(theCol, theRow, z.mX, z.mY);
        z.mHypno = theHypno;
        z.mWait = 60;
        z.mGroan = RandRangeInt(200, 900);
        mZombies.push_back(z);
        mDirty = true;
    }

    Reanimation* ZombieReanim(StreetZombie& z)
    {
        ZombieBody(z);
        return mApp->ReanimationTryToGet(z.mReanim);
    }
    void ZombieAnim(StreetZombie& z, int theAnim)
    {
        Reanimation* aReanim = ZombieReanim(z);
        if (aReanim == nullptr || z.mAnim == theAnim)
            return;
        z.mAnim = theAnim;
        // v2.60: every zombie's reanim names its moves a little differently: use the first one it has
        static const char* kWalk[] = { "anim_walk", "anim_walk2", "anim_run", "anim_drive", "anim_pogo", "anim_idle" };
        static const char* kEat[] = { "anim_eat", "anim_walk", "anim_drive", "anim_pogo", "anim_idle" };
        static const char* kDie[] = { "anim_death", "anim_die", "anim_idle" };
        static const char* kIdle[] = { "anim_idle", "anim_walk", "anim_drive", "anim_pogo" };
        const char* const* aList = theAnim == 0 ? kWalk : theAnim == 1 ? kEat : theAnim == 2 ? kDie : kIdle;
        int aCount = theAnim == 0 ? 6 : theAnim == 1 ? 5 : theAnim == 2 ? 3 : 4;
        for (int i = 0; i < aCount; i++)
            if (aReanim->TrackExists(aList[i]))
            {
                bool aOnce = theAnim == 2 && i < 2;
                aReanim->PlayReanim(aList[i], aOnce ? ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD : ReanimLoopType::REANIM_LOOP, 20,
                    theAnim == 0 ? 6.0f : theAnim == 3 ? 12.0f : 24.0f);
                return;
            }
    }
    void KillZombieReanims()
    {
        for (StreetZombie& z : mZombies)
            FreeZombie(z);
    }

    void HurtZombie(StreetZombie& z, int theDamage)
    {
        if (z.mDying > 0)
            return;
        if (z.mArmor > 0)
        {
            int aTake = std::min(z.mArmor, theDamage);
            z.mArmor -= aTake;
            theDamage -= aTake;
            if (z.mArmor <= 0 && (z.mKind == ZombieType::ZOMBIE_TRAFFIC_CONE || z.mKind == ZombieType::ZOMBIE_PAIL || z.mKind == ZombieType::ZOMBIE_DOOR))
                if (Reanimation* aReanim = mApp->ReanimationTryToGet(z.mReanim))
                    Zombie::SetupReanimLayers(aReanim, ZombieType::ZOMBIE_NORMAL);   // the cone, bucket or door falls off
        }
        z.mHP -= theDamage;
        if (z.mHP <= 0)
        {
            z.mDying = 180;   // falls over, then goes
            z.mEating = false;
            ZombieAnim(z, 2);
            mApp->PlaySample(SOUND_LIMBS_POP);
            mDirty = true;
        }
    }
    void Boom(float theX, float theY, float theRadius, int theDamage, bool theHurtPets)
    {
        for (StreetZombie& z : mZombies)
            if ((!z.mHypno || theHurtPets) && z.mDying == 0)
            {
                float dx = z.mX - theX, dy = z.mY - theY;
                if (dx * dx + dy * dy <= theRadius * theRadius)
                    HurtZombie(z, theDamage);
            }
        mBooms.push_back({ static_cast<int>(theX), static_cast<int>(theY), static_cast<int>(theRadius), 30 });
    }

    // next step: toward the nearest tile beside a house (or, with no house in reach, a plant), plants don't stop the search
    bool ZombieNextStep(const StreetZombie& z, int& theToCol, int& theToRow) const
    {
        std::vector<int> aFrom(STREET_W * STREET_H, -2);
        std::vector<int> aQueue = { z.mCol * STREET_H + z.mRow };
        aFrom[aQueue[0]] = -1;
        static const int kDX[4] = { 1, -1, 0, 0 }, kDY[4] = { 0, 0, 1, -1 };
        int aGoal = -1, aPlantGoal = -1;
        for (size_t i = 0; i < aQueue.size() && aGoal < 0; i++)
        {
            int aCol = aQueue[i] / STREET_H, aRow = aQueue[i] % STREET_H;
            for (int d = 0; d < 4 && aGoal < 0; d++)
            {
                int x = aCol + kDX[d], y = aRow + kDY[d];
                if (x >= 0 && x < STREET_W && y >= 0 && y < STREET_H && IsHome(x, y))
                    aGoal = aQueue[i];
            }
            if (aPlantGoal < 0 && i > 0 && Edible(aCol, aRow))
                aPlantGoal = aQueue[i];
            for (int d = 0; d < 4; d++)
            {
                int x = aCol + kDX[d], y = aRow + kDY[d];
                if (!ZombieWalkable(x, y) || aFrom[x * STREET_H + y] != -2)
                    continue;
                aFrom[x * STREET_H + y] = aQueue[i];
                aQueue.push_back(x * STREET_H + y);
            }
        }
        if (aGoal < 0)
            aGoal = aPlantGoal;
        if (aGoal < 0 || aGoal == aQueue[0])
            return false;
        int aStep = aGoal;
        while (aFrom[aStep] != aQueue[0] && aFrom[aStep] >= 0)
            aStep = aFrom[aStep];
        theToCol = aStep / STREET_H;
        theToRow = aStep % STREET_H;
        return true;
    }
    // a hypno zombie: toward the nearest enemy zombie, or a random step
    bool PetNextStep(const StreetZombie& z, int& theToCol, int& theToRow) const
    {
        static const int kDX[4] = { 1, -1, 0, 0 }, kDY[4] = { 0, 0, 1, -1 };
        const StreetZombie* aFoe = nullptr;
        float aBest = 1e9f;
        for (const StreetZombie& o : mZombies)
            if (!o.mHypno && o.mDying == 0)
            {
                float d = std::fabs(o.mX - z.mX) + std::fabs(o.mY - z.mY);
                if (d < aBest)
                {
                    aBest = d;
                    aFoe = &o;
                }
            }
        if (aFoe)
        {
            int aBestD = -1;
            for (int d = 0; d < 4; d++)
            {
                int x = z.mCol + kDX[d], y = z.mRow + kDY[d];
                if (!ZombieWalkable(x, y))
                    continue;
                int aDist = std::abs(x - aFoe->mCol) + std::abs(y - aFoe->mRow);
                if (aBestD < 0 || aDist < aBestD)
                {
                    aBestD = aDist;
                    theToCol = x;
                    theToRow = y;
                }
            }
            return aBestD >= 0;
        }
        int aStart = Rand(4);
        for (int k = 0; k < 4; k++)
        {
            int d = (aStart + k) % 4, x = z.mCol + kDX[d], y = z.mRow + kDY[d];
            if (ZombieWalkable(x, y) && !Edible(x, y))
            {
                theToCol = x;
                theToRow = y;
                return true;
            }
        }
        return false;
    }

    void UpdateZombie(StreetZombie& z)
    {
        if (Reanimation* aReanim = ZombieReanim(z))
        {
            aReanim->mAnimRate = z.mFrozen > 0 ? 0.0f : aReanim->mAnimRate;
            if (z.mFrozen <= 0)
                aReanim->Update();
            if (z.mSlow > 0 && z.mFrozen <= 0 && mCounter % 2 == 0)
                aReanim->Update();   // (cheap: the slowed one animates the same; only its walk is slower)
        }
        if (z.mDying > 0)
            return;
        if (z.mFrozen > 0)
        {
            z.mFrozen--;
            return;
        }
        if (z.mSlow > 0)
            z.mSlow--;
        if (!z.mHypno && --z.mGroan <= 0)
        {
            z.mGroan = RandRangeInt(600, 1500);
            mApp->PlaySample(SOUND_GROAN);
        }
        // fighting: an enemy and a pet next to each other bite each other
        for (StreetZombie& o : mZombies)
            if (&o != &z && o.mDying == 0 && o.mHypno != z.mHypno && std::fabs(o.mX - z.mX) < 30.0f && std::fabs(o.mY - z.mY) < 20.0f)
            {
                ZombieAnim(z, 1);
                z.mLeft = o.mX < z.mX;
                if (mCounter % 4 == 0)
                    HurtZombie(o, 4);
                return;
            }
        // eating the plant on the tile he's heading into
        if (!z.mHypno && Edible(z.mToCol, z.mToRow) && (z.mToCol != z.mCol || z.mToRow != z.mRow))
        {
            float aDestX, aDestY;
            Feet(z.mToCol, z.mToRow, aDestX, aDestY);
            float aDist = std::fabs(aDestX - z.mX) + std::fabs(aDestY - z.mY);
            if (aDist < TILE * 0.75f)
            {
                ZombieAnim(z, 1);
                z.mEating = true;
                int i = z.mToCol * STREET_H + z.mToRow;
                if (mPlantDmgSeed[i] != mPlant[z.mToCol][z.mToRow])
                    ResetPlantState(z.mToCol, z.mToRow);
                if (mCounter % 40 == 0)
                    mApp->PlaySample(SOUND_CHOMP);
                if (mPlant[z.mToCol][z.mToRow] == SeedType::SEED_HYPNOSHROOM && mPlantDmg[i] >= 20)
                {
                    RemovePlant(z.mToCol, z.mToRow);   // he ate a Hypno-shroom: he's yours now
                    z.mHypno = true;
                    z.mEating = false;
                    z.mToCol = z.mCol;
                    z.mToRow = z.mRow;
                    z.mWait = 100;
                    mApp->PlaySample(SOUND_MINDCONTROLLED);
                    Say(std::format("The {} is hypnotized! Pick it up with DELETE, or SELL it.", ZombieName(z.mKind)));
                    return;
                }
                if (mPlant[z.mToCol][z.mToRow] == SeedType::SEED_GARLIC && mPlantDmg[i] >= 20)
                {
                    mPlantDmg[i] += 20;   // garlic: he turns back (a bite taken)
                    z.mToCol = z.mCol;
                    z.mToRow = z.mRow;
                    z.mWait = 150;
                    z.mEating = false;
                    return;
                }
                mPlantDmg[i] += (z.mSlow > 0 ? 1 : 2) * (mCounter % 2);   // about 1 a tick, half when slowed
                if (mPlantDmg[i] >= PlantToughness(mPlant[z.mToCol][z.mToRow]))
                {
                    RemovePlant(z.mToCol, z.mToRow);
                    mApp->PlaySample(SOUND_GULP);
                }
                return;
            }
        }
        z.mEating = false;
        if (z.mWait > 0)
        {
            z.mWait--;
            ZombieAnim(z, 3);
            return;
        }
        float aDestX, aDestY;
        Feet(z.mToCol, z.mToRow, aDestX, aDestY);
        float aDX = aDestX - z.mX, aDY = aDestY - z.mY;
        float aDist = sqrtf(aDX * aDX + aDY * aDY);
        float aSpeed = ZOMBIE_SPEED * (z.mSlow > 0 ? 0.5f : 1.0f) * (z.mHypno ? 1.5f : 1.0f) * ZombieSpeedScale(z.mKind);
        if (aDist > aSpeed)
        {
            ZombieAnim(z, 0);
            z.mX += aDX / aDist * aSpeed;
            z.mY += aDY / aDist * aSpeed;
            if (std::fabs(aDX) > 0.5f)
                z.mLeft = aDX < 0.0f;
            int aCol = std::clamp(static_cast<int>(z.mX / TILE), 0, STREET_W - 1), aRow = std::clamp(static_cast<int>((z.mY - 1.0f) / TILE), 0, STREET_H - 1);
            if (aDist < TILE * 0.5f)
            {
                z.mCol = aCol;
                z.mRow = aRow;
            }
            return;
        }
        z.mX = aDestX;
        z.mY = aDestY;
        z.mCol = z.mToCol;
        z.mRow = z.mToRow;
        int aToCol, aToRow;
        bool aGo = z.mHypno ? PetNextStep(z, aToCol, aToRow) : ZombieNextStep(z, aToCol, aToRow);
        if (!aGo || !ZombieWalkable(aToCol, aToRow))
        {
            z.mWait = z.mHypno ? RandRangeInt(60, 200) : 60;   // at a house door (or stuck): he waits there, moaning
            return;
        }
        if (z.mHypno && !AnyHostileZombie() && Rand(3) == 0)
            z.mWait = RandRangeInt(50, 250);
        z.mToCol = aToCol;
        z.mToRow = aToRow;
    }

    // ---- plants fighting
    struct ShooterInfo { int mDamage, mShots, mRange, mCooldown, mEffect, mLook; };
    static bool Shooter(int theSeed, ShooterInfo& theInfo)
    {
        switch (theSeed)
        {
        case SeedType::SEED_PEASHOOTER:    theInfo = { 20, 1, 5, 150, 0, 0 }; return true;
        case SeedType::SEED_SNOWPEA:       theInfo = { 20, 1, 5, 150, 1, 1 }; return true;
        case SeedType::SEED_REPEATER:      theInfo = { 20, 2, 5, 150, 0, 0 }; return true;
        case SeedType::SEED_THREEPEATER:   theInfo = { 20, 3, 5, 150, 0, 0 }; return true;
        case SeedType::SEED_SPLITPEA:      theInfo = { 20, 2, 5, 150, 0, 0 }; return true;
        case SeedType::SEED_GATLINGPEA:    theInfo = { 20, 4, 5, 150, 0, 0 }; return true;
        case SeedType::SEED_CACTUS:        theInfo = { 20, 1, 6, 150, 0, 4 }; return true;
        case SeedType::SEED_STARFRUIT:     theInfo = { 20, 5, 4, 150, 0, 5 }; return true;
        case SeedType::SEED_PUFFSHROOM:    theInfo = { 20, 1, 3, 150, 0, 2 }; return true;
        case SeedType::SEED_SEASHROOM:     theInfo = { 20, 1, 3, 150, 0, 2 }; return true;
        case SeedType::SEED_SCAREDYSHROOM: theInfo = { 20, 1, 6, 150, 0, 2 }; return true;
        case SeedType::SEED_FUMESHROOM:    theInfo = { 20, 1, 4, 150, 0, 2 }; return true;
        case SeedType::SEED_GLOOMSHROOM:   theInfo = { 20, 4, 2, 200, 0, 2 }; return true;
        case SeedType::SEED_CATTAIL:       theInfo = { 20, 2, 7, 150, 0, 4 }; return true;
        case SeedType::SEED_CABBAGEPULT:   theInfo = { 40, 1, 6, 300, 0, 3 }; return true;
        case SeedType::SEED_KERNELPULT:    theInfo = { 20, 1, 6, 300, 2, 6 }; return true;
        case SeedType::SEED_MELONPULT:     theInfo = { 80, 1, 6, 300, 0, 7 }; return true;
        case SeedType::SEED_WINTERMELON:   theInfo = { 80, 1, 6, 300, 1, 8 }; return true;
        case SeedType::SEED_COBCANNON:     theInfo = { 300, 1, 10, 3000, 0, 6 }; return true;
        default: return false;
        }
    }
    StreetZombie* NearestEnemy(float theX, float theY, float theRange)
    {
        StreetZombie* aBest = nullptr;
        float aBestD = theRange * theRange;
        for (StreetZombie& z : mZombies)
            if (!z.mHypno && z.mDying == 0)
            {
                float dx = z.mX - theX, dy = z.mY - theY;
                float d = dx * dx + dy * dy;
                if (d <= aBestD)
                {
                    aBestD = d;
                    aBest = &z;
                }
            }
        return aBest;
    }
    void UpdatePlantsFighting()
    {
        if (!AnyHostileZombie())
            return;
        for (int x = 0; x < STREET_W; x++)
            for (int y = 0; y < STREET_H; y++)
            {
                int aSeed = mPlant[x][y];
                if (aSeed < 0)
                    continue;
                int i = x * STREET_H + y;
                if (mPlantDmgSeed[i] != aSeed)
                    ResetPlantState(x, y);
                if (mPlantCool[i] > 0)
                {
                    mPlantCool[i]--;
                    continue;
                }
                float aX = x * TILE + TILE / 2.0f, aY = (y + 1) * TILE - 4.0f;
                ShooterInfo aInfo;
                if (Shooter(aSeed, aInfo))
                {
                    if (StreetZombie* z = NearestEnemy(aX, aY, aInfo.mRange * TILE))
                    {
                        for (int k = 0; k < aInfo.mShots; k++)
                        {
                            StreetShot s;
                            s.mX = aX - k * 7.0f * (z->mX < aX ? -1.0f : 1.0f);
                            s.mY = aY - 34.0f + (aInfo.mShots > 2 ? (k - aInfo.mShots / 2) * 5.0f : 0.0f);
                            s.mTarget = z->mId;
                            s.mDamage = aInfo.mDamage;
                            s.mEffect = aInfo.mEffect == 2 ? (Rand(4) == 0 ? 2 : 0) : aInfo.mEffect;
                            s.mLook = s.mEffect == 2 ? 9 : aInfo.mLook;
                            mShots.push_back(s);
                        }
                        mPlantCool[i] = aInfo.mCooldown;
                    }
                    else
                        mPlantCool[i] = 10;
                    continue;
                }
                switch (aSeed)
                {
                case SeedType::SEED_CHERRYBOMB:
                case SeedType::SEED_DOOMSHROOM:
                case SeedType::SEED_JALAPENO:
                case SeedType::SEED_ICESHROOM:
                {
                    float aTrigger = aSeed == SeedType::SEED_DOOMSHROOM ? 2.5f : aSeed == SeedType::SEED_JALAPENO ? 3.0f : 1.5f;
                    if (NearestEnemy(aX, aY, aTrigger * TILE) == nullptr)
                        break;
                    RemovePlant(x, y);
                    if (aSeed == SeedType::SEED_ICESHROOM)
                    {
                        for (StreetZombie& z : mZombies)
                            if (!z.mHypno && z.mDying == 0 && std::fabs(z.mX - aX) + std::fabs(z.mY - aY) < 5.0f * TILE)
                            {
                                z.mFrozen = 500;
                                z.mSlow = 1500;
                                HurtZombie(z, 20);
                            }
                        mApp->PlaySample(SOUND_FROZEN);
                    }
                    else if (aSeed == SeedType::SEED_JALAPENO)
                    {
                        for (StreetZombie& z : mZombies)   // the whole row, 6 tiles each way
                            if (!z.mHypno && z.mDying == 0 && z.mRow == y && std::fabs(z.mX - aX) < 6.5f * TILE)
                                HurtZombie(z, 1800);
                        mBooms.push_back({ static_cast<int>(aX), static_cast<int>(aY), static_cast<int>(6.5f * TILE), -30 });   // -: a row of fire
                        mApp->PlaySample(SOUND_JALAPENO);
                    }
                    else
                    {
                        Boom(aX, aY, (aSeed == SeedType::SEED_DOOMSHROOM ? 4.0f : 1.6f) * TILE, 1800, false);
                        mApp->PlaySample(aSeed == SeedType::SEED_DOOMSHROOM ? SOUND_DOOMSHROOM : SOUND_CHERRYBOMB);
                    }
                    break;
                }
                case SeedType::SEED_POTATOMINE:
                    if (NearestEnemy(aX, aY, 0.7f * TILE))
                    {
                        RemovePlant(x, y);
                        Boom(aX, aY, 1.0f * TILE, 1800, false);
                        mApp->PlaySample(SOUND_POTATO_MINE);
                    }
                    break;
                case SeedType::SEED_SQUASH:
                    if (StreetZombie* z = NearestEnemy(aX, aY, 1.2f * TILE))
                    {
                        RemovePlant(x, y);
                        HurtZombie(*z, 1800);
                        mBooms.push_back({ static_cast<int>(z->mX), static_cast<int>(z->mY), TILE / 2, 20 });
                        mApp->PlaySample(SOUND_SQUASH_HMM);
                    }
                    break;
                case SeedType::SEED_CHOMPER:
                    if (StreetZombie* z = NearestEnemy(aX, aY, 1.2f * TILE))
                    {
                        HurtZombie(*z, 1800);
                        mApp->PlaySample(SOUND_BIGCHOMP);
                        mPlantCool[i] = 4000;   // chewing
                    }
                    break;
                case SeedType::SEED_TANGLEKELP:
                    if (StreetZombie* z = NearestEnemy(aX, aY, 1.2f * TILE))
                    {
                        RemovePlant(x, y);
                        HurtZombie(*z, 1800);
                        mApp->PlaySample(SOUND_ZOMBIE_ENTERING_WATER);
                    }
                    break;
                case SeedType::SEED_SPIKEWEED:
                case SeedType::SEED_SPIKEROCK:
                    for (StreetZombie& z : mZombies)
                        if (!z.mHypno && z.mDying == 0 && z.mCol == x && z.mRow == y)
                        {
                            HurtZombie(z, aSeed == SeedType::SEED_SPIKEROCK ? 40 : 20);
                            mPlantCool[i] = 100;
                        }
                    break;
                case SeedType::SEED_MAGNETSHROOM:
                    for (StreetZombie& z : mZombies)
                        if (!z.mHypno && z.mDying == 0 && MetalArmor(z.mKind) && z.mArmor > 0 && std::fabs(z.mX - aX) + std::fabs(z.mY - aY) < 5.0f * TILE)
                        {
                            z.mArmor = 0;   // the bucket flies off
                            if (z.mKind == ZombieType::ZOMBIE_PAIL || z.mKind == ZombieType::ZOMBIE_DOOR)
                                if (Reanimation* aReanim = mApp->ReanimationTryToGet(z.mReanim))
                                    Zombie::SetupReanimLayers(aReanim, ZombieType::ZOMBIE_NORMAL);
                            mApp->PlaySample(SOUND_MAGNETSHROOM);
                            mPlantCool[i] = 1500;
                            break;
                        }
                    break;
                default:
                    break;
                }
            }
    }
    void UpdateShots()
    {
        for (size_t k = 0; k < mShots.size();)
        {
            StreetShot& s = mShots[k];
            StreetZombie* z = ZombieById(s.mTarget);
            if (z == nullptr || z->mDying > 0)
            {
                mShots.erase(mShots.begin() + k);
                continue;
            }
            float aTX = z->mX, aTY = z->mY - 40.0f;
            float dx = aTX - s.mX, dy = aTY - s.mY, d = sqrtf(dx * dx + dy * dy);
            if (d < 8.0f)
            {
                HurtZombie(*z, s.mDamage);
                if (s.mEffect == 1)
                    z->mSlow = 1000;
                else if (s.mEffect == 2)
                    z->mFrozen = std::max(z->mFrozen, 300);   // butter
                mApp->PlaySample(z->mArmor > 0 && MetalArmor(z->mKind) ? SOUND_SHIELDHIT : SOUND_SPLAT);
                mShots.erase(mShots.begin() + k);
                continue;
            }
            float aSpeed = s.mLook == 3 || s.mLook >= 6 ? 4.0f : 6.0f;
            s.mX += dx / d * aSpeed;
            s.mY += dy / d * aSpeed;
            k++;
        }
        for (size_t k = 0; k < mBooms.size();)
        {
            std::array<int, 4>& b = mBooms[k];
            b[3] += b[3] < 0 ? 1 : -1;
            if (b[3] == 0)
                mBooms.erase(mBooms.begin() + k);
            else
                k++;
        }
        for (size_t k = 0; k < mZombies.size();)   // the fallen ones go
        {
            StreetZombie& z = mZombies[k];
            if (z.mDying > 0 && --z.mDying == 0)
            {
                FreeZombie(z);
                mZombies.erase(mZombies.begin() + k);
                mDirty = true;
                continue;
            }
            k++;
        }
    }

    void DrawZombie(Graphics* g, StreetZombie& z)
    {
        Reanimation* aReanim = ZombieReanim(z);
        if (aReanim == nullptr)
            return;
        float aScale = ZOMBIE_SCALE * mZoom;
        float aSX = z.mLeft ? aScale : -aScale;   // the zombie art faces left
        aReanim->OverrideScale(aSX, aScale);
        aReanim->SetPosition(ScreenX(z.mX) - ZOMBIE_FEET_X * aSX, ScreenY(z.mY) - ZOMBIE_FEET_Y * aScale);
        if (z.mHypno)
            aReanim->mColorOverride = Color(128, 64, 192, 255);
        else if (z.mFrozen > 0 || z.mSlow > 0)
            aReanim->mColorOverride = Color(120, 170, 255);
        else
            aReanim->mColorOverride = Color::White;
        aReanim->Draw(g);
    }
    void DrawShotsAndBooms(Graphics* g)
    {
        static const Color kLook[10] = { Color(90, 220, 60), Color(120, 200, 255), Color(200, 120, 230), Color(70, 170, 50), Color(170, 170, 170),
                                         Color(255, 230, 60), Color(250, 220, 90), Color(60, 150, 50), Color(150, 210, 240), Color(255, 245, 160) };
        for (const StreetShot& s : mShots)
        {
            int aSize = std::max(2, static_cast<int>((s.mLook == 7 || s.mLook == 8 ? 12.0f : s.mLook == 3 ? 10.0f : 6.0f) * mZoom));
            g->SetColor(kLook[std::clamp(s.mLook, 0, 9)]);
            g->FillRect(static_cast<int>(ScreenX(s.mX)) - aSize / 2, static_cast<int>(ScreenY(s.mY)) - aSize / 2, aSize, aSize);
        }
        for (const std::array<int, 4>& b : mBooms)
        {
            int aLeft = std::abs(b[3]);
            g->SetColor(Color(255, 150 + aLeft * 3, 40, std::min(220, aLeft * 8)));
            if (b[3] < 0)   // jalapeno: a row of fire
                g->FillRect(static_cast<int>(ScreenX(b[0] - b[2])), static_cast<int>(ScreenY(b[1] - TILE)), static_cast<int>(b[2] * 2 * mZoom), static_cast<int>(TILE * mZoom));
            else
                g->FillRect(static_cast<int>(ScreenX(b[0] - b[2])), static_cast<int>(ScreenY(b[1] - b[2])), static_cast<int>(b[2] * 2 * mZoom), static_cast<int>(b[2] * 2 * mZoom));
        }
    }
    StreetZombie* ZombieAt(int theX, int theY)
    {
        for (StreetZombie& z : mZombies)
        {
            if (z.mDying > 0)
                continue;
            float aX = ScreenX(z.mX), aY = ScreenY(z.mY), s = std::max(mZoom, 0.6f);
            if (std::fabs(theX - aX) < 20.0f * s && theY > aY - 70.0f * s && theY < aY + 6.0f)
                return &z;
        }
        return nullptr;
    }
    // DELETE or SELL clicked on a zombie: true if it was used
    bool ZombieClick(int theX, int theY)
    {
        if (mTool != TOOL_DELETE && mTool != TOOL_SELL)
            return false;
        StreetZombie* z = ZombieAt(theX, theY);
        if (z == nullptr)
            return false;
        if (!z->mHypno)
        {
            if (mTool == TOOL_SELL)
            {
                Say("Only hypnotized zombies can be sold! Feed it a Hypno-shroom.");
                return true;
            }
            Say(std::format("The {} is gone.", ZombieName(z->mKind)));   // DELETE takes an enemy away for nothing
        }
        else if (mTool == TOOL_SELL)
        {
            int aCoins = PetCoins(z->mKind);
            mApp->mPlayerInfo->mCoins += aCoins;
            mApp->mPlayerInfo->SaveDetails();
            mApp->PlayFoley(FoleyType::FOLEY_COIN);
            Say(std::format("Sold the hypnotized {} for ${}!", ZombieName(z->mKind), aCoins * 10));
        }
        else
        {
            mPets[z->mKind]++;
            mPickPet = z->mKind;
            SavePets();
            mApp->PlaySample(SOUND_MINDCONTROLLED);
            Say(std::format("You picked up the hypnotized {}! Put it back with PETS.", ZombieName(z->mKind)));
        }
        FreeZombie(*z);
        int aId = z->mId;
        mZombies.erase(std::remove_if(mZombies.begin(), mZombies.end(), [aId](const StreetZombie& o) { return o.mId == aId; }), mZombies.end());
        mDirty = true;
        return true;
    }

    // ---- Widget
    void Update() override
    {
        Widget::Update();
        mCounter++;
        if (mMessageTime > 0)
            mMessageTime--;
        if (mOnMap)
        {
            SyncDaves();
            for (StreetDave& aDave : mDaves)
                UpdateDave(aDave);
            for (size_t k = 0; k < mZombies.size(); k++)   // v2.59
                UpdateZombie(mZombies[k]);
            UpdatePlantsFighting();
            UpdateShots();
            UpdateLive();   // v2.50
            if (mCounter % 100 == 0)
                UpdateGrowth();   // v2.53
            if (mDirty && ++mSaveTimer >= 1500)   // autosave every 15 seconds of changes
            {
                mSaveTimer = 0;
                SaveStreet();
            }
        }
        MarkDirty();
    }

    static void DrawPath(Graphics* g, int x, int y, int theSize)
    {
        g->SetColor(Color(90, 87, 82));
        g->FillRect(x, y, theSize, theSize);
        if (theSize < 12)
            return;
        g->SetColor(Color(160, 157, 150));
        int aStone = theSize / 3;
        for (int r = 0; r < 3; r++)
            for (int c = 0; c < 3; c++)
                g->FillRect(x + c * aStone + 1 + (r % 2) * aStone / 3, y + r * aStone + 1,
                    std::max(1, aStone - 2 - (c == 2 ? (r % 2) * aStone / 3 : 0)), std::max(1, aStone - 2));
    }

    void DrawTile(Graphics* g, int theCol, int theRow, int x, int y, int theSize)
    {
        switch (mGround[theCol][theRow])
        {
        case SG_GRASS:
        case SG_HOUSE:
        case SG_TENT:
        case SG_WORK:
        case SG_CAVE:
        case SG_SHOP:
            g->SetColor((theCol + theRow) % 2 ? Color(78, 150, 48) : Color(70, 140, 42));
            g->FillRect(x, y, theSize, theSize);
            break;
        case SG_DIRT:
            g->SetColor((theCol + theRow) % 2 ? Color(120, 85, 50) : Color(112, 78, 45));
            g->FillRect(x, y, theSize, theSize);
            break;
        case SG_PATH:
            DrawPath(g, x, y, theSize);
            break;
        case SG_ROAD:   // v2.55: the line runs the way the road goes
        {
            auto aRoad = [&](int c, int r) { return c >= 0 && c < STREET_W && r >= 0 && r < STREET_H && mGround[c][r] == SG_ROAD; };
            bool aAcross = aRoad(theCol - 1, theRow) || aRoad(theCol + 1, theRow);
            bool aDown = aRoad(theCol, theRow - 1) || aRoad(theCol, theRow + 1);
            DrawRoad(g, x, y, theSize, aAcross && !aDown, aDown && !aAcross);
            break;
        }
        case SG_FARM:   // v2.53
            DrawFarm(g, x, y, theSize, IsWatered(theCol, theRow));
            break;
        case SG_WATER:  // v2.53
            DrawWater(g, x, y, theSize, mCounter + theCol * 13 + theRow * 7);
            break;
        }
    }

    void DrawMap(Graphics* g)
    {
        Rect v = ViewRect();
        Graphics aG(*g);
        aG.ClipRect(v);
        aG.SetColor(Color(40, 70, 30));
        aG.FillRect(v);
        int aFirstCol = std::max(0, static_cast<int>(mCamX / TILE)), aFirstRow = std::max(0, static_cast<int>(mCamY / TILE));
        int aLastCol = std::min(STREET_W - 1, static_cast<int>((mCamX + v.mWidth / mZoom) / TILE));
        int aLastRow = std::min(STREET_H - 1, static_cast<int>((mCamY + v.mHeight / mZoom) / TILE));
        int aSize = static_cast<int>(std::ceil(TILE * mZoom)) + 1;
        for (int y = aFirstRow; y <= aLastRow; y++)
            for (int x = aFirstCol; x <= aLastCol; x++)
                DrawTile(&aG, x, y, static_cast<int>(ScreenX(x * TILE)), static_cast<int>(ScreenY(y * TILE)), aSize);
        // houses, plants and Daves, row by row so lower ones are in front
        ReanimatorCache* aCache = mApp->mReanimatorCache.get();
        for (int y = aFirstRow; y <= aLastRow; y++)
        {
            for (int x = aFirstCol; x <= aLastCol; x++)
            {
                int aSX = static_cast<int>(ScreenX(x * TILE)), aSY = static_cast<int>(ScreenY(y * TILE));
                if (mGround[x][y] == SG_HOUSE)
                    DrawHouse(&aG, aSX, aSY, aSize, DaveOutOf(x, y));
                else if (mGround[x][y] == SG_TENT)
                    DrawTent(&aG, aSX, aSY, aSize, DaveOutOf(x, y));   // v2.62
                else if (mGround[x][y] == SG_WORK)
                    DrawWork(&aG, aSX, aSY, aSize, DaveInside(x, y));   // v2.51
                else if (mGround[x][y] == SG_SHOP)
                    DrawShop(&aG, aSX, aSY, aSize, DaveInside(x, y));   // v2.52
                else if (mGround[x][y] == SG_CAVE)
                    DrawCave(&aG, aSX, aSY, aSize, DaveInside(x, y));   // v2.60
                if (mCar[x][y])   // v2.55: a parked car
                    DrawCar(&aG, static_cast<int>(aSX + TILE * mZoom / 2.0f), static_cast<int>(aSY + TILE * mZoom - 6.0f * mZoom),
                        static_cast<int>(TILE * mZoom * 0.85f), mCar[x][y], ((x + y) % 2) == 1);
                auto aLive = mPlant[x][y] >= 0 ? mLive.find(x * STREET_H + y) : mLive.end();
                if (aLive != mLive.end())
                {
                    // v2.50: a moving plant
                    Plant* aPlant = aLive->second.get();
                    float aScale = aPlant->mStreetScale;
                    aPlant->mX = static_cast<int>(aSX + (TILE * mZoom - 80.0f * aScale) / 2.0f);
                    aPlant->mY = static_cast<int>(aSY + TILE * mZoom - 80.0f * aScale - 2.0f * mZoom);
                    Graphics aPG(aG);
                    if (aPlant->BeginDraw(&aPG))
                        aPlant->Draw(&aPG);
                }
                else if (mPlant[x][y] >= 0 && aSize >= 8 && aCache)
                {
                    Graphics aPG(aG);
                    float aScale = TILE * mZoom / 80.0f * 0.95f;
                    aPG.mScaleX = aPG.mScaleY = aScale;
                    aCache->DrawCachedPlant(&aPG, aSX + (TILE * mZoom - 80.0f * aScale) / 2.0f, aSY + TILE * mZoom - 80.0f * aScale - 2.0f * mZoom,
                        static_cast<SeedType>(mPlant[x][y]), DrawVariation::VARIATION_NORMAL);
                }
            }
            for (StreetZombie& z : mZombies)   // v2.59
                if (std::clamp(static_cast<int>((z.mY - 1.0f) / TILE), 0, STREET_H - 1) == y)
                    DrawZombie(&aG, z);
            for (StreetDave& aDave : mDaves)
            {
                if (!aDave.mOut || aDave.mInside > 0 || static_cast<int>((aDave.mY - 1.0f) / TILE) != y)
                    continue;
                if (aDave.mDriving)   // v2.55: just the car, zooming along
                {
                    DrawCar(&aG, static_cast<int>(ScreenX(aDave.mX)), static_cast<int>(ScreenY(aDave.mY)), static_cast<int>(TILE * mZoom * 0.85f),
                        aDave.mCarColor, aDave.mLeft);
                    if (aDave.mCarry >= 0)
                        DrawSmallPlant(&aG, aDave.mCarry, static_cast<int>(ScreenX(aDave.mX) - 14.0f * mZoom), static_cast<int>(ScreenY(aDave.mY) - 60.0f * mZoom), 0.35f * mZoom);
                    continue;
                }
                Reanimation* aReanim = mApp->ReanimationTryToGet(aDave.mReanim);
                if (aReanim == nullptr)
                    continue;
                float aScale = DAVE_SCALE * mZoom;
                float aSX = aDave.mLeft ? -aScale : aScale;
                float aBob = aDave.mWait > 0 ? 0.0f : std::fabs(sinf(mCounter * 0.25f)) * 3.0f * mZoom;
                aReanim->OverrideScale(aSX, aScale);
                float aLunge = aDave.mEvil && aDave.mHitCool > EVIL_HIT_TICKS - 8 ? (aDave.mLeft ? -6.0f : 6.0f) * mZoom : 0.0f;   // v2.62: a punch
                aReanim->SetPosition(ScreenX(aDave.mX) + aLunge - DAVE_FEET_X * aSX, ScreenY(aDave.mY) - aBob - DAVE_FEET_Y * aScale);
                aReanim->mColorOverride = aDave.mEvil ? Color(170, 70, 90) : Color::White;   // v2.62: Evil Dave is dark red
                aReanim->Draw(&aG);
                if (aDave.mCarry >= 0)   // v2.52: the plant he bought, over his head (spot a guess)
                {
                    float aPlantScale = 0.35f * mZoom;
                    DrawSmallPlant(&aG, aDave.mCarry, static_cast<int>(ScreenX(aDave.mX) - 40.0f * aPlantScale),
                        static_cast<int>(ScreenY(aDave.mY) - aBob - 70.0f * mZoom - 80.0f * aPlantScale), aPlantScale);
                }
            }
        }
        DrawShotsAndBooms(&aG);   // v2.59
        {
            // v2.53: what the plant under the mouse sells for
            int aCol, aRow;
            if (!mPanning && TileAt(mMouseX, mMouseY, aCol, aRow) && mPlant[aCol][aRow] >= 0 && (mTool == TOOL_SELL || mGround[aCol][aRow] == SG_FARM))
            {
                std::string aText = std::format("${}", PlantValueCoins(aCol, aRow) * 10);
                if (IsWatered(aCol, aRow))
                    aText += " and growing";
                int aW = 16 + static_cast<int>(aText.size()) * 8;
                int aX = static_cast<int>(ScreenX(aCol * TILE + TILE / 2.0f)), aY = static_cast<int>(ScreenY((aRow + 1) * TILE)) + 4;
                aG.SetColor(Color(0, 0, 0, 170));
                aG.FillRect(aX - aW / 2, aY, aW, 22);
                PvzpDrawString(&aG, aText, aX, aY + 17, FONT_BRIANNETOD16, Color(140, 255, 120), DS_ALIGN_CENTER);
            }
        }
        DrawDaveMoney(&aG);   // v2.51
        if (mBoxing)   // v2.54: the Shift-drag box and what it needs
        {
            int c1, r1, c2, r2;
            BoxRange(c1, r1, c2, r2);
            int aX1 = static_cast<int>(ScreenX(c1 * TILE)), aY1 = static_cast<int>(ScreenY(r1 * TILE));
            int aX2 = static_cast<int>(ScreenX((c2 + 1) * TILE)), aY2 = static_cast<int>(ScreenY((r2 + 1) * TILE));
            bool aEnough = mTool == TOOL_DELETE || mTool == TOOL_SELL || BoxTotal() <= BoxHave();
            aG.SetColor(aEnough ? Color(255, 255, 140, 70) : Color(255, 80, 80, 70));
            aG.FillRect(aX1, aY1, aX2 - aX1, aY2 - aY1);
            aG.SetColor(aEnough ? Color(255, 255, 140, 230) : Color(255, 90, 80, 230));
            aG.DrawRect(aX1, aY1, aX2 - aX1 - 1, aY2 - aY1 - 1);
            aG.DrawRect(aX1 + 1, aY1 + 1, aX2 - aX1 - 3, aY2 - aY1 - 3);
            std::string aText = std::format("{} x {}", c2 - c1 + 1, r2 - r1 + 1);
            if (mTool != TOOL_DELETE && mTool != TOOL_SELL)
                aText += std::format(": needs {}, you have {}", BoxTotal(), BoxHave());
            int aW = 16 + static_cast<int>(aText.size()) * 8;
            aG.SetColor(Color(0, 0, 0, 180));
            aG.FillRect(mMouseX - aW / 2, mMouseY - 44, aW, 24);
            PvzpDrawString(&aG, aText, mMouseX, mMouseY - 26, FONT_BRIANNETOD16, aEnough ? Color(255, 255, 200) : Color(255, 140, 120), DS_ALIGN_CENTER);
        }
        // the tile under the mouse
        int aCol, aRow;
        if (!mPanning && !mBoxing && TileAt(mMouseX, mMouseY, aCol, aRow))
        {
            aG.SetColor(mTool == TOOL_DELETE ? Color(255, 90, 80, 200) : Color(255, 255, 140, 200));
            aG.DrawRect(static_cast<int>(ScreenX(aCol * TILE)), static_cast<int>(ScreenY(aRow * TILE)), aSize - 2, aSize - 2);
        }
    }

    void DrawButton(Graphics* g, const Rect& r, const char* theText, bool theOn = false)
    {
        g->SetColor(theOn ? Color(200, 150, 60) : Over(r) ? Color(170, 115, 60) : Color(130, 85, 40));
        g->FillRect(r);
        g->SetColor(Color(60, 35, 15));
        g->DrawRect(r.mX, r.mY, r.mWidth - 1, r.mHeight - 1);
        PvzpDrawString(g, theText, r.mX + r.mWidth / 2, r.mY + r.mHeight / 2 + 8, FONT_HOUSEOFTERROR16, Color(255, 240, 200), DS_ALIGN_CENTER);
    }

    void DrawSmallPlant(Graphics* g, int theSeed, int x, int y, float theScale)
    {
        ReanimatorCache* aCache = mApp->mReanimatorCache.get();
        if (aCache == nullptr || theSeed < 0)
            return;
        Graphics aPG(*g);
        aPG.mScaleX = aPG.mScaleY = theScale;
        aCache->DrawCachedPlant(&aPG, x, y, static_cast<SeedType>(theSeed), DrawVariation::VARIATION_NORMAL);
    }

    static int SellCoins(int theSeed)   // v2.52: a plant sells for its sun cost in $ (coins are $10)
    {
        return std::max(1, (Plant::GetCost(static_cast<SeedType>(theSeed), SeedType::SEED_NONE) + 5) / 10);
    }

    void DrawPlantPanel(Graphics* g)   // v2.50: the plants picked up
    {
        Rect r = PanelRect();
        g->SetColor(Color(60, 38, 18, 230));
        g->FillRect(r);
        std::vector<int> aSeeds = OwnedSeeds();
        if (aSeeds.empty())
        {
            PvzpDrawString(g, "No plants yet. Pick plants up with DELETE, or open a gift box.", 400, 478, FONT_BRIANNETOD16, Color(255, 240, 200), DS_ALIGN_CENTER);
            return;
        }
        for (int k = 0; k < static_cast<int>(aSeeds.size()) && k < 54; k++)
        {
            Rect c = PickRect(k);
            g->SetColor(aSeeds[k] == mPickSeed ? Color(220, 170, 70) : Over(c) ? Color(130, 90, 45) : Color(95, 65, 30));
            g->FillRect(c);
            DrawSmallPlant(g, aSeeds[k], c.mX + 2, c.mY + 2, 0.4f);
            PvzpDrawString(g, std::format("{}", mBag[aSeeds[k]]), c.mX + c.mWidth - 3, c.mY + c.mHeight - 3, FONT_BRIANNETOD12, Color(255, 255, 160), DS_ALIGN_RIGHT);
        }
        if (mPickSeed >= 0)   // v2.52
        {
            Rect r = SellRect();
            g->SetColor(Over(r) ? Color(90, 170, 70) : Color(60, 130, 45));
            g->FillRect(r);
            g->SetColor(Color(30, 60, 20));
            g->DrawRect(r.mX, r.mY, r.mWidth - 1, r.mHeight - 1);
            PvzpDrawString(g, "SELL", r.mX + r.mWidth / 2, r.mY + 24, FONT_HOUSEOFTERROR16, Color(255, 255, 220), DS_ALIGN_CENTER);
            PvzpDrawString(g, std::format("${}", SellCoins(mPickSeed) * 10), r.mX + r.mWidth / 2, r.mY + 46, FONT_BRIANNETOD12, Color(255, 255, 160), DS_ALIGN_CENTER);
        }
    }

    void DrawToolIcon(Graphics* g, int theTool, int x, int y)
    {
        switch (theTool)
        {
        case TOOL_DELETE:
            g->SetColor(Color(90, 30, 30)); g->FillRect(x, y, 36, 36);
            g->SetColor(Color(255, 90, 80));
            for (int i = 0; i < 24; i++)
            {
                g->FillRect(x + 6 + i, y + 6 + i, 3, 3);
                g->FillRect(x + 27 - i, y + 6 + i, 3, 3);
            }
            break;
        case TOOL_PATH:  DrawPath(g, x, y, 36); break;
        case TOOL_GRASS: g->SetColor(Color(78, 150, 48)); g->FillRect(x, y, 36, 36); break;
        case TOOL_GIFT:  DrawGiftBox(g, x, y, 36); break;
        case TOOL_ZOMBIE_GIFT: DrawGiftBox(g, x, y, 36, true); break;
        case TOOL_PETS:
            g->SetColor(Color(120, 60, 140)); g->FillRect(x, y, 36, 36);
            PvzpDrawString(g, "Z", x + 18, y + 30, FONT_HOUSEOFTERROR28, Color(255, 150, 255), DS_ALIGN_CENTER);
            break;
        case TOOL_PLANTS:
            DrawSmallPlant(g, mPickSeed >= 0 ? mPickSeed : SeedType::SEED_SUNFLOWER, x, y, 0.45f);
            break;
        case TOOL_HOUSE: g->SetColor(Color(78, 150, 48)); g->FillRect(x, y, 36, 36); DrawHouse(g, x, y, 36, false); break;
        case TOOL_TENT:  g->SetColor(Color(78, 150, 48)); g->FillRect(x, y, 36, 36); DrawTent(g, x, y, 36, false); break;
        case TOOL_WORK:  g->SetColor(Color(78, 150, 48)); g->FillRect(x, y, 36, 36); DrawWork(g, x, y, 36, false); break;
        case TOOL_CAVE:  g->SetColor(Color(78, 150, 48)); g->FillRect(x, y, 36, 36); DrawCave(g, x, y, 36, false); break;
        case TOOL_SHOP:  g->SetColor(Color(78, 150, 48)); g->FillRect(x, y, 36, 36); DrawShop(g, x, y, 36, false); break;
        case TOOL_FARM:  DrawFarm(g, x, y, 36, false); break;
        case TOOL_ROAD:  DrawRoad(g, x, y, 36, true, false); break;
        case TOOL_CAR:   g->SetColor(Color(62, 62, 68)); g->FillRect(x, y, 36, 36); DrawCar(g, x + 18, y + 30, 34, 3, false); break;
        case TOOL_WATER: DrawWater(g, x, y, 36, mCounter); break;
        case TOOL_SELL:
            g->SetColor(Color(40, 100, 40)); g->FillRect(x, y, 36, 36);
            PvzpDrawString(g, "$", x + 18, y + 30, FONT_HOUSEOFTERROR28, Color(140, 255, 120), DS_ALIGN_CENTER);
            break;
        }
    }

    void Draw(Graphics* g) override
    {
        g->SetColor(Color(30, 50, 25));
        g->FillRect(0, 0, mWidth, mHeight);
        if (!mOnMap)
        {
            DrawList(g);
            return;
        }
        DrawMap(g);
        // top bar
        g->SetColor(Color(70, 45, 20));
        g->FillRect(0, 0, 800, 44);
        PvzpDrawString(g, mName, 16, 30, FONT_HOUSEOFTERROR20, Color(255, 235, 140), DS_ALIGN_LEFT);
        PvzpDrawString(g, std::format("${}", mApp->mPlayerInfo->mCoins * 10), 420, 30, FONT_HOUSEOFTERROR20, Color(255, 255, 160), DS_ALIGN_CENTER);
        DrawButton(g, ShopRect(), "SHOP");
        DrawButton(g, BackRect(), "BACK");
        // toolbar
        g->SetColor(Color(70, 45, 20));
        g->FillRect(0, 514, 800, 86);
        static const char* kNames[NUM_TOOLS] = { "DELETE", "SELL", "PATH", "ROAD", "CAR", "GRASS", "FARM", "WATER", "GIFT BOX", "HOUSE", "TENT", "WORK", "CAVE", "SHOP", "PLANTS", "ZOMBIE BOX", "PETS" };
        DrawButton(g, ToolLeftRect(), "<", false);   // v2.55
        DrawButton(g, ToolRightRect(), ">", false);
        for (int i = mToolScroll; i < NUM_TOOLS && i < mToolScroll + kToolsShown; i++)
        {
            Rect r = ToolRect(i);
            g->SetColor(mTool == i ? Color(200, 150, 60) : Over(r) ? Color(150, 100, 50) : Color(110, 75, 35));
            g->FillRect(r);
            g->SetColor(Color(50, 30, 10));
            g->DrawRect(r.mX, r.mY, r.mWidth - 1, r.mHeight - 1);
            DrawToolIcon(g, i, r.mX + (r.mWidth - 36) / 2, r.mY + 6);
            PvzpDrawString(g, kNames[i], r.mX + r.mWidth / 2, r.mY + 56, FONT_BRIANNETOD12, Color(255, 240, 200), DS_ALIGN_CENTER);
            if (i != TOOL_DELETE && i != TOOL_SELL)
                PvzpDrawString(g, std::format("x{}", Count(i)), r.mX + r.mWidth / 2, r.mY + 70, FONT_BRIANNETOD12,
                    Count(i) > 0 ? Color(255, 255, 160) : Color(255, 120, 100), DS_ALIGN_CENTER);
        }
        if (mTool == TOOL_PLANTS)
            DrawPlantPanel(g);
        else if (mTool == TOOL_PETS)
            DrawPetPanel(g);   // v2.60
        DrawButton(g, ZoomInRect(), "+");
        DrawButton(g, ZoomOutRect(), "-");
        PvzpDrawString(g, "Right-drag or arrows: move", 743, 572, FONT_BRIANNETOD12, Color(220, 210, 180), DS_ALIGN_CENTER);
        PvzpDrawString(g, "Wheel: zoom / tools", 743, 588, FONT_BRIANNETOD12, Color(220, 210, 180), DS_ALIGN_CENTER);
        DrawDavePanel(g);   // v2.58
        if (mMessageTime > 0)
        {
            int aAlpha = std::min(255, mMessageTime * 6);
            g->SetColor(Color(0, 0, 0, aAlpha * 2 / 3));
            g->FillRect(150, 50, 500, 34);
            PvzpDrawString(g, mMessage, 400, 73, FONT_BRIANNETOD16, Color(255, 255, 220, aAlpha), DS_ALIGN_CENTER);
        }
    }

    // ---- v2.60: the PETS panel: every hypno zombie you have, pick one to put down, or sell one
    static Rect PetRect(int k)      { return Rect(18 + (k % 13) * 52, 398 + (k / 13) * 56, 50, 54); }
    void DrawPetPanel(Graphics* g)
    {
        Rect p = PanelRect();
        g->SetColor(Color(40, 25, 50, 235));
        g->FillRect(p);
        g->SetColor(Color(150, 90, 170));
        g->DrawRect(p.mX, p.mY, p.mWidth - 1, p.mHeight - 1);
        if (mPets.empty())
        {
            PvzpDrawString(g, "No pet zombies yet! Let a zombie eat a Hypno-shroom, then pick it up with DELETE.", 400, 460,
                FONT_BRIANNETOD16, Color(255, 220, 255), DS_ALIGN_CENTER);
            return;
        }
        ReanimatorCache* aCache = mApp->mReanimatorCache.get();
        int k = 0;
        std::string aHover;
        for (const auto& [aType, aCount] : mPets)
        {
            if (k >= 26)
                break;
            Rect c = PetRect(k++);
            g->SetColor(aType == mPickPet ? Color(200, 120, 220) : Over(c) ? Color(110, 70, 130) : Color(70, 45, 85));
            g->FillRect(c);
            if (aCache)
            {
                Graphics aZG(*g);
                aZG.mScaleX = aZG.mScaleY = 0.28f;   // the picture's size and spot are guesses
                aZG.SetColorizeImages(true);
                aZG.SetColor(Color(128, 64, 192, 255));
                aCache->DrawCachedZombie(&aZG, c.mX - 6.0f, c.mY - 4.0f, static_cast<ZombieType>(aType));
            }
            PvzpDrawString(g, std::format("{}", aCount), c.mX + c.mWidth - 3, c.mY + c.mHeight - 3, FONT_BRIANNETOD12, Color(255, 255, 160), DS_ALIGN_RIGHT);
            if (Over(c))
                aHover = std::format("{} (sells for ${})", ZombieName(aType), PetCoins(aType) * 10);
        }
        if (aHover.empty() && mPickPet >= 0)
            aHover = std::format("Picked: {} (sells for ${})", ZombieName(mPickPet), PetCoins(mPickPet) * 10);
        PvzpDrawString(g, aHover, 360, 510, FONT_BRIANNETOD12, Color(255, 230, 255), DS_ALIGN_CENTER);
        DrawButton(g, SellRect(), "SELL");
    }
    bool PetPanelClick(int x, int y)
    {
        if (!PanelRect().Contains(x, y))
            return false;
        if (SellRect().Contains(x, y) && mPickPet >= 0 && mPets.count(mPickPet))
        {
            int aCoins = PetCoins(mPickPet);
            mApp->mPlayerInfo->mCoins += aCoins;
            mApp->mPlayerInfo->SaveDetails();
            mApp->PlayFoley(FoleyType::FOLEY_COIN);
            Say(std::format("Sold a hypnotized {} for ${}!", ZombieName(mPickPet), aCoins * 10));
            if (--mPets[mPickPet] <= 0)
            {
                mPets.erase(mPickPet);
                mPickPet = mPets.empty() ? -1 : mPets.begin()->first;
            }
            SavePets();
            return true;
        }
        int k = 0;
        for (const auto& [aType, aCount] : mPets)
        {
            if (k >= 26)
                break;
            if (PetRect(k++).Contains(x, y))
            {
                mPickPet = aType;
                mApp->PlaySample(SOUND_TAP);
            }
        }
        return true;
    }

    // ---- v2.58: click a Dave (or his house) to see his name and stats
    static Rect DavePanelRect()     { return Rect(170, 110, 460, 330); }
    static Rect DaveNameRect()      { return Rect(190, 124, 300, 38); }
    static Rect DaveRenameRect()    { return Rect(500, 124, 110, 38); }
    static Rect DaveTakeRect()      { return Rect(190, 388, 200, 40); }
    static Rect DaveCloseRect()     { return Rect(470, 388, 140, 40); }
    StreetDave* PanelDave()
    {
        for (StreetDave& aDave : mDaves)
            if (aDave.mHouseX * STREET_H + aDave.mHouseY == mPanelHouse)
                return &aDave;
        return nullptr;
    }
    void OpenDavePanel(const StreetDave& theDave)
    {
        mPanelHouse = theDave.mHouseX * STREET_H + theDave.mHouseY;
        mNamingDave = false;
        mApp->PlaySample(SOUND_TAP);
    }
    void DrawDavePanel(Graphics* g)
    {
        StreetDave* aDave = PanelDave();
        if (aDave == nullptr)
        {
            mPanelHouse = -1;
            return;
        }
        Rect r = DavePanelRect();
        g->SetColor(Color(0, 0, 0, 200));
        g->FillRect(r.mX - 4, r.mY - 4, r.mWidth + 8, r.mHeight + 8);
        g->SetColor(Color(90, 60, 30));
        g->FillRect(r);
        Rect n = DaveNameRect();
        g->SetColor(mNamingDave ? Color(30, 20, 10) : Color(70, 45, 20));
        g->FillRect(n);
        std::string aName = mNamingDave ? mRenameText + (((mListBlink++ / 30) % 2 == 0) ? "_" : " ") : aDave->mName;
        PvzpDrawString(g, aName, n.mX + 10, n.mY + 28, FONT_HOUSEOFTERROR20, Color(255, 235, 140), DS_ALIGN_LEFT);
        DrawButton(g, DaveRenameRect(), mNamingDave ? "OK" : "NAME");
        int y = 190;
        auto aLine = [&](const std::string& theLabel, const std::string& theValue, const Color& theColor) {
            PvzpDrawString(g, theLabel, 196, y, FONT_BRIANNETOD16, Color(230, 220, 200), DS_ALIGN_LEFT);
            PvzpDrawString(g, theValue, 600, y, FONT_BRIANNETOD16, theColor, DS_ALIGN_RIGHT);
            y += 24;
        };
        aLine("Money now", std::format("${}", aDave->mMoney), Color(140, 255, 120));
        aLine("Total money earned", std::format("${}", aDave->mEarned), Color(140, 255, 120));
        aLine("Plants planted", std::format("{}", aDave->mPlanted), Color(255, 255, 160));
        std::string aDoing = aDave->mCarry >= 0 ? std::format("Carrying a {}", Plant::GetNameString(static_cast<SeedType>(aDave->mCarry), SeedType::SEED_NONE)) :
            aDave->mWant >= 0 ? std::format("Saving for a {} (${})", Plant::GetNameString(static_cast<SeedType>(aDave->mWant), SeedType::SEED_NONE), Price(aDave->mWant)) : "Taking it easy";
        if (aDave->mFighting)
            aDoing = "Fighting zombies!";
        else if (aDave->mInside > 0)
            aDoing += aDave->mErrand == ERRAND_SHOP ? ", shopping" : IsGround(aDave->mCol, aDave->mRow, SG_CAVE) ? ", mining" : ", at work";
        else if (!aDave->mOut)
            aDoing += ", at home";
        else if (aDave->mDriving)
            aDoing += ", driving";
        aLine("Now", aDoing, Color(255, 255, 255));
        PvzpDrawString(g, "What he planted:", 196, y + 4, FONT_BRIANNETOD16, Color(230, 220, 200), DS_ALIGN_LEFT);
        if (aDave->mKinds.empty())
            PvzpDrawString(g, "nothing yet", 600, y + 4, FONT_BRIANNETOD16, Color(200, 200, 200), DS_ALIGN_RIGHT);
        int k = 0;
        for (const auto& [aSeed, aCount] : aDave->mKinds)
        {
            if (k >= 22)
                break;
            int aX = 190 + (k % 11) * 38, aY = y + 12 + (k / 11) * 40;
            DrawSmallPlant(g, aSeed, aX, aY, 0.4f);
            PvzpDrawString(g, std::format("{}", aCount), aX + 34, aY + 36, FONT_BRIANNETOD12, Color(255, 255, 160), DS_ALIGN_RIGHT);
            k++;
        }
        if (aDave->mCarry >= 0)
            DrawButton(g, DaveTakeRect(), "TAKE HIS PLANT");
        DrawButton(g, DaveCloseRect(), "CLOSE");
    }
    // true if the click was the panel's
    bool DavePanelClick(int x, int y)
    {
        StreetDave* aDave = PanelDave();
        if (aDave == nullptr)
            return false;
        if (DaveRenameRect().Contains(x, y) || (!mNamingDave && DaveNameRect().Contains(x, y)))
        {
            if (mNamingDave)
                FinishDaveName();
            else
            {
                mNamingDave = true;
                mRenameText = aDave->mName;
            }
            mApp->PlaySample(SOUND_TAP);
            return true;
        }
        if (aDave->mCarry >= 0 && DaveTakeRect().Contains(x, y))
        {
            mApp->PlaySample(Rand(2) ? SOUND_NEWSPAPER_RARRGH : SOUND_NEWSPAPER_RARRGH2);   // v2.52's grab, now a button
            Say(std::format("You took {}'s {}! He's not happy.", aDave->mName, Plant::GetNameString(static_cast<SeedType>(aDave->mCarry), SeedType::SEED_NONE)));
            mBag[aDave->mCarry]++;
            SaveBag();
            aDave->mCarry = -1;
            aDave->mErrand = ERRAND_NONE;
            aDave->mWait = 100;
            mDirty = true;
            return true;
        }
        if (DaveCloseRect().Contains(x, y) || !DavePanelRect().Contains(x, y))
        {
            if (mNamingDave)
                FinishDaveName();
            mPanelHouse = -1;
            mApp->PlaySample(SOUND_TAP);
            return DavePanelRect().Contains(x, y) || true;
        }
        return true;
    }
    void FinishDaveName()
    {
        mNamingDave = false;
        std::string aNew = mRenameText;
        while (!aNew.empty() && aNew.back() == ' ')
            aNew.pop_back();
        while (!aNew.empty() && aNew.front() == ' ')
            aNew.erase(aNew.begin());
        if (StreetDave* aDave = PanelDave(); aDave && !aNew.empty())
        {
            aDave->mName = aNew;
            mDirty = true;
        }
    }

    void DrawList(Graphics* g)
    {
        PvzpDrawString(g, "CRAZY DAVE'S STREET", 400, 70, FONT_HOUSEOFTERROR28, Color(255, 220, 120), DS_ALIGN_CENTER);
        PvzpDrawString(g, "Build a street! Buy paths, grass, gift boxes and houses in Crazy Dave's shop.", 400, 96,
            FONT_BRIANNETOD12, Color(220, 230, 200), DS_ALIGN_CENTER);
        DrawButton(g, NewRect(), "+ NEW STREET");
        for (int i = 0; i < kRows && mScroll + i < static_cast<int>(mSaves.size()); i++)
        {
            DrawButton(g, RowRect(i), mSaves[mScroll + i].c_str());
            DrawButton(g, RowRename(i), "NAME");   // v2.57
            DrawButton(g, RowDelete(i), "X");
        }
        if (mSaves.empty())
            PvzpDrawString(g, "No streets yet.", 400, 200, FONT_BRIANNETOD16, Color(220, 230, 200), DS_ALIGN_CENTER);
        if (mScroll > 0)
            DrawButton(g, ScrollUpRect(), "UP");
        if (mScroll + kRows < static_cast<int>(mSaves.size()))
            DrawButton(g, ScrollDownRect(), "DOWN");
        DrawButton(g, ListBackRect(), "BACK");
        if (mRenaming >= 0 && mRenaming < static_cast<int>(mSaves.size()))   // v2.57: type a new name
        {
            g->SetColor(Color(0, 0, 0, 160));
            g->FillRect(0, 0, 800, 600);
            g->SetColor(Color(90, 60, 30));
            g->FillRect(200, 200, 400, 180);
            PvzpDrawString(g, "Rename street", 400, 236, FONT_HOUSEOFTERROR20, Color(255, 235, 140), DS_ALIGN_CENTER);
            g->SetColor(Color(30, 20, 10));
            g->FillRect(230, 254, 340, 40);
            bool aCursor = (mListBlink++ / 30) % 2 == 0;
            PvzpDrawString(g, mRenameText + (aCursor ? "_" : " "), 400, 282, FONT_BRIANNETOD16, Color(255, 255, 255), DS_ALIGN_CENTER);
            PvzpDrawString(g, "Type a name, then press Enter", 400, 312, FONT_BRIANNETOD12, Color(220, 210, 180), DS_ALIGN_CENTER);
            DrawButton(g, YesRect(), "OK");
            DrawButton(g, NoRect(), "CANCEL");
        }
        if (mConfirmDelete >= 0 && mConfirmDelete < static_cast<int>(mSaves.size()))
        {
            g->SetColor(Color(0, 0, 0, 160));
            g->FillRect(0, 0, 800, 600);
            g->SetColor(Color(90, 60, 30));
            g->FillRect(220, 220, 360, 160);
            PvzpDrawString(g, "Are you sure?", 400, 260, FONT_HOUSEOFTERROR20, Color(255, 235, 140), DS_ALIGN_CENTER);
            PvzpDrawString(g, std::format("Delete \"{}\" for good?", mSaves[mConfirmDelete]), 400, 292, FONT_BRIANNETOD16, Color(255, 255, 255), DS_ALIGN_CENTER);
            DrawButton(g, YesRect(), "YES");
            DrawButton(g, NoRect(), "NO");
        }
    }

    void MouseMove(int x, int y) override
    {
        mMouseX = x;
        mMouseY = y;
    }

    void MouseDrag(int x, int y) override
    {
        mMouseX = x;
        mMouseY = y;
        if (!mOnMap)
            return;
        if (mPanning)
        {
            mCamX -= (x - mPanX) / mZoom;
            mCamY -= (y - mPanY) / mZoom;
            mPanX = x;
            mPanY = y;
            ClampCamera();
            return;
        }
        int aCol, aRow;
        if (mBoxing)
        {
            // v2.54: the box follows the mouse (to the map's edge, even outside the view)
            Rect v = ViewRect();
            float aWX = mCamX + (std::clamp(x, v.mX, v.mX + v.mWidth - 1) - v.mX) / mZoom;
            float aWY = mCamY + (std::clamp(y, v.mY, v.mY + v.mHeight - 1) - v.mY) / mZoom;
            mLastCol = std::clamp(static_cast<int>(aWX / TILE), 0, STREET_W - 1);
            mLastRow = std::clamp(static_cast<int>(aWY / TILE), 0, STREET_H - 1);
            return;
        }
        if (mPainting && TileAt(x, y, aCol, aRow) && (aCol != mLastCol || aRow != mLastRow))
        {
            mLastCol = aCol;
            mLastRow = aRow;
            UseTool(aCol, aRow, true);
        }
    }

    void MouseUp(int x, int y, int theBtnNum, int theClickCount) override
    {
        (void)x; (void)y; (void)theBtnNum; (void)theClickCount;
        if (mBoxing && theBtnNum == 0)
        {
            mBoxing = false;
            FillBox();   // v2.54
        }
        mPainting = false;
        mPanning = false;
    }

    void MouseWheel(int theDelta) override
    {
        if (mOnMap && theDelta != 0 && mMouseY >= 514)
        {
            ScrollTools(theDelta > 0 ? -1 : 1);   // v2.55: the wheel over the bar scrolls the tools
            return;
        }
        if (mOnMap && theDelta != 0)
            ZoomAt(theDelta > 0 ? 1.15f : 1.0f / 1.15f, mMouseX, mMouseY);
    }

    void MouseDown(int x, int y, int theBtnNum, int theClickCount) override
    {
        (void)theClickCount;
        mMouseX = x;
        mMouseY = y;
        if (!mOnMap)
        {
            if (theBtnNum == 0)
                ListClick(x, y);
            return;
        }
        if (theBtnNum == 0 && mPanelHouse >= 0 && DavePanelClick(x, y))
            return;   // v2.58
        if (theBtnNum != 0)
        {
            mPanning = true;   // right or middle button: move the map
            mPanX = x;
            mPanY = y;
            return;
        }
        if (BackRect().Contains(x, y))
        {
            mApp->PlaySample(SOUND_TAP);
            LeaveStreet();
            return;
        }
        if (ShopRect().Contains(x, y))
        {
            OpenShop();
            return;
        }
        if (ZoomInRect().Contains(x, y) || ZoomOutRect().Contains(x, y))
        {
            Rect v = ViewRect();
            ZoomAt(ZoomInRect().Contains(x, y) ? 1.25f : 0.8f, v.mX + v.mWidth / 2, v.mY + v.mHeight / 2);
            mApp->PlaySample(SOUND_TAP);
            return;
        }
        if (mTool == TOOL_PETS && PetPanelClick(x, y))   // v2.60
            return;
        if (mTool == TOOL_PLANTS && PanelRect().Contains(x, y))   // v2.50: pick a plant
        {
            if (SellRect().Contains(x, y) && mPickSeed >= 0 && mBag[mPickSeed] > 0)
            {
                int aCoins = SellCoins(mPickSeed);   // v2.52: sell one
                mApp->mPlayerInfo->mCoins += aCoins;
                mBag[mPickSeed]--;
                SaveBag();
                mApp->mPlayerInfo->SaveDetails();
                mApp->PlayFoley(FoleyType::FOLEY_COIN);
                Say(std::format("Sold a {} for ${}!", Plant::GetNameString(static_cast<SeedType>(mPickSeed), SeedType::SEED_NONE), aCoins * 10));
                PickFirstSeed();
                return;
            }
            std::vector<int> aSeeds = OwnedSeeds();
            for (int k = 0; k < static_cast<int>(aSeeds.size()) && k < 54; k++)
                if (PickRect(k).Contains(x, y))
                {
                    mPickSeed = aSeeds[k];
                    mApp->PlaySample(SOUND_TAP);
                }
            return;
        }
        if (ToolLeftRect().Contains(x, y) || ToolRightRect().Contains(x, y))
        {
            ScrollTools(ToolLeftRect().Contains(x, y) ? -1 : 1);   // v2.55
            mApp->PlaySample(SOUND_TAP);
            return;
        }
        for (int i = 0; i < NUM_TOOLS; i++)
            if (ToolRect(i).Contains(x, y))
            {
                mTool = i;
                mApp->PlaySample(SOUND_TAP);
                if (i == TOOL_PLANTS)
                    PickFirstSeed();
                else if (i != TOOL_DELETE && i != TOOL_SELL && Count(i) <= 0)
                    Say("You don't have any! Buy some in Crazy Dave's shop.");
                return;
            }
        if (ZombieClick(x, y))   // v2.59: pick up or sell a hypno zombie
            return;
        for (StreetDave& aDave : mDaves)   // v2.58: click a Dave to see his name and stats (taking his plant is a button there)
            if (MouseOnDave(aDave, x, y))
            {
                OpenDavePanel(aDave);
                return;
            }
        {
            int aHouseCol, aHouseRow;   // v2.58: or click his house with anything but DELETE
            if (mTool != TOOL_DELETE && TileAt(x, y, aHouseCol, aHouseRow) && IsHome(aHouseCol, aHouseRow))
                for (StreetDave& aDave : mDaves)
                    if (aDave.mHouseX == aHouseCol && aDave.mHouseY == aHouseRow)
                    {
                        OpenDavePanel(aDave);
                        return;
                    }
        }
        int aCol, aRow;
        if (TileAt(x, y, aCol, aRow))
        {
            mLastCol = aCol;
            mLastRow = aRow;
            if (BoxTool() && mApp->mWidgetManager->mKeyDown[KeyCode::KEYCODE_SHIFT])
            {
                mBoxing = true;   // v2.54: Shift held: drag out a box, it fills when you let go
                mBoxCol = aCol;
                mBoxRow = aRow;
                return;
            }
            mPainting = true;
            UseTool(aCol, aRow, false);
        }
    }

    // v2.57: rename a street save (the file in pvz15_streets)
    void FinishRename()
    {
        if (mRenaming < 0 || mRenaming >= static_cast<int>(mSaves.size()))
        {
            mRenaming = -1;
            return;
        }
        std::string aNew = mRenameText;
        while (!aNew.empty() && aNew.back() == ' ')
            aNew.pop_back();
        while (!aNew.empty() && aNew.front() == ' ')
            aNew.erase(aNew.begin());
        const std::string& aOld = mSaves[mRenaming];
        if (aNew.empty() || aNew == aOld)
        {
            mRenaming = -1;
            return;
        }
        for (const std::string& aSave : mSaves)
            if (aSave == aNew)
            {
                mApp->PlaySample(SOUND_BUZZER);   // taken: keep typing
                return;
            }
        std::error_code aErr;
        std::filesystem::rename(ToPath(StreetsFolder() + "/" + aOld + ".txt"), ToPath(StreetsFolder() + "/" + aNew + ".txt"), aErr);
        if (aErr)
        {
            mApp->PlaySample(SOUND_BUZZER);
            return;
        }
        InvalidateFileCache();
        mApp->PlaySample(SOUND_TAP);
        mRenaming = -1;
        mSaves = ListStreets();
    }

    void ListClick(int x, int y)
    {
        if (mRenaming >= 0)   // v2.57
        {
            if (YesRect().Contains(x, y))
                FinishRename();
            else if (NoRect().Contains(x, y))
            {
                mApp->PlaySample(SOUND_TAP);
                mRenaming = -1;
            }
            return;
        }
        if (mConfirmDelete >= 0)
        {
            if (YesRect().Contains(x, y) && mConfirmDelete < static_cast<int>(mSaves.size()))
            {
                EraseDiskFile(ToPath(StreetsFolder() + "/" + mSaves[mConfirmDelete] + ".txt"));
                mApp->PlayFoley(FoleyType::FOLEY_USE_SHOVEL);
                mSaves = ListStreets();
                mScroll = std::clamp(mScroll, 0, std::max(0, static_cast<int>(mSaves.size()) - kRows));
                mConfirmDelete = -1;
            }
            else if (NoRect().Contains(x, y))
            {
                mApp->PlaySample(SOUND_TAP);
                mConfirmDelete = -1;
            }
            return;
        }
        if (NewRect().Contains(x, y))
        {
            OpenStreet(FreeName(), true);
            return;
        }
        if (ListBackRect().Contains(x, y))
        {
            mApp->PlaySample(SOUND_TAP);
            Street_Close(mApp);
            return;
        }
        if (ScrollUpRect().Contains(x, y) && mScroll > 0)
        {
            mScroll--;
            return;
        }
        if (ScrollDownRect().Contains(x, y) && mScroll + kRows < static_cast<int>(mSaves.size()))
        {
            mScroll++;
            return;
        }
        for (int i = 0; i < kRows && mScroll + i < static_cast<int>(mSaves.size()); i++)
        {
            if (RowRename(i).Contains(x, y))   // v2.57
            {
                mApp->PlaySample(SOUND_TAP);
                mRenaming = mScroll + i;
                mRenameText = mSaves[mRenaming];
                return;
            }
            if (RowDelete(i).Contains(x, y))
            {
                mApp->PlaySample(SOUND_TAP);
                mConfirmDelete = mScroll + i;
                return;
            }
            if (RowRect(i).Contains(x, y))
            {
                OpenStreet(mSaves[mScroll + i], false);
                return;
            }
        }
    }

    void OpenShop()
    {
        mApp->PlaySample(SOUND_TAP);
        SaveStreet();
        StoreScreen* aStore = mApp->ShowStoreScreen();
        aStore->mPage = STORE_PAGE_STREET;   // open on the street page
        aStore->WaitForResult(true);
        mApp->mMusic->MakeSureMusicIsPlaying(MusicTune::MUSIC_TUNE_ZEN_GARDEN);   // v2.60
        mApp->mWidgetManager->SetFocus(this);
    }

    void KeyChar(char theChar) override   // v2.57: typing a street's new name (v2.58: or a Dave's)
    {
        if (mOnMap ? !mNamingDave : mRenaming < 0)
            return;
        bool aOk = (theChar >= 'a' && theChar <= 'z') || (theChar >= 'A' && theChar <= 'Z') || (theChar >= '0' && theChar <= '9') ||
            theChar == ' ' || theChar == '-' || theChar == '_' || theChar == '!' || theChar == '\'' || theChar == '&';
        if (aOk && mRenameText.size() < 24)
            mRenameText += theChar;
    }

    void KeyDown(KeyCode theKey) override
    {
        if (mOnMap && mNamingDave)   // v2.58: naming a Dave
        {
            if (theKey == KeyCode::KEYCODE_BACK && !mRenameText.empty())
                mRenameText.pop_back();
            else if (theKey == KeyCode::KEYCODE_RETURN)
                FinishDaveName();
            else if (theKey == KeyCode::KEYCODE_ESCAPE)
                mNamingDave = false;
            return;
        }
        if (mOnMap && mPanelHouse >= 0 && theKey == KeyCode::KEYCODE_ESCAPE)
        {
            mPanelHouse = -1;   // v2.58
            return;
        }
        if (mRenaming >= 0 && !mOnMap)   // v2.57
        {
            if (theKey == KeyCode::KEYCODE_BACK && !mRenameText.empty())
                mRenameText.pop_back();
            else if (theKey == KeyCode::KEYCODE_RETURN)
                FinishRename();
            else if (theKey == KeyCode::KEYCODE_ESCAPE)
                mRenaming = -1;
            return;
        }
        if (theKey == KeyCode::KEYCODE_ESCAPE)
        {
            if (mOnMap)
                LeaveStreet();
            else if (mConfirmDelete >= 0)
                mConfirmDelete = -1;
            else
                Street_Close(mApp);
            return;
        }
        if (!mOnMap)
            return;
        float aStep = 60.0f / mZoom;
        if (theKey == KeyCode::KEYCODE_LEFT || theKey == static_cast<KeyCode>('A'))
            mCamX -= aStep;
        else if (theKey == KeyCode::KEYCODE_RIGHT || theKey == static_cast<KeyCode>('D'))
            mCamX += aStep;
        else if (theKey == KeyCode::KEYCODE_UP || theKey == static_cast<KeyCode>('W'))
            mCamY -= aStep;
        else if (theKey == KeyCode::KEYCODE_DOWN || theKey == static_cast<KeyCode>('S'))
            mCamY += aStep;
        else if (theKey == KeyCode::KEYCODE_ADD || theKey == KeyCode::KEYCODE_PRIOR)
            ZoomAt(1.25f, 400, 279);
        else if (theKey == KeyCode::KEYCODE_SUBTRACT || theKey == KeyCode::KEYCODE_NEXT)
            ZoomAt(0.8f, 400, 279);
        ClampCamera();
    }
};

static StreetWidget* gStreet = nullptr;

bool Street_IsOpen()
{
    return gStreet != nullptr;
}

void Street_Open(LawnApp* theApp)
{
    if (gStreet)
        return;
    gStreet = new StreetWidget(theApp);
    gStreet->Resize(0, 0, BOARD_WIDTH, BOARD_HEIGHT);
    theApp->mWidgetManager->AddWidget(gStreet);
    theApp->mWidgetManager->BringToFront(gStreet);
    theApp->mWidgetManager->SetFocus(gStreet);
}

void Street_Close(LawnApp* theApp)
{
    if (gStreet == nullptr)
        return;
    if (gStreet->mOnMap)
        gStreet->LeaveStreet();
    gStreet->KillDaves();
    StreetWidget* aStreet = gStreet;
    gStreet = nullptr;
    theApp->mWidgetManager->RemoveWidget(aStreet);
    theApp->SafeDeleteWidget(aStreet);
    Cheats_FocusMoreMenu(theApp);
}
