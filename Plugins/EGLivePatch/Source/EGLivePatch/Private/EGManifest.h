#pragma once

#include "CoreMinimal.h"
#include "EGLivePatchProvider.h"

namespace EGManifest
{
	constexpr int32 MaxBytes = 4096;
	// Exactly 32 raw bytes in canonical, padded Base64. Network data cannot choose a key.
	constexpr int32 PublicKeyChars = 44;
	bool ReadBaseline(FString& PublicKey, TArray<uint8>& Body);
	bool Verify(TConstArrayView<uint8> Body, const FString& Key, FEGRunConfigSnapshot& Out);
	bool AllowedAddress(const FString& URL);
	bool ReadFile(const FString& Path, TArray<uint8>& Out);
	bool StoreFile(const FString& Path, TConstArrayView<uint8> Data);

	/** Only successfully verified canonical bytes can reach the pending slot.
	 *  Persistence happens before publication. The active copy is never mutated by a poll. */
	class FChannel
	{
	public:
		bool Open(const FString& PublicKey, TConstArrayView<uint8> Base, TConstArrayView<uint8> Saved);
		bool Offer(TConstArrayView<uint8> Body);
		bool Confirm(int32 ExpectedRevision, bool bAtTitle, TFunctionRef<bool(TConstArrayView<uint8>)> Save);
		const FEGRunConfigSnapshot& Active() const { return Applied; }
		const TOptional<FEGRunConfigSnapshot>& Candidate() const { return Pending; }
		bool Ready() const { return !Key.IsEmpty(); }

	private:
		FString Key;
		FEGRunConfigSnapshot Applied;
		TOptional<FEGRunConfigSnapshot> Pending;
		TArray<uint8> Envelope;
		bool bApplying = false;
	};
} // namespace EGManifest
