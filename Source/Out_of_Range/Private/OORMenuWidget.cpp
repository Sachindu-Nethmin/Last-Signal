#include "OORMenuWidget.h"
#include "OORDirector.h"
#include "OORGameInstance.h"
#include "OORPlayerCombatComponent.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/ScrollBox.h"
#include "Components/BackgroundBlur.h"
#include "Components/ButtonSlot.h"
#include "Components/Spacer.h"
#include "Engine/Font.h"
#include "Styling/CoreStyle.h"
#include "Kismet/GameplayStatics.h"

namespace OORUI
{
	static const FLinearColor Amber(1.f, 0.62f, 0.16f, 1.f);
	static const FLinearColor Paper(0.92f, 0.9f, 0.86f, 1.f);
	static const FLinearColor Dim(0.62f, 0.62f, 0.6f, 1.f);
	static const FLinearColor Ink(0.03f, 0.03f, 0.03f, 1.f);
	static const FLinearColor Red(0.9f, 0.16f, 0.1f, 1.f);

	static FSlateBrush ColorBrush(const FLinearColor& C)
	{
		FSlateBrush B;
		B.DrawAs = ESlateBrushDrawType::Image;
		B.TintColor = FSlateColor(C);
		return B;
	}

	static FString DifficultyName(EOORDifficulty D)
	{
		switch (D)
		{
		case EOORDifficulty::Easy: return TEXT("RECRUIT");
		case EOORDifficulty::Hard: return TEXT("VETERAN");
		default: return TEXT("SURVIVOR");
		}
	}

	static FString TimeString(float Seconds)
	{
		const int32 S = FMath::FloorToInt(Seconds);
		return FString::Printf(TEXT("%02d:%02d"), S / 60, S % 60);
	}
}

// ---------------------------------------------------------------- button

void UOORMenuButton::Init(UOORMenuWidget* InMenu, EOORMenuAction InAction, UTextBlock* InLabel, const FString& InHint)
{
	Menu = InMenu;
	Action = InAction;
	Label = InLabel;
	Hint = InHint;
	OnClicked.AddUniqueDynamic(this, &UOORMenuButton::HandleClicked);
}

void UOORMenuButton::HandleClicked()
{
	if (Menu) Menu->HandleAction(Action);
}

// ---------------------------------------------------------------- widget

FSlateFontInfo UOORMenuWidget::Font(int32 Size, bool bBold, int32 Spacing) const
{
	FSlateFontInfo Info;
	UFont* F = Director ? Director->GetHudFont(bBold) : nullptr;
	if (F && F != (GEngine ? GEngine->GetLargeFont() : nullptr)) Info = FSlateFontInfo(F, Size);
	else Info = FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size);
	Info.LetterSpacing = Spacing;
	return Info;
}

TSharedRef<SWidget> UOORMenuWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget) BuildTree();
	SetIsFocusable(true);
	return Super::RebuildWidget();
}

