#include "ModArt.h"
#include "ModArtData.h"
#include "../LawnApp.h"
#include "../Resources.h"
#include "FileSystem.h"
#include "graphics/Graphics.h"
#include "graphics/GLImage.h"
#include "graphics/MemoryImage.h"
#include <png.h>
#include <csetjmp>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <cstring>
#include <algorithm>
#include <vector>

using namespace Sexy;

static std::map<std::string, std::unique_ptr<Image>> gModArt;
static std::map<std::string, int> gModArtTries;         // failed loads, so a missing picture is retried a few times
static std::vector<std::string> gModArtProblems;        // shown on the lawn so we can tell what went wrong

static const ModArtFile* BuiltIn(const char* theName)
{
    for (const ModArtFile& aFile : kModArtFiles)
        if (std::strcmp(aFile.mName, theName) == 0)
            return &aFile;
    return nullptr;
}

static bool WriteBuiltIn(const ModArtFile* theFile, const std::string& thePath)
{
    std::ofstream aOut(thePath, std::ios::binary | std::ios::trunc);
    if (!aOut.good())
        return false;
    aOut.write(reinterpret_cast<const char*>(theFile->mData), static_cast<std::streamsize>(theFile->mSize));
    bool aGood = aOut.good();
    aOut.close();
    InvalidateFileCache();   // the game remembers which files a folder had; tell it this one is new
    return aGood;
}

static Image* LoadFile(const std::string& thePath)
{
    LawnApp* aApp = static_cast<LawnApp*>(gSexyAppBase);
    if (aApp == nullptr)
        return nullptr;
    InvalidateFileCache();   // make sure the game looks at the folder as it is now
    Image* aImage = aApp->GetImage(thePath);
    if (aImage && (aImage->GetWidth() <= 0 || aImage->GetHeight() <= 0))
    {
        delete aImage;
        aImage = nullptr;
    }
    return aImage;
}

bool ModArt_Known(const char* theName)
{
    return BuiltIn(theName) != nullptr;
}

// Decodes a built-in picture straight from the exe's memory: no files involved, so it always works.
struct PngMemReader { const unsigned char* mData; size_t mSize; size_t mPos; };

static void PngMemRead(png_structp thePng, png_bytep theOut, png_size_t theLength)
{
    PngMemReader* aReader = static_cast<PngMemReader*>(png_get_io_ptr(thePng));
    if (aReader->mPos + theLength > aReader->mSize)
        png_error(thePng, "Read Error");
    std::memcpy(theOut, aReader->mData + aReader->mPos, theLength);
    aReader->mPos += theLength;
}

static Image* DecodeBuiltIn(const ModArtFile* theFile)
{
    PngMemReader aReader{ theFile->mData, theFile->mSize, 0 };
    png_structp aPng = png_create_read_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
    if (aPng == nullptr)
        return nullptr;
    png_infop aInfo = png_create_info_struct(aPng);
    if (aInfo == nullptr)
    {
        png_destroy_read_struct(&aPng, nullptr, nullptr);
        return nullptr;
    }
    png_bytep* volatile aRows = nullptr;
    MemoryImage* volatile aImage = nullptr;
    if (setjmp(png_jmpbuf(aPng)))
    {
        png_destroy_read_struct(&aPng, &aInfo, nullptr);
        delete[] aRows;
        delete aImage;
        return nullptr;
    }
    png_set_read_fn(aPng, &aReader, PngMemRead);
    png_read_info(aPng, aInfo);
    png_uint_32 aWidth, aHeight;
    png_get_IHDR(aPng, aInfo, &aWidth, &aHeight, nullptr, nullptr, nullptr, nullptr, nullptr);
    png_set_expand(aPng);
    png_set_strip_16(aPng);
    png_set_filler(aPng, 0xff, PNG_FILLER_AFTER);   // the same pixel layout the game's own PNG loader makes
    png_set_bgr(aPng);
    png_set_palette_to_rgb(aPng);
    png_set_gray_to_rgb(aPng);

    aImage = new MemoryImage();
    aImage->mBits = std::make_unique<uint32_t[]>(aWidth * aHeight + 1);
    aImage->mWidth = static_cast<int>(aWidth);
    aImage->mHeight = static_cast<int>(aHeight);
    aImage->mHasTrans = true;
    aImage->mHasAlpha = true;
    aImage->mBits[aWidth * aHeight] = Sexy::MEMORYCHECK_ID;
    aRows = new png_bytep[aHeight];
    for (png_uint_32 y = 0; y < aHeight; y++)
        aRows[y] = reinterpret_cast<png_bytep>(aImage->mBits.get() + y * aWidth);
    png_read_image(aPng, aRows);
    png_read_end(aPng, aInfo);
    png_destroy_read_struct(&aPng, &aInfo, nullptr);
    delete[] aRows;
    aImage->BitsChanged();
    return aImage;
}

