#include "ModArt.h"
#include "ModArtData.h"
#include "PvZ15Debug.h"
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

// PvZ 1.5: plant art auto-scale -- Bubba puts a full-size PNG; the game derives all variants from it
struct AutoScaleEntry { const char* mVariant; const char* mBase; int mTargetW; };
static const AutoScaleEntry kAutoScaleArt[] = {
    { "solar_pea",            "solar_pea",          70  },
    { "solar_pea_sm",         "solar_pea",          42  },
    { "solar_pea_al",         "solar_pea",         100  },
    { "lunar_shroom",         "lunar_shroom",        70  },
    { "lunar_shroom_sm",      "lunar_shroom",        42  },
    { "lunar_shroom_al",      "lunar_shroom",       100  },
    { "mirror_pea",           "mirror_pea",          70  },
    { "mirror_pea_sm",        "mirror_pea",          42  },
    { "mirror_pea_al",        "mirror_pea",         100  },
    { "blackberry_cannon",    "blackberry_cannon",   70  },
    { "blackberry_cannon_sm", "blackberry_cannon",   42  },
    { "blackberry_cannon_al", "blackberry_cannon",  100  },
};

// Bilinear-downscale (or upscale) a MemoryImage to a new width; height is proportional.
static MemoryImage* ScaleImageToWidth(MemoryImage* aSrc, int aTargetW)
{
    if (aSrc->mWidth <= 0 || aSrc->mHeight <= 0 || aTargetW <= 0)
        return nullptr;
    int aTargetH = std::max(1, aSrc->mHeight * aTargetW / aSrc->mWidth);
    MemoryImage* aDst = new MemoryImage();
    aDst->mBits = std::make_unique<uint32_t[]>(aTargetW * aTargetH + 1);
    aDst->mWidth  = aTargetW;
    aDst->mHeight = aTargetH;
    aDst->mHasTrans = aSrc->mHasTrans;
    aDst->mHasAlpha = aSrc->mHasAlpha;
    aDst->mBits[aTargetW * aTargetH] = Sexy::MEMORYCHECK_ID;
    float xRatio = (float)aSrc->mWidth  / aTargetW;
    float yRatio = (float)aSrc->mHeight / aTargetH;
    const uint32_t* aSrcBits = aSrc->mBits.get();
    uint32_t*       aDstBits = aDst->mBits.get();
    for (int y = 0; y < aTargetH; y++)
    {
        float fy0 = y * yRatio;
        int   sy0 = (int)fy0;
        int   sy1 = std::min(sy0 + 1, aSrc->mHeight - 1);
        float fy  = fy0 - sy0;
        for (int x = 0; x < aTargetW; x++)
        {
            float fx0 = x * xRatio;
            int   sx0 = (int)fx0;
            int   sx1 = std::min(sx0 + 1, aSrc->mWidth - 1);
            float fx  = fx0 - sx0;
            uint32_t p00 = aSrcBits[sy0 * aSrc->mWidth + sx0];
            uint32_t p10 = aSrcBits[sy0 * aSrc->mWidth + sx1];
            uint32_t p01 = aSrcBits[sy1 * aSrc->mWidth + sx0];
            uint32_t p11 = aSrcBits[sy1 * aSrc->mWidth + sx1];
            uint32_t aPixel = 0;
            for (int ch = 0; ch < 4; ch++)
            {
                float v = ((p00 >> (ch*8)) & 0xFF) * (1-fx) * (1-fy)
                        + ((p10 >> (ch*8)) & 0xFF) * fx     * (1-fy)
                        + ((p01 >> (ch*8)) & 0xFF) * (1-fx) * fy
                        + ((p11 >> (ch*8)) & 0xFF) * fx     * fy;
                aPixel |= ((uint32_t)(v + 0.5f) & 0xFF) << (ch * 8);
            }
            aDstBits[y * aTargetW + x] = aPixel;
        }
    }
    aDst->BitsChanged();
    return aDst;
}

