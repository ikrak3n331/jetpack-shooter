#include "TribesGameMode.h"
#include "TribesCharacter.h"
#include "TribesFlag.h"
#include "TribesGameState.h"
#include "TribesPlayerState.h"
#include "TribesPlayerController.h"
#include "TribesHUD.h"

#include "GameFramework/PlayerStart.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "TimerManager.h"

ATribesGameMode::ATribesGameMode()
{
	PrimaryActorTick.bCanEverTick = true;

	DefaultPawnClass = ATribesCharacter::StaticClass();
	PlayerControllerClass = ATribesPlayerController::StaticClass();
	PlayerStateClass = ATribesPlayerState::StaticClass();
	GameStateClass = ATribesGameState::StaticClass();
	HUDClass = ATribesHUD::StaticClass();

	bStartPlayersAsSpectators = false;
}

void ATribesGameMode::BeginPlay()
{
	Super::BeginPlay();

	TribesGameState = GetGameState<ATribesGameState>();
	if (TribesGameState)
	{
		TribesGameState->ScoreLimit = ScoreLimit;
		TribesGameState->MatchTimeRemaining = MatchDuration;
	}

	RegisterFlags();
}

void ATribesGameMode::RegisterFlags()
{
	if (!TribesGameState)
	{
		return;
	}

	TArray<AActor*> Flags;
	UGameplayStatics::GetAllActorsOfClass(this, ATribesFlag::StaticClass(), Flags);

	for (AActor* Actor : Flags)
	{
		ATribesFlag* Flag = Cast<ATribesFlag>(Actor);
		if (!Flag)
		{
			continue;
		}

		Flag->SetHomeTransform(Flag->GetActorTransform());

		if (Flag->GetTeam() == ETribesTeam::Blue)
		{
			TribesGameState->BlueFlag = Flag;
		}
		else if (Flag->GetTeam() == ETribesTeam::Red)
		{
			TribesGameState->RedFlag = Flag;
		}
	}
}

void ATribesGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!TribesGameState || TribesGameState->bMatchOver || MatchDuration <= 0.f)
	{
		return;
	}

	TribesGameState->MatchTimeRemaining = FMath::Max(0.f, TribesGameState->MatchTimeRemaining - DeltaSeconds);

	if (TribesGameState->MatchTimeRemaining <= 0.f)
	{
		const ETribesTeam Leader =
			TribesGameState->BlueScore > TribesGameState->RedScore ? ETribesTeam::Blue :
			TribesGameState->RedScore > TribesGameState->BlueScore ? ETribesTeam::Red :
			ETribesTeam::None;

		EndMatch(Leader);
	}
}

ETribesTeam ATribesGameMode::PickTeamForNewPlayer() const
{
	int32 BlueCount = 0;
	int32 RedCount = 0;

	if (const AGameStateBase* State = GameState)
	{
		for (const APlayerState* PS : State->PlayerArray)
		{
			const ATribesPlayerState* TribesPS = Cast<ATribesPlayerState>(PS);
			if (!TribesPS)
			{
				continue;
			}

			if (TribesPS->GetTeam() == ETribesTeam::Blue) { ++BlueCount; }
			else if (TribesPS->GetTeam() == ETribesTeam::Red) { ++RedCount; }
		}
	}

	return RedCount < BlueCount ? ETribesTeam::Red : ETribesTeam::Blue;
}

void ATribesGameMode::PostLogin(APlayerController* NewPlayer)
{
	// Assign the team before Super restarts the player, so spawn selection sees it.
	if (ATribesPlayerState* TribesPS = NewPlayer ? NewPlayer->GetPlayerState<ATribesPlayerState>() : nullptr)
	{
		if (TribesPS->GetTeam() == ETribesTeam::None)
		{
			TribesPS->SetTeam(PickTeamForNewPlayer());
		}
	}

	Super::PostLogin(NewPlayer);
}

