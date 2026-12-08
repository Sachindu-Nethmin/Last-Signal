#include "OORGameInstance.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/GameUserSettings.h"
#include "AudioDevice.h"
#include "Engine/Engine.h"

static const TCHAR* GOORSlot = TEXT("OutOfRange");

void UOORGameInstance::Init()
{
	Super::Init();
	GetSave();
	ApplySettings();
}

UOORSaveGame* UOORGameInstance::GetSave()
{
	if (!Save)
	{
		Save = Cast<UOORSaveGame>(UGameplayStatics::LoadGameFromSlot(GOORSlot, 0));
		if (!Save)
		{
			Save = Cast<UOORSaveGame>(UGameplayStatics::CreateSaveGameObject(UOORSaveGame::StaticClass()));
		}
	}
	return Save;
}

void UOORGameInstance::SaveNow()
{
	if (GetSave())
	{
		UGameplayStatics::SaveGameToSlot(Save, GOORSlot, 0);
	}
}

void UOORGameInstance::ApplySettings()
{
	UOORSaveGame* S = GetSave();
	if (!S) return;

	if (GEngine)
	{
		if (FAudioDeviceHandle Audio = GEngine->GetMainAudioDevice())
		{
			Audio->SetTransientPrimaryVolume(FMath::Clamp(S->MasterVolume, 0.f, 1.f));
		}
	}

#if !WITH_EDITOR
	if (UGameUserSettings* GUS = GEngine ? GEngine->GetGameUserSettings() : nullptr)
	{
		GUS->SetOverallScalabilityLevel(FMath::Clamp(S->GraphicsQuality, 0, 3));
		GUS->SetFullscreenMode(S->bFullscreen ? EWindowMode::WindowedFullscreen : EWindowMode::Windowed);
		GUS->ApplySettings(false);
	}
#else
	if (UGameUserSettings* GUS = GEngine ? GEngine->GetGameUserSettings() : nullptr)
	{
		GUS->SetOverallScalabilityLevel(FMath::Clamp(S->GraphicsQuality, 0, 3));
		GUS->ApplyNonResolutionSettings();
	}
#endif
}

FOORDifficultyTuning UOORGameInstance::GetTuning() const
{
	return FOORDifficultyTuning::For(Save ? Save->Difficulty : EOORDifficulty::Normal);
}
