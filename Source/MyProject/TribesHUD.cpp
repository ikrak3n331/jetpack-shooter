#include "TribesHUD.h"
#include "TribesCharacter.h"
#include "TribesMovementComponent.h"
#include "TribesGameState.h"
#include "TribesFlag.h"

#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "GameFramework/PlayerController.h"

ATribesHUD::ATribesHUD()
{
}

void ATribesHUD::DrawHUD()
{
	Super::DrawHUD();

	if (!Canvas)
	{
		return;
	}

	const float ScreenW = Canvas->SizeX;
	const float ScreenH = Canvas->SizeY;

	const ATribesCharacter* Character = Cast<ATribesCharacter>(GetOwningPawn());
	const ATribesGameState* State = GetWorld() ? GetWorld()->GetGameState<ATribesGameState>() : nullptr;

	DrawTopScoreStrip(State, ScreenW);
	DrawEdgeBars(Character, ScreenW, ScreenH);
	DrawStatusCluster(Character, ScreenW, ScreenH);
	DrawObjectiveState(Character, State, ScreenW, ScreenH);
	DrawCrosshair(ScreenW * 0.5f, ScreenH * 0.5f);
	DrawMatchOverBanner(State, ScreenW, ScreenH);
}

// -------------------------------------------------------------------- Primitives

void ATribesHUD::DrawPanel(float X, float Y, float Width, float Height)
{
	DrawRect(PanelColor, X, Y, Width, Height);
}

void ATribesHUD::DrawCenteredText(const FString& Text, const FLinearColor& Color, float CenterX, float Y, UFont* Font, float Scale)
{
	float TextW = 0.f;
	float TextH = 0.f;
	GetTextSize(Text, TextW, TextH, Font, Scale);

	DrawText(Text, Color, CenterX - TextW * 0.5f, Y, Font, Scale);
}

void ATribesHUD::DrawSegmentedBar(float X, float Y, float Width, float Height, float Percent,
	const FLinearColor& FillColor, int32 SegmentCount, bool bVertical)
{
	Percent = FMath::Clamp(Percent, 0.f, 1.f);
	SegmentCount = FMath::Max(1, SegmentCount);

	const float Gap = 2.f;

	if (bVertical)
	{
		const float SegHeight = (Height - Gap * (SegmentCount - 1)) / SegmentCount;
		for (int32 i = 0; i < SegmentCount; ++i)
		{
			// Fill from the bottom up.
			const float SegBottomPercent = static_cast<float>(i) / SegmentCount;
			const bool bFilled = Percent > SegBottomPercent;

			const float SegY = Y + Height - (i + 1) * SegHeight - i * Gap;
			DrawRect(bFilled ? FillColor : EmptySegmentColor, X, SegY, Width, SegHeight);
		}
	}
	else
	{
		const float SegWidth = (Width - Gap * (SegmentCount - 1)) / SegmentCount;
		for (int32 i = 0; i < SegmentCount; ++i)
		{
			const float SegLeftPercent = static_cast<float>(i) / SegmentCount;
			const bool bFilled = Percent > SegLeftPercent;

			const float SegX = X + i * (SegWidth + Gap);
			DrawRect(bFilled ? FillColor : EmptySegmentColor, SegX, Y, SegWidth, Height);
		}
	}
}

void ATribesHUD::DrawCrosshair(float CenterX, float CenterY)
{
	const FLinearColor CrosshairColor(0.65f, 1.f, 0.85f, 0.9f);

	const float Gap = 6.f;
	const float Len = 9.f;
	const float Thickness = 1.6f;

	DrawLine(CenterX - Gap - Len, CenterY, CenterX - Gap, CenterY, CrosshairColor, Thickness);
	DrawLine(CenterX + Gap, CenterY, CenterX + Gap + Len, CenterY, CrosshairColor, Thickness);
	DrawLine(CenterX, CenterY - Gap - Len, CenterX, CenterY - Gap, CrosshairColor, Thickness);
	DrawLine(CenterX, CenterY + Gap, CenterX, CenterY + Gap + Len, CrosshairColor, Thickness);

	DrawRect(CrosshairColor, CenterX - 1.f, CenterY - 1.f, 2.f, 2.f);
}

// -------------------------------------------------------------------- Top strip