void UOORMenuWidget::BuildTree()
{
	UOverlay* Root = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Root"));
	WidgetTree->RootWidget = Root;

	Blur = WidgetTree->ConstructWidget<UBackgroundBlur>(UBackgroundBlur::StaticClass(), TEXT("Blur"));
	Blur->SetBlurStrength(6.f);
	if (UOverlaySlot* S = Root->AddChildToOverlay(Blur)) { S->SetHorizontalAlignment(HAlign_Fill); S->SetVerticalAlignment(VAlign_Fill); }

	Shade = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Shade"));
	Shade->SetBrush(OORUI::ColorBrush(FLinearColor(0.f, 0.f, 0.f, 0.45f)));
	if (UOverlaySlot* S = Root->AddChildToOverlay(Shade)) { S->SetHorizontalAlignment(HAlign_Fill); S->SetVerticalAlignment(VAlign_Fill); }

	// Dark left panel the menu sits on.
	USizeBox* PanelSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("PanelSize"));
	PanelSize->SetWidthOverride(760.f);
	UImage* Panel = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Panel"));
	Panel->SetBrush(OORUI::ColorBrush(FLinearColor(0.01f, 0.012f, 0.014f, 0.72f)));
	PanelSize->AddChild(Panel);
	if (UOverlaySlot* S = Root->AddChildToOverlay(PanelSize)) { S->SetHorizontalAlignment(HAlign_Left); S->SetVerticalAlignment(VAlign_Fill); }

	// Thin amber rule on the panel edge.
	USizeBox* EdgeSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("EdgeSize"));
	EdgeSize->SetWidthOverride(2.f);
	UImage* Edge = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Edge"));
	Edge->SetBrush(OORUI::ColorBrush(FLinearColor(1.f, 0.62f, 0.16f, 0.35f)));
	EdgeSize->AddChild(Edge);
	if (UOverlaySlot* S = Root->AddChildToOverlay(EdgeSize)) { S->SetHorizontalAlignment(HAlign_Left); S->SetVerticalAlignment(VAlign_Fill); S->SetPadding(FMargin(760.f, 0.f, 0.f, 0.f)); }

	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Column"));
	if (UOverlaySlot* S = Root->AddChildToOverlay(Column)) { S->SetHorizontalAlignment(HAlign_Left); S->SetVerticalAlignment(VAlign_Center); S->SetPadding(FMargin(110.f, 60.f, 0.f, 60.f)); }

	Subtitle = AddText(Column, TEXT(""), 18, true, OORUI::Amber);
	Subtitle->SetFont(Font(18, true, 420));
	Title = AddText(Column, TEXT("OUT OF RANGE"), 86, true, OORUI::Paper);
	Title->SetFont(Font(86, true, 120));

	USizeBox* RuleSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	RuleSize->SetWidthOverride(360.f);
	RuleSize->SetHeightOverride(3.f);
	UImage* Rule = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	Rule->SetBrush(OORUI::ColorBrush(OORUI::Amber));
	RuleSize->AddChild(Rule);
	if (UVerticalBoxSlot* S = Column->AddChildToVerticalBox(RuleSize)) { S->SetPadding(FMargin(0.f, 4.f, 0.f, 36.f)); S->SetHorizontalAlignment(HAlign_Left); }

	Body = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Body"));
	Column->AddChildToVerticalBox(Body);

	HintText = AddText(Column, TEXT(""), 20, false, OORUI::Dim, 28.f);
	HintText->SetAutoWrapText(true);
	HintText->SetWrapTextAt(540.f);

	Footer = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Footer"));
	Footer->SetFont(Font(15, false, 200));
	Footer->SetColorAndOpacity(FSlateColor(FLinearColor(0.6f, 0.6f, 0.58f, 0.7f)));
	Footer->SetText(FText::FromString(TEXT("GAMORA 2026  ·  OUT OF RANGE  ·  UNREAL ENGINE 5")));
	if (UOverlaySlot* S = Root->AddChildToOverlay(Footer)) { S->SetHorizontalAlignment(HAlign_Left); S->SetVerticalAlignment(VAlign_Bottom); S->SetPadding(FMargin(110.f, 0.f, 0.f, 40.f)); }
}

UTextBlock* UOORMenuWidget::AddText(UVerticalBox* Box, const FString& Text, int32 Size, bool bBold, const FLinearColor& Color, float TopPad)
{
	UTextBlock* T = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	T->SetText(FText::FromString(Text));
	T->SetFont(Font(Size, bBold));
	T->SetColorAndOpacity(FSlateColor(Color));
	if (UVerticalBoxSlot* S = Box->AddChildToVerticalBox(T)) S->SetPadding(FMargin(0.f, TopPad, 0.f, 0.f));
	return T;
}