Image* ModArt_Get(const char* theName)
{
    auto it = gModArt.find(theName);
    if (it != gModArt.end() && (it->second != nullptr || gModArtTries[theName] >= 3))
        return it->second.get();

    const ModArtFile* aBuiltIn = BuiltIn(theName);
    MkDir(GetAppDataPath("userdata"));
    MkDir(GetAppDataPath("userdata/pvz15_art"));
    std::string aPath = GetAppDataPath(std::string("userdata/pvz15_art/") + theName + ".png");
    bool aExists;
    {
        std::ifstream aCheck(aPath, std::ios::binary);
        aExists = aCheck.good();
    }

    Image* aImage = nullptr;
    if (aExists)
    {
        // 1) Bubba's own copy in the art folder, if he has redrawn it
        aImage = LoadFile(aPath);
        if (aImage == nullptr)
            gModArtProblems.push_back(std::string(theName) + ".png in the art folder couldn't be read, so the built-in one is used");
    }
    else if (aBuiltIn)
    {
        WriteBuiltIn(aBuiltIn, aPath);   // so there's a copy to redraw (if this fails, the game still works)
    }
    // 2) the drawing built into the game
    if (aImage == nullptr && aBuiltIn)
    {
        aImage = DecodeBuiltIn(aBuiltIn);
        if (aImage == nullptr)
            gModArtProblems.push_back(std::string("the built-in ") + theName + " picture couldn't be decoded");
    }
    if (aImage == nullptr)
        gModArtTries[theName]++;
    gModArt[theName].reset(aImage);
    return aImage;
}

void ModArt_DrawProblems(Graphics* g)
{
    if (gModArtProblems.empty())
        return;
    g->SetFont(Sexy::FONT_BRIANNETOD12);
    int y = 8;
    for (size_t i = 0; i < gModArtProblems.size() && i < 6; i++, y += 14)
    {
        g->SetColor(Color(0, 0, 0, 160));
        g->FillRect(4, y - 1, 470, 14);
        g->SetColor(Color(255, 120, 120));
        g->DrawString("Art: " + gModArtProblems[i], 8, y + 11);
    }
}

bool ModArt_DrawScaled(Graphics* g, const char* theName, float x, float y, float theScale, float theCropHeight)
{
    Image* aImage = ModArt_Get(theName);
    if (aImage == nullptr)
        return false;
    int aSrcH = std::max(1, static_cast<int>(aImage->GetHeight() * theCropHeight));
    Rect aSrc(0, 0, aImage->GetWidth(), aSrcH);
    Rect aDest(static_cast<int>(x), static_cast<int>(y), std::max(1, static_cast<int>(aImage->GetWidth() * theScale + 0.5f)),
        std::max(1, static_cast<int>(aSrcH * theScale + 0.5f)));
    bool aColorize = g->GetColorizeImages();
    g->SetColorizeImages(false);
    g->DrawImage(aImage, aDest, aSrc);
    g->SetColorizeImages(aColorize);
    return true;
}

bool ModArt_Draw(Graphics* g, const char* theName, float x, float y)
{
    Image* aImage = ModArt_Get(theName);
    if (aImage == nullptr)
        return false;
    bool aColorize = g->GetColorizeImages();
    g->SetColorizeImages(false);
    g->DrawImageF(aImage, x, y);
    g->SetColorizeImages(aColorize);
    return true;
}
