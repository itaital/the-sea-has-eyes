#include "Game/SeaEncounterDirector.h"

#include "Components/ExponentialHeightFogComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UObject/ConstructorHelpers.h"

#include "Sim/SeaPresentation.h"

#include <string>

DEFINE_LOG_CATEGORY_STATIC(LogSeaEncounter, Log, All);

namespace
{
constexpr float SeaLanternHeightCm = 4000.0f;
constexpr int32 SeaWakeTrailLength = 10;
const FName SeaColorParam(TEXT("Color"));

FLinearColor SeaLampColor(const SeaSim::LampLook& Look)
{
	return FLinearColor(Look.R, Look.G, Look.B);
}
} // namespace

ASeaEncounterDirector::ASeaEncounterDirector()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	CubeMesh = Cube.Object;
	SphereMesh = Sphere.Object;
	CylinderMesh = Cylinder.Object;
	PlaneMesh = Plane.Object;
	BaseMaterial = Material.Object;
}

FVector ASeaEncounterDirector::ToWorld(SeaSim::Vec2 P, float HeightCm)
{
	return FVector(P.Y * 100.0, P.X * 100.0, HeightCm);
}

void ASeaEncounterDirector::BeginPlay()
{
	Super::BeginPlay();
	Sim = MakeUnique<SeaSim::Encounter>();
	Clock = SeaSim::FixedStepClock(Sim->GetTuning().FixedStepSeconds);
	Previous = Sim->GetState();

	// Optional: -SeaReplay=Recordings/winning_run.seareplay [-SeaReplayExit]
	FString ReplayPath;
	if (FParse::Value(FCommandLine::Get(), TEXT("SeaReplay="), ReplayPath))
	{
		if (FPaths::IsRelative(ReplayPath))
		{
			ReplayPath = FPaths::Combine(FPaths::ProjectDir(), ReplayPath);
		}
		FString Text;
		std::string Error;
		if (FFileHelper::LoadFileToString(Text, *ReplayPath) &&
			SeaSim::Replay::FromText(std::string(TCHAR_TO_UTF8(*Text)), LoadedReplay, &Error))
		{
			Player = MakeUnique<SeaSim::ReplayPlayer>(LoadedReplay);
			bExitWhenReplayEnds = FParse::Param(FCommandLine::Get(), TEXT("SeaReplayExit"));
			UE_LOG(LogSeaEncounter, Display, TEXT("Replaying %s (%u steps, expects %s)"), *ReplayPath, LoadedReplay.StepCount,
				UTF8_TO_TCHAR(SeaSim::ToString(LoadedReplay.ExpectedResult)));
		}
		else
		{
			UE_LOG(LogSeaEncounter, Error, TEXT("Could not load replay %s: %s"), *ReplayPath, UTF8_TO_TCHAR(Error.c_str()));
		}
	}

	BuildGreybox();
	UpdatePresentation(1.0f);
}

UStaticMeshComponent* ASeaEncounterDirector::MakeMesh(UStaticMesh* Mesh, const FLinearColor& Color, const FVector& Location,
	const FVector& Scale, UMaterialInstanceDynamic** OutMaterial)
{
	UStaticMeshComponent* Component = NewObject<UStaticMeshComponent>(this);
	Component->SetupAttachment(RootComponent);
	Component->SetStaticMesh(Mesh);
	Component->SetRelativeLocation(Location);
	Component->SetRelativeScale3D(Scale);
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->RegisterComponent();
	if (BaseMaterial)
	{
		UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(BaseMaterial, this);
		Mid->SetVectorParameterValue(SeaColorParam, Color);
		Component->SetMaterial(0, Mid);
		if (OutMaterial)
		{
			*OutMaterial = Mid;
		}
	}
	return Component;
}