UOORMenuButton* UOORMenuWidget::AddButton(const FString& Text, EOORMenuAction Action, const FString& Hint)
{
	UOORMenuButton* B = WidgetTree->ConstructWidget<UOORMenuButton>(UOORMenuButton::StaticClass());
	FButtonStyle Style;
	Style.SetNormal(OORUI::ColorBrush(FLinearColor(1.f, 1.f, 1.f, 0.0f)));
	Style.SetHovered(OORUI::ColorBrush(OORUI::Amber));
	Style.SetPressed(OORUI::ColorBrush(FLinearColor(0.8f, 0.45f, 0.1f, 1.f)));
	Style.SetDisabled(OORUI::ColorBrush(FLinearColor(1.f, 1.f, 1.f, 0.0f)));
	Style.SetNormalPadding(FMargin(0.f));
	Style.SetPressedPadding(FMargin(0.f));
	B->SetStyle(Style);
	B->SetClickMethod(EButtonClickMethod::MouseDown);

	UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	Label->SetText(FText::FromString(Text.ToUpper()));
	Label->SetFont(Font(28, true, 160));
	Label->SetColorAndOpacity(FSlateColor(OORUI::Paper));
	B->AddChild(Label);
	if (UButtonSlot* BS = Cast<UButtonSlot>(Label->Slot))
	{
		BS->SetHorizontalAlignment(HAlign_Left);
		BS->SetVerticalAlignment(VAlign_Center);
		BS->SetPadding(FMargin(18.f, 6.f, 18.f, 6.f));
	}

	USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	Size->SetWidthOverride(440.f);
	Size->SetHeightOverride(54.f);
	Size->AddChild(B);
	if (UVerticalBoxSlot* S = Body->AddChildToVerticalBox(Size)) S->SetPadding(FMargin(0.f, 2.f, 0.f, 2.f));

	B->Init(this, Action, Label, Hint);
	Buttons.Add(B);
	return B;
}

void UOORMenuWidget::AddSettingRow(const FString& LabelText, const FString& Value, EOORMenuAction Down, EOORMenuAction Up)
{
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	if (UVerticalBoxSlot* S = Body->AddChildToVerticalBox(Row)) S->SetPadding(FMargin(0.f, 4.f, 0.f, 4.f));

	USizeBox* LabelSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	LabelSize->SetWidthOverride(260.f);
	UTextBlock* L = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	L->SetText(FText::FromString(LabelText.ToUpper()));
	L->SetFont(Font(22, true, 160));
	L->SetColorAndOpacity(FSlateColor(OORUI::Dim));
	LabelSize->AddChild(L);
	if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(LabelSize)) S->SetVerticalAlignment(VAlign_Center);

	auto MakeArrow = [&](const FString& Glyph, EOORMenuAction Act)
	{
		UOORMenuButton* B = WidgetTree->ConstructWidget<UOORMenuButton>(UOORMenuButton::StaticClass());
		FButtonStyle Style;
		Style.SetNormal(OORUI::ColorBrush(FLinearColor(1.f, 1.f, 1.f, 0.06f)));
		Style.SetHovered(OORUI::ColorBrush(OORUI::Amber));
		Style.SetPressed(OORUI::ColorBrush(FLinearColor(0.8f, 0.45f, 0.1f, 1.f)));
		B->SetStyle(Style);
		B->SetClickMethod(EButtonClickMethod::MouseDown);
		UTextBlock* T = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		T->SetText(FText::FromString(Glyph));
		T->SetFont(Font(24, true));
		T->SetColorAndOpacity(FSlateColor(OORUI::Paper));
		B->AddChild(T);
		if (UButtonSlot* BS = Cast<UButtonSlot>(T->Slot)) { BS->SetHorizontalAlignment(HAlign_Center); BS->SetVerticalAlignment(VAlign_Center); }
		USizeBox* SB = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		SB->SetWidthOverride(46.f);
		SB->SetHeightOverride(42.f);
		SB->AddChild(B);
		Row->AddChildToHorizontalBox(SB);
		B->Init(this, Act, T, FString());
		B->bSmall = true;
		Buttons.Add(B);
	};

	MakeArrow(TEXT("<"), Down);
	USizeBox* ValueSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	ValueSize->SetWidthOverride(190.f);
	UTextBlock* V = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	V->SetText(FText::FromString(Value.ToUpper()));
	V->SetFont(Font(22, true, 120));
	V->SetColorAndOpacity(FSlateColor(OORUI::Paper));
	V->SetJustification(ETextJustify::Center);
	ValueSize->AddChild(V);
	if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(ValueSize)) S->SetVerticalAlignment(VAlign_Center);
	MakeArrow(TEXT(">"), Up);
}

