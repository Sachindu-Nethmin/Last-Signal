#include "OORHUD.h"
#include "OORDirector.h"
#include "OORHealthComponent.h"
#include "OORPlayerCombatComponent.h"
#include "OORGameInstance.h"
#include "OORRobot.h"
#include "OORCompanionDrone.h"
#include "EngineUtils.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
#include "Engine/Engine.h"
#include "CanvasItem.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

namespace OORHud
{
	static const FLinearColor Amber(1.f, 0.62f, 0.16f, 1.f);
	static const FLinearColor Paper(0.93f, 0.92f, 0.88f, 1.f);
	static const FLinearColor Dim(0.7f, 0.7f, 0.68f, 0.85f);
	static const FLinearColor Red(0.95f, 0.18f, 0.12f, 1.f);
	static const FLinearColor Back(0.f, 0.f, 0.f, 0.45f);
}

FVector2D AOORHUD::Measure(const FString& Text, float Size, bool bBold)
{
	AOORDirector* D = AOORDirector::Get(this);
	UFont* F = D ? D->GetHudFont(bBold) : GEngine->GetLargeFont();
	float W = 0.f, H = 0.f;
	const float Scale = Size / FMath::Max(1, F ? F->LegacyFontSize : 24);
	GetTextSize(Text, W, H, F, Scale);
	return FVector2D(W, H);
}

void AOORHUD::DrawTextAt(const FString& Text, float X, float Y, float Size, const FLinearColor& Color, bool bBold, bool bCenter, bool bRight, bool bShadow)
{
	if (Text.IsEmpty() || !Canvas) return;
	AOORDirector* D = AOORDirector::Get(this);
	UFont* F = D ? D->GetHudFont(bBold) : GEngine->GetLargeFont();
	const float Scale = Size / FMath::Max(1, F ? F->LegacyFontSize : 24);
	if (bCenter || bRight)
	{
		const FVector2D Sz = Measure(Text, Size, bBold);
		X -= bCenter ? Sz.X * 0.5f : Sz.X;
	}
	FCanvasTextItem Item(FVector2D(X, Y), FText::FromString(Text), F, Color);
	Item.Scale = FVector2D(Scale, Scale);
	Item.EnableShadow(bShadow ? FLinearColor(0.f, 0.f, 0.f, 0.6f * Color.A) : FLinearColor::Transparent, FVector2D(1.f, 1.f));
	Canvas->DrawItem(Item);
}

void AOORHUD::DrawHUD()
{
	Super::DrawHUD();
	AOORDirector* D = AOORDirector::Get(this);
	if (!Canvas || !D) return;

	const float S = Canvas->ClipY / 1080.f;   // design at 1080p, scale to any resolution

	if (UOORGameInstance* GI = Cast<UOORGameInstance>(GetGameInstance()))
	{
		if (GI->GetSave() && GI->GetSave()->bShowFPS)
		{
			const float Dt = GetWorld()->GetDeltaSeconds();
			if (Dt > 0.f) SmoothedFPS = FMath::Lerp(SmoothedFPS, 1.f / Dt, 0.05f);
			DrawTextAt(FString::Printf(TEXT("%d FPS"), FMath::RoundToInt(SmoothedFPS)), Canvas->ClipX - 24.f * S, 16.f * S, 16.f * S, OORHud::Dim, false, false, true);
		}
	}

	if (!D->bStarted || D->IsMenuOpen()) return;

	DrawDamage(D, S);
	DrawRobotMarks(D, S);
	DrawObjective(D, S);
	DrawMarker(D, S);
	if (!D->bPlayerDead)
	{
		DrawVitals(D, S);
		DrawAmmo(D, S);
		DrawCrosshair(D, S);
		DrawDroneStatus(D, S);
	}
	DrawToasts(D, S);
	// Door in reach: a steady prompt under the crosshair for as long as the player stands there.
	if (const int32 Door = D->GetDoorPrompt())
	{
		DrawTextAt(Door == 1 ? TEXT("PRESS  E  TO OPEN") : TEXT("PRESS  E  TO CLOSE"), Canvas->ClipX * 0.5f, Canvas->ClipY * 0.5f + 70.f * S, 20.f * S, OORHud::Amber, true, true);
	}
	DrawSubtitle(D, S);
}

