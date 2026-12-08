#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/Button.h"
#include "OORTypes.h"
#include "OORMenuWidget.generated.h"

class AOORDirector;
class UVerticalBox;
class UTextBlock;
class UImage;
class UBackgroundBlur;
class UOORMenuWidget;

UENUM()
enum class EOORMenuAction : uint8
{
	NewGame, Continue, Settings, Credits, Quit, Resume, MainMenu, Back, Retry,
	Easy, Normal, Hard,
	SensDown, SensUp, VolDown, VolUp, GfxDown, GfxUp, InvertToggle, FullscreenToggle, FpsToggle
};

/** A menu button that reports which action it stands for. */
UCLASS()
class OUT_OF_RANGE_API UOORMenuButton : public UButton
{
	GENERATED_BODY()
public:
	void Init(UOORMenuWidget* InMenu, EOORMenuAction InAction, UTextBlock* InLabel, const FString& InHint);
	UPROPERTY() TObjectPtr<UOORMenuWidget> Menu;
	UPROPERTY() TObjectPtr<UTextBlock> Label;
	EOORMenuAction Action = EOORMenuAction::Back;
	FString Hint;
	bool bSmall = false;
private:
	UFUNCTION() void HandleClicked();
};

/**
 * Every menu page of the game, built in code: realistic, minimal style
 * (blurred live scene, dark panel, thin amber accent, Rajdhani type).
 */
UCLASS()
class OUT_OF_RANGE_API UOORMenuWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<AOORDirector> Director;

	void SetPage(EOORMenuPage Page);
	EOORMenuPage GetPage() const { return Page; }
	void HandleAction(EOORMenuAction Action);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

private:
	void BuildTree();
	void Rebuild();
	UOORMenuButton* AddButton(const FString& Text, EOORMenuAction Action, const FString& Hint = FString());
	void AddSettingRow(const FString& Label, const FString& Value, EOORMenuAction Down, EOORMenuAction Up);
	UTextBlock* AddText(UVerticalBox* Box, const FString& Text, int32 Size, bool bBold, const FLinearColor& Color, float TopPad = 0.f);
	FSlateFontInfo Font(int32 Size, bool bBold, int32 Spacing = 0) const;

	EOORMenuPage Page = EOORMenuPage::None;
	EOORMenuPage SettingsReturnPage = EOORMenuPage::Main;

	UPROPERTY() TObjectPtr<UBackgroundBlur> Blur;
	UPROPERTY() TObjectPtr<UImage> Shade;
	UPROPERTY() TObjectPtr<UTextBlock> Title;
	UPROPERTY() TObjectPtr<UTextBlock> Subtitle;
	UPROPERTY() TObjectPtr<UVerticalBox> Body;
	UPROPERTY() TObjectPtr<UTextBlock> HintText;
	UPROPERTY() TObjectPtr<UTextBlock> Footer;
	UPROPERTY() TArray<TObjectPtr<UOORMenuButton>> Buttons;
	float Fade = 0.f;
};