void UOORMenuWidget::SetPage(EOORMenuPage NewPage)
{
	if (NewPage == EOORMenuPage::Settings && Page != EOORMenuPage::Settings) SettingsReturnPage = Page;
	Page = NewPage;
	TakeWidget();
	Rebuild();
}

void UOORMenuWidget::Rebuild()
{
	if (!Body) return;
	Body->ClearChildren();
	Buttons.Reset();
	HintText->SetText(FText::GetEmpty());

	UOORGameInstance* GI = GetWorld() ? Cast<UOORGameInstance>(GetWorld()->GetGameInstance()) : nullptr;
	UOORSaveGame* Save = GI ? GI->GetSave() : nullptr;
	const bool bStarted = Director && Director->bStarted;

	Title->SetColorAndOpacity(FSlateColor(OORUI::Paper));
	Shade->SetBrush(OORUI::ColorBrush(FLinearColor(0.f, 0.f, 0.f, Page == EOORMenuPage::Main && !bStarted ? 0.15f : 0.45f)));
	Blur->SetBlurStrength(Page == EOORMenuPage::Main && !bStarted ? 0.f : 6.f);

	switch (Page)
	{
	case EOORMenuPage::Main:
		Subtitle->SetText(FText::FromString(TEXT("A SURVIVAL ADVENTURE")));
		Title->SetText(FText::FromString(TEXT("OUT OF RANGE")));
		if (bStarted) AddButton(TEXT("Continue"), EOORMenuAction::Continue, TEXT("Return to the island where you left off."));
		AddButton(TEXT("New Game"), EOORMenuAction::NewGame, TEXT("Crash-landed, alone, out of range. Restore the last signal."));
		AddButton(TEXT("Settings"), EOORMenuAction::Settings, TEXT("Controls, audio and graphics."));
		AddButton(TEXT("Credits"), EOORMenuAction::Credits, TEXT("The people and assets behind the game."));
		AddButton(TEXT("Quit"), EOORMenuAction::Quit, TEXT("Exit to desktop."));
		break;

	case EOORMenuPage::Difficulty:
		Subtitle->SetText(FText::FromString(TEXT("NEW GAME")));
		Title->SetText(FText::FromString(TEXT("DIFFICULTY")));
		AddButton(TEXT("Recruit"), EOORMenuAction::Easy, TEXT("Robots react slowly and miss more. You heal quickly and carry extra ammo."));
		AddButton(TEXT("Survivor"), EOORMenuAction::Normal, TEXT("The intended experience. Fair fights, careful play rewarded."));
		AddButton(TEXT("Veteran"), EOORMenuAction::Hard, TEXT("Fast, accurate robots and extra patrols. No health regeneration. Ammo is scarce."));
		AddButton(TEXT("Back"), EOORMenuAction::Back);
		break;

	case EOORMenuPage::Pause:
	{
		Subtitle->SetText(FText::FromString(Director ? Director->ObjectiveTitle : FString()));
		Title->SetText(FText::FromString(TEXT("PAUSED")));
		AddButton(TEXT("Resume"), EOORMenuAction::Resume, Director ? Director->ObjectiveText : FString());
		AddButton(TEXT("Settings"), EOORMenuAction::Settings, TEXT("Controls, audio and graphics."));
		AddButton(TEXT("Main Menu"), EOORMenuAction::MainMenu, TEXT("Your game stays where it is. Choose Continue to come back."));
		AddButton(TEXT("Quit to Desktop"), EOORMenuAction::Quit, TEXT("Progress in this run will be lost."));
		break;
	}

	case EOORMenuPage::Settings:
	{
		Subtitle->SetText(FText::FromString(TEXT("OPTIONS")));
		Title->SetText(FText::FromString(TEXT("SETTINGS")));
		static const TCHAR* Gfx[] = { TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Epic") };
		if (Save)
		{
			AddSettingRow(TEXT("Mouse Sensitivity"), FString::Printf(TEXT("%.1f"), Save->MouseSensitivity), EOORMenuAction::SensDown, EOORMenuAction::SensUp);
			AddSettingRow(TEXT("Invert Look"), Save->bInvertY ? TEXT("On") : TEXT("Off"), EOORMenuAction::InvertToggle, EOORMenuAction::InvertToggle);
			AddSettingRow(TEXT("Master Volume"), FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Save->MasterVolume * 100.f)), EOORMenuAction::VolDown, EOORMenuAction::VolUp);
			AddSettingRow(TEXT("Graphics"), Gfx[FMath::Clamp(Save->GraphicsQuality, 0, 3)], EOORMenuAction::GfxDown, EOORMenuAction::GfxUp);
			AddSettingRow(TEXT("Display"), Save->bFullscreen ? TEXT("Fullscreen") : TEXT("Windowed"), EOORMenuAction::FullscreenToggle, EOORMenuAction::FullscreenToggle);
			AddSettingRow(TEXT("Show FPS"), Save->bShowFPS ? TEXT("On") : TEXT("Off"), EOORMenuAction::FpsToggle, EOORMenuAction::FpsToggle);
		}
		UVerticalBox* Gap = Body;
		AddText(Gap, TEXT("WASD move  ·  Mouse look  ·  Shift sprint  ·  Space jump  ·  E interact\nLMB fire  ·  RMB aim  ·  R reload  ·  F drone ping  ·  Esc / P pause"), 18, false, OORUI::Dim, 22.f);
		AddButton(TEXT("Back"), EOORMenuAction::Back);
		break;
	}

	case EOORMenuPage::Credits:
	{
		Subtitle->SetText(FText::FromString(TEXT("OUT OF RANGE")));
		Title->SetText(FText::FromString(TEXT("CREDITS")));
		UScrollBox* Scroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass());
		USizeBox* ScrollSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		ScrollSize->SetWidthOverride(560.f);
		ScrollSize->SetHeightOverride(430.f);
		ScrollSize->AddChild(Scroll);
		Body->AddChildToVerticalBox(ScrollSize);
		UVerticalBox* Lines = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		Scroll->AddChild(Lines);
		struct FLine { const TCHAR* Head; const TCHAR* Text; };
		const FLine Credits[] = {
			{ TEXT("A GAME BY"), TEXT("Out of Range Team — University of Kelaniya") },
			{ TEXT("BUILT FOR"), TEXT("GAMORA Game Buildathon 2026 — SESA × IEEE SB UOK\nTopic: Last Signal") },
			{ TEXT("OFFICIAL GAMORA ASSETS"), TEXT("Wooden Crate · Power Cable · Bridge · Military Radio") },
			{ TEXT("ENVIRONMENT"), TEXT("Post-Apocalyptic Overgrown Factory — Indus North (Fab)\nSeyeonjeong Pavilion environment (Fab)\nPoly Haven textures and models (CC0)") },
			{ TEXT("WEAPONS & VEHICLES"), TEXT("Pistol M84 (Fab)\nJet Fighter Camo Desert (Fab)\nMH-6 helicopter model") },
			{ TEXT("COMPANION"), TEXT("Advanced Companion Drone System (Fab)") },
			{ TEXT("TYPE"), TEXT("Rajdhani — Indian Type Foundry (SIL Open Font License)") },
			{ TEXT("ENGINE"), TEXT("Unreal Engine 5.8 — Epic Games\nUnreal Engine mannequin and First Person template") },
			{ TEXT("AI DISCLOSURE"), TEXT("Gameplay code, robot AI and documentation were written with AI assistance (Claude by Anthropic) and reviewed by the team.") },
			{ TEXT("THANK YOU FOR PLAYING"), TEXT("") },
		};
		for (const FLine& L : Credits)
		{
			AddText(Lines, L.Head, 16, true, OORUI::Amber, 16.f)->SetFont(Font(16, true, 300));
			if (FCString::Strlen(L.Text) > 0)
			{
				UTextBlock* T = AddText(Lines, L.Text, 21, false, OORUI::Paper, 2.f);
				T->SetAutoWrapText(true);
			}
		}
		AddButton(TEXT("Back"), EOORMenuAction::Back);
		break;
	}

	case EOORMenuPage::Dead:
		Subtitle->SetText(FText::FromString(TEXT("VITALS FLATLINED")));
		Title->SetText(FText::FromString(TEXT("SIGNAL LOST")));
		Title->SetColorAndOpacity(FSlateColor(OORUI::Red));
		AddButton(TEXT("Retry from Checkpoint"), EOORMenuAction::Retry, TEXT("KITE can reboot your suit at the last safe point."));
		AddButton(TEXT("Main Menu"), EOORMenuAction::MainMenu);
		AddButton(TEXT("Quit to Desktop"), EOORMenuAction::Quit);
		break;

	case EOORMenuPage::Victory:
	{
		Subtitle->SetText(FText::FromString(TEXT("RESCUE 2-1 · MISSION COMPLETE")));
		Title->SetText(FText::FromString(TEXT("SIGNAL RECEIVED")));
		if (Director)
		{
			UOORPlayerCombatComponent* C = Director->GetPlayerCombat();
			const int32 Acc = C && C->ShotsFired > 0 ? FMath::RoundToInt(100.f * C->ShotsHit / C->ShotsFired) : 0;
			const FString Stats = FString::Printf(TEXT("Time on island   %s\nDifficulty   %s\nRobots neutralized   %d\nAccuracy   %d%%\nDeaths   %d"),
				*OORUI::TimeString(Director->PlayTime), *OORUI::DifficultyName(Director->GetDifficulty()), Director->RobotsKilled, Acc, Director->Deaths);
			AddText(Body, TEXT("The last signal made it out. You're going home."), 24, false, OORUI::Paper, 0.f);
			AddText(Body, Stats, 22, true, OORUI::Dim, 18.f)->SetFont(Font(22, true, 120));
			if (USpacer* Sp = WidgetTree->ConstructWidget<USpacer>(USpacer::StaticClass())) { Sp->SetSize(FVector2D(1.f, 26.f)); Body->AddChildToVerticalBox(Sp); }
		}
		AddButton(TEXT("Credits"), EOORMenuAction::Credits);
		AddButton(TEXT("Main Menu"), EOORMenuAction::MainMenu);
		AddButton(TEXT("Quit to Desktop"), EOORMenuAction::Quit);
		break;
	}

	default:
		break;
	}

	if (Buttons.Num() > 0)
	{
		// Focus the first full-size button for keyboard / gamepad navigation.
		for (UOORMenuButton* B : Buttons)
		{
			if (!B->bSmall) { B->SetKeyboardFocus(); break; }
		}
	}
}

