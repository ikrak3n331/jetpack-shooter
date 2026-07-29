#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"

#include "TribesCharacter.h"
#include "TribesMovementComponent.h"
#include "TribesMapBuilder.h"

#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "FileHelpers.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "UnrealClient.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace TribesTest
{
	static const TCHAR* ArenaMap = TEXT("/Game/Maps/L_TribesArena");

	/** Top of the long descent on the centre line; the map's best sustained ski route. */
	static constexpr float SkiStartU = 0.40f;
	static constexpr float SkiStartV = 0.50f;

	/** Long enough to measure a real run rather than the first few metres. */
	static constexpr float SkiDuration = 6.0f;

	static UWorld* GetPIEWorld()
	{
		if (GEditor && GEditor->PlayWorld)
		{
			return GEditor->PlayWorld;
		}

		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (Context.WorldType == EWorldType::PIE && Context.World())
			{
				return Context.World();
			}
		}

		return nullptr;
	}
}

/**
 * Drives a real PIE session and measures the two mechanics that define the game:
 * skiing must convert a downhill slope into speed, and the jetpack must lift against gravity
 * while draining and then regenerating energy.
 */
class FTribesMovementLatentCommand : public IAutomationLatentCommand
{
public:
	explicit FTribesMovementLatentCommand(FAutomationTestBase* InTest)
		: Test(InTest)
	{
	}

