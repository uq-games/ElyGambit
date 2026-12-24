#include "EGTitlePicture.h"

#include "Engine/Texture2D.h"
#include "IImageWrapperModule.h"

namespace EGManifest
{
	namespace
	{
		uint32 BigEndian(const uint8* P)
		{
			return uint32(P[0]) << 24 | uint32(P[1]) << 16 | uint32(P[2]) << 8 | uint32(P[3]);
		}
	}

	bool FTitleJob::IsLandscapePNG(TConstArrayView<uint8> Data)
	{
		constexpr uint8 Start[]{137, 80, 78, 71, 13, 10, 26, 10, 0, 0, 0, 13, 'I', 'H', 'D', 'R'};
		constexpr uint8 End[]{0, 0, 0, 0, 'I', 'E', 'N', 'D', 174, 66, 96, 130};
		if (Data.Num() < 45 || Data.Num() > MaxPictureBytes ||
			FMemory::Memcmp(Data.GetData(), Start, sizeof(Start)) != 0 ||
			FMemory::Memcmp(Data.GetData() + Data.Num() - sizeof(End), End, sizeof(End)) != 0)
		{
			return false;
		}
		const uint32 W = BigEndian(Data.GetData() + 16);
		const uint32 H = BigEndian(Data.GetData() + 20);
		if (W < 320 || W > 2560 || H < 180 || H > 1440 || W * 100 < H * 155 || W * 100 > H * 205 ||
			Data[24] != 8 || Data[25] != 2 || Data[26] || Data[27] || Data[28])
		{
			return false;
		}
		// No animation, transparency or alternate header. Bound the decoder's output before allocating.
		bool bHasPixels = false;
		int32 At = 33;
		while (At < Data.Num() - int32(sizeof(End)))
		{
			const auto* Chunk = Data.GetData() + At;
			const uint32 Size = BigEndian(Chunk);
			if (Size > uint32(Data.Num() - At - 12) || !FMemory::Memcmp(Chunk + 4, "acTL", 4) ||
				!FMemory::Memcmp(Chunk + 4, "tRNS", 4) || !FMemory::Memcmp(Chunk + 4, "IHDR", 4) ||
				!FMemory::Memcmp(Chunk + 4, "IEND", 4))
			{
				return false;
			}
			bHasPixels |= Size && !FMemory::Memcmp(Chunk + 4, "IDAT", 4);
			At += int32(Size) + 12;
		}
		return bHasPixels && At == Data.Num() - int32(sizeof(End));
	}

	FTitleJob::EResult FTitleJob::Prepare(IImageWrapperModule& Codec, TArray<uint8> Download)
	{
		if (!Picture.IsValid())
		{
			return EResult::Invalid;
		}
		TArray<uint8> File;
		bCacheHit = ReadFile(Cache, File, Picture.Size) && Picture.Matches(File);
		if (!bCacheHit)
		{
			if (!Download.IsEmpty())
			{
				File = MoveTemp(Download);
			}
			else if (!RemoteSource.IsEmpty())
			{
				return EResult::Fetch;
			}
			else if (LocalSource.IsEmpty() || !ReadFile(LocalSource, File, Picture.Size))
			{
				return EResult::Invalid;
			}
			if (!Picture.Matches(File))
			{
				return EResult::Invalid;
			}
		}
		if (!IsLandscapePNG(File) || !Codec.DecompressImage(File.GetData(), File.Num(), Decoded) ||
			Decoded.NumSlices != 1 || Decoded.SizeX != int32(BigEndian(File.GetData() + 16)) ||
			Decoded.SizeY != int32(BigEndian(File.GetData() + 20)))
		{
			return EResult::Invalid;
		}
		Decoded.ChangeFormat(ERawImageFormat::BGRA8, EGammaSpace::sRGB);
		if (!bCacheHit && !StoreFile(Cache, File, Picture.Size))
		{
			return EResult::DiskError;
		}
		return EResult::Ready;
	}

	UTexture2D* FTitleJob::CreateTexture() const
	{
		check(IsInGameThread());
		if (!Decoded.RawData.Num())
		{
			return nullptr;
		}
		auto* Texture = UTexture2D::CreateTransientFromImage(&Decoded);
		if (Texture)
		{
			Texture->NeverStream = true;
			Texture->SRGB = true;
			Texture->UpdateResource();
		}
		return Texture;
	}
}
