// Debug-only diagnostics for impact / wreck VFX (Task 9d). Inert unless the console command is invoked.
// Logs AC130_VFXDUMP lines (registration, visibility, transform, bounds, MID parent, Progress, frustum, WasRecentlyRendered,
// fireball occlusion of sampled surface points). Non-shipping builds only.
// Usage: ac130.VFXDump [25|40|105] [vfx|fire] [wreck=0|1] [delay=sec] [quit=sec] [shots=0|1]
#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING
#include "HAL/IConsoleManager.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "CollisionQueryParams.h"
#include "Engine/HitResult.h"
#include "Engine/DamageEvents.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/LocalPlayer.h"
#include "Engine/GameViewportClient.h"
#include "SceneView.h"
#include "ConvexVolume.h"
#include "UnrealClient.h"
#include "Misc/Paths.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "AI/AC130GroundTarget.h"
#include "Core/AC130GunshipPawn.h"
#include "Weapons/AC130ImpactVFX.h"
#include "Weapons/AC130Projectile.h"
#include "Weapons/AC130WeaponComponent.h"

namespace AC130VFXDebug
{
	struct FViewCtx
	{
		bool bValid = false;
		APlayerController* PC = nullptr;
		FConvexVolume Frustum;
		FVector CamLoc = FVector::ZeroVector;
		FRotator CamRot = FRotator::ZeroRotator;
		float FOV = 90.0f;
		FIntPoint Size = FIntPoint(1, 1);
	};

	struct FSphere3 { FVector C; float R; };

	struct FSession
	{
		TWeakObjectPtr<UWorld> World;
		TWeakObjectPtr<AAC130ImpactVFX> Vfx;
		TWeakObjectPtr<AAC130GroundTarget> Wreck;
		TArray<TWeakObjectPtr<AAC130ImpactVFX>> Preexisting;
		FString Tag;
		EAC130WeaponType Weapon = EAC130WeaponType::Howitzer105mm;
		bool bFire = false;
		bool bWreck = true;
		bool bShots = true;
		int32 Sample = 0;
		int32 WaitTicks = 0;
		float QuitAfter = 0.0f;
		float GroundZ = 0.0f;
		FTimerHandle Timer;
	};

	static TArray<TSharedPtr<FSession>> GSessions;

	static FViewCtx GetView(UWorld* World)
	{
		FViewCtx V;
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		if (!PC) { return V; }
		V.PC = PC;
		if (PC->PlayerCameraManager)
		{
			V.CamLoc = PC->PlayerCameraManager->GetCameraLocation();
			V.CamRot = PC->PlayerCameraManager->GetCameraRotation();
			V.FOV = PC->PlayerCameraManager->GetFOVAngle();
		}
		ULocalPlayer* LP = PC->GetLocalPlayer();
		if (!LP || !LP->ViewportClient || !LP->ViewportClient->Viewport) { return V; }
		FSceneViewProjectionData PD;
		if (!LP->GetProjectionData(LP->ViewportClient->Viewport, PD)) { return V; }
		GetViewFrustumBounds(V.Frustum, PD.ComputeViewProjectionMatrix(), false);
		V.Size = LP->ViewportClient->Viewport->GetSizeXY();
		V.bValid = true;
		return V;
	}

	static bool Occluded(const FVector& Cam, const FVector& P, const TArray<FSphere3>& Spheres)
	{
		const FVector D = P - Cam;
		const float DD = FMath::Max(1.0f, (float)D.SizeSquared());
		for (const FSphere3& S : Spheres)
		{
			const float T = FMath::Clamp((float)FVector::DotProduct(S.C - Cam, D) / DD, 0.0f, 1.0f);
			if (FVector::Dist(Cam + D * T, S.C) < S.R) { return true; }
		}
		return false;
	}

