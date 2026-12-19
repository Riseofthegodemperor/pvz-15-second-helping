/*
 * Copyright (C) 2026 Zhou Qiankang <wszqkzqk@qq.com>
 *
 * SPDX-License-Identifier: LGPL-3.0-or-later
 *
 * This file is part of PvZ-Portable.
 *
 * PvZ-Portable is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * PvZ-Portable is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with PvZ-Portable. If not, see <https://www.gnu.org/licenses/>.
 */

#include <format>
#include <memory>
#include "../Board.h"
#include "../Plant.h"
#include "../Zombie.h"
#include "GameButton.h"
#include "../SeedPacket.h"
#include "../../LawnApp.h"
#include "AlmanacDialog.h"
#include "../../Resources.h"
#include "../System/Music.h"
#include "../../GameConstants.h"
#include "../System/PlayerInfo.h"
#include "../System/PoolEffect.h"
#include "../System/ReanimationLawn.h"
#include "../../PvzpLib/PvzpStringFile.h"
#include "../Families.h"
#include "../Cheats.h"

// ---- PvZ 1.5: Sky zombies in the Almanac (they're normal zombie types wearing extra gear) ----
struct ModAlmanacZombie
{
    int         mKind;          // 1 cloak, 2 imp attacker (SkyCity_DrawAlmanacExtras)
    ZombieType  mBaseType;
    int         mX, mY;
    int         mBeatenNeeded;  // Extra Levels beaten before it shows
    const char* mName;
    const char* mDescription;
};
static const ModAlmanacZombie gModAlmanacZombies[] = {
    { 1, ZombieType::ZOMBIE_NORMAL, 277, 486, 1, "Cloak Zombie",
      "Cloak Zombie hides his jetpack under a heavy cloak.{SHORTLINE}"
      "{KEYWORD}Toughness: {STAT}medium{SHORTLINE}"
      "{KEYWORD}Special: {STAT}Magnet-shrooms can't take his jetpack until the cloak is broken{SHORTLINE}"
      "{KEYWORD}First seen: {STAT}Sky 2{SHORTLINE}{FLAVOR}"
      "He says it's not a cape, it's a cloak. Capes are for show. Cloaks are for business." },
    { 3, ZombieType::ZOMBIE_NORMAL, 107, 486, 2, "Imp Carrier",
      "Imp Carriers are flying cannons. They hover up top where zombies come in and fire imps onto the back of your deck.{SHORTLINE}"
      "{KEYWORD}Toughness: {STAT}high{SHORTLINE}"
      "{KEYWORD}Special: {STAT}fires 3 imps onto your last two tiles in any lane; the imps walk right, eating plants from behind{SHORTLINE}"
      "{KEYWORD}First seen: {STAT}Sky 3{SHORTLINE}{FLAVOR}"
      "The imps love it. They line up for another go. Every single time." },
    { 2, ZombieType::ZOMBIE_IMP, 362, 486, 2, "Imp Attacker",
      "Imp Attackers fly little gold ships with a cannon in the nose.{SHORTLINE}"
      "{KEYWORD}Toughness: {STAT}low{SHORTLINE}"
      "{KEYWORD}Special: {STAT}stops to shoot your airship six times, right over your plants, then flies on{SHORTLINE}"
      "{KEYWORD}Weakness: {STAT}Spinapple bats his shots right back at him{SHORTLINE}"
      "{KEYWORD}First seen: {STAT}Sky 3{SHORTLINE}{FLAVOR}"
      "He built the ship himself. He is very proud of it. Please do not mention that it's a bucket with a cannon taped on." },
};
static int gAlmanacModZombie = 0;   // which one is selected (0 = a normal entry)

static const ModAlmanacZombie* ModAlmanacEntry(int theKind)
{
    for (const ModAlmanacZombie& aEntry : gModAlmanacZombies)
        if (aEntry.mKind == theKind)
            return &aEntry;
    return nullptr;
}

static bool ModAlmanacShown(LawnApp* theApp, const ModAlmanacZombie& theEntry)
{
    return Cheats_ExtraLevelsBeaten(theApp) >= theEntry.mBeatenNeeded;
}

static int ModAlmanacHitTest(LawnApp* theApp, int x, int y)
{
    for (const ModAlmanacZombie& aEntry : gModAlmanacZombies)
        if (ModAlmanacShown(theApp, aEntry) && Rect(aEntry.mX, aEntry.mY, 76, 76).Contains(x, y))
            return aEntry.mKind;
    return 0;
}
#include "widget/WidgetManager.h"

bool gZombieDefeated[NUM_ZOMBIE_TYPES] = { false };

// PvZ 1.5: the plant pages. Page 1 is the original almanac, page 2 has the new plants.
static int gAlmanacPlantPage = 0;
static const int ALMANAC_NUM_PLANT_PAGES = 2;
static Rect AlmanacArrowRect()
{
	return Rect(66, 34, 44, 28);   // next to the Imitater, left of the title
}
// PvZ 1.5: swaps the Flower Pot between normal and its Great Wall skin
static Rect AlmanacSkinArrowRect()
{
	return Rect(674, 112, 66, 28);
}

// PvZ 1.5: a description too long for its card scrolls, with a scroll bar on the right
// (mouse wheel, or click/drag the bar). It goes back to the top when you pick another entry.
static const int ALMANAC_SCROLL_STEP = 18;   // about one line per wheel notch
static int gAlmanacScroll = 0;
static int gAlmanacScrollMax = 0;            // 0 = the text fits, no bar
static int gAlmanacScrollKey = -1;           // which entry the scroll belongs to
static bool gAlmanacScrollDragging = false;
static Rect gAlmanacScrollTrack;

static void AlmanacScrollToMouse(int y)
{
	if (gAlmanacScrollMax <= 0 || gAlmanacScrollTrack.mHeight <= 0)
		return;
	float aFrac = static_cast<float>(y - gAlmanacScrollTrack.mY) / gAlmanacScrollTrack.mHeight;
	gAlmanacScroll = std::clamp(static_cast<int>(aFrac * gAlmanacScrollMax + 0.5f), 0, gAlmanacScrollMax);
}

