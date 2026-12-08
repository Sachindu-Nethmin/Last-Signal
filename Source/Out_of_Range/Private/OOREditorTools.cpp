#include "OOREditorTools.h"

#include "LandscapeProxy.h"
#include "NavigationSystem.h"
#include "NavMesh/RecastNavMesh.h"
#include "EngineUtils.h"

#if WITH_EDITOR
#include "Landscape.h"
#include "LandscapeInfo.h"
#include "LandscapeEdit.h"
#include "LandscapeEditLayer.h"
#include "LandscapeDataAccess.h"
#include "LandscapeLayerInfoObject.h"

namespace
{
	// Signed distance to a rounded rectangle with a little shoreline wobble (negative inside).
	float PlateauDist(const FVector& P, const FVector2D& Center, const FVector2D& HalfSize, float CornerRadius, float Falloff)
	{
		const FVector2D Inner(FMath::Max(0.f, HalfSize.X - CornerRadius), FMath::Max(0.f, HalfSize.Y - CornerRadius));
		const FVector2D D(FMath::Abs(P.X - Center.X) - Inner.X, FMath::Abs(P.Y - Center.Y) - Inner.Y);
		const FVector2D DPos(FMath::Max(D.X, 0.f), FMath::Max(D.Y, 0.f));
		float Dist = DPos.Size() + FMath::Min(FMath::Max(D.X, D.Y), 0.f) - CornerRadius;
		Dist += FMath::PerlinNoise2D(FVector2D(P.X, P.Y) / 2600.f) * Falloff * 0.35f;
		return Dist;
	}

	float PlateauAlpha(float Dist, float Falloff)
	{
		if (Dist >= Falloff) return 0.f;
		if (Dist <= 0.f) return 1.f;
		const float t = Dist / Falloff;
		return 1.f - t * t * (3.f - 2.f * t);
	}

	bool QuadRect(ULandscapeInfo* Info, const FTransform& T, FVector2D Center, float Reach, int32& X1, int32& Y1, int32& X2, int32& Y2)
	{
		int32 MinX, MinY, MaxX, MaxY;
		if (!Info->GetLandscapeExtent(MinX, MinY, MaxX, MaxY)) return false;
		const FVector A = T.InverseTransformPosition(FVector(Center.X - Reach, Center.Y - Reach, 0));
		const FVector B = T.InverseTransformPosition(FVector(Center.X + Reach, Center.Y + Reach, 0));
		X1 = FMath::Max(MinX, FMath::FloorToInt(FMath::Min(A.X, B.X)));
		Y1 = FMath::Max(MinY, FMath::FloorToInt(FMath::Min(A.Y, B.Y)));
		X2 = FMath::Min(MaxX, FMath::CeilToInt(FMath::Max(A.X, B.X)));
		Y2 = FMath::Min(MaxY, FMath::CeilToInt(FMath::Max(A.Y, B.Y)));
		return X1 < X2 && Y1 < Y2;
	}
}
#endif

