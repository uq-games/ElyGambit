#include "EGManifest.h"

#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/Base64.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#if PLATFORM_WINDOWS
#define UI UI_ST
THIRD_PARTY_INCLUDES_START
#include <openssl/evp.h>
THIRD_PARTY_INCLUDES_END
#undef UI
#include "Windows/WindowsHWrapper.h"
#include "Windows/AllowWindowsPlatformTypes.h"
#include <bcrypt.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

namespace EGManifest
{
	namespace
	{
		bool CheckSignature(const TArray<uint8>& Data, const TArray<uint8>& Key, TArray<uint8>& Signature,
							const FString& Digest)
		{
#if PLATFORM_WINDOWS
			if (Signature.Num() != 64 || Data.IsEmpty())
			{
				return false;
			}
			BCRYPT_ALG_HANDLE Sha = nullptr;
			if (BCryptOpenAlgorithmProvider(&Sha, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0)
			{
				return false;
			}
			ON_SCOPE_EXIT
			{
				BCryptCloseAlgorithmProvider(Sha, 0);
			};
			BCRYPT_HASH_HANDLE Hash = nullptr;
			if (BCryptCreateHash(Sha, &Hash, nullptr, 0, nullptr, 0, 0) < 0)
			{
				return false;
			}
			ON_SCOPE_EXIT
			{
				BCryptDestroyHash(Hash);
			};
			uint8 Result[32];
			if (BCryptHashData(Hash, const_cast<uint8*>(Data.GetData()), Data.Num(), 0) < 0 ||
				BCryptFinishHash(Hash, Result, sizeof(Result), 0) < 0 ||
				!Digest.Equals(BytesToHex(Result, sizeof(Result)).ToLower(), ESearchCase::CaseSensitive))
			{
				return false;
			}

			// The envelope checksum is independent of the Ed25519 signature. Verify
			// the entire canonical payload once, using the engine's OpenSSL library.
			if (Key.Num() == 32)
			{
				EVP_PKEY* Issuer = EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, nullptr, Key.GetData(), Key.Num());
				if (!Issuer) return false;
				ON_SCOPE_EXIT { EVP_PKEY_free(Issuer); };
				EVP_MD_CTX* Context = EVP_MD_CTX_new();
				if (!Context) return false;
				ON_SCOPE_EXIT { EVP_MD_CTX_free(Context); };
				return EVP_DigestVerifyInit(Context, nullptr, nullptr, nullptr, Issuer) == 1 &&
					   EVP_DigestVerify(Context, Signature.GetData(), Signature.Num(), Data.GetData(), Data.Num()) == 1;
			}
#if WITH_DEV_AUTOMATION_TESTS
			// Historical P-256 fixtures stay covered. No legacy key is staged or
			// accepted by ReadBaseline and no legacy verifier is compiled in Shipping.
			if (Key.Num() != 64)
			{
				return false;
			}
			BCRYPT_ALG_HANDLE Curve = nullptr;
			if (BCryptOpenAlgorithmProvider(&Curve, BCRYPT_ECDSA_P256_ALGORITHM, nullptr, 0) < 0)
			{
				return false;
			}
			ON_SCOPE_EXIT
			{
				BCryptCloseAlgorithmProvider(Curve, 0);
			};
			struct FPublicPoint
			{
				BCRYPT_ECCKEY_BLOB Header{BCRYPT_ECDSA_PUBLIC_P256_MAGIC, 32};
				uint8 Coordinates[64];
			} Point;
			FMemory::Memcpy(Point.Coordinates, Key.GetData(), 64);
			BCRYPT_KEY_HANDLE PublicKey = nullptr;
			if (BCryptImportKeyPair(Curve, nullptr, BCRYPT_ECCPUBLIC_BLOB, &PublicKey, reinterpret_cast<uint8*>(&Point),
									sizeof(Point), 0) < 0)
			{
				return false;
			}
			ON_SCOPE_EXIT
			{
				BCryptDestroyKey(PublicKey);
			};
			return BCryptVerifySignature(PublicKey, nullptr, Result, sizeof(Result), Signature.GetData(),
										 Signature.Num(), 0) >= 0;
#else
			return false;
#endif
#else
			return false;
#endif
		}

		bool Decode(const FString& Encoded, TArray<uint8>& Out)
		{
			return !Encoded.IsEmpty() && FBase64::Decode(Encoded, Out) &&
				   Encoded.Equals(FBase64::Encode(Out), ESearchCase::CaseSensitive);
		}