static void AlmanacDrawScrollingText(Graphics* g, const std::string& theText, const Rect& theRect, int theKey)
{
	if (theKey != gAlmanacScrollKey)
	{
		gAlmanacScrollKey = theKey;
		gAlmanacScroll = 0;
		gAlmanacScrollDragging = false;
	}

	const Color aInk(40, 50, 90);
	std::string aText(PvzpStringTranslate(theText));
	int aHeight = PvzpDrawStringWrappedHelper(g, aText, theRect, Sexy::FONT_BRIANNETOD12, aInk, DS_ALIGN_LEFT, false);
	if (aHeight <= theRect.mHeight)
	{
		gAlmanacScrollMax = 0;
		gAlmanacScroll = 0;
		PvzpDrawStringWrappedHelper(g, aText, theRect, Sexy::FONT_BRIANNETOD12, aInk, DS_ALIGN_LEFT, true);
		return;
	}

	// too long: narrower text to make room for the bar, clipped to the card
	Rect aTextRect(theRect.mX, theRect.mY, theRect.mWidth - 12, theRect.mHeight);
	aHeight = PvzpDrawStringWrappedHelper(g, aText, aTextRect, Sexy::FONT_BRIANNETOD12, aInk, DS_ALIGN_LEFT, false);
	gAlmanacScrollMax = std::max(0, aHeight - theRect.mHeight + 6);
	gAlmanacScroll = std::clamp(gAlmanacScroll, 0, gAlmanacScrollMax);

	Graphics aClipG(*g);
	aClipG.SetClipRect(theRect.mX - 4, theRect.mY - 2, theRect.mWidth + 4, theRect.mHeight + 4);
	PvzpDrawStringWrappedHelper(&aClipG, aText, Rect(aTextRect.mX, aTextRect.mY - gAlmanacScroll, aTextRect.mWidth, aTextRect.mHeight),
		Sexy::FONT_BRIANNETOD12, aInk, DS_ALIGN_LEFT, true);

	gAlmanacScrollTrack = Rect(theRect.mX + theRect.mWidth - 7, theRect.mY, 6, theRect.mHeight);
	int aThumbH = std::max(20, gAlmanacScrollTrack.mHeight * theRect.mHeight / (aHeight + 6));
	int aThumbY = gAlmanacScrollTrack.mY + (gAlmanacScrollTrack.mHeight - aThumbH) * gAlmanacScroll / gAlmanacScrollMax;
	g->SetColor(Color(40, 50, 90, 50));
	g->FillRect(gAlmanacScrollTrack);
	g->SetColor(Color(40, 50, 90, 190));
	g->FillRect(gAlmanacScrollTrack.mX, aThumbY, gAlmanacScrollTrack.mWidth, aThumbH);
}
static int AlmanacPageOf(SeedType theSeedType)
{
	return Family_IsNewPlant(theSeedType) ? 1 : 0;
}
static bool AlmanacListsSeed(SeedType theSeedType)
{
	return theSeedType < NUM_ALMANAC_SEEDS || Family_IsNewPlant(theSeedType);
}

AlmanacDialog::AlmanacDialog(LawnApp* theApp) : LawnDialog(theApp, DIALOG_ALMANAC, true, theApp->GetString("ALMANAC_HEADER", "Almanac"), "", "", BUTTONS_NONE)
{
	gAlmanacPlantPage = 0;
	mApp = (LawnApp*)gSexyAppBase;
	mOpenPage = ALMANAC_PAGE_INDEX;
	mSelectedSeed = SEED_PEASHOOTER;
	mSelectedZombie = ZOMBIE_NORMAL;
	gAlmanacModZombie = 0;
	mDrawStandardBack = false;
	mLoadedResourceNames.push_back("DelayLoad_Almanac");
	LawnDialog::Resize(0, 0, BOARD_WIDTH, BOARD_HEIGHT);

	for (std::string& resource : mLoadedResourceNames)
		PvzpLoadResources(resource.c_str());

	mCloseButton = std::make_unique<GameButton>(AlmanacDialog::ALMANAC_BUTTON_CLOSE);
	mCloseButton->SetLabel("[CLOSE_BUTTON]");
	mCloseButton->mButtonImage = Sexy::IMAGE_ALMANAC_CLOSEBUTTON;
	mCloseButton->mOverImage = Sexy::IMAGE_ALMANAC_CLOSEBUTTONHIGHLIGHT;
	mCloseButton->mDownImage = nullptr;
	mCloseButton->SetFont(Sexy::FONT_BRIANNETOD12);
	Color aColor = Color(42, 42, 90);
	mCloseButton->SetLabelColor(aColor);
	mCloseButton->SetLabelHiliteColor(aColor);
	mCloseButton->Resize(676, 567, 89, 26);
	mCloseButton->mParentWidget = this;
	mCloseButton->mTextOffsetX = -8;
	mCloseButton->mTextOffsetY = 1;

	mIndexButton = std::make_unique<GameButton>(AlmanacDialog::ALMANAC_BUTTON_INDEX);
	mIndexButton->SetLabel("[ALMANAC_INDEX]");
	mIndexButton->mButtonImage = Sexy::IMAGE_ALMANAC_INDEXBUTTON;
	mIndexButton->mOverImage = Sexy::IMAGE_ALMANAC_INDEXBUTTONHIGHLIGHT;
	mIndexButton->mDownImage = nullptr;
	mIndexButton->SetFont(Sexy::FONT_BRIANNETOD12);
	mIndexButton->SetLabelColor(aColor);
	mIndexButton->SetLabelHiliteColor(aColor);
	mIndexButton->Resize(32, 567, 164, 26);
	mIndexButton->mParentWidget = this;
	mIndexButton->mTextOffsetX = 8;
	mIndexButton->mTextOffsetY = 1;

	mPlantButton = std::make_unique<GameButton>(AlmanacDialog::ALMANAC_BUTTON_PLANT);
	mPlantButton->SetLabel("[VIEW_PLANTS]");
	mPlantButton->mButtonImage = Sexy::IMAGE_SEEDCHOOSER_BUTTON;
	mPlantButton->mOverImage = nullptr;
	mPlantButton->mDownImage = nullptr;
	mPlantButton->mDisabledImage = Sexy::IMAGE_SEEDCHOOSER_BUTTON_DISABLED;
	mPlantButton->mOverOverlayImage = Sexy::IMAGE_SEEDCHOOSER_BUTTON_GLOW;
	mPlantButton->SetFont(Sexy::FONT_DWARVENTODCRAFT18YELLOW);
	mPlantButton->SetLabelColor(Color::White);
	mPlantButton->SetLabelHiliteColor(Color::White);
	mPlantButton->Resize(130, 345, 156, 42);
	mPlantButton->mTextOffsetY = -1;
	mPlantButton->mParentWidget = this;

	mZombieButton = std::make_unique<GameButton>(AlmanacDialog::ALMANAC_BUTTON_ZOMBIE);
	mZombieButton->SetLabel("[VIEW_ZOMBIES]");
	mZombieButton->Resize(487, 345, 210, 48);
	mZombieButton->mDrawStoneButton = true;
	mZombieButton->mParentWidget = this;

	SetPage(ALMANAC_PAGE_INDEX);
	if (!mApp->mBoard || !mApp->mBoard->mPaused)
		mApp->mMusic->MakeSureMusicIsPlaying(MUSIC_TUNE_CHOOSE_YOUR_SEEDS);
}

AlmanacDialog::~AlmanacDialog()
{
	ClearPlantsAndZombies();
}

void AlmanacDialog::ClearPlantsAndZombies()
{
	if (mPlant)
	{
		mPlant->Die();
		mPlant.reset();
	}
	if (mZombie)
	{
		mZombie->DieNoLoot();
		mZombie.reset();
	}
	for (std::unique_ptr<Zombie>& aZombie : mZombiePerfTest)
	{
		if (aZombie)
		{
			aZombie->DieNoLoot();
			aZombie.reset();
		}
	}
}