void ATribesHUD::DrawTopScoreStrip(const ATribesGameState* State, float ScreenW)
{
	UFont* BigFont = GEngine->GetLargeFont();
	UFont* SmallFont = GEngine->GetMediumFont();

	const float StripW = 460.f;
	const float StripH = 52.f;
	const float StripX = (ScreenW - StripW) * 0.5f;
	const float StripY = 12.f;

	DrawPanel(StripX, StripY, StripW, StripH);

	const int32 BlueScore = State ? State->BlueScore : 0;
	const int32 RedScore = State ? State->RedScore : 0;
	const int32 Limit = State ? State->ScoreLimit : 5;

	const FLinearColor BlueColor = TribesTeam::GetColor(ETribesTeam::Blue);
	const FLinearColor RedColor = TribesTeam::GetColor(ETribesTeam::Red);

	// Team colour chips at each end of the strip.
	DrawRect(BlueColor, StripX + 10.f, StripY + 10.f, 8.f, StripH - 20.f);
	DrawRect(RedColor, StripX + StripW - 18.f, StripY + 10.f, 8.f, StripH - 20.f);

	DrawText(FString::FromInt(BlueScore), BlueColor, StripX + 30.f, StripY + 12.f, BigFont, 1.5f);

	const FString RedScoreText = FString::FromInt(RedScore);
	float RedW = 0.f, RedH = 0.f;
	GetTextSize(RedScoreText, RedW, RedH, BigFont, 1.5f);
	DrawText(RedScoreText, RedColor, StripX + StripW - 30.f - RedW, StripY + 12.f, BigFont, 1.5f);

	// Match clock.
	const float TimeRemaining = State ? State->MatchTimeRemaining : 0.f;
	const int32 Minutes = FMath::FloorToInt(TimeRemaining / 60.f);
	const int32 Seconds = FMath::FloorToInt(TimeRemaining) % 60;

	DrawCenteredText(FString::Printf(TEXT("%02d:%02d"), Minutes, Seconds),
		FLinearColor(0.9f, 1.f, 0.95f, 1.f), StripX + StripW * 0.5f, StripY + 8.f, BigFont, 1.4f);

	DrawCenteredText(FString::Printf(TEXT("FIRST TO %d"), Limit),
		FLinearColor(0.55f, 0.7f, 0.7f, 0.9f), StripX + StripW * 0.5f, StripY + 34.f, SmallFont, 0.85f);
}

// -------------------------------------------------------------------- Edge bars

void ATribesHUD::DrawEdgeBars(const ATribesCharacter* Character, float ScreenW, float ScreenH)
{
	const float BarW = 12.f;
	const float BarH = ScreenH * 0.34f;
	const float BarY = (ScreenH - BarH) * 0.5f;

	const float HealthPercent = Character ? Character->GetHealthPercent() : 0.f;

	float EnergyPercent = 0.f;
	if (Character && Character->GetTribesMovement())
	{
		EnergyPercent = Character->GetTribesMovement()->GetEnergyPercent();
	}

	DrawSegmentedBar(22.f, BarY, BarW, BarH, HealthPercent, HealthColor, 12, /*bVertical=*/true);
	DrawSegmentedBar(ScreenW - 22.f - BarW, BarY, BarW, BarH, EnergyPercent, EnergyColor, 12, /*bVertical=*/true);
}

// -------------------------------------------------------------------- Bottom clusters

