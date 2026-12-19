#pragma once
// PvZ 1.5 (v2.48): Crazy Dave's Street, on the More menu. A big grass map (saved in
// <save folder>/userdata/pvz15_streets/<name>.txt) you can zoom and move around, built with things
// bought in Crazy Dave's Twiddydinkies (the shop's STREET page): stone paths, grass, gift boxes (a random
// plant when placed) and houses (a Crazy Dave lives in each and walks the paths joined to it). You
// start with a delete tool. No zombies: it's just for building.

#include "../ConstEnums.h"

class LawnApp;
namespace Sexy { class Graphics; }

void            Street_Open(LawnApp* theApp);        // from the More menu
void            Street_Close(LawnApp* theApp);       // saves first
bool            Street_IsOpen();

// The shop's STREET page (StoreScreen.cpp)
bool            Street_IsStoreItem(StoreItem theItem);
void            Street_FullUnlock(uint32_t* thePurchases);   // v2.54/2.55: 999 of everything (ApplyFullUnlockMod)
int             Street_StoreCost(StoreItem theItem);
void            Street_StoreBought(LawnApp* theApp, StoreItem theItem);
const char*     Street_StoreDaveText(StoreItem theItem);
void            Street_DrawStoreIcon(Sexy::Graphics* g, StoreItem theItem, int x, int y);