void AlmanacDialog::RemovedFromManager(WidgetManager* theWidgetManager)
{
	LawnDialog::RemovedFromManager(theWidgetManager);
	ClearPlantsAndZombies();
}

void AlmanacDialog::SetupPlant()
{
	ClearPlantsAndZombies();

	float aPosX = ALMANAC_PLANT_POSITION_X;
	float aPosY = ALMANAC_PLANT_POSITION_Y;
	if (mSelectedSeed == SEED_TALLNUT)				aPosY += 18;
	else if (mSelectedSeed == SEED_COBCANNON)		aPosX -= 40;
	else if (mSelectedSeed == SEED_FLOWERPOT)		aPosY -= 20;
	else if (mSelectedSeed == SEED_INSTANT_COFFEE)	aPosY += 20;
	else if (mSelectedSeed == SEED_GRAVEBUSTER)		aPosY += 55;

	mPlant = std::make_unique<Plant>();
	mPlant->mBoard = nullptr;
	mPlant->mIsOnBoard = false;
	mPlant->PlantInitialize(0, 0, mSelectedSeed, SEED_NONE);
	mPlant->mX = aPosX;
	mPlant->mY = aPosY;
}

void AlmanacDialog::SetupZombie()
{
	ClearPlantsAndZombies();

	mZombie = std::make_unique<Zombie>();
	mZombie->mBoard = nullptr;
	mZombie->ZombieInitialize(0, mSelectedZombie, false, nullptr, Zombie::ZOMBIE_WAVE_UI);
	mZombie->mPosX = ALMANAC_ZOMBIE_POSITION_X;
	mZombie->mPosY = ALMANAC_ZOMBIE_POSITION_Y;
}

void AlmanacDialog::SetPage(AlmanacPage thePage)
{
	mOpenPage = thePage;
	ClearPlantsAndZombies();

	if (mOpenPage == AlmanacPage::ALMANAC_PAGE_INDEX)
	{
		mPlant = std::make_unique<Plant>();
		mPlant->mBoard = nullptr;
		mPlant->mIsOnBoard = false;
		mPlant->PlantInitialize(0, 0, SeedType::SEED_SUNFLOWER, SeedType::SEED_NONE);
		mPlant->mX = ALMANAC_INDEXPLANT_POSITION_X;
		mPlant->mY = ALMANAC_INDEXPLANT_POSITION_Y;

		mZombie = std::make_unique<Zombie>();
		mZombie->mBoard = nullptr;
		mZombie->ZombieInitialize(0, ZombieType::ZOMBIE_NORMAL, false, nullptr, Zombie::ZOMBIE_WAVE_UI);
		mZombie->mPosX = ALMANAC_INDEXZOMBIE_POSITION_X;
		mZombie->mPosY = ALMANAC_INDEXZOMBIE_POSITION_Y;

		mIndexButton->mBtnNoDraw = true;
		mPlantButton->mBtnNoDraw = false;
		mZombieButton->mBtnNoDraw = false;
	}
	else
	{
		if (mOpenPage == AlmanacPage::ALMANAC_PAGE_PLANTS)
			SetupPlant();
		else if (mOpenPage == AlmanacPage::ALMANAC_PAGE_ZOMBIES)
			SetupZombie();
		else return;

		mIndexButton->mBtnNoDraw = false;
		mPlantButton->mBtnNoDraw = true;
		mZombieButton->mBtnNoDraw = true;
	}
}

void AlmanacDialog::ShowPlant(SeedType theSeedType)
{
	mSelectedSeed = theSeedType;
	SetPage(ALMANAC_PAGE_PLANTS);
}

void AlmanacDialog::ShowZombie(ZombieType theZombieType)
{
	mSelectedZombie = theZombieType;
	gAlmanacModZombie = 0;
	SetPage(ALMANAC_PAGE_ZOMBIES);
}

void AlmanacDialog::Update()
{
	if (Cheats_PotSkinHint(mApp, true, 1))
	{
		// PvZ 1.5: first time in the Almanac after winning the Great Wall pot
		mApp->DoDialog(20104, true, "NEW SKIN!", "Look at the Flower Pot!", "[DIALOG_BUTTON_OK]", Dialog::BUTTONS_FOOTER);
	}
	else if (Cheats_SnowPeaSkinHint(mApp, true, 1))
	{
		// PvZ 1.5 (v2.26): first time in the Almanac after winning the ice Snow Pea
		mApp->DoDialog(20104, true, "NEW SKIN!", "Look at the Snow Pea!", "[DIALOG_BUTTON_OK]", Dialog::BUTTONS_FOOTER);
	}
	mCloseButton->Update();
	mIndexButton->Update();
	mPlantButton->Update();
	mZombieButton->Update();
	if (mPlant) mPlant->Update();
	if (mZombie) mZombie->Update();
	for (const std::unique_ptr<Zombie>& aZombie : mZombiePerfTest)
	{
		if (aZombie)
		{
			aZombie->Update();
		}
	}

	int aMouseX = mApp->mWidgetManager->mLastMouseX;
	int aMouseY = mApp->mWidgetManager->mLastMouseY;
	if (SeedHitTest(aMouseX, aMouseY) != SeedType::SEED_NONE || ZombieHitTest(aMouseX, aMouseY) != ZombieType::ZOMBIE_INVALID ||
		(mOpenPage == AlmanacPage::ALMANAC_PAGE_ZOMBIES && mMouseVisible && ModAlmanacHitTest(mApp, aMouseX, aMouseY) != 0) ||
		mCloseButton->IsMouseOver() || mIndexButton->IsMouseOver() || mPlantButton->IsMouseOver() || mZombieButton->IsMouseOver())
	{
		mApp->SetCursor(CURSOR_HAND);
	}
	else
	{
		mApp->SetCursor(CURSOR_POINTER);
	}

	mApp->mPoolEffect->PoolEffectUpdate();
	MarkDirty();
}

ZombieType AlmanacDialog::GetZombieType(int theIndex)
{
	return theIndex < NUM_ZOMBIE_TYPES ? (ZombieType)theIndex : ZOMBIE_INVALID;
}

void AlmanacDialog::DrawIndex(Graphics* g)
{
	g->DrawImage(Sexy::IMAGE_ALMANAC_INDEXBACK, 0, 0);
	PvzpDrawString(g, "[SUBURBAN_ALMANAC_INDEX]", BOARD_WIDTH / 2, 60, Sexy::FONT_HOUSEOFTERROR28, Color(220, 220, 220), DrawStringJustification::DS_ALIGN_CENTER);

	if (mPlant)
	{
		Graphics aPlantGraphics = Graphics(*g);
		mPlant->BeginDraw(&aPlantGraphics);
		mPlant->Draw(&aPlantGraphics);
	}
	if (mZombie)
	{
		Graphics aZombieGraphics = Graphics(*g);
		mZombie->BeginDraw(&aZombieGraphics);
		mZombie->Draw(&aZombieGraphics);
	}
}