int32 UOOREditorTools::RaiseLandscapePlateau(ALandscapeProxy* Proxy, FVector2D Center, FVector2D HalfSize, float CornerRadius,
                                             float Falloff, float TargetZ, float NoiseAmp, float FlatHalfWidth)
{
#if WITH_EDITOR
	if (!Proxy) return -1;
	ULandscapeInfo* Info = Proxy->GetLandscapeInfo();
	if (!Info) return -2;
	ALandscape* LS = Info->LandscapeActor.Get();
	if (!LS) return -3;

	const FTransform T = LS->GetTransform();
	const FVector Scale = T.GetScale3D();
	int32 MinX, MinY, MaxX, MaxY;
	if (!Info->GetLandscapeExtent(MinX, MinY, MaxX, MaxY)) return -4;

	const float Reach = FMath::Max(HalfSize.X, HalfSize.Y) + Falloff;
	const FVector A = T.InverseTransformPosition(FVector(Center.X - Reach, Center.Y - Reach, 0));
	const FVector B = T.InverseTransformPosition(FVector(Center.X + Reach, Center.Y + Reach, 0));
	int32 X1 = FMath::Max(MinX, FMath::FloorToInt(FMath::Min(A.X, B.X)));
	int32 Y1 = FMath::Max(MinY, FMath::FloorToInt(FMath::Min(A.Y, B.Y)));
	int32 X2 = FMath::Min(MaxX, FMath::CeilToInt(FMath::Max(A.X, B.X)));
	int32 Y2 = FMath::Min(MaxY, FMath::CeilToInt(FMath::Max(A.Y, B.Y)));
	if (X1 >= X2 || Y1 >= Y2) return 0;

	FGuid LayerGuid;
	if (const ULandscapeEditLayerBase* L = LS->GetEditLayerConst(0)) LayerGuid = L->GetGuid();

	int32 Changed = 0;
	{
		FScopedSetLandscapeEditingLayer Scope(LS, LayerGuid, [LS] { LS->RequestLayersContentUpdateForceAll(); });
		FLandscapeEditDataInterface Edit(Info, LayerGuid);
		const int32 W = X2 - X1 + 1, H = Y2 - Y1 + 1;
		TArray<uint16> Data;
		Data.SetNumZeroed(W * H);
		int32 RX1 = X1, RY1 = Y1, RX2 = X2, RY2 = Y2;
		Edit.GetHeightData(RX1, RY1, RX2, RY2, Data.GetData(), 0);

		const float ZPerUnit = Scale.Z * LANDSCAPE_ZSCALE;
		const float TargetLocal = (TargetZ - T.GetLocation().Z) / ZPerUnit + LandscapeDataAccess::MidValue;

		for (int32 y = 0; y < H; ++y)
		{
			for (int32 x = 0; x < W; ++x)
			{
				const FVector P = T.TransformPosition(FVector(X1 + x, Y1 + y, 0));
				const float Dist = PlateauDist(P, Center, HalfSize, CornerRadius, Falloff);
				const float Alpha = PlateauAlpha(Dist, Falloff);
				if (Alpha <= 0.f) continue;
				// Keep the factory pad flat; let the rest of the plateau undulate.
				float Noise = FMath::PerlinNoise2D(FVector2D(P.X, P.Y) / 1800.f) * NoiseAmp;
				if (FlatHalfWidth > 0.f && Dist < -FlatHalfWidth) Noise = 0.f;
				const float Goal = TargetLocal + Noise / ZPerUnit;

				uint16& V = Data[y * W + x];
				const float NewV = V + FMath::Max(0.f, Goal - V) * Alpha;
				const uint16 Out = (uint16)FMath::Clamp(FMath::RoundToInt(NewV), 0, 65535);
				if (Out != V)
				{
					V = Out;
					++Changed;
				}
			}
		}
		Edit.SetHeightData(X1, Y1, X2, Y2, Data.GetData(), 0, true);
		Edit.Flush();
	}
	LS->ForceUpdateLayersContent();
	LS->MarkPackageDirty();
	Proxy->MarkPackageDirty();
	return Changed;
#else
	return -100;
#endif
}