void UOORMenuWidget::HandleAction(EOORMenuAction Action)
{
	if (!Director) return;
	Director->PlayClick();
	UOORGameInstance* GI = GetWorld() ? Cast<UOORGameInstance>(GetWorld()->GetGameInstance()) : nullptr;
	UOORSaveGame* Save = GI ? GI->GetSave() : nullptr;
	auto SaveAndRefresh = [&]()
	{
		if (GI) { GI->ApplySettings(); GI->SaveNow(); }
		Rebuild();
	};

	switch (Action)
	{
	case EOORMenuAction::NewGame: SetPage(EOORMenuPage::Difficulty); break;
	case EOORMenuAction::Continue:
	case EOORMenuAction::Resume: Director->ContinueGame(); break;
	case EOORMenuAction::Settings: SetPage(EOORMenuPage::Settings); break;
	case EOORMenuAction::Credits: SetPage(EOORMenuPage::Credits); break;
	case EOORMenuAction::Quit: Director->QuitGame(); break;
	case EOORMenuAction::MainMenu: Director->ReturnToMainMenu(); break;
	case EOORMenuAction::Retry: Director->RetryFromCheckpoint(); break;
	case EOORMenuAction::Easy: Director->StartNewGame(EOORDifficulty::Easy); break;
	case EOORMenuAction::Normal: Director->StartNewGame(EOORDifficulty::Normal); break;
	case EOORMenuAction::Hard: Director->StartNewGame(EOORDifficulty::Hard); break;
	case EOORMenuAction::Back:
		if (Page == EOORMenuPage::Settings) SetPage(SettingsReturnPage == EOORMenuPage::Settings ? EOORMenuPage::Main : SettingsReturnPage);
		else if (Page == EOORMenuPage::Credits && Director->bVictory) SetPage(EOORMenuPage::Victory);
		else if (Page == EOORMenuPage::Credits || Page == EOORMenuPage::Difficulty) SetPage(EOORMenuPage::Main);
		else if (Director->bStarted) SetPage(EOORMenuPage::Pause);
		else SetPage(EOORMenuPage::Main);
		break;
	case EOORMenuAction::SensDown: if (Save) { Save->MouseSensitivity = FMath::Max(0.2f, Save->MouseSensitivity - 0.1f); SaveAndRefresh(); } break;
	case EOORMenuAction::SensUp: if (Save) { Save->MouseSensitivity = FMath::Min(3.f, Save->MouseSensitivity + 0.1f); SaveAndRefresh(); } break;
	case EOORMenuAction::VolDown: if (Save) { Save->MasterVolume = FMath::Max(0.f, Save->MasterVolume - 0.1f); SaveAndRefresh(); } break;
	case EOORMenuAction::VolUp: if (Save) { Save->MasterVolume = FMath::Min(1.f, Save->MasterVolume + 0.1f); SaveAndRefresh(); } break;
	case EOORMenuAction::GfxDown: if (Save) { Save->GraphicsQuality = FMath::Max(0, Save->GraphicsQuality - 1); SaveAndRefresh(); } break;
	case EOORMenuAction::GfxUp: if (Save) { Save->GraphicsQuality = FMath::Min(3, Save->GraphicsQuality + 1); SaveAndRefresh(); } break;
	case EOORMenuAction::InvertToggle: if (Save) { Save->bInvertY = !Save->bInvertY; SaveAndRefresh(); } break;
	case EOORMenuAction::FullscreenToggle: if (Save) { Save->bFullscreen = !Save->bFullscreen; SaveAndRefresh(); } break;
	case EOORMenuAction::FpsToggle: if (Save) { Save->bShowFPS = !Save->bShowFPS; SaveAndRefresh(); } break;
	}
}

void UOORMenuWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	FString Hint;
	for (UOORMenuButton* B : Buttons)
	{
		if (!B || !B->Label) continue;
		const bool bHot = B->IsHovered() || B->HasKeyboardFocus();
		B->Label->SetColorAndOpacity(FSlateColor(bHot ? OORUI::Ink : OORUI::Paper));
		if (bHot && !B->Hint.IsEmpty()) Hint = B->Hint;
	}
	if (HintText && (!Hint.IsEmpty() || Page != EOORMenuPage::Pause))
	{
		HintText->SetText(FText::FromString(Hint));
	}
	Fade = FMath::Min(1.f, Fade + InDeltaTime * 4.f);
	SetRenderOpacity(Fade);
}

FReply UOORMenuWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (Key == EKeys::Escape || Key == EKeys::P || Key == EKeys::Gamepad_FaceButton_Right || Key == EKeys::Gamepad_Special_Right)
	{
		switch (Page)
		{
		case EOORMenuPage::Pause: HandleAction(EOORMenuAction::Resume); return FReply::Handled();
		case EOORMenuPage::Settings:
		case EOORMenuPage::Credits:
		case EOORMenuPage::Difficulty: HandleAction(EOORMenuAction::Back); return FReply::Handled();
		case EOORMenuPage::Main: if (Director && Director->bStarted) { HandleAction(EOORMenuAction::Continue); return FReply::Handled(); } break;
		default: break;
		}
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}