void AlmanacDialog::DrawPlants(Graphics* g)
{
	g->DrawImage(Sexy::IMAGE_ALMANAC_PLANTBACK, 0, 0);
	PvzpDrawString(g, "[SUBURBAN_ALMANAC_PLANTS]", BOARD_WIDTH / 2, 48, Sexy::FONT_HOUSEOFTERROR20, Color(213, 159, 43), DrawStringJustification::DS_ALIGN_CENTER);

	SeedType aSeedMouseOn = SeedHitTest(mApp->mWidgetManager->mLastMouseX, mApp->mWidgetManager->mLastMouseY);

	// PvZ 1.5: arrow to the page of new plants
	{
		Rect aArrow = AlmanacArrowRect();
		bool aOver = aArrow.Contains(mApp->mWidgetManager->mLastMouseX, mApp->mWidgetManager->mLastMouseY);
		g->SetColor(aOver ? Color(120, 95, 50) : Color(90, 70, 40));
		g->FillRect(aArrow);
		g->SetColor(Color(230, 200, 110));
		g->DrawRect(aArrow.mX, aArrow.mY, aArrow.mWidth - 1, aArrow.mHeight - 1);
		bool aLeft = gAlmanacPlantPage == ALMANAC_NUM_PLANT_PAGES - 1;
		int aCX = aArrow.mX + aArrow.mWidth / 2;
		int aCY = aArrow.mY + aArrow.mHeight / 2;
		g->SetColor(aOver ? Color(255, 245, 140) : Color(255, 225, 80));
		for (int i = 0; i <= 8; i++)
		{
			int aHalf = 8 - i;
			int aColX = aLeft ? aCX + 5 - i : aCX - 5 + i;
			g->FillRect(aColX, aCY - aHalf, 1, aHalf * 2 + 1);
		}
		g->FillRect(aLeft ? aCX + 5 : aCX - 13, aCY - 3, 9, 7);
		PvzpDrawString(g, std::format("{}/{}", gAlmanacPlantPage + 1, ALMANAC_NUM_PLANT_PAGES), aArrow.mX + aArrow.mWidth + 6, aArrow.mY + 19,
			Sexy::FONT_BRIANNETOD12, Color(255, 240, 160), DS_ALIGN_LEFT);
		if (gAlmanacPlantPage == 1)
			PvzpDrawString(g, "NEW IN PvZ 1.5", 230, 80, Sexy::FONT_BRIANNETOD16, Color(255, 230, 120), DS_ALIGN_CENTER);
	}

	for (SeedType aSeedType = SeedType::SEED_PEASHOOTER; aSeedType < NUM_SEEDS_IN_CHOOSER; aSeedType = (SeedType)(aSeedType + 1))
	{
		if (!AlmanacListsSeed(aSeedType) || AlmanacPageOf(aSeedType) != gAlmanacPlantPage)
			continue;
		int aPosX, aPosY;
		GetSeedPosition(aSeedType, aPosX, aPosY);
		if (mApp->HasSeedType(aSeedType))
		{
			if (aSeedType == SeedType::SEED_IMITATER)
			{
				if (aSeedType == aSeedMouseOn)
					g->DrawImage(Sexy::IMAGE_ALMANAC_IMITATER, aPosX, aPosY);
				g->DrawImage(Sexy::IMAGE_ALMANAC_IMITATER, aPosX, aPosY);
			}
			else
			{
				DrawSeedPacket(g, aPosX, aPosY, aSeedType, SeedType::SEED_NONE, 0, 255, true, false);
				if (aSeedType == aSeedMouseOn)
					g->DrawImage(Sexy::IMAGE_SEEDPACKETFLASH, aPosX, aPosY);
			}
		}
	}

	if (mSelectedSeed == SeedType::SEED_LILYPAD || mSelectedSeed == SeedType::SEED_TANGLEKELP ||
		mSelectedSeed == SeedType::SEED_CATTAIL || mSelectedSeed == SeedType::SEED_SEASHROOM)
	{
		bool aNight = mSelectedSeed == SeedType::SEED_SEASHROOM;
		g->DrawImage(aNight ? Sexy::IMAGE_ALMANAC_GROUNDNIGHTPOOL : Sexy::IMAGE_ALMANAC_GROUNDPOOL, 521, 107);

		if (mApp->Is3DAccelerated())
		{
			g->SetClipRect(475, 0, 397, 500);
			g->mTransY -= 145;
			mApp->mPoolEffect->PoolEffectDraw(g, aNight);
			g->mTransY += 145;
			g->ClearClipRect();
		}
	}
	else
	{
		g->DrawImage(
			Plant::IsNocturnal(mSelectedSeed) || mSelectedSeed == SeedType::SEED_GRAVEBUSTER || mSelectedSeed == SeedType::SEED_PLANTERN ? Sexy::IMAGE_ALMANAC_GROUNDNIGHT :
			mSelectedSeed == SeedType::SEED_FLOWERPOT ? Sexy::IMAGE_ALMANAC_GROUNDROOF : Sexy::IMAGE_ALMANAC_GROUNDDAY,
			521, 107
		);
	}

	if (mPlant)
	{
		Graphics aPlantGraphics = Graphics(*g);
		mPlant->BeginDraw(&aPlantGraphics);
		mPlant->Draw(&aPlantGraphics);
	}

	bool aSnowPeaSkin = mSelectedSeed == SeedType::SEED_SNOWPEA && Cheats_SnowPeaSkinUnlocked(mApp);   // PvZ 1.5 (v2.26)
	if ((mSelectedSeed == SeedType::SEED_FLOWERPOT && Cheats_PotSkinUnlocked(mApp)) || aSnowPeaSkin)
	{
		// PvZ 1.5: the skin arrow
		Rect aArrow = AlmanacSkinArrowRect();
		bool aOver = aArrow.Contains(mApp->mWidgetManager->mLastMouseX, mApp->mWidgetManager->mLastMouseY);
		g->SetColor(aOver ? Color(120, 95, 50) : Color(90, 70, 40));
		g->FillRect(aArrow);
		g->SetColor(Color(230, 200, 110));
		g->DrawRect(aArrow.mX, aArrow.mY, aArrow.mWidth - 1, aArrow.mHeight - 1);
		int aCY = aArrow.mY + aArrow.mHeight / 2;
		for (int i = 0; i <= 8; i++)
			g->FillRect(aArrow.mX + aArrow.mWidth - 16 + i, aCY - (8 - i), 1, (8 - i) * 2 + 1);
		PvzpDrawString(g, (aSnowPeaSkin ? Cheats_SnowPeaSkinOn(mApp) : Cheats_PotSkinOn(mApp)) ? "SKIN" : "NORMAL", aArrow.mX + 25, aArrow.mY + 19, Sexy::FONT_BRIANNETOD12, Color(255, 235, 170), DS_ALIGN_CENTER);
	}

	g->DrawImage(Sexy::IMAGE_ALMANAC_PLANTCARD, 459, 86);
	const PlantDefinition& aPlantDef = GetPlantDefinition(mSelectedSeed);
	std::string aName = Plant::GetNameString(mSelectedSeed, SEED_NONE);
	std::string aDescriptionName = std::format("[{}_DESCRIPTION]", aPlantDef.mPlantName);
	if (Family_IsNewPlant(mSelectedSeed))
	{
		aDescriptionName = Family_AlmanacDescription(mSelectedSeed);   // PvZ 1.5 plants have no string-table entry
	}
	else if (const char* aPlantFood = PlantFood_AlmanacText(mSelectedSeed))
	{
		// PvZ 1.5: a Plant Food line before the flavor text
		std::string aText(PvzpStringTranslate(aDescriptionName));
		std::string aLine = std::string("\n{KEYWORD}Plant Food:{STAT} ") + aPlantFood;
		size_t aFlavor = aText.find("{FLAVOR}");
		if (aFlavor != std::string::npos)
		{
			// right after the last stat line, keeping the gap before the flavor text
			while (aFlavor > 0 && (aText[aFlavor - 1] == '\n' || aText[aFlavor - 1] == '\r' || aText[aFlavor - 1] == ' '))
				aFlavor--;
			aText.insert(aFlavor, aLine);
		}
		else
			aText += aLine;
		aDescriptionName = aText;
	}
	PvzpDrawString(g, aName, 617, 288, Sexy::FONT_DWARVENTODCRAFT18YELLOW, Color::White, DS_ALIGN_CENTER);
	AlmanacDrawScrollingText(g, aDescriptionName, Rect(485, 309, 258, 207), static_cast<int>(mSelectedSeed));   // PvZ 1.5: long ones scroll

	if (mSelectedSeed != SeedType::SEED_IMITATER)
	{
		std::string aCostStr = PvzpReplaceString(std::format("{{KEYWORD}}{{COST}}:{{STAT}} {}", aPlantDef.mSeedCost), "{COST}", "[COST]");
		PvzpDrawStringWrapped(g, aCostStr, Rect(485, 520, 134, 50), Sexy::FONT_BRIANNETOD12, Color::White, DS_ALIGN_LEFT);

		std::string aRechargeStr = PvzpReplaceString(
			"{KEYWORD}{WAIT_TIME}: {STAT}{WAIT_TIME_LENGTH}",
			"{WAIT_TIME_LENGTH}",
			aPlantDef.mRefreshTime == 750 ? "[WAIT_TIME_SHORT]" : aPlantDef.mRefreshTime == 3000 ? "[WAIT_TIME_LONG]" : "[WAIT_TIME_VERY_LONG]"
		);
		aRechargeStr = PvzpReplaceString(aRechargeStr, "{WAIT_TIME}", "[WAIT_TIME]");
		PvzpDrawStringWrapped(g, aRechargeStr, Rect(600, 520, 139, 50), Sexy::FONT_BRIANNETOD12, Color(40, 50, 90), DS_ALIGN_RIGHT);
	}
}