	virtual bool Update() override
	{
		UWorld* World = TribesTest::GetPIEWorld();
		if (!World)
		{
			return false;	// PIE still spinning up.
		}

		ATribesCharacter* Character = Cast<ATribesCharacter>(UGameplayStatics::GetPlayerCharacter(World, 0));
		if (!Character || !Character->GetTribesMovement())
		{
			return false;
		}

		UTribesMovementComponent* Movement = Character->GetTribesMovement();
		const float Now = World->GetTimeSeconds();

		switch (Phase)
		{
		case 0:
		{
			// Drop the character onto a known downhill stretch and let it settle.
			const float U = TribesTest::SkiStartU;
			const float V = TribesTest::SkiStartV;
			const float TerrainZ = UTribesMapBuilder::SampleTerrainHeight(U, V);

			const FVector Start(-50400.f + U * 100800.f, -50400.f + V * 100800.f, TerrainZ + 250.f);

			Character->SetActorLocation(Start, false, nullptr, ETeleportType::TeleportPhysics);
			Movement->Velocity = FVector::ZeroVector;
			Movement->bWantsToSki = false;
			Movement->bWantsToJetpack = false;

			PhaseStart = Now;
			Phase = 1;
			return false;
		}

		case 1:
		{
			// Settle on the ground before measuring.
			if (Now - PhaseStart < 1.5f)
			{
				return false;
			}

			if (!Movement->IsMovingOnGround())
			{
				if (Now - PhaseStart > 6.f)
				{
					Test->AddError(TEXT("Ski test: character never reached the ground after teleport."));
					return true;
				}
				return false;
			}

			SkiStartLocation = Character->GetActorLocation();
			SkiStartSpeed = Movement->Velocity.Size();

			Movement->bWantsToSki = true;

			PhaseStart = Now;
			Phase = 2;
			return false;
		}

		case 2:
		{
			PeakSpeed = FMath::Max(PeakSpeed, Movement->Velocity.Size());

			if (Now - PhaseStart < TribesTest::SkiDuration)
			{
				return false;
			}

			const float EndSpeed = Movement->Velocity.Size();
			const float Descended = SkiStartLocation.Z - Character->GetActorLocation().Z;

			UE_LOG(LogTemp, Display,
				TEXT("TRIBESTEST Ski: %.0f -> %.0f uu/s over %.0fs | peak %.0f uu/s (%.0f kph) | descended %.0f uu | skiing=%s"),
				SkiStartSpeed, EndSpeed, TribesTest::SkiDuration, PeakSpeed, PeakSpeed * 0.036f, Descended,
				Movement->IsSkiing() ? TEXT("true") : TEXT("false"));

			Test->TestTrue(
				FString::Printf(TEXT("Skiing downhill should build speed past 400 uu/s (got %.0f)"), EndSpeed),
				EndSpeed > 400.f);

			Test->TestTrue(
				FString::Printf(TEXT("Skiing should accelerate the character (start %.0f, end %.0f)"), SkiStartSpeed, EndSpeed),
				EndSpeed > SkiStartSpeed + 200.f);

			Test->TestTrue(
				FString::Printf(TEXT("Skiing should lose altitude (descended %.0f uu)"), Descended),
				Descended > 100.f);

			// Hand over to the carving phase, still skiing.
			CarveStartHeading = Movement->Velocity.GetSafeNormal2D();
			CarveStartSpeed = Movement->Velocity.Size2D();

			PhaseStart = Now;
			Phase = 5;
			return false;
		}

		case 5:
		{
			// Hold strafe-right and see whether the ski line actually bends.
			const FVector TravelDirection = Movement->Velocity.GetSafeNormal2D();
			const FVector RightOfTravel = FVector::CrossProduct(FVector::UpVector, TravelDirection);
			Character->AddMovementInput(RightOfTravel, 1.f);

			if (Now - PhaseStart < 1.5f)
			{
				return false;
			}

			const FVector EndHeading = Movement->Velocity.GetSafeNormal2D();
			const float EndSpeed = Movement->Velocity.Size2D();

			const float TurnDegrees = FMath::RadiansToDegrees(
				FMath::Acos(FMath::Clamp(FVector::DotProduct(CarveStartHeading, EndHeading), -1.f, 1.f)));

			const float SpeedChangePercent = CarveStartSpeed > 1.f
				? (EndSpeed - CarveStartSpeed) / CarveStartSpeed * 100.f
				: 0.f;

			UE_LOG(LogTemp, Display,
				TEXT("TRIBESTEST Carve: strafe-right for 1.5s turned heading %.1f deg, horizontal speed %.0f -> %.0f (%+.1f%%)"),
				TurnDegrees, CarveStartSpeed, EndSpeed, SpeedChangePercent);

			Test->TestTrue(
				FString::Printf(TEXT("Strafing while skiing should steer the line (turned %.1f deg)"), TurnDegrees),
				TurnDegrees > 5.f);

			// The carve itself preserves speed exactly, but turning changes how the slope is
			// aligned under you, so gravity legitimately does more or less work afterwards.
			// This is a sanity bound on that, not a claim that carving is speed-neutral.
			Test->TestTrue(
				FString::Printf(TEXT("Carving should not run away with speed (changed %+.1f%%)"), SpeedChangePercent),
				SpeedChangePercent < 60.f);

			Movement->bWantsToSki = false;
			Movement->bWantsToJetpack = true;

			JetStartZ = Character->GetActorLocation().Z;
			JetStartEnergy = Movement->Energy;

			PhaseStart = Now;
			Phase = 3;
			return false;
		}

		case 3:
		{
			// Capture the ignition burst on the very first frame of thrust.
			if (!bCapturedBurst)
			{
				BurstVelocityZ = Movement->Velocity.Z;
				JetHorizontalStart = Movement->Velocity.Size2D();
				bCapturedBurst = true;

				UE_LOG(LogTemp, Display,
					TEXT("TRIBESTEST Jet burst: vz immediately after ignition = %.0f uu/s (impulse %.0f)"),
					BurstVelocityZ, Movement->JetpackBurstImpulse);

				Test->TestTrue(
					FString::Printf(TEXT("Ignition should produce an immediate upward pop (vz %.0f)"), BurstVelocityZ),
					BurstVelocityZ >= Movement->JetpackBurstImpulse * 0.9f);
			}

			// Hold forward while jetting to exercise directional air thrust.
			Character->AddMovementInput(FVector(1.f, 0.f, 0.f), 1.f);

			if (Now - PhaseStart < 1.2f)
			{
				return false;
			}

			const float JetHorizontalEnd = Movement->Velocity.Size2D();
			UE_LOG(LogTemp, Display,
				TEXT("TRIBESTEST Jet steering: horizontal %.0f -> %.0f uu/s while holding forward"),
				JetHorizontalStart, JetHorizontalEnd);

			Test->TestTrue(
				FString::Printf(TEXT("Jetting with a direction held should change horizontal velocity (%.0f -> %.0f)"),
					JetHorizontalStart, JetHorizontalEnd),
				FMath::Abs(JetHorizontalEnd - JetHorizontalStart) > 50.f);

			const float RiseRate = Movement->Velocity.Z;
			const float Climbed = Character->GetActorLocation().Z - JetStartZ;
			const float EnergyUsed = JetStartEnergy - Movement->Energy;

			UE_LOG(LogTemp, Display,
				TEXT("TRIBESTEST Jetpack: vz=%.0f uu/s, climbed %.0f uu, energy %.1f -> %.1f"),
				RiseRate, Climbed, JetStartEnergy, Movement->Energy);

			Test->TestTrue(
				FString::Printf(TEXT("Jetpack should produce upward velocity (got %.0f uu/s)"), RiseRate),
				RiseRate > 100.f);

			Test->TestTrue(
				FString::Printf(TEXT("Jetpack should drain energy (used %.1f)"), EnergyUsed),
				EnergyUsed > 1.f);

			Movement->bWantsToJetpack = false;
			RegenStartEnergy = Movement->Energy;

			PhaseStart = Now;
			Phase = 4;
			return false;
		}

		case 4:
		{
			if (Now - PhaseStart < 1.5f)
			{
				return false;
			}

			const float Regained = Movement->Energy - RegenStartEnergy;

			UE_LOG(LogTemp, Display, TEXT("TRIBESTEST Energy regen: %.1f -> %.1f over 1.5s"),
				RegenStartEnergy, Movement->Energy);

			Test->TestTrue(
				FString::Printf(TEXT("Energy should regenerate when the jetpack is off (regained %.1f)"), Regained),
				Regained > 1.f);

			return true;
		}

		default:
			return true;
		}
	}

private:
	FAutomationTestBase* Test;