int32 UOOREditorTools::PaintLandscapeLikeSample(ALandscapeProxy* Proxy, ALandscapeProxy* SampleFrom, FVector2D SampleCenter, float SampleRadius,
                                                FVector2D Center, FVector2D HalfSize, float CornerRadius, float Falloff)
{
#if WITH_EDITOR
	if (!Proxy || !SampleFrom) return -1;
	ULandscapeInfo* Info = Proxy->GetLandscapeInfo();
	ULandscapeInfo* SInfo = SampleFrom->GetLandscapeInfo();
	if (!Info || !SInfo) return -2;
	ALandscape* LS = Info->LandscapeActor.Get();
	ALandscape* SLS = SInfo->LandscapeActor.Get();
	if (!LS || !SLS) return -3;

	// 1) Average ground mix around the sample point, by layer name.
	TMap<FName, float> Target;
	{
		int32 X1, Y1, X2, Y2;
		if (!QuadRect(SInfo, SLS->GetTransform(), SampleCenter, SampleRadius, X1, Y1, X2, Y2)) return -4;
		FGuid SGuid;
		if (const ULandscapeEditLayerBase* L = SLS->GetEditLayerConst(0)) SGuid = L->GetGuid();
		FLandscapeEditDataInterface SEdit(SInfo, SGuid);
		const int32 W = X2 - X1 + 1, H = Y2 - Y1 + 1;
		float Total = 0.f;
		for (const FLandscapeInfoLayerSettings& Layer : SInfo->Layers)
		{
			if (!Layer.LayerInfoObj) continue;
			TArray<uint8> Buf;
			Buf.SetNumZeroed(W * H);
			int32 A1 = X1, B1 = Y1, A2 = X2, B2 = Y2;
			SEdit.GetWeightData(Layer.LayerInfoObj, A1, B1, A2, B2, Buf.GetData(), 0);
			double Sum = 0;
			for (uint8 V : Buf) Sum += V;
			const float Avg = float(Sum / FMath::Max(1, Buf.Num()));
			Target.Add(Layer.GetLayerName(), Avg);
			Total += Avg;
		}
		if (Total <= 1.f) return -5;
		for (auto& KV : Target)
		{
			KV.Value *= 255.f / Total;
			UE_LOG(LogTemp, Display, TEXT("OOR paint sample %s = %.0f"), *KV.Key.ToString(), KV.Value);
		}
	}

	// 2) Blend every layer toward that mix over the plateau shape.
	const FTransform T = LS->GetTransform();
	int32 X1, Y1, X2, Y2;
	if (!QuadRect(Info, T, Center, FMath::Max(HalfSize.X, HalfSize.Y) + Falloff, X1, Y1, X2, Y2)) return 0;
	FGuid LayerGuid;
	if (const ULandscapeEditLayerBase* L = LS->GetEditLayerConst(0)) LayerGuid = L->GetGuid();

	const int32 NL = Info->Layers.Num();
	const int32 W = X2 - X1 + 1, H = Y2 - Y1 + 1;
	TArray<uint8> Data;
	Data.SetNumZeroed(W * H * NL);
	TSet<ULandscapeLayerInfoObject*> Dirty;
	int32 Changed = 0;
	{
		FScopedSetLandscapeEditingLayer Scope(LS, LayerGuid, [LS] { LS->RequestLayersContentUpdateForceAll(); });
		FLandscapeEditDataInterface Edit(Info, LayerGuid);
		TArray<float> Goal;
		Goal.SetNumZeroed(NL);
		for (int32 l = 0; l < NL; ++l)
		{
			ULandscapeLayerInfoObject* LI = Info->Layers[l].LayerInfoObj;
			if (!LI) continue;
			Dirty.Add(LI);
			if (const float* G = Target.Find(Info->Layers[l].GetLayerName())) Goal[l] = *G;
			TArray<uint8> Buf;
			Buf.SetNumZeroed(W * H);
			int32 A1 = X1, B1 = Y1, A2 = X2, B2 = Y2;
			Edit.GetWeightData(LI, A1, B1, A2, B2, Buf.GetData(), 0);
			for (int32 i = 0; i < W * H; ++i) Data[i * NL + l] = Buf[i];
		}
		for (int32 y = 0; y < H; ++y)
		{
			for (int32 x = 0; x < W; ++x)
			{
				const FVector P = T.TransformPosition(FVector(X1 + x, Y1 + y, 0));
				const float Alpha = PlateauAlpha(PlateauDist(P, Center, HalfSize, CornerRadius, Falloff), Falloff);
				if (Alpha <= 0.f) continue;
				uint8* V = &Data[(y * W + x) * NL];
				int32 Sum = 0, Big = 0;
				for (int32 l = 0; l < NL; ++l)
				{
					V[l] = (uint8)FMath::Clamp(FMath::RoundToInt(FMath::Lerp(float(V[l]), Goal[l], Alpha)), 0, 255);
					Sum += V[l];
					if (V[l] > V[Big]) Big = l;
				}
				V[Big] = (uint8)FMath::Clamp(V[Big] + (255 - Sum), 0, 255);
				++Changed;
			}
		}
		Edit.SetAlphaData(Dirty, X1, Y1, X2, Y2, Data.GetData(), 0);
		Edit.Flush();
	}
	LS->ForceUpdateLayersContent();
	LS->MarkPackageDirty();
	Proxy->MarkPackageDirty();
	return Changed;
#else
	return -100;
#endif
}

int32 UOOREditorTools::BuildNavigation(UObject* WorldContext)
{
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World) return -1;
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	if (!Nav) return -2;
	Nav->RemoveNavigationBuildLock(ENavigationBuildLock::AsyncLoadLock | ENavigationBuildLock::InitialLock
		| ENavigationBuildLock::NoUpdateInEditor | ENavigationBuildLock::Custom,
		UNavigationSystemV1::ELockRemovalRebuildAction::NoRebuild);
	Nav->Build();
	int32 Tiles = 0;
	for (TActorIterator<ARecastNavMesh> It(World); It; ++It) Tiles += It->GetNavMeshTilesCount();
	return Tiles;
}