void AlmanacDialog::DrawZombies(Graphics* g)
{
	g->DrawImage(Sexy::IMAGE_ALMANAC_ZOMBIEBACK, 0, 0);
	PvzpDrawString(g, "[SUBURBAN_ALMANAC_ZOMBIES]", BOARD_WIDTH / 2, 54, Sexy::FONT_DWARVENTODCRAFT24, Color(0, 196, 0), DS_ALIGN_CENTER);

	ZombieType aZombieMouseOn = ZombieHitTest(mApp->mWidgetManager->mLastMouseX, mApp->mWidgetManager->mLastMouseY);
	for (int i = 0; i < NUM_ALMANAC_ZOMBIES; i++)
	{
		ZombieType aZombieType = GetZombieType(i);
		int aPosX, aPosY;
		GetZombiePosition(aZombieType, aPosX, aPosY);
		if (aZombieType != ZombieType::ZOMBIE_INVALID)
		{
			if (!ZombieIsShown(aZombieType))
				g->DrawImage(Sexy::IMAGE_ALMANAC_ZOMBIEBLANK, aPosX, aPosY);
			else
			{
				g->DrawImage(Sexy::IMAGE_ALMANAC_ZOMBIEWINDOW, aPosX, aPosY);
				if (aZombieType == aZombieMouseOn)
				{
					g->SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
					g->SetColor(Color(255, 255, 255, 48));
					g->SetColorizeImages(true);
					g->DrawImage(Sexy::IMAGE_ALMANAC_ZOMBIEWINDOW, aPosX, aPosY);
					g->SetDrawMode(Graphics::DRAWMODE_NORMAL);
					g->SetColorizeImages(false);
				}

				ZombieType aZombieTypeToDraw = aZombieType;
				Graphics aZombieGraphics = Graphics(*g);
				aZombieGraphics.SetClipRect(aPosX + 2, aPosY + 2, 72, 72);
				aZombieGraphics.Translate(aPosX + 1, aPosY - 6);
				aZombieGraphics.mScaleX = 0.5f;
				aZombieGraphics.mScaleY = 0.5f;
				switch (aZombieType)
				{
				case ZombieType::ZOMBIE_POLEVAULTER:
					aZombieGraphics.TranslateF(2, -3);
					aZombieTypeToDraw = ZombieType::ZOMBIE_CACHED_POLEVAULTER_WITH_POLE;		break;
				case ZombieType::ZOMBIE_FLAG:			aZombieGraphics.TranslateF(2, 10);	break;
				case ZombieType::ZOMBIE_TRAFFIC_CONE:	aZombieGraphics.TranslateF(0, 12);	break;
				case ZombieType::ZOMBIE_PAIL:			aZombieGraphics.TranslateF(0, 9);		break;
				case ZombieType::ZOMBIE_FOOTBALL:		aZombieGraphics.TranslateF(-15, -1);	break;
				case ZombieType::ZOMBIE_ZAMBONI:		aZombieGraphics.TranslateF(0, 3);		break;
				case ZombieType::ZOMBIE_DOLPHIN_RIDER:	aZombieGraphics.TranslateF(-2, -10);	break;
				case ZombieType::ZOMBIE_POGO:			aZombieGraphics.TranslateF(0, -3);	break;
				case ZombieType::ZOMBIE_GARGANTUAR:		aZombieGraphics.TranslateF(15, 17);	break;
				case ZombieType::ZOMBIE_IMP:			aZombieGraphics.TranslateF(-8, -7);	break;
				case ZombieType::ZOMBIE_BUNGEE:			aZombieGraphics.TranslateF(-4, 3);	break;
				case ZombieType::ZOMBIE_DANCER:			aZombieGraphics.TranslateF(0, 15);	break;
				case ZombieType::ZOMBIE_BACKUP_DANCER:	aZombieGraphics.TranslateF(-4, 20);	break;
				case ZombieType::ZOMBIE_SNORKEL:		aZombieGraphics.TranslateF(-10, 0);	break;
				case ZombieType::ZOMBIE_YETI:			aZombieGraphics.TranslateF(0, 4);		break;
				case ZombieType::ZOMBIE_CATAPULT:		aZombieGraphics.TranslateF(-24, -1);	break;
				case ZombieType::ZOMBIE_BOBSLED:		aZombieGraphics.TranslateF(0, -8);	break;
				case ZombieType::ZOMBIE_LADDER:			aZombieGraphics.TranslateF(0, -3);	break;
				default: break;
				}
				if (ZombieHasSilhouette(aZombieType))
				{
					aZombieGraphics.SetColor(Color(0, 0, 0, 40));
					aZombieGraphics.SetColorizeImages(true);
				}
				mApp->mReanimatorCache->DrawCachedZombie(&aZombieGraphics, 0, 0, aZombieTypeToDraw);
				aZombieGraphics.SetColorizeImages(false);

				g->DrawImage(Sexy::IMAGE_ALMANAC_ZOMBIEWINDOW2, aPosX, aPosY);
				if (aZombieType == aZombieMouseOn)
				{
					g->SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
					g->SetColor(Color(255, 255, 255, 48));
					g->SetColorizeImages(true);
					g->DrawImage(Sexy::IMAGE_ALMANAC_ZOMBIEWINDOW2, aPosX, aPosY);
					g->SetDrawMode(Graphics::DRAWMODE_NORMAL);
					g->SetColorizeImages(false);
				}
			}
		}
	}

	int aModMouseOn = mMouseVisible ? ModAlmanacHitTest(mApp, mApp->mWidgetManager->mLastMouseX, mApp->mWidgetManager->mLastMouseY) : 0;
	for (const ModAlmanacZombie& aEntry : gModAlmanacZombies)
	{
		if (!ModAlmanacShown(mApp, aEntry))
			continue;
		int aPosX = aEntry.mX, aPosY = aEntry.mY;
		for (int aLayer = 0; aLayer < 2; aLayer++)
		{
			Image* aWindow = aLayer == 0 ? Sexy::IMAGE_ALMANAC_ZOMBIEWINDOW : Sexy::IMAGE_ALMANAC_ZOMBIEWINDOW2;
			if (aLayer == 1)
			{
				Graphics aZombieGraphics = Graphics(*g);
				aZombieGraphics.SetClipRect(aPosX + 2, aPosY + 2, 72, 72);
				aZombieGraphics.Translate(aPosX + 1, aPosY - 6);
				aZombieGraphics.mScaleX = 0.5f;
				aZombieGraphics.mScaleY = 0.5f;
				if (aEntry.mBaseType == ZombieType::ZOMBIE_IMP)
					aZombieGraphics.TranslateF(-8, -7);
				if (aEntry.mKind != 3)   // the Imp Carrier is just a cannon, no zombie
					mApp->mReanimatorCache->DrawCachedZombie(&aZombieGraphics, 0, 0, aEntry.mBaseType);
				aZombieGraphics.mScaleX = 1.0f;
				aZombieGraphics.mScaleY = 1.0f;
				SkyCity_DrawAlmanacIcon(&aZombieGraphics, 0, 0, aEntry.mKind);
			}
			g->DrawImage(aWindow, aPosX, aPosY);
			if (aModMouseOn == aEntry.mKind)
			{
				g->SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
				g->SetColor(Color(255, 255, 255, 48));
				g->SetColorizeImages(true);
				g->DrawImage(aWindow, aPosX, aPosY);
				g->SetDrawMode(Graphics::DRAWMODE_NORMAL);
				g->SetColorizeImages(false);
			}
		}
	}

	g->DrawImage(mZombie->mZombieType == ZombieType::ZOMBIE_ZAMBONI || mZombie->mZombieType == ZombieType::ZOMBIE_BOBSLED ?
		Sexy::IMAGE_ALMANAC_GROUNDICE : Sexy::IMAGE_ALMANAC_GROUNDDAY, 518, 110);
	if (mZombie && !ZombieHasSilhouette(mZombie->mZombieType))
	{
		Graphics aZombieGraphics = Graphics(*g);
		mZombie->BeginDraw(&aZombieGraphics);
		aZombieGraphics.SetClipRect(-42, -51, 197, 187);
		switch (mZombie->mZombieType)
		{
		case ZombieType::ZOMBIE_ZAMBONI:		aZombieGraphics.TranslateF(-30, 5);		break;
		case ZombieType::ZOMBIE_GARGANTUAR:		aZombieGraphics.TranslateF(0, 40);		break;
		case ZombieType::ZOMBIE_FOOTBALL:		aZombieGraphics.TranslateF(-10, 0);		break;
		case ZombieType::ZOMBIE_BALLOON:		aZombieGraphics.TranslateF(0, -20);		break;
		case ZombieType::ZOMBIE_BUNGEE:			aZombieGraphics.TranslateF(15, 0);		break;
		case ZombieType::ZOMBIE_CATAPULT:		aZombieGraphics.TranslateF(-10, 0);		break;
		case ZombieType::ZOMBIE_BOSS:			aZombieGraphics.TranslateF(-540, -175);	break;
		default: break;
		}
		if (mZombie->mZombieType != ZombieType::ZOMBIE_BUNGEE && mZombie->mZombieType != ZombieType::ZOMBIE_BOSS &&
			mZombie->mZombieType != ZombieType::ZOMBIE_ZAMBONI && mZombie->mZombieType != ZombieType::ZOMBIE_CATAPULT)
			if (gAlmanacModZombie != 3)
				mZombie->DrawShadow(&aZombieGraphics);
		if (gAlmanacModZombie != 3)   // the Imp Carrier is just a cannon, no zombie
			mZombie->Draw(&aZombieGraphics);
		if (gAlmanacModZombie != 0)
			SkyCity_DrawAlmanacExtras(&aZombieGraphics, mZombie.get(), gAlmanacModZombie);
	}
	g->DrawImage(Sexy::IMAGE_ALMANAC_ZOMBIECARD, 455, 78);

	const ZombieDefinition& aZombieDef = GetZombieDefinition(mSelectedZombie);
	std::string aName = ZombieHasSilhouette(mSelectedZombie) ? "???" : std::format("[{}]", aZombieDef.mZombieName);
	const ModAlmanacZombie* aModEntry = ModAlmanacEntry(gAlmanacModZombie);
	if (aModEntry)
		aName = aModEntry->mName;
	PvzpDrawString(g, aName, 613, 362, Sexy::FONT_DWARVENTODCRAFT18GREENINSET, Color(190, 255, 235, 255), DS_ALIGN_CENTER);

	std::string aDescription;
	DrawStringJustification aAlign;
	if (aModEntry)
	{
		aDescription = aModEntry->mDescription;
		aAlign = DS_ALIGN_LEFT;
	}
	else if (ZombieHasDescription(mSelectedZombie))
	{
		aDescription = PvzpStringTranslate(std::format("[{}_DESCRIPTION]", aZombieDef.mZombieName));
		aAlign = DS_ALIGN_LEFT;
	}
	else
	{
		aDescription = "[NOT_ENCOUNTERED_YET]";
		aAlign = DS_ALIGN_CENTER_VERTICAL_MIDDLE;
	}
	for (PvzpStringListFormat& aFormat : gLawnStringFormats)
	{
		if (TestBit(aFormat.mFormatFlags, PvzpStringFormatFlag::PVZP_FORMAT_HIDE_UNTIL_MAGNETSHROOM))
		{
			if (mApp->HasSeedType(SeedType::SEED_MAGNETSHROOM))
			{
				aFormat.mNewColor.mAlpha = 255;
				aFormat.mLineSpacingOffset = 0;
			}
			else
			{
				aFormat.mNewColor.mAlpha = 0;
				aFormat.mLineSpacingOffset = -17;
			}
		}
	}
	// todo: fix stuff that have another formatter after them, ex: "{KEYWORD}Weakness:{STAT} fume-shroom{METAL} and magnet-shroom{KEYWORD}" (magnet-shroom will show with the {KEYWORD} colors)
	Rect aDescRect(484, mSelectedZombie == ZombieType::ZOMBIE_ZAMBONI ? 372 : 377, 258, 170);
	if (aAlign == DS_ALIGN_LEFT)
		AlmanacDrawScrollingText(g, aDescription, aDescRect, 100000 + static_cast<int>(mSelectedZombie) * 1000 + gAlmanacModZombie);   // PvZ 1.5: long ones scroll
	else
	{
		gAlmanacScrollMax = 0;
		PvzpDrawStringWrapped(g, aDescription, aDescRect, Sexy::FONT_BRIANNETOD12, Color(40, 50, 90), aAlign);
	}
}