		bool ParseFlat(TConstArrayView<uint8> Bytes, FString& Text, TSharedPtr<FJsonObject>& Object)
		{
			if (Bytes.Num() < 2 || Bytes.Num() > MaxBytes || Bytes[0] != '{' || Bytes.Last() != '}')
			{
				return false;
			}
			for (int32 I = 1; I < Bytes.Num() - 1; ++I)
			{
				const uint8 C = Bytes[I];
				if (C < 33 || C > 126 || C == '{' || C == '}' || C == '[' || C == ']' || C == '\\')
				{
					return false;
				}
			}
			Text = FString(Bytes.Num(), reinterpret_cast<const ANSICHAR*>(Bytes.GetData()));
			return FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Object) && Object.IsValid();
		}
	} // namespace

	bool ReadBaseline(FString& PublicKey, TArray<uint8>& Body)
	{
		const FString Root =
			FPaths::Combine(FPaths::ProjectPluginsDir(), TEXT("EGLivePatch"), TEXT("Resources"), TEXT("Ed25519"));
		TArray<uint8> Encoded, Raw;
		if (!ReadFile(Root / TEXT("manifest.pub"), Encoded) || Encoded.Num() != PublicKeyChars)
		{
			return false;
		}
		const FString Candidate(Encoded.Num(), reinterpret_cast<const ANSICHAR*>(Encoded.GetData()));
		if (!Decode(Candidate, Raw) || Raw.Num() != 32 || !ReadFile(Root / TEXT("base.json"), Body))
		{
			return false;
		}
		PublicKey = Candidate;
		return true;
	}

	bool Verify(TConstArrayView<uint8> Body, const FString& Key, FEGRunConfigSnapshot& Out)
	{
		FString Raw, Payload, Digest, Signature;
		TSharedPtr<FJsonObject> Outer;
		bool bPinnedLength = Key.Len() == PublicKeyChars;
#if WITH_DEV_AUTOMATION_TESTS
		bPinnedLength |= Key.Len() == 88;
#endif
		if (!bPinnedLength || !ParseFlat(Body, Raw, Outer) || Outer->Values.Num() != 3 ||
			!Outer->TryGetStringField(TEXT("payload"), Payload) || !Outer->TryGetStringField(TEXT("sha256"), Digest) ||
			!Outer->TryGetStringField(TEXT("signature"), Signature) || Digest.Len() != 64 || Signature.Len() != 88)
		{
			return false;
		}
		const auto Canonical = FString::Printf(TEXT("{\"payload\":\"%s\",\"sha256\":\"%s\",\"signature\":\"%s\"}"),
											   *Payload, *Digest, *Signature);
		if (!Raw.Equals(Canonical, ESearchCase::CaseSensitive))
		{
			return false;
		}
		TArray<uint8> Public, Data, Proof;
		if (!Decode(Key, Public) || !Decode(Payload, Data) || !Decode(Signature, Proof) ||
			!CheckSignature(Data, Public, Proof, Digest))
		{
			return false;
		}

		FString Plain;
		TSharedPtr<FJsonObject> Fields;
		FEGRunConfigSnapshot Parsed;
		if (!ParseFlat(Data, Plain, Fields) || !Fields->TryGetNumberField(TEXT("revision"), Parsed.Revision))
		{
			return false;
		}
		FString Expected;
		if (Parsed.Revision == 0)
		{
			Expected = TEXT("{\"product\":\"ElyGambit\",\"revision\":0,\"version\":\"1.0\"}");
		}
		else
		{
			int32 Gold = 0;
			if (!Fields->TryGetNumberField(TEXT("gold"), Gold))
			{
				return false;
			}
			Parsed.StartingGold = Gold;
			Expected =
				FString::Printf(TEXT("{\"gold\":%d,\"product\":\"ElyGambit\",\"revision\":%d,\"version\":\"1.0\"}"),
								Gold, Parsed.Revision);
		}
		if (!Parsed.IsValid() || !Plain.Equals(Expected, ESearchCase::CaseSensitive))
		{
			return false;
		}
		Out = Parsed;
		return true;
	}

	bool FChannel::Open(const FString& PublicKey, TConstArrayView<uint8> Base, TConstArrayView<uint8> Saved)
	{
		if (Ready() || bApplying || !Verify(Base, PublicKey, Applied) || Applied.Revision != 0)
		{
			if (!Ready())
			{
				Applied = {};
			}
			return false;
		}
		Key = PublicKey;
		if (Saved.IsEmpty())
		{
			return true;
		}
		FEGRunConfigSnapshot Last;
		if (!Verify(Saved, Key, Last) || Last.Revision <= 0)
		{
			return false;
		}
		Applied = Last;
		return true;
	}

	bool FChannel::Offer(TConstArrayView<uint8> Body)
	{
		FEGRunConfigSnapshot Next;
		if (!Ready() || bApplying || !Verify(Body, Key, Next))
		{
			return false;
		}
		const auto& Latest = Pending.IsSet() ? Pending.GetValue() : Applied;
		if (Next.Revision <= Latest.Revision)
		{
			return Next.Revision == Latest.Revision && Next.StartingGold == Latest.StartingGold;
		}
		Pending = Next;
		Envelope.Reset();
		Envelope.Append(Body.GetData(), Body.Num());
		return true;
	}

	bool FChannel::Confirm(int32 ExpectedRevision, bool bAtTitle, TFunctionRef<bool(TConstArrayView<uint8>)> Save)
	{
		if (!Ready() || bApplying || !bAtTitle || !Pending.IsSet() || ExpectedRevision != Pending->Revision ||
			ExpectedRevision <= Applied.Revision)
		{
			return false;
		}
		TGuardValue<bool> Guard(bApplying, true);
		if (!Save(Envelope))
		{
			return false;
		}
		Applied = Pending.GetValue();
		Pending.Reset();
		Envelope.Reset();
		return true;
	}

	bool ReadFile(const FString& Path, TArray<uint8>& Out)
	{
		Out.Reset();
		auto& Files = IFileManager::Get();
		const int64 Size = Files.FileSize(*Path);
		if (Size < 1 || Size > MaxBytes)
		{
			return false;
		}
		TUniquePtr<FArchive> Reader(Files.CreateFileReader(*Path));
		if (!Reader || Reader->TotalSize() != Size)
		{
			return false;
		}
		Out.SetNumUninitialized(int32(Size));
		Reader->Serialize(Out.GetData(), Size);
		return Reader->Close() && !Reader->IsError();
	}

	bool StoreFile(const FString& Path, TConstArrayView<uint8> Data)
	{
		if (Data.IsEmpty() || Data.Num() > MaxBytes)
		{
			return false;
		}
		auto& Files = IFileManager::Get();
		if (!Files.MakeDirectory(*FPaths::GetPath(Path), true))
		{
			return false;
		}
		const FString Scratch = Path + TEXT(".") + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".partial");
		bool bStored = false;
		ON_SCOPE_EXIT
		{
			if (!bStored)
			{
				Files.Delete(*Scratch, false, false, true);
			}
		};
		TUniquePtr<FArchive> Writer(Files.CreateFileWriter(*Scratch, FILEWRITE_NoReplaceExisting));
		if (!Writer)
		{
			return false;
		}
		Writer->Serialize(const_cast<uint8*>(Data.GetData()), Data.Num());
		if (!Writer->Close() || Writer->IsError())
		{
			return false;
		}
		Writer.Reset();
		// Replace in one directory; an invalid manifest never becomes an input for the next run.