// Load a PNG from a file path into a MemoryImage (same pixel layout as DecodeBuiltIn).
static MemoryImage* LoadPngToMemory(const std::string& thePath)
{
    FILE* aFile = fopen(thePath.c_str(), "rb");
    if (aFile == nullptr)
        return nullptr;
    png_structp aPng = png_create_read_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
    if (aPng == nullptr) { fclose(aFile); return nullptr; }
    png_infop aInfo = png_create_info_struct(aPng);
    if (aInfo == nullptr) { png_destroy_read_struct(&aPng, nullptr, nullptr); fclose(aFile); return nullptr; }
    png_bytep* volatile aRows  = nullptr;
    MemoryImage* volatile aImg = nullptr;
    if (setjmp(png_jmpbuf(aPng)))
    {
        png_destroy_read_struct(&aPng, &aInfo, nullptr);
        fclose(aFile);
        delete[] aRows;
        delete aImg;
        return nullptr;
    }
    png_init_io(aPng, aFile);
    png_read_info(aPng, aInfo);
    png_uint_32 aW, aH;
    png_get_IHDR(aPng, aInfo, &aW, &aH, nullptr, nullptr, nullptr, nullptr, nullptr);
    png_set_expand(aPng);
    png_set_strip_16(aPng);
    png_set_filler(aPng, 0xff, PNG_FILLER_AFTER);
    png_set_bgr(aPng);
    png_set_palette_to_rgb(aPng);
    png_set_gray_to_rgb(aPng);
    aImg = new MemoryImage();
    aImg->mBits = std::make_unique<uint32_t[]>(aW * aH + 1);
    aImg->mWidth  = (int)aW;
    aImg->mHeight = (int)aH;
    aImg->mHasTrans = true;
    aImg->mHasAlpha = true;
    aImg->mBits[aW * aH] = Sexy::MEMORYCHECK_ID;
    aRows = new png_bytep[aH];
    for (png_uint_32 y = 0; y < aH; y++)
        aRows[y] = reinterpret_cast<png_bytep>(aImg->mBits.get() + y * aW);
    png_read_image(aPng, aRows);
    png_read_end(aPng, aInfo);
    png_destroy_read_struct(&aPng, &aInfo, nullptr);
    delete[] aRows;
    fclose(aFile);
    aImg->BitsChanged();
    return aImg;
}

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

    MkDir(GetAppDataPath("userdata"));
    MkDir(GetAppDataPath("userdata/pvz15_art"));

    // PvZ 1.5: plant art auto-scale -- if Bubba placed a full-size PNG for the base name,
    // load it once and derive all three variants (lawn/packet/almanac) from it.
    const char* aAutoBase = nullptr;
    for (const auto& e : kAutoScaleArt)
    {
        if (std::strcmp(theName, e.mVariant) == 0) { aAutoBase = e.mBase; break; }
    }
    if (aAutoBase)
    {
        // Check whether a custom base file exists
        std::string aBasePath = GetAppDataPath(std::string("userdata/pvz15_art/") + aAutoBase + ".png");
        bool aBaseExists;
        { std::ifstream aChk(aBasePath, std::ios::binary); aBaseExists = aChk.good(); }

        if (aBaseExists)
        {
            InvalidateFileCache();
            MemoryImage* aFull = LoadPngToMemory(aBasePath);
            if (aFull && aFull->mWidth > 0 && aFull->mHeight > 0)
            {
                // Derive every variant from the full-size source
                for (const auto& e2 : kAutoScaleArt)
                {
                    if (std::strcmp(e2.mBase, aAutoBase) != 0) continue;
                    auto it2 = gModArt.find(e2.mVariant);
                    if (it2 != gModArt.end() && it2->second) continue;
                    gModArt[e2.mVariant].reset(ScaleImageToWidth(aFull, e2.mTargetW));
                    PvZ15Log("[Setup] %s: loaded from pvz15_art/%s.png (auto-scaled %dpx)", e2.mVariant, aAutoBase, e2.mTargetW);
                }
            }
            delete aFull;
            // Return the specific variant (may be nullptr if scaling failed)
            auto it3 = gModArt.find(theName);
            if (it3 != gModArt.end())
                return it3->second.get();
        }

        // No custom base file -- use the embedded pre-sized variant packed by gen_modart.py
        const ModArtFile* aBuiltIn = BuiltIn(theName);
        Image* aImage = nullptr;
        if (aBuiltIn)
        {
            aImage = DecodeBuiltIn(aBuiltIn);
            if (aImage == nullptr)
                gModArtProblems.push_back(std::string("the built-in ") + theName + " picture couldn't be decoded");
        }
        PvZ15Log("[Setup] %s: %s", theName, aImage ? "loaded from embedded" : "FAILED to load");
        if (aImage == nullptr)
            gModArtTries[theName]++;
        gModArt[theName].reset(aImage);
        return aImage;
    }

    const ModArtFile* aBuiltIn = BuiltIn(theName);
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
        else
            PvZ15Log("[Setup] %s: loaded from pvz15_art/%s.png (extracted/custom)", theName, theName);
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
        else
            PvZ15Log("[Setup] %s: loaded from embedded", theName);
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