void AlmanacDialog::Draw(Graphics* g)
{
	g->SetLinearBlend(true);
	switch (mOpenPage)
	{
	case AlmanacPage::ALMANAC_PAGE_INDEX:	DrawIndex(g);	break;
	case AlmanacPage::ALMANAC_PAGE_PLANTS:	DrawPlants(g);	break;
	case AlmanacPage::ALMANAC_PAGE_ZOMBIES:	DrawZombies(g);	break;
	}

	for (const std::unique_ptr<Zombie>& aZombie : mZombiePerfTest)
	{
		if (aZombie)
		{
			Graphics aTestGraphics = Graphics(*g);
			aZombie->Draw(&aTestGraphics);
		}
	}

	mCloseButton->Draw(g);
	mIndexButton->Draw(g);
	mPlantButton->Draw(g);
	mZombieButton->Draw(g);
}

void AlmanacDialog::GetSeedPosition(SeedType theSeedType, int& x, int& y)
{
	if (theSeedType == SeedType::SEED_IMITATER)
		x = 20, y = 23;
	else
	{
		int aSlot = Family_IsNewPlant(theSeedType) ? theSeedType - SeedType::SEED_ICEBERG_LETTUCE : theSeedType;
		x = aSlot % 8 * 52 + 26;
		y = aSlot / 8 * 78 + 92;
	}
}

