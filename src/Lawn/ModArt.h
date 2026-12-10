// PvZ 1.5: replaceable art. Each picture lives as a PNG in
// <save folder>/userdata/pvz15_art/<name>.png. The game writes the built-in version there the
// first time, so it can be opened, redrawn and saved back; the game then uses the new one.
#pragma once

namespace Sexy { class Image; class Graphics; }

Sexy::Image* ModArt_Get(const char* theName);   // nullptr if it can't be loaded
bool ModArt_Known(const char* theName);         // the game has a built-in picture with this name
void ModArt_DrawProblems(Sexy::Graphics* g);    // a note on the lawn if any picture failed to load
// Draws the picture with its top-left at (x, y), never tinted. Returns false if missing.
bool ModArt_Draw(Sexy::Graphics* g, const char* theName, float x, float y);
// Same, scaled (1 = actual size). theCropHeight (0..1) keeps only the top part of the picture.
bool ModArt_DrawScaled(Sexy::Graphics* g, const char* theName, float x, float y, float theScale, float theCropHeight = 1.0f);