UPointLightComponent* ASeaEncounterDirector::MakePointLight(const FVector& Location, const FLinearColor& Color, float Intensity, float Radius)
{
	UPointLightComponent* Light = NewObject<UPointLightComponent>(this);
	Light->SetupAttachment(RootComponent);
	Light->SetRelativeLocation(Location);
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetIntensity(Intensity);
	Light->SetLightColor(Color);
	Light->SetAttenuationRadius(Radius);
	Light->SetCastShadows(false);
	Light->RegisterComponent();
	return Light;
}

void ASeaEncounterDirector::BuildGreybox()
{
	const SeaSim::Encounter& E = *Sim;
	const SeaSim::Tuning& T = E.GetTuning();

	// Sea, moonlight and storm fog (the fog makes the beam visible).
	MakeMesh(PlaneMesh, FLinearColor(0.01f, 0.025f, 0.045f), FVector(30000.0, 0.0, 0.0), FVector(1400.0, 1400.0, 1.0));
	UDirectionalLightComponent* Moon = NewObject<UDirectionalLightComponent>(this);
	Moon->SetupAttachment(RootComponent);
	Moon->SetRelativeRotation(FRotator(-35.0, 160.0, 0.0));
	Moon->SetIntensity(0.4f);
	Moon->SetLightColor(FLinearColor(0.45f, 0.55f, 0.8f));
	Moon->RegisterComponent();
	UExponentialHeightFogComponent* Fog = NewObject<UExponentialHeightFogComponent>(this);
	Fog->SetupAttachment(RootComponent);
	Fog->SetFogDensity(0.03f);
	Fog->SetFogInscatteringColor(FLinearColor(0.02f, 0.03f, 0.05f));
	Fog->SetVolumetricFog(true);
	Fog->SetVolumetricFogDistance(T.BeamRange * 100.0f + 10000.0f); // default is ~60 m; the beam must read out to the reef
	Fog->RegisterComponent();

	// Lighthouse tower and lantern.
	MakeMesh(CylinderMesh, FLinearColor(0.5f, 0.5f, 0.48f), FVector(-600.0, 0.0, SeaLanternHeightCm * 0.5), FVector(8.0, 8.0, SeaLanternHeightCm / 100.0));
	LensHousing = MakeMesh(CubeMesh, FLinearColor(0.6f, 0.45f, 0.2f), FVector(0.0, 0.0, SeaLanternHeightCm), FVector(1.2, 0.6, 0.6));
	Beam = NewObject<USpotLightComponent>(this);
	Beam->SetupAttachment(RootComponent);
	Beam->SetRelativeLocation(FVector(0.0, 0.0, SeaLanternHeightCm));
	Beam->SetIntensityUnits(ELightUnits::Candelas);
	Beam->SetIntensity(4000000.0f);
	Beam->SetLightColor(FLinearColor(1.0f, 0.9f, 0.7f));
	Beam->SetAttenuationRadius(T.BeamRange * 100.0f);
	Beam->SetInnerConeAngle(T.BeamHalfAngleDeg);
	Beam->SetOuterConeAngle(T.BeamHalfAngleDeg * 1.3f);
	Beam->SetVolumetricScatteringIntensity(6.0f);
	Beam->SetCastShadows(false);
	Beam->RegisterComponent();

	// Reef: rows of rocks either side of every gap.
	for (int32 Gate = 0; Gate < SeaSim::GateCount; ++Gate)
	{
		SeaSim::Vec2 A, B;
		E.GateRocks(Gate, A, B);
		const SeaSim::Vec2 Dir = {A.X - B.X, A.Y - B.Y};
		for (int32 K = 0; K < 4; ++K)
		{
			const float Off = K * 0.5f;
			const float Radius = T.GateRockRadius * (K == 0 ? 1.0f : 0.8f);
			const FVector Scale(Radius * 2.0f, Radius * 2.0f, 6.0f + (K % 2) * 3.0f);
			MakeMesh(CylinderMesh, FLinearColor(0.08f, 0.08f, 0.09f), ToWorld({A.X + Dir.X * Off, A.Y + Dir.Y * Off}, 200.0f), Scale);
			MakeMesh(CylinderMesh, FLinearColor(0.08f, 0.08f, 0.09f), ToWorld({B.X - Dir.X * Off, B.Y - Dir.Y * Off}, 200.0f), Scale);
		}
	}

	// Dock.
	MakeMesh(CubeMesh, FLinearColor(0.2f, 0.14f, 0.08f), ToWorld(T.Route[4], 100.0f), FVector(25.0, 8.0, 2.0));
	MakePointLight(ToWorld(T.Route[4], 600.0f), FLinearColor(1.0f, 0.75f, 0.45f), 2000.0f, 6000.0f);

	// Ferry (drawn larger than its light radius so it reads from the lantern).
	Ferry = MakeMesh(CubeMesh, FLinearColor(0.3f, 0.3f, 0.32f), ToWorld(E.GetState().FerryPosition, 200.0f), FVector(30.0, 10.0, 5.0));
	UMaterialInstanceDynamic* LampMaterial = nullptr;
	FerryLampMesh = MakeMesh(CubeMesh, FLinearColor(1.0f, 0.8f, 0.5f), FVector::ZeroVector, FVector(14.0, 10.5, 2.0), &LampMaterial);
	FerryLampMaterial = LampMaterial;
	FerryLamp = MakePointLight(FVector::ZeroVector, FLinearColor(1.0f, 0.8f, 0.5f), 20000.0f, 8000.0f);

	// Reflective buoy.
	Buoy = MakeMesh(CylinderMesh, FLinearColor(0.7f, 0.05f, 0.04f), ToWorld(T.BuoyPosition, 150.0f), FVector(3.0, 3.0, 4.0));
	BuoyLamp = MakePointLight(ToWorld(T.BuoyPosition, 500.0f), FLinearColor(1.0f, 0.1f, 0.08f), 3000.0f, 4000.0f);

	// The predator: an eye in the storm and a wake that runs at its target.
	UMaterialInstanceDynamic* IrisMaterial = nullptr;
	Eye = MakeMesh(SphereMesh, FLinearColor(0.02f, 0.015f, 0.01f), ToWorld({250.0f, 560.0f}, 3000.0f), FVector(60.0, 60.0, 5.0), &IrisMaterial);
	EyeMaterial = IrisMaterial;
	EyeGlow = MakePointLight(ToWorld({240.0f, 540.0f}, 3000.0f), FLinearColor(1.0f, 0.5f, 0.1f), 0.0f, 20000.0f);
	for (int32 Index = 0; Index < SeaWakeTrailLength; ++Index)
	{
		UStaticMeshComponent* Foam = MakeMesh(SphereMesh, FLinearColor(0.8f, 0.9f, 1.0f), FVector::ZeroVector, FVector(8.0, 8.0, 1.0));
		Foam->SetVisibility(false);
		WakeTrail.Add(Foam);
	}
}