SeedType AlmanacDialog::SeedHitTest(int x, int y)
{
	if (mMouseVisible && mOpenPage == AlmanacPage::ALMANAC_PAGE_PLANTS)
	{
		for (SeedType aSeedType = SeedType::SEED_PEASHOOTER; aSeedType < NUM_SEEDS_IN_CHOOSER; aSeedType = (SeedType)(aSeedType + 1))
		{
			if (!AlmanacListsSeed(aSeedType) || AlmanacPageOf(aSeedType) != gAlmanacPlantPage)
				continue;
			if (mApp->HasSeedType(aSeedType))
			{
				int aSeedX, aSeedY;
				GetSeedPosition(aSeedType, aSeedX, aSeedY);
				Rect aSeedRect = aSeedType == SeedType::SEED_IMITATER ? Rect(aSeedX, aSeedY, 34, 46) : Rect(aSeedX, aSeedY, SEED_PACKET_WIDTH, SEED_PACKET_HEIGHT);
				if (aSeedRect.Contains(x, y)) return aSeedType;
			}
		}
	}
	return SeedType::SEED_NONE;
}

bool AlmanacDialog::ZombieHasSilhouette(ZombieType theZombieType)
{
	// only the Yeti can be a silhouette, and not once it can spawn
	if (theZombieType != ZombieType::ZOMBIE_YETI || mApp->CanSpawnYetis())
		return false;

	// the silhouette shows once adventure is finished or the Yeti's debut level is passed
	return mApp->HasFinishedAdventure() || mApp->mPlayerInfo->GetLevel() > GetZombieDefinition(ZombieType::ZOMBIE_YETI).mStartingLevel;
}

bool AlmanacDialog::ZombieIsShown(ZombieType theZombieType)
{
	// trial mode only shows zombies up to the Snorkel Zombie
	if (mApp->IsTrialStageLocked() && theZombieType > ZombieType::ZOMBIE_SNORKEL)
		return false;

	// the Yeti is shown once it can spawn, or earlier as a silhouette
	if (theZombieType == ZombieType::ZOMBIE_YETI)
		return mApp->CanSpawnYetis() || ZombieHasSilhouette(ZombieType::ZOMBIE_YETI);

	// zombies encountered in adventure mode
	if (theZombieType <= ZombieType::ZOMBIE_BOSS)
	{
		// once adventure is finished, every zombie is shown
		if (mApp->HasFinishedAdventure())
			return true;

		int aLevel = mApp->mPlayerInfo->GetLevel();
		int aStart = GetZombieDefinition(theZombieType).mStartingLevel;
		// must have reached the zombie's debut level; spawn-only zombies also require passing it or defeating the zombie once
		return aStart <= aLevel && (aStart != aLevel || !Board::IsZombieTypeSpawnedOnly(theZombieType) || gZombieDefeated[theZombieType]);
	}

	return false;
}

bool AlmanacDialog::ZombieHasDescription(ZombieType theZombieType)
{
	int aLevel = mApp->mPlayerInfo->GetLevel();
	int aStart = GetZombieDefinition(theZombieType).mStartingLevel;

	if (theZombieType == ZombieType::ZOMBIE_YETI)
	{
		// no description until the Yeti can spawn
		if (!mApp->CanSpawnYetis())
			return false;
		// from the third playthrough on, the description always shows
		if (mApp->mPlayerInfo->mFinishedAdventure >= 2)
			return true;
	}
	// other zombies always show their description once adventure is finished
	else if (mApp->HasFinishedAdventure())
		return true;

	// otherwise require reaching the zombie's debut level, plus passing it or defeating the zombie
	return aStart <= aLevel && (aStart != aLevel || gZombieDefeated[theZombieType]);
}

void AlmanacDialog::GetZombiePosition(ZombieType theZombieType, int& x, int& y)
{
	if (theZombieType == ZombieType::ZOMBIE_BOSS)
		x = 192, y = 486;
	else
	{
		x = theZombieType % 5 * 85 + 22;
		y = theZombieType / 5 * 80 + 86;
	}
}

