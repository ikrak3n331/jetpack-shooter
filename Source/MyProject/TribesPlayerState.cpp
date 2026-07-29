#include "TribesPlayerState.h"
#include "Net/UnrealNetwork.h"

ATribesPlayerState::ATribesPlayerState()
{
	SetReplicates(true);
}

void ATribesPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ATribesPlayerState, Team);
	DOREPLIFETIME(ATribesPlayerState, Kills);
	DOREPLIFETIME(ATribesPlayerState, Deaths);
	DOREPLIFETIME(ATribesPlayerState, Captures);
}
