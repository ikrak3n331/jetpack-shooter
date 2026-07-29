#include "TribesGameState.h"
#include "Net/UnrealNetwork.h"

ATribesGameState::ATribesGameState()
{
	PrimaryActorTick.bCanEverTick = false;
}

void ATribesGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ATribesGameState, BlueScore);
	DOREPLIFETIME(ATribesGameState, RedScore);
	DOREPLIFETIME(ATribesGameState, ScoreLimit);
	DOREPLIFETIME(ATribesGameState, MatchTimeRemaining);
	DOREPLIFETIME(ATribesGameState, bMatchOver);
	DOREPLIFETIME(ATribesGameState, WinningTeam);
	DOREPLIFETIME(ATribesGameState, BlueFlag);
	DOREPLIFETIME(ATribesGameState, RedFlag);
}

int32 ATribesGameState::GetScoreForTeam(ETribesTeam InTeam) const
{
	switch (InTeam)
	{
	case ETribesTeam::Blue:	return BlueScore;
	case ETribesTeam::Red:	return RedScore;
	default:				return 0;
	}
}

void ATribesGameState::AddScoreForTeam(ETribesTeam InTeam, int32 Amount)
{
	switch (InTeam)
	{
	case ETribesTeam::Blue:	BlueScore += Amount; break;
	case ETribesTeam::Red:	RedScore += Amount; break;
	default: break;
	}
}