ZombieType AlmanacDialog::ZombieHitTest(int x, int y)
{
	if (mMouseVisible && mOpenPage == AlmanacPage::ALMANAC_PAGE_ZOMBIES)
	{
		for (int i = 0; i < NUM_ALMANAC_ZOMBIES; i++)
		{
			ZombieType aZombieType = GetZombieType(i);
			if (aZombieType != ZombieType::ZOMBIE_INVALID && ZombieIsShown(aZombieType))
			{
				int aZombieX, aZombieY;
				GetZombiePosition(aZombieType, aZombieX, aZombieY);
				if (Rect(aZombieX, aZombieY, 76, 76).Contains(x, y))
					return aZombieType;
			}
		}
	}
	return ZombieType::ZOMBIE_INVALID;
}

void AlmanacDialog::MouseWheel(int theDelta)
{
	// PvZ 1.5: scroll a long description
	if (gAlmanacScrollMax > 0 && mOpenPage != AlmanacPage::ALMANAC_PAGE_INDEX)
		gAlmanacScroll = std::clamp(gAlmanacScroll - theDelta * ALMANAC_SCROLL_STEP, 0, gAlmanacScrollMax);
}

void AlmanacDialog::MouseDrag(int x, int y)
{
	LawnDialog::MouseDrag(x, y);
	if (gAlmanacScrollDragging)
		AlmanacScrollToMouse(y);
}

void AlmanacDialog::MouseUp([[maybe_unused]] int x, [[maybe_unused]] int y, [[maybe_unused]] int theClickCount)
{
	gAlmanacScrollDragging = false;
	if (mPlantButton->IsMouseOver())		SetPage(ALMANAC_PAGE_PLANTS);
	else if (mZombieButton->IsMouseOver())	SetPage(ALMANAC_PAGE_ZOMBIES);
	else if (mCloseButton->IsMouseOver())	mApp->KillAlmanacDialog();
	else if (mIndexButton->IsMouseOver())	SetPage(ALMANAC_PAGE_INDEX);
}

void AlmanacDialog::MouseDown(int x, int y, [[maybe_unused]] int theClickCount)
{
	if (mPlantButton->IsMouseOver() || mCloseButton->IsMouseOver() || mIndexButton->IsMouseOver())
		mApp->PlaySample(Sexy::SOUND_TAP);
	if (mZombieButton->IsMouseOver())
		mApp->PlaySample(Sexy::SOUND_GRAVEBUTTON);

	if (mOpenPage != AlmanacPage::ALMANAC_PAGE_INDEX && gAlmanacScrollMax > 0)
	{
		// PvZ 1.5: click or drag the scroll bar of a long description
		Rect aGrab(gAlmanacScrollTrack.mX - 6, gAlmanacScrollTrack.mY, gAlmanacScrollTrack.mWidth + 12, gAlmanacScrollTrack.mHeight);
		if (aGrab.Contains(x, y))
		{
			gAlmanacScrollDragging = true;
			AlmanacScrollToMouse(y);
			return;
		}
	}

	bool aSnowPeaArrow = mSelectedSeed == SeedType::SEED_SNOWPEA && Cheats_SnowPeaSkinUnlocked(mApp);   // PvZ 1.5 (v2.26)
	if (mOpenPage == AlmanacPage::ALMANAC_PAGE_PLANTS && ((mSelectedSeed == SeedType::SEED_FLOWERPOT && Cheats_PotSkinUnlocked(mApp)) || aSnowPeaArrow) &&
		AlmanacSkinArrowRect().Contains(x, y))
	{
		if (aSnowPeaArrow)
			Cheats_ToggleSnowPeaSkin(mApp);
		else
			Cheats_TogglePotSkin(mApp);   // PvZ 1.5
		SetupPlant();
		mApp->PlaySample(Sexy::SOUND_TAP);
		return;
	}

	if (mOpenPage == AlmanacPage::ALMANAC_PAGE_PLANTS && AlmanacArrowRect().Contains(x, y))
	{
		gAlmanacPlantPage = (gAlmanacPlantPage + 1) % ALMANAC_NUM_PLANT_PAGES;
		mApp->PlaySample(Sexy::SOUND_TAP);
		return;
	}

	SeedType aSeedType = SeedHitTest(x, y);
	if (aSeedType != SeedType::SEED_NONE && aSeedType != mSelectedSeed)
	{
		mSelectedSeed = aSeedType;
		SetupPlant();
		mApp->PlaySample(Sexy::SOUND_TAP);
	}
	if (aSeedType == SeedType::SEED_FLOWERPOT && Cheats_PotSkinHint(mApp, true, 2))
	{
		// PvZ 1.5: the first look at the Flower Pot after winning its skin
		mApp->DoDialog(20105, true, "FLOWER POT SKIN", "Click the arrow to swap from normal and skins anytime!", "[DIALOG_BUTTON_OK]", Dialog::BUTTONS_FOOTER);
		return;
	}
	if (aSeedType == SeedType::SEED_SNOWPEA && Cheats_SnowPeaSkinHint(mApp, true, 2))
	{
		// PvZ 1.5 (v2.26): the first look at the Snow Pea after winning its skin
		mApp->DoDialog(20105, true, "SNOW PEA SKIN", "Click the arrow to swap from normal and skins anytime!", "[DIALOG_BUTTON_OK]", Dialog::BUTTONS_FOOTER);
		return;
	}
	int aModKind = mOpenPage == AlmanacPage::ALMANAC_PAGE_ZOMBIES && mMouseVisible ? ModAlmanacHitTest(mApp, x, y) : 0;
	if (aModKind != 0)
	{
		if (aModKind != gAlmanacModZombie)
		{
			gAlmanacModZombie = aModKind;
			mSelectedZombie = ModAlmanacEntry(aModKind)->mBaseType;
			SetupZombie();
			mApp->PlaySample(Sexy::SOUND_TAP);
		}
		return;
	}
	ZombieType aZombieType = ZombieHitTest(x, y);
	if (aZombieType != ZombieType::ZOMBIE_INVALID && (aZombieType != mSelectedZombie || gAlmanacModZombie != 0))
	{
		gAlmanacModZombie = 0;
		mSelectedZombie = aZombieType;
		SetupZombie();
		mApp->PlaySample(Sexy::SOUND_TAP);
	}
}

void AlmanacDialog::KeyDown(KeyCode theKey)
{
	if (theKey == KeyCode::KEYCODE_ESCAPE)
	{
		if (mOpenPage == AlmanacPage::ALMANAC_PAGE_INDEX)
			mApp->KillAlmanacDialog();
		else
			SetPage(AlmanacPage::ALMANAC_PAGE_INDEX);
		return;
	}

	LawnDialog::KeyDown(theKey);
}

void AlmanacInitForPlayer()
{
	for (int i = 0; i < ZombieType::NUM_ZOMBIE_TYPES; i++)
		gZombieDefeated[i] = false;
}

void AlmanacPlayerDefeatedZombie(ZombieType theZombieType)
{
	gZombieDefeated[theZombieType] = true;
}