void AOORHUD::DrawObjective(AOORDirector* D, float S)
{
	if (D->ObjectiveTitle.IsEmpty()) return;
	const float X = 48.f * S, Y = 44.f * S;
	DrawRect(OORHud::Amber, X, Y + 4.f * S, 3.f * S, 46.f * S);
	DrawTextAt(D->ObjectiveTitle, X + 16.f * S, Y, 16.f * S, OORHud::Amber, true);
	DrawTextAt(D->ObjectiveText, X + 16.f * S, Y + 20.f * S, 26.f * S, OORHud::Paper, true);
	if (D->IsPlayerInFactory())
	{
		const int32 N = D->GetHostilesNearFactory();
		DrawTextAt(N > 0 ? FString::Printf(TEXT("HOSTILES IN AREA  %d"), N) : FString(TEXT("AREA CLEAR")), X + 16.f * S, Y + 58.f * S, 17.f * S, N > 0 ? OORHud::Red : OORHud::Dim, true);
	}
}

void AOORHUD::DrawMarker(AOORDirector* D, float S)
{
	FVector Loc;
	FString Label;
	APlayerController* PC = GetOwningPlayerController();
	if (!PC || !D->HasMarker(Loc, Label)) return;
	APawn* Pawn = PC->GetPawn();
	if (!Pawn) return;

	FVector CamLoc;
	FRotator CamRot;
	PC->GetPlayerViewPoint(CamLoc, CamRot);
	const FVector Target = Loc + FVector(0, 0, 60.f);
	const bool bInFront = FVector::DotProduct(CamRot.Vector(), (Target - CamLoc).GetSafeNormal()) > 0.f;
	FVector2D P;
	const float Margin = 70.f * S;
	if (bInFront && PC->ProjectWorldLocationToScreen(Target, P, true))
	{
		P.X = FMath::Clamp(P.X, Margin, Canvas->ClipX - Margin);
		P.Y = FMath::Clamp(P.Y, Margin + 80.f * S, Canvas->ClipY - Margin - 120.f * S);
	}
	else
	{
		// Behind the camera: pin it to the screen edge on the correct side.
		const FVector Local = CamRot.UnrotateVector(Target - CamLoc);
		P.X = Local.Y >= 0.f ? Canvas->ClipX - Margin : Margin;
		P.Y = Canvas->ClipY * 0.5f;
	}
	const float Dist = FVector::Dist(Pawn->GetActorLocation(), Loc) / 100.f;
	const float R = 9.f * S;
	// Diamond
	const FVector2D Pts[4] = { P + FVector2D(0, -R), P + FVector2D(R, 0), P + FVector2D(0, R), P + FVector2D(-R, 0) };
	for (int32 i = 0; i < 4; ++i) DrawLine(Pts[i].X, Pts[i].Y, Pts[(i + 1) % 4].X, Pts[(i + 1) % 4].Y, OORHud::Amber, 2.f * S);
	DrawTextAt(Label, P.X, P.Y + 14.f * S, 15.f * S, OORHud::Amber, true, true);
	DrawTextAt(FString::Printf(TEXT("%dm"), FMath::RoundToInt(Dist)), P.X, P.Y + 32.f * S, 15.f * S, OORHud::Paper, true, true);
}