#if PLATFORM_WINDOWS
		const auto From = Files.ConvertToAbsolutePathForExternalAppForWrite(*Scratch);
		const auto To = Files.ConvertToAbsolutePathForExternalAppForWrite(*Path);
		bStored = ::MoveFileExW(*From, *To, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#endif
		return bStored;
	}

	bool AllowedAddress(const FString& URL)
	{
		if (URL.Len() > 2048 || URL.Contains(TEXT("\\")) || URL.Contains(TEXT("@")) || URL.Contains(TEXT("#")))
		{
			return false;
		}
		for (TCHAR C : URL)
		{
			if (C <= 32 || C >= 127)
			{
				return false;
			}
		}
		const bool bTls = URL.StartsWith(TEXT("https://"), ESearchCase::CaseSensitive);
		if (!bTls && !URL.StartsWith(TEXT("http://"), ESearchCase::CaseSensitive))
		{
			return false;
		}
		FString Host, Path;
		if (!URL.Mid(bTls ? 8 : 7).Split(TEXT("/"), &Host, &Path) || Host.IsEmpty() || Path.IsEmpty())
		{
			return false;
		}
		FString Domain, Port;
		if (Host.Split(TEXT(":"), &Domain, &Port))
		{
			for (TCHAR C : Port)
			{
				if (!FChar::IsDigit(C))
				{
					return false;
				}
			}
			if (Port.IsEmpty() || Port.Len() > 5 || !Port.IsNumeric() || FCString::Atoi(*Port) < 1 ||
				FCString::Atoi(*Port) > 65535)
			{
				return false;
			}
			Host = Domain;
		}
		for (TCHAR C : Host)
		{
			if (!FChar::IsAlnum(C) && C != '.' && C != '-')
			{
				return false;
			}
		}
		return !Host.IsEmpty() && (bTls || Host == TEXT("127.0.0.1") || Host == TEXT("localhost"));
	}
} // namespace EGManifest