SeaSim::InputFrame ASeaEncounterDirector::BuildInput()
{
	if (Player)
	{
		return Player->Next();
	}
	SeaSim::InputFrame In;
	In.TurnAxis = TurnAxis;
	In.AimDeltaDeg = PendingAimDeg;
	In.ToggleShutter = bPendingToggle;
	In.Restart = bPendingRestart;
	PendingAimDeg = 0.0f;
	bPendingToggle = false;
	bPendingRestart = false;
	return In;
}

void ASeaEncounterDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Sim)
	{
		return;
	}
	PresentationSeconds += DeltaSeconds;
	const int32 Steps = Clock.Advance(DeltaSeconds);
	for (int32 Index = 0; Index < Steps; ++Index)
	{
		if (Player && Player->Finished())
		{
			break;
		}
		const SeaSim::InputFrame In = BuildInput();
		Previous = Sim->GetState();
		Sim->Step(In);
		OnStepped(In);
	}

	if (Player && Player->Finished() && !bReplayReported)
	{
		bReplayReported = true;
		const bool bMatches = Sim->GetState().Result == LoadedReplay.ExpectedResult && Sim->Fingerprint() == LoadedReplay.ExpectedFingerprint;
		UE_LOG(LogSeaEncounter, Display, TEXT("Replay finished: %s, fingerprint %016llx, %s"), UTF8_TO_TCHAR(SeaSim::ToString(Sim->GetState().Result)),
			static_cast<unsigned long long>(Sim->Fingerprint()), bMatches ? TEXT("MATCHES the recording") : TEXT("DOES NOT match the recording"));
		if (bExitWhenReplayEnds)
		{
			FPlatformMisc::RequestExitWithStatus(false, static_cast<uint8>(bMatches ? 0 : 1));
		}
	}
	UpdatePresentation(Clock.Alpha());
}

