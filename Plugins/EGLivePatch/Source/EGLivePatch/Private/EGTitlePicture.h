#pragma once

#include "EGManifest.h"
#include "ImageCore.h"

class IImageWrapperModule;
class UTexture2D;

namespace EGManifest
{
	/** All file and image work uses values only. The game thread owns the UTexture and the channel. */
	struct FTitleJob
	{
		FPicture Picture;
		FString Cache;
		FString LocalSource;
		FString RemoteSource;
		TArray<uint8> Envelope;
		FImage Decoded;
		bool bCacheHit = false;

		enum class EResult : uint8 { Ready, Fetch, Invalid, DiskError };
		EResult Prepare(IImageWrapperModule& Codec, TArray<uint8> Download = {});
		UTexture2D* CreateTexture() const;
		static bool IsLandscapePNG(TConstArrayView<uint8> Data);
	};
}