AActor* ATribesGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	const ATribesPlayerState* TribesPS = Player ? Player->GetPlayerState<ATribesPlayerState>() : nullptr;
	const ETribesTeam Team = TribesPS ? TribesPS->GetTeam() : ETribesTeam::None;

	if (Team != ETribesTeam::None)
	{
		const FName DesiredTag = (Team == ETribesTeam::Blue) ? FName(TEXT("Blue")) : FName(TEXT("Red"));

		TArray<AActor*> Starts;
		UGameplayStatics::GetAllActorsOfClass(this, APlayerStart::StaticClass(), Starts);

		TArray<AActor*> TeamStarts;
		for (AActor* Actor : Starts)
		{
			const APlayerStart* Start = Cast<APlayerStart>(Actor);
			if (Start && Start->PlayerStartTag == DesiredTag)
			{
				TeamStarts.Add(Actor);
			}
		}

		if (TeamStarts.Num() > 0)
		{
			return TeamStarts[FMath::RandRange(0, TeamStarts.Num() - 1)];
		}
	}

	return Super::ChoosePlayerStart_Implementation(Player);
}

void ATribesGameMode::OnCharacterKilled(ATribesCharacter* Victim, AController* Killer)
{
	if (!Victim)
	{
		return;
	}

	AController* VictimController = Victim->GetController();

	if (ATribesPlayerState* VictimPS = VictimController ? VictimController->GetPlayerState<ATribesPlayerState>() : nullptr)
	{
		++VictimPS->Deaths;
	}

	// Suicides and team kills do not award a frag.
	if (Killer && Killer != VictimController)
	{
		if (ATribesPlayerState* KillerPS = Killer->GetPlayerState<ATribesPlayerState>())
		{
			const ATribesPlayerState* VictimPS = VictimController ? VictimController->GetPlayerState<ATribesPlayerState>() : nullptr;
			if (!VictimPS || KillerPS->GetTeam() != VictimPS->GetTeam())
			{
				++KillerPS->Kills;
			}
		}
	}

	Victim->SetLifeSpan(5.f);

	if (VictimController && TribesGameState && !TribesGameState->bMatchOver)
	{
		FTimerHandle RespawnHandle;
		FTimerDelegate RespawnDelegate;
		RespawnDelegate.BindUObject(this, &ATribesGameMode::RespawnController, VictimController);

		GetWorldTimerManager().SetTimer(RespawnHandle, RespawnDelegate, RespawnDelay, false);
	}
}

void ATribesGameMode::RespawnController(AController* Controller)
{
	if (!Controller || (TribesGameState && TribesGameState->bMatchOver))
	{
		return;
	}

	if (APawn* OldPawn = Controller->GetPawn())
	{
		Controller->UnPossess();
		OldPawn->Destroy();
	}

	RestartPlayer(Controller);
}

void ATribesGameMode::ScoreCapture(ATribesCharacter* Capturer, ATribesFlag* CapturedFlag)
{
	if (!Capturer || !CapturedFlag || !TribesGameState || TribesGameState->bMatchOver)
	{
		return;
	}

	const ETribesTeam ScoringTeam = Capturer->GetTeam();

	TribesGameState->AddScoreForTeam(ScoringTeam, 1);

	if (ATribesPlayerState* CapturerPS = Capturer->GetPlayerState<ATribesPlayerState>())
	{
		++CapturerPS->Captures;
	}

	Capturer->SetCarriedFlag(nullptr);
	CapturedFlag->ReturnHome();

	if (TribesGameState->GetScoreForTeam(ScoringTeam) >= ScoreLimit)
	{
		EndMatch(ScoringTeam);
	}
}

void ATribesGameMode::EndMatch(ETribesTeam Winner)
{
	if (!TribesGameState || TribesGameState->bMatchOver)
	{
		return;
	}

	TribesGameState->bMatchOver = true;
	TribesGameState->WinningTeam = Winner;

	// Freeze everyone where they stand.
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (APlayerController* PC = It->Get())
		{
			PC->SetIgnoreMoveInput(true);
			PC->SetIgnoreLookInput(true);
		}
	}
}