void AOORHUD::DrawVitals(AOORDirector* D, float S)
{
	UOORHealthComponent* H = D->GetPlayerHealth();
	if (!H) return;
	const float X = 48.f * S, Y = Canvas->ClipY - 86.f * S;
	const float W = 300.f * S, BarH = 8.f * S;
	const float Frac = H->GetFraction();
	const bool bLow = Frac < 0.3f;
	const float Pulse = bLow ? 0.6f + 0.4f * FMath::Sin(GetWorld()->GetRealTimeSeconds() * 8.f) : 1.f;
	DrawTextAt(TEXT("VITALS"), X, Y, 15.f * S, OORHud::Dim, true);
	DrawTextAt(FString::Printf(TEXT("%d"), FMath::CeilToInt(H->Health)), X + W, Y - 10.f * S, 30.f * S, bLow ? OORHud::Red : OORHud::Paper, true, false, true);
	DrawRect(OORHud::Back, X, Y + 26.f * S, W, BarH);
	FLinearColor C = bLow ? OORHud::Red : OORHud::Paper;
	C.A = Pulse;
	DrawRect(C, X, Y + 26.f * S, W * Frac, BarH);
	for (int32 i = 1; i < 10; ++i) DrawRect(FLinearColor(0, 0, 0, 0.5f), X + W * i / 10.f, Y + 26.f * S, 1.f * S, BarH);
}

void AOORHUD::DrawAmmo(AOORDirector* D, float S)
{
	UOORPlayerCombatComponent* C = D->GetPlayerCombat();
	if (!C) return;
	const float X = Canvas->ClipX - 48.f * S, Y = Canvas->ClipY - 108.f * S;
	const bool bEmpty = C->AmmoInMag == 0;
	DrawTextAt(TEXT("M84"), X, Y + 2.f * S, 15.f * S, OORHud::Dim, true, false, true);
	DrawTextAt(FString::Printf(TEXT("%02d"), C->AmmoInMag), X - 70.f * S, Y + 18.f * S, 48.f * S, bEmpty ? OORHud::Red : OORHud::Paper, true, false, true);
	DrawTextAt(FString::Printf(TEXT("/ %d"), C->ReserveAmmo), X, Y + 38.f * S, 24.f * S, OORHud::Dim, true, false, true);
	// Round pips
	const float PipW = 4.f * S, Gap = 3.f * S;
	for (int32 i = 0; i < C->MagazineSize; ++i)
	{
		const float PX = X - (i + 1) * (PipW + Gap);
		DrawRect(i < C->AmmoInMag ? OORHud::Amber : OORHud::Back, PX, Y + 80.f * S, PipW, 10.f * S);
	}
	if (C->bReloading) DrawTextAt(TEXT("RELOADING"), Canvas->ClipX * 0.5f, Canvas->ClipY * 0.5f + 40.f * S, 18.f * S, OORHud::Amber, true, true);
	else if (bEmpty && C->ReserveAmmo == 0) DrawTextAt(TEXT("NO AMMO"), Canvas->ClipX * 0.5f, Canvas->ClipY * 0.5f + 40.f * S, 18.f * S, OORHud::Red, true, true);
	else if (C->AmmoInMag <= 3) DrawTextAt(TEXT("R  RELOAD"), Canvas->ClipX * 0.5f, Canvas->ClipY * 0.5f + 40.f * S, 16.f * S, OORHud::Dim, true, true);
}

void AOORHUD::DrawCrosshair(AOORDirector* D, float S)
{
	UOORPlayerCombatComponent* C = D->GetPlayerCombat();
	const float CX = Canvas->ClipX * 0.5f, CY = Canvas->ClipY * 0.5f;
	const float Bloom = C ? C->CrosshairBloom : 0.f;
	const bool bAim = C && C->bAiming;
	const float Gap = (bAim ? 3.f : 7.f + Bloom * 14.f) * S;
	const float Len = (bAim ? 5.f : 8.f) * S;
	const FLinearColor Col(1.f, 1.f, 1.f, 0.85f);
	DrawLine(CX - Gap - Len, CY, CX - Gap, CY, Col, 2.f * S);
	DrawLine(CX + Gap, CY, CX + Gap + Len, CY, Col, 2.f * S);
	DrawLine(CX, CY + Gap, CX, CY + Gap + Len, Col, 2.f * S);
	if (!bAim) DrawLine(CX, CY - Gap - Len, CX, CY - Gap, Col, 2.f * S);

	if (C)
	{
		const float Since = GetWorld()->GetTimeSeconds() - C->LastHitMarkerTime;
		if (Since < 0.25f)
		{
			const float A = 1.f - Since / 0.25f;
			FLinearColor HC = C->bLastHitWasKill ? OORHud::Red : FLinearColor::White;
			HC.A = A;
			const float R1 = 6.f * S, R2 = 13.f * S;
			DrawLine(CX - R2, CY - R2, CX - R1, CY - R1, HC, 2.f * S);
			DrawLine(CX + R1, CY - R1, CX + R2, CY - R2, HC, 2.f * S);
			DrawLine(CX - R2, CY + R2, CX - R1, CY + R1, HC, 2.f * S);
			DrawLine(CX + R1, CY + R1, CX + R2, CY + R2, HC, 2.f * S);
		}
	}
}