void ATribesHUD::DrawStatusCluster(const ATribesCharacter* Character, float ScreenW, float ScreenH)
{
	UFont* BigFont = GEngine->GetLargeFont();
	UFont* SmallFont = GEngine->GetMediumFont();

	if (!Character)
	{
		return;
	}

	const UTribesMovementComponent* Movement = Character->GetTribesMovement();

	// ---- Bottom left: health over energy
	const float ClusterX = 56.f;
	const float ClusterY = ScreenH - 104.f;
	const float BarWidth = 268.f;

	DrawPanel(ClusterX - 10.f, ClusterY - 26.f, BarWidth + 128.f, 96.f);

	DrawText(TEXT("HEALTH"), FLinearColor(0.5f, 0.7f, 0.65f, 0.9f), ClusterX, ClusterY - 20.f, SmallFont, 0.8f);
	DrawSegmentedBar(ClusterX, ClusterY, BarWidth, 20.f, Character->GetHealthPercent(), HealthColor, 10, false);
	DrawText(FString::FromInt(FMath::CeilToInt(Character->Health)), HealthColor,
		ClusterX + BarWidth + 12.f, ClusterY - 4.f, BigFont, 1.3f);

	const float EnergyY = ClusterY + 34.f;
	DrawText(TEXT("ENERGY"), FLinearColor(0.5f, 0.7f, 0.75f, 0.9f), ClusterX, EnergyY - 18.f, SmallFont, 0.75f);

	if (Movement)
	{
		DrawSegmentedBar(ClusterX, EnergyY, BarWidth, 12.f, Movement->GetEnergyPercent(), EnergyColor, 10, false);
		DrawText(FString::FromInt(FMath::CeilToInt(Movement->Energy)), EnergyColor,
			ClusterX + BarWidth + 12.f, EnergyY - 4.f, SmallFont, 1.f);
	}

	// ---- Bottom right: ammo
	const FString AmmoText = FString::FromInt(Character->Ammo);
	float AmmoW = 0.f, AmmoH = 0.f;
	GetTextSize(AmmoText, AmmoW, AmmoH, BigFont, 2.2f);

	const float AmmoX = ScreenW - 90.f - AmmoW;
	const float AmmoY = ScreenH - 96.f;

	DrawPanel(AmmoX - 22.f, AmmoY - 12.f, AmmoW + 78.f, 74.f);
	DrawText(AmmoText, FLinearColor(0.85f, 0.95f, 1.f, 1.f), AmmoX, AmmoY, BigFont, 2.2f);
	DrawText(FString::Printf(TEXT("/ %d"), Character->MaxAmmo),
		FLinearColor(0.5f, 0.65f, 0.7f, 0.9f), AmmoX + AmmoW + 8.f, AmmoY + 22.f, SmallFont, 0.9f);
	DrawText(TEXT("SPINFUSOR"), FLinearColor(0.5f, 0.65f, 0.7f, 0.9f), AmmoX - 14.f, AmmoY + 46.f, SmallFont, 0.8f);

	// ---- Speedometer: the number that matters most in a skiing game.
	if (Movement)
	{
		const float SpeedKPH = Movement->GetSpeedKPH();
		const bool bFast = SpeedKPH > 120.f;
		const FLinearColor SpeedColor = bFast
			? FLinearColor(1.f, 0.75f, 0.25f, 1.f)
			: FLinearColor(0.7f, 0.9f, 0.95f, 0.95f);

		DrawCenteredText(FString::Printf(TEXT("%d"), FMath::RoundToInt(SpeedKPH)),
			SpeedColor, ScreenW * 0.5f, ScreenH * 0.5f + 64.f, BigFont, 1.6f);
		DrawCenteredText(TEXT("KPH"), FLinearColor(0.5f, 0.65f, 0.7f, 0.85f),
			ScreenW * 0.5f, ScreenH * 0.5f + 92.f, SmallFont, 0.8f);

		// Movement state readout, so it is obvious what the character is doing.
		FString StateText;
		if (Movement->IsJetpacking())
		{
			StateText = TEXT("JET");
		}
		else if (Movement->IsSkiing())
		{
			StateText = TEXT("SKI");
		}

		if (!StateText.IsEmpty())
		{
			DrawCenteredText(StateText, FLinearColor(0.35f, 1.f, 0.8f, 0.95f),
				ScreenW * 0.5f, ScreenH * 0.5f - 96.f, BigFont, 1.1f);
		}
	}
}

// -------------------------------------------------------------------- Objective

void ATribesHUD::DrawObjectiveState(const ATribesCharacter* Character, const ATribesGameState* State, float ScreenW, float ScreenH)
{
	UFont* SmallFont = GEngine->GetMediumFont();

	if (!State)
	{
		return;
	}

	auto FlagStatusText = [](const ATribesFlag* Flag) -> FString
	{
		if (!Flag)
		{
			return TEXT("--");
		}

		switch (Flag->GetState())
		{
		case EFlagState::AtBase:	return TEXT("HOME");
		case EFlagState::Carried:	return TEXT("TAKEN");
		case EFlagState::Dropped:	return TEXT("DROPPED");
		default:					return TEXT("--");
		}
	};

	const float StatusY = 74.f;

	DrawCenteredText(FString::Printf(TEXT("BLUE FLAG  %s"), *FlagStatusText(State->BlueFlag)),
		TribesTeam::GetColor(ETribesTeam::Blue), ScreenW * 0.5f - 110.f, StatusY, SmallFont, 0.85f);

	DrawCenteredText(FString::Printf(TEXT("RED FLAG  %s"), *FlagStatusText(State->RedFlag)),
		TribesTeam::GetColor(ETribesTeam::Red), ScreenW * 0.5f + 110.f, StatusY, SmallFont, 0.85f);

	if (Character && Character->IsCarryingFlag())
	{
		DrawCenteredText(TEXT("YOU HAVE THE ENEMY FLAG - RETURN TO YOUR BASE"),
			FLinearColor(1.f, 0.9f, 0.3f, 1.f), ScreenW * 0.5f, ScreenH * 0.5f - 140.f, SmallFont, 1.1f);
	}
}

void ATribesHUD::DrawMatchOverBanner(const ATribesGameState* State, float ScreenW, float ScreenH)
{
	if (!State || !State->bMatchOver)
	{
		return;
	}

	UFont* BigFont = GEngine->GetLargeFont();

	const FString Result = State->WinningTeam == ETribesTeam::None
		? TEXT("DRAW")
		: FString::Printf(TEXT("%s TEAM WINS"), State->WinningTeam == ETribesTeam::Blue ? TEXT("BLUE") : TEXT("RED"));

	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.55f), 0.f, ScreenH * 0.5f - 60.f, ScreenW, 120.f);
	DrawCenteredText(Result, TribesTeam::GetColor(State->WinningTeam), ScreenW * 0.5f, ScreenH * 0.5f - 20.f, BigFont, 2.4f);
}
