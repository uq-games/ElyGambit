#pragma once

#include "CoreMinimal.h"
#include "EGLivePatchProvider.h"

namespace EGManifest
{
	constexpr int32 MaxBytes = 4096;
	constexpr int32 MaxPictureBytes = 4 * 1024 * 1024;
	struct FPicture
	{
		FString Digest;
		int32 Size = 0;

		bool IsSet() const { return Size != 0; }
		bool IsValid() const;
		bool Matches(TConstArrayView<uint8> Data) const;
		FString Filename() const { return Digest + TEXT(".png"); }
	};

	struct FRelease : FEGRunConfigSnapshot
	{
		FPicture Picture;
	};
	// Exactly 32 raw bytes in canonical, padded Base64. Network data cannot choose a key.
	constexpr int32 PublicKeyChars = 44;
	bool ReadBaseline(FString& PublicKey, TArray<uint8>& Body, bool bPreview = false);
	bool Verify(TConstArrayView<uint8> Body, const FString& Key, FEGRunConfigSnapshot& Out);
	bool AllowedAddress(const FString& URL);
	bool ReadFile(const FString& Path, TArray<uint8>& Out, int32 Limit = MaxBytes);
	bool StoreFile(const FString& Path, TConstArrayView<uint8> Data, int32 Limit = MaxBytes);

	/** Only successfully verified canonical bytes can reach the pending slot.
	 *  Persistence happens before publication. The active copy is never mutated by a poll. */
	class FChannel
	{
	public:
		using FLoad = TFunction<bool(const FPicture&)>;
		bool Open(const FString& PublicKey, TConstArrayView<uint8> Base, TConstArrayView<uint8> Saved,
				  FLoad Load = {});
		bool Inspect(TConstArrayView<uint8> Body, FRelease& Out) const;
		bool Offer(TConstArrayView<uint8> Body, FLoad Load = {});
		bool Confirm(int32 ExpectedRevision, bool bAtTitle, TFunctionRef<bool(TConstArrayView<uint8>)> Save);
		const FRelease& Active() const { return Applied; }
		const TOptional<FRelease>& Candidate() const { return Pending; }
		int32 LatestRevision() const { return Pending ? Pending->Revision : Applied.Revision; }
		bool Ready() const { return !Key.IsEmpty(); }

	private:
		FString Key;
		FRelease Applied;
		TOptional<FRelease> Pending;
		TArray<uint8> Envelope;
		bool bApplying = false;
	};
} // namespace EGManifest