	int32 Phase = 0;
	float PhaseStart = 0.f;

	FVector SkiStartLocation = FVector::ZeroVector;
	float SkiStartSpeed = 0.f;
	float PeakSpeed = 0.f;
	FVector CarveStartHeading = FVector::ZeroVector;
	float CarveStartSpeed = 0.f;
	bool bCapturedBurst = false;
	float BurstVelocityZ = 0.f;
	float JetHorizontalStart = 0.f;
	float JetStartZ = 0.f;
	float JetStartEnergy = 0.f;
	float RegenStartEnergy = 0.f;
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTribesMovementTest,
	"Tribes.Movement.SkiAndJetpack",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTribesMovementTest::RunTest(const FString& Parameters)
{
	UEditorLoadingAndSavingUtils::LoadMap(TribesTest::ArenaMap);

	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FTribesMovementLatentCommand(this));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());

	return true;
}

/** Fires the player at the arena edge at full ski speed and checks the barrier holds. */
class FTribesBarrierCommand : public IAutomationLatentCommand
{
public:
	explicit FTribesBarrierCommand(FAutomationTestBase* InTest)
		: Test(InTest)
	{
	}

	virtual bool Update() override
	{
		UWorld* World = TribesTest::GetPIEWorld();
		if (!World)
		{
			return false;
		}

		ATribesCharacter* Character = Cast<ATribesCharacter>(UGameplayStatics::GetPlayerCharacter(World, 0));
		if (!Character || !Character->GetTribesMovement())
		{
			return false;
		}

		UTribesMovementComponent* Movement = Character->GetTribesMovement();
		const float Now = World->GetTimeSeconds();

		if (Phase == 0)
		{
			// Launch high enough to clear the raised terrain rim, otherwise the rim stops the
			// player first and the barrier is never actually exercised.
			const FVector Launch(40000.f, 0.f, 14000.f);

			Character->SetActorLocation(Launch, false, nullptr, ETeleportType::TeleportPhysics);
			Movement->SetMovementMode(MOVE_Falling);
			Movement->Velocity = FVector(12000.f, 0.f, 0.f);

			PhaseStart = Now;
			Phase = 1;
			return false;
		}

		MaxReachedX = FMath::Max(MaxReachedX, Character->GetActorLocation().X);

		if (Now - PhaseStart < 3.0f)
		{
			return false;
		}

		UE_LOG(LogTemp, Display,
			TEXT("TRIBESTEST Barrier: launched east at 12000 uu/s from Z=14000, furthest X reached %.0f (wall at 50400)"),
			MaxReachedX);

		Test->TestTrue(
			FString::Printf(TEXT("Barrier should stop the player leaving the arena (reached X %.0f)"), MaxReachedX),
			MaxReachedX < 50400.f);

		// Guard against a false pass: if the player never got near the wall, something else
		// stopped them and this test proved nothing about the barrier.
		Test->TestTrue(
			FString::Printf(TEXT("Player should actually reach the barrier to test it (reached X %.0f)"), MaxReachedX),
			MaxReachedX > 45000.f);

		return true;
	}

private:
	FAutomationTestBase* Test;
	int32 Phase = 0;
	float PhaseStart = 0.f;
	float MaxReachedX = -100000.f;
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTribesBarrierTest,
	"Tribes.Map.BarrierBlocksExit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTribesBarrierTest::RunTest(const FString& Parameters)
{
	UEditorLoadingAndSavingUtils::LoadMap(TribesTest::ArenaMap);

	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FTribesBarrierCommand(this));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());

	return true;
}