void AOORHUD::DrawDamage(AOORDirector* D, float S)
{
	const float Since = GetWorld()->GetTimeSeconds() - D->LastHurtTime;
	UOORHealthComponent* H = D->GetPlayerHealth();
	const float Low = H ? FMath::Clamp(1.f - H->GetFraction() / 0.35f, 0.f, 1.f) : 0.f;
	const float A = FMath::Max(Since < 0.6f ? (1.f - Since / 0.6f) * 0.45f : 0.f, Low * 0.35f);
	if (A > 0.01f)
	{
		const float E = 90.f * S;
		const FLinearColor C(0.55f, 0.f, 0.f, A);
		DrawRect(C, 0, 0, Canvas->ClipX, E);
		DrawRect(C, 0, Canvas->ClipY - E, Canvas->ClipX, E);
		DrawRect(C, 0, E, E, Canvas->ClipY - 2 * E);
		DrawRect(C, Canvas->ClipX - E, E, E, Canvas->ClipY - 2 * E);
	}
	// Direction the last hit came from: an arc segment around the crosshair.
	if (Since < 1.2f)
	{
		APlayerController* PC = GetOwningPlayerController();
		APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		if (Pawn)
		{
			const FVector To = (D->LastHurtFrom - Pawn->GetActorLocation()).GetSafeNormal2D();
			const FRotator Yaw(0.f, PC->GetControlRotation().Yaw, 0.f);
			const FVector L = Yaw.UnrotateVector(To);
			const float Ang = FMath::Atan2(L.Y, L.X);
			const float CX = Canvas->ClipX * 0.5f, CY = Canvas->ClipY * 0.5f, R = 120.f * S;
			FLinearColor C = OORHud::Red;
			C.A = 1.f - Since / 1.2f;
			for (int32 i = -3; i < 3; ++i)
			{
				const float A0 = Ang + i * 0.08f, A1 = Ang + (i + 1) * 0.08f;
				DrawLine(CX + FMath::Sin(A0) * R, CY - FMath::Cos(A0) * R, CX + FMath::Sin(A1) * R, CY - FMath::Cos(A1) * R, C, 4.f * S);
			}
		}
	}
}

void AOORHUD::DrawSubtitle(AOORDirector* D, float S)
{
	if (!D->bHasSubtitle) return;
	const float T = D->SubtitleTime, Dur = D->CurrentSubtitle.Duration;
	const float A = FMath::Clamp(FMath::Min(T / 0.25f, (Dur - T) / 0.35f), 0.f, 1.f);
	const FString Line = D->CurrentSubtitle.Text;
	const float Size = 24.f * S;
	const FVector2D Sz = Measure(Line, Size, false);
	const float CX = Canvas->ClipX * 0.5f, Y = Canvas->ClipY - 190.f * S;
	DrawRect(FLinearColor(0, 0, 0, 0.55f * A), CX - Sz.X * 0.5f - 20.f * S, Y - 26.f * S, Sz.X + 40.f * S, Sz.Y + 40.f * S);
	FLinearColor SC = OORHud::Amber; SC.A = A;
	FLinearColor TC = OORHud::Paper; TC.A = A;
	DrawTextAt(D->CurrentSubtitle.Speaker, CX, Y - 20.f * S, 15.f * S, SC, true, true);
	DrawTextAt(Line, CX, Y, Size, TC, false, true);
}