void ASeaEncounterDirector::OnStepped(const SeaSim::InputFrame& Input)
{
	const SeaSim::State& S = Sim->GetState();
	if (Input.Restart)
	{
		Recorder.Clear();
		Previous = S;
		for (UStaticMeshComponent* Foam : WakeTrail)
		{
			Foam->SetVisibility(false);
		}
	}
	else
	{
		Recorder.Record(Input);
	}

	const uint32_t Ev = S.EventsThisStep;
	auto Report = [&](uint32_t Bit, const TCHAR* What) {
		if (Ev & Bit)
		{
			UE_LOG(LogSeaEncounter, Log, TEXT("t=%6.2f %s"), S.TimeSeconds, What);
		}
	};
	Report(SeaSim::Events::CaptainAcknowledged, TEXT("captain acknowledged the heading"));
	Report(SeaSim::Events::CaptainLostHeading, TEXT("captain lost the heading"));
	Report(SeaSim::Events::GatePassed, TEXT("ferry passed a reef gate"));
	Report(SeaSim::Events::PredatorWarning, TEXT("predator warning"));
	Report(SeaSim::Events::PredatorRetargeted, TEXT("predator retargeted"));
	Report(SeaSim::Events::PredatorStruckBuoy, TEXT("predator struck the buoy"));
	Report(SeaSim::Events::PredatorStruckWater, TEXT("predator struck open water"));
	Report(SeaSim::Events::BuoyResurfaced, TEXT("buoy resurfaced"));
	Report(SeaSim::Events::PredatorStruckFerry, TEXT("END: devoured"));
	Report(SeaSim::Events::FerryGrounded, TEXT("END: grounded"));
	Report(SeaSim::Events::FerryDocked, TEXT("END: docked"));
	Report(SeaSim::Events::Restarted, TEXT("restarted"));

	if (S.Phase == SeaSim::PredatorPhase::Warning && (S.Tick % 12) == 0 && WakeTrail.Num() > 0)
	{
		UStaticMeshComponent* Foam = WakeTrail[WakeTrailCursor];
		WakeTrailCursor = (WakeTrailCursor + 1) % WakeTrail.Num();
		Foam->SetRelativeLocation(ToWorld(S.WakePosition, 50.0f));
		Foam->SetVisibility(true);
	}
	if (Ev & (SeaSim::Events::PredatorStruckBuoy | SeaSim::Events::PredatorStruckWater))
	{
		for (UStaticMeshComponent* Foam : WakeTrail)
		{
			Foam->SetVisibility(false);
		}
	}
}