	static TArray<FSphere3> GatherFireballs(UWorld* World)
	{
		TArray<FSphere3> Out;
		for (TActorIterator<AAC130Projectile> It(World); It; ++It)
		{
			TArray<UStaticMeshComponent*> Comps;
			It->GetComponents<UStaticMeshComponent>(Comps);
			for (UStaticMeshComponent* C : Comps)
			{
				if (C && C->GetName().Contains(TEXT("Blast")) && C->IsVisible())
				{
					Out.Add({ C->GetComponentLocation(), 50.0f * (float)C->GetComponentScale().X });
				}
			}
		}
		return Out;
	}

	static void DumpPrim(const FString& Tag, double T, UPrimitiveComponent* P, const FViewCtx& V, const TArray<FSphere3>& Fireballs, float GroundZ)
	{
		if (!P) { return; }
		UWorld* World = P->GetWorld();
		static const FBoolProperty* HidProp = FindFProperty<FBoolProperty>(USceneComponent::StaticClass(), TEXT("bHiddenInGame"));
		static const FIntProperty* SortProp = FindFProperty<FIntProperty>(UPrimitiveComponent::StaticClass(), TEXT("TranslucencySortPriority"));
		const bool bHid = HidProp ? HidProp->GetPropertyValue_InContainer(P) : false;
		const int32 SortPri = SortProp ? *SortProp->ContainerPtrToValuePtr<int32>(P) : -999;
		const FBoxSphereBounds B = P->Bounds;
		const FVector L = P->GetComponentLocation();
		const FVector S = P->GetComponentScale();
		USceneComponent* Par = P->GetAttachParent();
		const bool bFrustum = V.bValid && V.Frustum.IntersectBox(B.Origin, B.BoxExtent);
		FVector2D Scr(-1.0, -1.0);
		const bool bProj = V.PC && V.PC->ProjectWorldLocationToScreen(B.Origin, Scr, false);
		const float Dist = (float)FVector::Dist(V.CamLoc, B.Origin);
		const float PxPerM = 100.0f * (V.Size.X * 0.5f) / FMath::Max(1.0f, Dist * FMath::Tan(FMath::DegreesToRadians(V.FOV * 0.5f)));
		const float FacingDot = (float)FVector::DotProduct(P->GetUpVector(), (V.CamLoc - L).GetSafeNormal());
		const float Now = World ? World->GetTimeSeconds() : 0.0f;

		// Sample the drawn area: ring circle at r=Progress (shockwave), 5x5 grid otherwise
		float Progress = -1.0f;
		for (int32 i = 0; i < P->GetNumMaterials(); ++i)
		{
			if (UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(P->GetMaterial(i)))
			{
				Progress = MID->K2_GetScalarParameterValue(TEXT("Progress"));
				break;
			}
		}
		TArray<FVector> Pts;
		const FTransform& X = P->GetComponentTransform();
		if (P->GetName().Contains(TEXT("Shockwave")))
		{
			const float Rl = 50.0f * FMath::Clamp(Progress, 0.0f, 1.0f);
			for (int32 k = 0; k < 16; ++k)
			{
				const float A = 2.0f * UE_PI * k / 16.0f;
				Pts.Add(X.TransformPosition(FVector(Rl * FMath::Cos(A), Rl * FMath::Sin(A), 0.0f)));
			}
		}
		else
		{
			for (int32 a = -2; a <= 2; ++a) { for (int32 b = -2; b <= 2; ++b) { Pts.Add(X.TransformPosition(FVector(a * 20.0f, b * 20.0f, 0.0f))); } }
		}
		int32 InFr = 0, Occ = 0, Below = 0;
		for (const FVector& Pt : Pts)
		{
			if (V.bValid && V.Frustum.IntersectSphere(Pt, 1.0f)) { ++InFr; }
			if (Occluded(V.CamLoc, Pt, Fireballs)) { ++Occ; }
			if (Pt.Z <= GroundZ + 1.0f) { ++Below; }
		}

		UE_LOG(LogTemp, Display, TEXT("AC130_VFXDUMP %s t=%.2f %s.%s reg=%d vis=%d hidInGame=%d actorHidden=%d parent=%s loc=(%.0f,%.0f,%.0f) scale=(%.2f,%.2f,%.2f) bOrigin=(%.0f,%.0f,%.0f) bExt=(%.0f,%.0f,%.0f) sortPri=%d frustum=%d proj=%d scr=(%.0f,%.0f) px/m=%.2f facingDot=%.2f recent0.2=%d lastOnScreen=%.2f now=%.2f pts=%d inFrustum=%d fireballOccluded=%d atOrBelowGround=%d"),
			*Tag, T, P->GetOwner() ? *P->GetOwner()->GetName() : TEXT("?"), *P->GetName(),
			P->IsRegistered() ? 1 : 0, P->IsVisible() ? 1 : 0, bHid ? 1 : 0, (P->GetOwner() && P->GetOwner()->IsHidden()) ? 1 : 0,
			Par ? *Par->GetName() : TEXT("none"), L.X, L.Y, L.Z, S.X, S.Y, S.Z, B.Origin.X, B.Origin.Y, B.Origin.Z, B.BoxExtent.X, B.BoxExtent.Y, B.BoxExtent.Z,
			SortPri, bFrustum ? 1 : 0, bProj ? 1 : 0, Scr.X, Scr.Y, PxPerM, FacingDot, P->WasRecentlyRendered(0.2f) ? 1 : 0, P->GetLastRenderTimeOnScreen(), Now,
			Pts.Num(), InFr, Occ, Below);

		for (int32 i = 0; i < P->GetNumMaterials(); ++i)
		{
			UMaterialInterface* M = P->GetMaterial(i);
			UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(M);
			UMaterial* Base = M ? M->GetMaterial() : nullptr;
			UE_LOG(LogTemp, Display, TEXT("AC130_VFXDUMP %s t=%.2f %s.%s slot%d/%d mat=%s isMID=%d midParent=%s base=%s blend=%d twoSided=%d Progress=%.3f"),
				*Tag, T, P->GetOwner() ? *P->GetOwner()->GetName() : TEXT("?"), *P->GetName(), i, P->GetNumMaterials(),
				M ? *M->GetName() : TEXT("null"), MID ? 1 : 0, (MID && MID->Parent) ? *MID->Parent->GetName() : TEXT("-"),
				Base ? *Base->GetName() : TEXT("null"), M ? (int32)M->GetBlendMode() : -1, (M && M->IsTwoSided()) ? 1 : 0,
				MID ? MID->K2_GetScalarParameterValue(TEXT("Progress")) : -1.0f);
		}
	}