/** Starts PIE, lets the scene settle, and captures a screenshot with the HUD visible. */
class FTribesScreenshotCommand : public IAutomationLatentCommand
{
public:
	virtual bool Update() override
	{
		UWorld* World = TribesTest::GetPIEWorld();
		if (!World)
		{
			return false;
		}

		if (StartTime < 0.f)
		{
			// Put the camera out on the terrain looking down a slope, so the capture actually
			// shows the ground surface rather than the base deck.
			if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0))
			{
				// Out on the terrain facing the eastern barrier, so the capture shows both the
				// ground surface up close and the boundary grid a couple of hundred metres away.
				const float U = 0.80f;
				const float V = 0.50f;
				const FVector Spot(
					-50400.f + U * 100800.f,
					-50400.f + V * 100800.f,
					UTribesMapBuilder::SampleTerrainHeight(U, V) + 260.f);

				Pawn->SetActorLocation(Spot, false, nullptr, ETeleportType::TeleportPhysics);

				if (AController* Controller = Pawn->GetController())
				{
					Controller->SetControlRotation(FRotator(-5.f, 0.f, 0.f));
				}

				// The player's own armour is OwnerNoSee, so stand a second character in front of
				// the camera to actually see the assembled model.
				FActorSpawnParameters SpawnParams;
				SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

				const FVector TargetSpot = Spot + FVector(320.f, 0.f, -60.f);
				World->SpawnActor<ATribesCharacter>(
					ATribesCharacter::StaticClass(), TargetSpot, FRotator(0.f, 180.f, 0.f), SpawnParams);
			}


			StartTime = World->GetTimeSeconds();
			return false;
		}

		const float Elapsed = World->GetTimeSeconds() - StartTime;

		// Give shaders, streaming and the sky capture time to settle before capturing.
		if (Elapsed < 4.f)
		{
			return false;
		}

		if (!bRequested)
		{
			const FString Path = FPaths::ProjectSavedDir() / TEXT("Screenshots") / TEXT("TribesArena.png");
			FScreenshotRequest::RequestScreenshot(Path, /*bInShowUI=*/true, /*bAddFilenameSuffix=*/false);

			UE_LOG(LogTemp, Display, TEXT("TRIBESTEST Screenshot requested: %s"), *Path);

			bRequested = true;
			return false;
		}

		// Hold a few more frames so the capture actually flushes to disk.
		return Elapsed > 6.f;
	}

private:
	float StartTime = -1.f;
	bool bRequested = false;
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTribesScreenshotTest,
	"Tribes.Map.Screenshot",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTribesScreenshotTest::RunTest(const FString& Parameters)
{
	UEditorLoadingAndSavingUtils::LoadMap(TribesTest::ArenaMap);

	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FTribesScreenshotCommand());
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());

	return true;
}

/** The generated terrain must actually contain skiable grades, not just gentle undulation. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTribesTerrainProfileTest,
	"Tribes.Map.TerrainIsSkiable",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTribesTerrainProfileTest::RunTest(const FString& Parameters)
{
	constexpr int32 Samples = 200;
	constexpr float ExtentUU = 100800.f;

	int32 SteepSegments = 0;
	float MaxSlopeDegrees = 0.f;

	float PreviousHeight = UTribesMapBuilder::SampleTerrainHeight(0.f, 0.5f);

	for (int32 i = 1; i <= Samples; ++i)
	{
		const float U = static_cast<float>(i) / Samples;
		const float Height = UTribesMapBuilder::SampleTerrainHeight(U, 0.5f);

		const float Run = ExtentUU / Samples;
		const float SlopeDegrees = FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(Height - PreviousHeight), Run));

		if (SlopeDegrees > 8.f)
		{
			++SteepSegments;
		}
		MaxSlopeDegrees = FMath::Max(MaxSlopeDegrees, SlopeDegrees);

		PreviousHeight = Height;
	}

	UE_LOG(LogTemp, Display, TEXT("TRIBESTEST Terrain: %d/%d segments steeper than 8deg, max %.1fdeg"),
		SteepSegments, Samples, MaxSlopeDegrees);

	TestTrue(TEXT("Terrain should offer a meaningful number of skiable grades"), SteepSegments > Samples / 8);
	TestTrue(TEXT("Terrain should contain at least one properly steep face"), MaxSlopeDegrees > 15.f);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