void ASeaEncounterDirector::UpdatePresentation(float Alpha)
{
	const SeaSim::State& S = Sim->GetState();
	const SeaSim::Tuning& T = Sim->GetTuning();

	// Searchlight.
	const float BeamDeg = FMath::Lerp(Previous.BeamDeg, S.BeamDeg, Alpha);
	const float Pitch = -FMath::RadiansToDegrees(FMath::Atan2(SeaLanternHeightCm, T.BeamRange * 50.0f));
	Beam->SetRelativeRotation(FRotator(Pitch, BeamDeg, 0.0f));
	Beam->SetVisibility(S.ShutterOpen);
	LensHousing->SetRelativeRotation(FRotator(0.0f, BeamDeg, 0.0f));

	// Ferry and its lamps.
	const SeaSim::Vec2 FerryPos = {FMath::Lerp(Previous.FerryPosition.X, S.FerryPosition.X, Alpha), FMath::Lerp(Previous.FerryPosition.Y, S.FerryPosition.Y, Alpha)};
	const FRotator FerryRot(S.Result == SeaSim::Outcome::Grounded ? 12.0f : 0.0f, S.FerryHeadingDeg, S.Result == SeaSim::Outcome::Grounded ? 8.0f : 0.0f);
	const bool bFerryGone = S.Result == SeaSim::Outcome::Devoured;
	Ferry->SetRelativeLocationAndRotation(ToWorld(FerryPos, bFerryGone ? -800.0f : 200.0f), FerryRot);
	FerryLampMesh->SetRelativeLocationAndRotation(ToWorld(FerryPos, bFerryGone ? -800.0f : 550.0f), FerryRot);
	const SeaSim::LampLook Look = SeaSim::FerryLamps(S, T, PresentationSeconds);
	FerryLamp->SetRelativeLocation(ToWorld(FerryPos, 900.0f));
	FerryLamp->SetLightColor(SeaLampColor(Look));
	FerryLamp->SetIntensity(bFerryGone ? 0.0f : 20000.0f * Look.Brightness);
	FerryLampMaterial->SetVectorParameterValue(SeaColorParam, SeaLampColor(Look) * Look.Brightness);

	// Buoy: sinks while on cooldown; glints while it is the bait.
	const bool bBuoyUp = Sim->BuoyAvailable();
	Buoy->SetRelativeLocation(ToWorld(T.BuoyPosition, bBuoyUp ? 150.0f : -600.0f));
	const bool bBlink = FMath::Fmod(PresentationSeconds, 1.6f) < 0.25f;
	const bool bBait = S.LastBrightTarget == SeaSim::Target::Buoy;
	BuoyLamp->SetIntensity(!bBuoyUp ? 0.0f : (bBait ? 12000.0f : (bBlink ? 3000.0f : 300.0f)));
	BuoyLamp->SetLightColor(bBait ? FLinearColor(1.0f, 0.95f, 0.9f) : FLinearColor(1.0f, 0.1f, 0.08f));

	// Predator eye: opens with attention, red and wide during a warning.
	const float Open = SeaSim::PredatorEyeOpen(S);
	const bool bHunting = SeaSim::PredatorIsHunting(S);
	Eye->SetRelativeScale3D(FVector(60.0f, 60.0f, 2.0f + Open * (bHunting ? 40.0f : 25.0f)));
	const FLinearColor Iris = bHunting ? FLinearColor(1.0f, 0.12f, 0.05f) : FLinearColor::LerpUsingHSV(FLinearColor(0.1f, 0.08f, 0.02f), FLinearColor(1.0f, 0.6f, 0.1f), Open);
	EyeMaterial->SetVectorParameterValue(SeaColorParam, Iris);
	EyeGlow->SetLightColor(Iris);
	EyeGlow->SetIntensity(Open * (bHunting ? 400000.0f : 120000.0f));

	if (bShowDebug)
	{
		UWorld* World = GetWorld();
		for (int32 Index = 0; Index < 4; ++Index)
		{
			DrawDebugLine(World, ToWorld(T.Route[Index], 300.0f), ToWorld(T.Route[Index + 1], 300.0f), FColor(40, 140, 140), false, -1.0f, 0, 30.0f);
		}
		if (bHunting)
		{
			DrawDebugLine(World, ToWorld(S.WakePosition, 300.0f), ToWorld(Sim->TargetPosition(S.StrikeTarget), 300.0f), FColor::Red, false, -1.0f, 0, 40.0f);
		}
	}
}

void ASeaEncounterDirector::SaveRecording()
{
	const SeaSim::Replay Rec = Recorder.Finish(*Sim);
	const FString Path = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Recordings"), TEXT("last_run.seareplay"));
	FFileHelper::SaveStringToFile(FString(UTF8_TO_TCHAR(Rec.ToText().c_str())), *Path);
	UE_LOG(LogSeaEncounter, Display, TEXT("Saved recording to %s"), *Path);
}