	static void DumpActor(const FString& Tag, double T, AActor* A, const FViewCtx& V, const TArray<FSphere3>& Fireballs, float GroundZ, const TCHAR* NameFilter)
	{
		if (!A) { return; }
		TArray<UPrimitiveComponent*> Prims;
		A->GetComponents<UPrimitiveComponent>(Prims);
		for (UPrimitiveComponent* P : Prims)
		{
			if (P && (!NameFilter || P->GetName().Contains(NameFilter)))
			{
				DumpPrim(Tag, T, P, V, Fireballs, GroundZ);
			}
		}
	}

	static float ProbeGround(UWorld* World, const FVector& XY)
	{
		FCollisionQueryParams Q(SCENE_QUERY_STAT(AC130VFXDump), true);
		float FirstZ = 0.0f;
		bool bFirst = true;
		for (int32 i = 0; i < 6; ++i)
		{
			FHitResult Hit;
			if (!World->LineTraceSingleByChannel(Hit, FVector(XY.X, XY.Y, 200000.0f), FVector(XY.X, XY.Y, -200000.0f), ECC_Visibility, Q)) { break; }
			UE_LOG(LogTemp, Display, TEXT("AC130_VFXDUMP ground probe at (%.0f,%.0f): hit #%d actor=%s comp=%s Z=%.1f"), XY.X, XY.Y, i,
				Hit.GetActor() ? *Hit.GetActor()->GetActorNameOrLabel() : TEXT("none"), Hit.GetComponent() ? *Hit.GetComponent()->GetName() : TEXT("none"), Hit.ImpactPoint.Z);
			const FString HitName = Hit.GetActor() ? Hit.GetActor()->GetActorNameOrLabel() : FString();
			if (bFirst && (HitName.Contains(TEXT("GB_Ground")) || HitName.Contains(TEXT("GB_Pad")))) { FirstZ = Hit.ImpactPoint.Z; bFirst = false; }
			if (!Hit.GetActor()) { break; }
			Q.AddIgnoredActor(Hit.GetActor());
		}
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			const FString N = It->GetActorNameOrLabel();
			if (N.Contains(TEXT("GB_Ground")) || N.Contains(TEXT("GB_Pad")))
			{
				FVector O, E;
				It->GetActorBounds(false, O, E);
				UE_LOG(LogTemp, Display, TEXT("AC130_VFXDUMP ground actor %s boundsTopZ=%.1f boundsBottomZ=%.1f actorZ=%.1f"), *N, O.Z + E.Z, O.Z - E.Z, It->GetActorLocation().Z);
			}
		}
		return FirstZ;
	}

	static void Finish(const TSharedPtr<FSession>& S)
	{
		UWorld* World = S->World.Get();
		UE_LOG(LogTemp, Display, TEXT("AC130_VFXDUMP %s END"), *S->Tag);
		if (World)
		{
			World->GetTimerManager().ClearTimer(S->Timer);
			if (S->QuitAfter > 0.0f)
			{
				FTimerHandle QuitHandle;
				World->GetTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda([]() { FPlatformMisc::RequestExit(false); }), S->QuitAfter, false);
			}
		}
	}

	static void Step(const TSharedPtr<FSession>& S)
	{
		UWorld* World = S->World.Get();
		if (!World) { return; }
		if (!S->Vfx.IsValid())
		{
			if (S->Sample > 0)
			{
				UE_LOG(LogTemp, Display, TEXT("AC130_VFXDUMP %s VFX actor gone at sample %d"), *S->Tag, S->Sample);
				Finish(S);
				return;
			}
			for (TActorIterator<AAC130ImpactVFX> It(World); It; ++It)
			{
				if (!S->Preexisting.Contains(TWeakObjectPtr<AAC130ImpactVFX>(*It))) { S->Vfx = *It; break; }
			}
			if (!S->Vfx.IsValid())
			{
				if (++S->WaitTicks > 150) { UE_LOG(LogTemp, Display, TEXT("AC130_VFXDUMP %s no impact VFX within 15s"), *S->Tag); Finish(S); }
				return;
			}
			S->GroundZ = ProbeGround(World, S->Vfx->GetActorLocation());
		}
		AAC130ImpactVFX* Vfx = S->Vfx.Get();
		const double T = Vfx->GetGameTimeSinceCreation();
		const FViewCtx V = GetView(World);
		const TArray<FSphere3> Fireballs = GatherFireballs(World);
		UE_LOG(LogTemp, Display, TEXT("AC130_VFXDUMP %s t=%.2f sample=%d vfxActor=%s actorLoc=(%.0f,%.0f,%.0f) groundZ=%.1f cam=(%.0f,%.0f,%.0f) camRot=(%.1f,%.1f,%.1f) fov=%.1f view=%dx%d fireballs=%d"),
			*S->Tag, T, S->Sample, *Vfx->GetName(), Vfx->GetActorLocation().X, Vfx->GetActorLocation().Y, Vfx->GetActorLocation().Z, S->GroundZ,
			V.CamLoc.X, V.CamLoc.Y, V.CamLoc.Z, V.CamRot.Pitch, V.CamRot.Yaw, V.CamRot.Roll, V.FOV, V.Size.X, V.Size.Y, Fireballs.Num());
		for (const FSphere3& F : Fireballs)
		{
			UE_LOG(LogTemp, Display, TEXT("AC130_VFXDUMP %s t=%.2f fireball center=(%.0f,%.0f,%.0f) radius=%.0f"), *S->Tag, T, F.C.X, F.C.Y, F.C.Z, F.R);
		}
		DumpActor(S->Tag, T, Vfx, V, Fireballs, S->GroundZ, nullptr);
		if (AAC130GroundTarget* W = S->Wreck.Get())
		{
			DumpActor(S->Tag + TEXT("_wreck"), T, W, V, Fireballs, S->GroundZ, TEXT("WreckSmoke"));
		}
		if (S->bShots && (S->Sample == 4 || S->Sample == 10 || S->Sample == 16))
		{
			const FString File = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("VFXDump") / FString::Printf(TEXT("%s_s%02d.png"), *S->Tag, S->Sample));
			FScreenshotRequest::RequestScreenshot(File, false, false);
			UE_LOG(LogTemp, Display, TEXT("AC130_VFXDUMP %s screenshot %s"), *S->Tag, *File);
		}
		if (++S->Sample > 16) { Finish(S); }
	}

	static void Begin(const TSharedPtr<FSession>& S)
	{
		UWorld* World = S->World.Get();
		if (!World) { return; }
		AAC130GunshipPawn* Pawn = World->GetFirstPlayerController() ? Cast<AAC130GunshipPawn>(World->GetFirstPlayerController()->GetPawn()) : nullptr;
		const FVector Aim = Pawn ? Pawn->GetTargetWorldLocation() : FVector::ZeroVector;
		UE_LOG(LogTemp, Display, TEXT("AC130_VFXDUMP %s BEGIN weapon=%d mode=%s pawn=%s aim=(%.0f,%.0f,%.0f)"), *S->Tag, (int32)S->Weapon, S->bFire ? TEXT("fire") : TEXT("vfx"),
			Pawn ? *Pawn->GetName() : TEXT("none"), Aim.X, Aim.Y, Aim.Z);
		const float GroundZ = ProbeGround(World, Aim);
		S->GroundZ = GroundZ;

		if (S->bWreck)
		{
			AAC130GroundTarget* Best = nullptr;
			float BestD = TNumericLimits<float>::Max();
			for (TActorIterator<AAC130GroundTarget> It(World); It; ++It)
			{
				const float D = (float)FVector::Dist2D(It->GetActorLocation(), Aim);
				if (It->IsAlive() && D < BestD) { BestD = D; Best = *It; }
			}
			if (Best)
			{
				Best->TakeDamage(100000.0f, FDamageEvent(), nullptr, nullptr);
				S->Wreck = Best;
				UE_LOG(LogTemp, Display, TEXT("AC130_VFXDUMP %s wreck=%s kind=%d alive=%d loc=(%.0f,%.0f,%.0f) rot=(%.1f,%.1f,%.1f)"), *S->Tag, *Best->GetName(), (int32)Best->GetTargetKind(),
					Best->IsAlive() ? 1 : 0, Best->GetActorLocation().X, Best->GetActorLocation().Y, Best->GetActorLocation().Z,
					Best->GetActorRotation().Pitch, Best->GetActorRotation().Yaw, Best->GetActorRotation().Roll);
			}
		}

		for (TActorIterator<AAC130ImpactVFX> It(World); It; ++It) { S->Preexisting.Add(*It); }

		if (S->bFire)
		{
			UAC130WeaponComponent* WC = Pawn ? Pawn->GetWeaponComponent() : nullptr;
			bool bFired = false;
			if (WC) { WC->SelectWeapon(S->Weapon); bFired = WC->FireSingleShot(); }
			UE_LOG(LogTemp, Display, TEXT("AC130_VFXDUMP %s fired=%d"), *S->Tag, bFired ? 1 : 0);
		}
		else
		{
			const float Radius = S->Weapon == EAC130WeaponType::Howitzer105mm ? 1800.0f : (S->Weapon == EAC130WeaponType::Bofors40mm ? 600.0f : 250.0f);
			FActorSpawnParameters P;
			P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			if (AAC130ImpactVFX* Vfx = World->SpawnActor<AAC130ImpactVFX>(AAC130ImpactVFX::StaticClass(), FVector(Aim.X, Aim.Y, GroundZ), FRotator::ZeroRotator, P))
			{
				const float BlastDur = S->Weapon == EAC130WeaponType::Howitzer105mm ? 1.55f : (S->Weapon == EAC130WeaponType::Bofors40mm ? 1.25f : 0.90f);
				Vfx->InitializeImpact(S->Weapon, Radius, BlastDur);
				S->Vfx = Vfx;
			}
		}
		World->GetTimerManager().SetTimer(S->Timer, FTimerDelegate::CreateLambda([S]() { Step(S); }), 0.1f, true, S->bFire ? 0.1f : 0.0f);
	}

	static void Command(const TArray<FString>& Args, UWorld* World)
	{
		if (!World) { UE_LOG(LogTemp, Warning, TEXT("AC130_VFXDUMP no world")); return; }
		TSharedPtr<FSession> S = MakeShared<FSession>();
		S->World = World;
		float Delay = 0.0f;
		for (const FString& A : Args)
		{
			if (A == TEXT("25")) { S->Weapon = EAC130WeaponType::Cannon25mm; }
			else if (A == TEXT("40")) { S->Weapon = EAC130WeaponType::Bofors40mm; }
			else if (A == TEXT("105")) { S->Weapon = EAC130WeaponType::Howitzer105mm; }
			else if (A == TEXT("fire")) { S->bFire = true; }
			else if (A == TEXT("vfx")) { S->bFire = false; }
			else if (A.StartsWith(TEXT("wreck="))) { S->bWreck = FCString::Atoi(*A.Mid(6)) != 0; }
			else if (A.StartsWith(TEXT("shots="))) { S->bShots = FCString::Atoi(*A.Mid(6)) != 0; }
			else if (A.StartsWith(TEXT("delay="))) { Delay = FCString::Atof(*A.Mid(6)); }
			else if (A.StartsWith(TEXT("quit="))) { S->QuitAfter = FCString::Atof(*A.Mid(5)); }
		}
		S->Tag = FString::Printf(TEXT("[%s_%s_%d]"), S->Weapon == EAC130WeaponType::Howitzer105mm ? TEXT("105") : (S->Weapon == EAC130WeaponType::Bofors40mm ? TEXT("40") : TEXT("25")),
			S->bFire ? TEXT("fire") : TEXT("vfx"), GSessions.Num());
		GSessions.Add(S);
		UE_LOG(LogTemp, Display, TEXT("AC130_VFXDUMP %s scheduled delay=%.1f world=%s"), *S->Tag, Delay, *World->GetName());
		if (Delay > 0.0f)
		{
			FTimerHandle H;
			World->GetTimerManager().SetTimer(H, FTimerDelegate::CreateLambda([S]() { Begin(S); }), Delay, false);
		}
		else
		{
			Begin(S);
		}
	}

	static FAutoConsoleCommandWithWorldAndArgs GVFXDumpCmd(
		TEXT("ac130.VFXDump"),
		TEXT("Debug: spawn/fire an impact VFX and log AC130_VFXDUMP component state every 0.1s for 1s. Args: [25|40|105] [vfx|fire] [wreck=0|1] [delay=s] [quit=s] [shots=0|1]"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Command));
}

#endif // !UE_BUILD_SHIPPING
