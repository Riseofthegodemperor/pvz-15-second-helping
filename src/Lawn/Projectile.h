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

#ifndef PVZP_LAWN_PROJECTILE_H
#define PVZP_LAWN_PROJECTILE_H

#include <cstdint>
#include "../ConstEnums.h"
#include "misc/Rect.h"
#include "GameObject.h"

class Plant;
class Zombie;
namespace Sexy
{
class Graphics;
};
using namespace Sexy;

class ProjectileDefinition
{
public:
	ProjectileType          mProjectileType;
	int32_t                 mImageRow;
	int32_t                 mDamage;
};
extern const ProjectileDefinition gProjectileDefinition[NUM_PROJECTILES];

class Projectile : public GameObject
{
public:
	int32_t                 mFrame;
	int32_t                 mNumFrames;
	int32_t                 mAnimCounter;
	float                   mPosX;
	float                   mPosY;
	float                   mPosZ;
	float                   mVelX;
	float                   mVelY;
	float                   mVelZ;
	float                   mAccZ;
	float                   mShadowY;
	bool                    mDead;
	int32_t                 mAnimTicksPerFrame;
	ProjectileMotion        mMotionType;
	ProjectileType          mProjectileType;
	int32_t                 mProjectileAge;
	int32_t                 mClickBackoffCounter;
	float                   mRotation;
	float                   mRotationSpeed;
	bool                    mOnHighGround;
	int32_t                 mDamageRangeFlags;
	int32_t                 mHitTorchwoodGridX;
	AttachmentID            mAttachmentID;
	float                   mCobTargetX;
	int32_t                 mCobTargetRow;
	bool                    mCheatReversed;     // Cheats sandbox: fired by a backward plant
	int32_t                 mDamageMult;
	bool                    mLettuce;           // PvZ 1.5: Iceberg Lettuce (chills, +20 damage, blue)
	bool                    mKnockback;         // PvZ 1.5: Skyshooter pea that pushes the zombie back
	bool                    mShortKnockback;    // PvZ 1.5: only a small push (Primal Peashooter, Mega Threepeater)
	bool                    mImpShot;           // PvZ 1.5: an Imp Attacker's blaster shot (keeps its look when bounced back)
	int                     GetDamage();
	int32_t                 mShooterCol;        // column of the plant that fired it (Friendly Fire), -1 if unknown        // Plant Food: blue Torchwood (x3), electric Cactus (x2)
	ZombieID                mTargetZombieID;
	int32_t                 mLastPortalX;
	bool                    mGlass;         // PvZ 1.5: glass shard, applies bleed on hit
	bool                    mLumos;         // PvZ 1.5: lumos-converted (passed through Plantern)
	int32_t                 mChainLevel;    // PvZ 1.5: chain beam jump count

public:
	Projectile();
	~Projectile();

	void                    ProjectileInitialize(int theX, int theY, int theRenderOrder, int theRow, ProjectileType theProjectileType);
	void                    Update();
	void                    Draw(Graphics* g);
	void                    DrawShadow(Graphics* g);
	void                    Die();
	void                    DoImpact(Zombie* theZombie);
	void                    UpdateMotion();
	void                    CheckForCollision();
	Zombie*                 FindCollisionTarget();
	void                    UpdateLobMotion();
	void                    CheckForHighGround();
	bool                    CantHitHighGround();
	void                    DoSplashDamage(Zombie* theZombie);
	const ProjectileDefinition&   GetProjectileDef();
	unsigned int            GetDamageFlags(Zombie* theZombie/* = nullptr*/);
	Rect                    GetProjectileRect();
	void                    UpdateNormalMotion();
	Plant*                  FindCollisionTargetPlant();
	void                    ConvertToFireball(int theGridX);
	void                    ConvertToPea(int theGridX);
	bool                    IsSplashDamage(Zombie* theZombie/* = nullptr*/);
	void                    PlayImpactSound(Zombie* theZombie);
	bool                    IsZombieHitBySplash(Zombie* theZombie);
	bool                    PeaAboutToHitTorchwood();

};

#endif