void AOORHUD::DrawToasts(AOORDirector* D, float S)
{
	const float Now = GetWorld()->GetRealTimeSeconds();
	float Y = Canvas->ClipY * 0.36f;
	for (int32 i = D->Toasts.Num() - 1; i >= 0; --i)
	{
		const float Age = Now - D->Toasts[i].Time;
		if (Age > 3.f) continue;
		const float A = FMath::Clamp(FMath::Min(Age / 0.2f, (3.f - Age) / 0.6f), 0.f, 1.f);
		FLinearColor C = OORHud::Amber; C.A = A;
		DrawTextAt(D->Toasts[i].Text, Canvas->ClipX - 48.f * S, Y, 20.f * S, C, true, false, true);
		Y += 30.f * S;
	}
}

void AOORHUD::DrawRobotMarks(AOORDirector* D, float S)
{
	const float T = GetWorld()->GetTimeSeconds();
	APlayerController* PC = GetOwningPlayerController();
	if (!PC) return;
	FVector CamLoc; FRotator CamRot;
	PC->GetPlayerViewPoint(CamLoc, CamRot);
	for (TActorIterator<AOORRobot> It(GetWorld()); It; ++It)
	{
		AOORRobot* R = *It;
		if (R->IsDead() || R->MarkedUntil < T) continue;
		const FVector Top = R->GetActorLocation() + FVector(0, 0, 115.f);
		if (FVector::DotProduct(Top - CamLoc, CamRot.Vector()) <= 0.f) continue;
		const FVector P = Project(Top);
		const float Dist = FVector::Dist(CamLoc, Top) / 100.f;
		const float Fade = FMath::Clamp((R->MarkedUntil - T) / 0.6f, 0.f, 1.f);
		const float Sz = FMath::Clamp(900.f / FMath::Max(Dist, 1.f), 7.f, 16.f) * S;
		FLinearColor C = OORHud::Red; C.A = 0.9f * Fade;
		// Downward chevron above the robot's head.
		FCanvasLineItem L1(FVector2D(P.X - Sz, P.Y - Sz), FVector2D(P.X, P.Y));
		FCanvasLineItem L2(FVector2D(P.X + Sz, P.Y - Sz), FVector2D(P.X, P.Y));
		L1.LineThickness = L2.LineThickness = 2.5f * S;
		L1.SetColor(C); L2.SetColor(C);
		Canvas->DrawItem(L1); Canvas->DrawItem(L2);
		FLinearColor TC = OORHud::Paper; TC.A = 0.75f * Fade;
		DrawTextAt(FString::Printf(TEXT("%dm"), FMath::RoundToInt(Dist)), P.X, P.Y - Sz - 18.f * S, 13.f * S, TC, false, true);
	}
}

void AOORHUD::DrawDroneStatus(AOORDirector* D, float S)
{
	AOORCompanionDrone* K = D->GetDrone();
	if (!K) return;
	const float X = 48.f * S, Y = Canvas->ClipY - 140.f * S;
	const float Ping = K->GetPingCooldownLeft();
	const float Heal = K->GetHealCooldownLeft();
	DrawTextAt(TEXT("KITE"), X, Y, 15.f * S, OORHud::Amber, true);
	const FString PingTxt = Ping > 0.f ? FString::Printf(TEXT("[F] PING  %ds"), FMath::CeilToInt(Ping)) : FString(TEXT("[F] PING  READY"));
	const FString HealTxt = Heal > 0.f ? FString::Printf(TEXT("REPAIR  %ds"), FMath::CeilToInt(Heal)) : FString(TEXT("REPAIR  READY"));
	DrawTextAt(PingTxt, X + 52.f * S, Y, 15.f * S, Ping > 0.f ? OORHud::Dim : OORHud::Paper, false);
	DrawTextAt(HealTxt, X + 200.f * S, Y, 15.f * S, Heal > 0.f ? OORHud::Dim : OORHud::Paper, false);
}
