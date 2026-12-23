#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "EGManifest.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"

namespace EGManifestTest
{
	// Signed by a separate ephemeral key. The production trust anchor never accepts these fixtures.
	static const FString Key =
		TEXT("mKI4VYyNftk+k+fYPKIf16tHjZ0VNkW7IsWLhUh2DGh6kgS2Vdfe2P8jt1LcNcjrt9JWtjneTjCmd0mf9yVSxQ==");
	static TArray<uint8> Bytes(const ANSICHAR* Text)
	{
		return TArray<uint8>(reinterpret_cast<const uint8*>(Text), FCStringAnsi::Strlen(Text));
	}
	static const TArray<uint8> Baseline = Bytes(
		R"EG({"payload":"eyJwcm9kdWN0IjoiRWx5R2FtYml0IiwicmV2aXNpb24iOjAsInZlcnNpb24iOiIxLjAifQ==","sha256":"e1c77b854a253f3cb79b1f8fdbf84eb379641801452d33c0642e483a1bfbd894","signature":"3ZALRUW4B15piqEIWyW/635VpfPtROqBTW9Vg+bg5GuQD+EpItMmuq5NhntOo9ki486brqZMd9wdOXZ2hoH5xQ=="})EG");
	static const TArray<uint8> First = Bytes(
		R"EG({"payload":"eyJnb2xkIjo5LCJwcm9kdWN0IjoiRWx5R2FtYml0IiwicmV2aXNpb24iOjQsInZlcnNpb24iOiIxLjAifQ==","sha256":"c929a30aa0b821dacd67777bb591d1cc2587224d824f3b399ca9da03becf6b51","signature":"xgFZjuhqgwr+AVXSYThzKOvr4HIa307PJabH6CtRPMJ8yhBhiv/4BcbyksYW8pkMzpCLq/wwwMXxeR5wYZJRZQ=="})EG");
	static const TArray<uint8> Next = Bytes(
		R"EG({"payload":"eyJnb2xkIjo3LCJwcm9kdWN0IjoiRWx5R2FtYml0IiwicmV2aXNpb24iOjYsInZlcnNpb24iOiIxLjAifQ==","sha256":"288325bf6a54a8b50d5e61789c70729164540c4ea231003320f18303b95b41e8","signature":"ce3yS4fmVF6FSvryZk6c4JUWAwCeYpisQF4h8HQN4robsFw+MYuW5uL8+pUHjh6VBQp2eO8g7HWjgGdA+lycbw=="})EG");
	static const TArray<uint8> Conflicting = Bytes(
		R"EG({"payload":"eyJnb2xkIjo4LCJwcm9kdWN0IjoiRWx5R2FtYml0IiwicmV2aXNpb24iOjQsInZlcnNpb24iOiIxLjAifQ==","sha256":"98a9b2289eef52e0f3915819302fd863baddce68fb70fbaa81b148c7295af3d1","signature":"EhmXHVSOXMQO4VRc4DON58WFjWpJRujlTVgzdI5ex3QaLcptTMmFGSdEbR5+rNQ3qi39/z8kjjHrhLykJq+i8g=="})EG");

} // namespace EGManifestTest

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGSignatureContract, "ElyGambit.Contract.LivePatch.SignedBaselineAndValidation",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGSignatureContract::RunTest(const FString&)
{
	using namespace EGManifestTest;
	const FString Root = FPaths::Combine(FPaths::ProjectPluginsDir(), TEXT("EGLivePatch"), TEXT("Resources"));
	TArray<uint8> Public, Embedded;
	if (!TestTrue(TEXT("Staged key and base"), EGManifest::ReadFile(Root / TEXT("manifest.pub"), Public) &&
												   Public.Num() == 88 &&
												   EGManifest::ReadFile(Root / TEXT("base.json"), Embedded)))
	{
		return false;
	}
	const FString Shipped(Public.Num(), reinterpret_cast<const ANSICHAR*>(Public.GetData()));
	FEGRunConfigSnapshot Snapshot;
	TestTrue(TEXT("Embedded baseline is signed"), EGManifest::Verify(Embedded, Shipped, Snapshot) &&
													  Snapshot.IsValid() && !Snapshot.Revision &&
													  !Snapshot.StartingGold.IsSet());
	TestFalse(TEXT("No trust in the test issuer"), EGManifest::Verify(First, Shipped, Snapshot));
	TestTrue(TEXT("Signed revision"),
			 EGManifest::Verify(First, Key, Snapshot) && Snapshot.Revision == 4 && Snapshot.StartingGold.Get(-1) == 9);
	bool bAllRejected = true;
	for (int32 I = 0; I < First.Num(); ++I)
	{
		auto Damaged = First;
		Damaged[I] = Damaged[I] == 'a' ? 'b' : 'a';
		if (EGManifest::Verify(Damaged, Key, Snapshot))
		{
			bAllRejected = false;
			break;
		}
	}
	TestTrue(TEXT("Changing any byte is detected"), bAllRejected);
	TestEqual(TEXT("Invalid data cannot change the last output"), Snapshot.Revision, 4);
	TestTrue(TEXT("HTTPS or literal loopback"),
			 EGManifest::AllowedAddress(TEXT("https://content.example/manifest.json")) &&
				 EGManifest::AllowedAddress(TEXT("http://127.0.0.1:8001/manifest.json")));
	for (const TCHAR* Bad :
		 {TEXT("http://localhost.other/t"), TEXT("http://localhost@other/x"), TEXT("http://127.0.0.1:0/x"),
		  TEXT("http://127.0.0.1:1.2/x"), TEXT("file:///local"), TEXT("https:///nohost"), TEXT("http://site/x")})
	{
		TestFalse(Bad, EGManifest::AllowedAddress(Bad));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGConfirmationContract, "ElyGambit.Contract.LivePatch.MenuConfirmationSnapshot",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGConfirmationContract::RunTest(const FString&)
{
	using namespace EGManifestTest;
	EGManifest::FChannel Channel;
	TArray<uint8> Stored;
	auto Persist = [&](TConstArrayView<uint8> Data)
	{
		Stored.Reset();
		Stored.Append(Data.GetData(), Data.Num());
		TestFalse(TEXT("Nested offers during persistence are rejected"), Channel.Offer(Next));
		return true;
	};
	TestTrue(TEXT("Open"), Channel.Open(Key, Baseline, {}));
	const auto Before = Channel.Active();
	TestTrue(TEXT("Receive and repeat"), Channel.Offer(First) && Channel.Offer(First));
	TestFalse(TEXT("Conflicting revision rejected"), Channel.Offer(Conflicting));
	TestFalse(TEXT("No mid-round changes"), Channel.Confirm(4, false, Persist));
	TestTrue(TEXT("No writes during combat"), Stored.IsEmpty() && !Channel.Active().Revision);
	TestFalse(TEXT("Persistence failure"), Channel.Confirm(4, true, [](auto) { return false; }));
	TestTrue(TEXT("Persistence failure keeps pending intact"),
			 Channel.Candidate().IsSet() && !Channel.Active().Revision);
	TestTrue(TEXT("Return and confirm"), Channel.Confirm(4, true, Persist));
	const auto Running = Channel.Active();
	TestTrue(TEXT("No mutation of prior snapshot"),
			 Before.IsValid() && !Before.StartingGold.IsSet() && Running.StartingGold.Get(0) == 9);
	TestFalse(TEXT("Exactly once"), Channel.Confirm(4, true, Persist));
	TestTrue(TEXT("Next signed revision available"), Channel.Offer(Next));
	TestFalse(TEXT("Stale modal"), Channel.Confirm(4, true, Persist));
	TestFalse(TEXT("No rollback"), Channel.Offer(First));
	TestTrue(TEXT("Next run only"), Channel.Confirm(6, true, Persist) && Channel.Active().StartingGold.Get(0) == 7 &&
										Running.StartingGold.Get(0) == 9 && !Channel.Candidate().IsSet());
	EGManifest::FChannel Reopened;
	TestTrue(TEXT("Reload re-verifies"), Reopened.Open(Key, Baseline, Stored) && Reopened.Active().Revision == 6);
	if (Stored.IsEmpty())
	{
		return false;
	}
	Stored[0] = 0;
	EGManifest::FChannel Corrupt;
	TestTrue(TEXT("Corrupt cache falls back to authored rules"), !Corrupt.Open(Key, Baseline, Stored) &&
																	 Corrupt.Ready() && !Corrupt.Active().Revision &&
																	 Corrupt.Offer(First));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGEd25519Release, "ElyGambit.Contract.LivePatch.Ed25519Release",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGEd25519Release::RunTest(const FString&)
{
	// Offline cryptography Ed25519 test vectors from an independent ephemeral issuer.
	const FString TestKey = TEXT("zp+axoJw6tHOSqojYl9+UPLZe/Fx4569r7ivP064sYI=");
	const auto Zero = EGManifestTest::Bytes(
		R"EG({"payload":"eyJwcm9kdWN0IjoiRWx5R2FtYml0IiwicmV2aXNpb24iOjAsInZlcnNpb24iOiIxLjAifQ==","sha256":"e1c77b854a253f3cb79b1f8fdbf84eb379641801452d33c0642e483a1bfbd894","signature":"VfhTt5orI3wApWw2NQZTY3uODjyziM2WkLkXjuddnuEdL7CMrDBiAZ2+3c3Gf+k7JTGujrMSQD73KsAOWMFIAg=="})EG");
	const auto Four = EGManifestTest::Bytes(
		R"EG({"payload":"eyJnb2xkIjo5LCJwcm9kdWN0IjoiRWx5R2FtYml0IiwicmV2aXNpb24iOjQsInZlcnNpb24iOiIxLjAifQ==","sha256":"c929a30aa0b821dacd67777bb591d1cc2587224d824f3b399ca9da03becf6b51","signature":"erMyHN//CKJ+ldHB+kG22Xu40FatmBqNoDZuRhZv3RsNPFwDsZmBvSAIGQtbysneae4aPJgOYa54YGHzguNtDw=="})EG");
	const auto Different = EGManifestTest::Bytes(
		R"EG({"payload":"eyJnb2xkIjo4LCJwcm9kdWN0IjoiRWx5R2FtYml0IiwicmV2aXNpb24iOjQsInZlcnNpb24iOiIxLjAifQ==","sha256":"98a9b2289eef52e0f3915819302fd863baddce68fb70fbaa81b148c7295af3d1","signature":"j6EDn0tfBFfszsHQBZMKE94HLpsECv6ISdm1iNg+rraEoWHaCfPL4dWuPFyqfPCgmgrSEcSod548O618/f8oBg=="})EG");
	const auto Six = EGManifestTest::Bytes(
		R"EG({"payload":"eyJnb2xkIjo3LCJwcm9kdWN0IjoiRWx5R2FtYml0IiwicmV2aXNpb24iOjYsInZlcnNpb24iOiIxLjAifQ==","sha256":"288325bf6a54a8b50d5e61789c70729164540c4ea231003320f18303b95b41e8","signature":"NlmDaPi3J+PhqQ8YuGwSDcssdpEi9Zq/v/MjmvAkZHGO+qpfgl+XOlbSinITvtyIDG7TURis7S3M2I6n8+cnDw=="})EG");

	FString Pinned;
	TArray<uint8> Base;
	if (!TestTrue(TEXT("Staged Ed25519 issuer"), EGManifest::ReadBaseline(Pinned, Base) && Pinned.Len() == 44))
	{
		return false;
	}
	FEGRunConfigSnapshot Snapshot;
	TestTrue(TEXT("Authored 1.0 economy"), EGManifest::Verify(Base, Pinned, Snapshot) &&
			 Snapshot.IsValid() && Snapshot.Revision == 0 && !Snapshot.StartingGold.IsSet());
	TestFalse(TEXT("Wrong issuer"), EGManifest::Verify(Zero, Pinned, Snapshot));
	TestFalse(TEXT("Old signature is not a fallback"), EGManifest::Verify(EGManifestTest::Baseline, Pinned, Snapshot));
	TestTrue(TEXT("Valid release fixture"), EGManifest::Verify(Four, TestKey, Snapshot) &&
			 Snapshot.Revision == 4 && Snapshot.StartingGold.Get(-1) == 9);
	for (int32 I = 0; I < Four.Num(); ++I)
	{
		auto Changed = Four;
		Changed[I] ^= 1;
		if (EGManifest::Verify(Changed, TestKey, Snapshot))
		{
			AddError(TEXT("Modified envelope was accepted"));
			return false;
		}
	}
	TestEqual(TEXT("Untrusted input does not replace a snapshot"), Snapshot.Revision, 4);
	EGManifest::FChannel Installed;
	TestTrue(TEXT("Boot using the packaged resources"), Installed.Open(Pinned, Base, {}));
	TestFalse(TEXT("No legacy issuer for cached or downloaded revisions"), Installed.Offer(EGManifestTest::First));
	TestFalse(TEXT("Test revision cannot affect the actual channel"), Installed.Offer(Four));
	TestFalse(TEXT("A second open cannot replace the pinned issuer"), Installed.Open(TestKey, Zero, {}));
	EGManifest::FChannel Channel;
	TestTrue(TEXT("Authenticated pending revision"), Channel.Open(TestKey, Zero, {}) && Channel.Offer(Four));
	TestFalse(TEXT("Same revision, conflicting content"), Channel.Offer(Different));
	TestFalse(TEXT("Revision zero is not an update"), Channel.Offer(Zero));
	TArray<uint8> Saved;
	auto Save = [&](TConstArrayView<uint8> Bytes)
	{
		Saved.Reset();
		Saved.Append(Bytes.GetData(), Bytes.Num());
		TestFalse(TEXT("No callback re-entry"), Channel.Offer(Six));
		return true;
	};
	TestFalse(TEXT("No mid-game update"), Channel.Confirm(4, false, Save));
	TestFalse(TEXT("No state change on write failure"), Channel.Confirm(4, true, [](auto) { return false; }));
	TestTrue(TEXT("No partial commit"), !Channel.Active().Revision && Channel.Candidate().IsSet() && Saved.IsEmpty());
	TestTrue(TEXT("Title confirmation persists exactly the signed bytes"), Channel.Confirm(4, true, Save) && Saved == Four);
	const auto Running = Channel.Active();
	TestTrue(TEXT("Fresh pending revision"), Channel.Offer(Six));
	TestFalse(TEXT("Reject stale UI"), Channel.Confirm(4, true, Save));
	TestFalse(TEXT("Reject rollback"), Channel.Offer(Four));
	TestTrue(TEXT("New snapshot on next run only"), Channel.Confirm(6, true, Save) && Saved == Six &&
			 Channel.Active().StartingGold.Get(-1) == 7 && Running.StartingGold.Get(-1) == 9);
	EGManifest::FChannel Reopened, Fallback;
	TestTrue(TEXT("Reload validates again"), Reopened.Open(TestKey, Zero, Saved) && Reopened.Active().Revision == 6);
	TestTrue(TEXT("Foreign cache rejected, baseline stays live"), !Fallback.Open(Pinned, Base, Saved) &&
			 Fallback.Ready() && !Fallback.Active().Revision && !Fallback.Active().StartingGold.IsSet());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEGStorageContract, "ElyGambit.Contract.LivePatch.BoundedStorage",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEGStorageContract::RunTest(const FString&)
{
	using namespace EGManifestTest;
	auto& Files = IFileManager::Get();
	const FString Path =
		FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation"), FGuid::NewGuid().ToString() + TEXT(".json"));
	ON_SCOPE_EXIT
	{
		Files.Delete(*Path, false, false, true);
	};
	TArray<uint8> Bytes, Large;
	Large.SetNumZeroed(EGManifest::MaxBytes + 1);
	TestTrue(TEXT("Store and replace"), EGManifest::StoreFile(Path, First) && EGManifest::StoreFile(Path, Next));
	TestFalse(TEXT("Reject oversized"), EGManifest::StoreFile(Path, Large));
	TestTrue(TEXT("Read last accepted bytes"), EGManifest::ReadFile(Path, Bytes) && Bytes == Next);
	return true;
}
#endif
