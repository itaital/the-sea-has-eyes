// Unreal presentation of the first encounter. Owns the portable simulation,
// steps it at a fixed rate and maps its state onto greybox geometry and lights.
// No gameplay rules live here - see Sim/SeaEncounter.cpp and Sim/SeaTuning.h.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "Sim/SeaClock.h"
#include "Sim/SeaEncounter.h"
#include "Sim/SeaReplay.h"

#include "SeaEncounterDirector.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class USpotLightComponent;
class UStaticMesh;
class UStaticMeshComponent;

UCLASS()
class ASeaEncounterDirector : public AActor
{
	GENERATED_BODY()

public:
	ASeaEncounterDirector();

	virtual void Tick(float DeltaSeconds) override;

	// Device input from the pawn, latched until the next fixed simulation step.
	void AddAimDegrees(float Degrees) { PendingAimDeg += Degrees; }
	void SetTurnAxis(float Axis) { TurnAxis = Axis; }
	void RequestShutterToggle() { bPendingToggle = true; }
	void RequestRestart() { bPendingRestart = true; }
	void ToggleDebug() { bShowDebug = !bShowDebug; }
	void SaveRecording();

	const SeaSim::Encounter& GetEncounter() const { return *Sim; }
	bool IsDebugVisible() const { return bShowDebug; }
	bool IsReplaying() const { return Player.IsValid(); }
	float GetPresentationSeconds() const { return PresentationSeconds; }

	// Simulation metres on the sea plane -> Unreal centimetres. Sim +Y (seaward) is
	// Unreal +X, sim +X (east) is Unreal +Y, so a sim bearing equals an Unreal yaw.
	static FVector ToWorld(SeaSim::Vec2 P, float HeightCm = 0.0f);

protected:
	virtual void BeginPlay() override;

private:
	SeaSim::InputFrame BuildInput();
	void OnStepped(const SeaSim::InputFrame& Input);
	void BuildGreybox();
	void UpdatePresentation(float Alpha);
	UStaticMeshComponent* MakeMesh(UStaticMesh* Mesh, const FLinearColor& Color, const FVector& Location, const FVector& Scale,
		UMaterialInstanceDynamic** OutMaterial = nullptr);
	UPointLightComponent* MakePointLight(const FVector& Location, const FLinearColor& Color, float Intensity, float Radius);

	TUniquePtr<SeaSim::Encounter> Sim;
	SeaSim::State Previous;
	SeaSim::FixedStepClock Clock{1.0f / 60.0f};
	SeaSim::ReplayRecorder Recorder;
	SeaSim::Replay LoadedReplay;
	TUniquePtr<SeaSim::ReplayPlayer> Player;
	bool bExitWhenReplayEnds = false;
	bool bReplayReported = false;

	float PendingAimDeg = 0.0f;
	float TurnAxis = 0.0f;
	bool bPendingToggle = false;
	bool bPendingRestart = false;
	bool bShowDebug = false;
	float PresentationSeconds = 0.0f;
	int32 WakeTrailCursor = 0;

	UPROPERTY(Transient) TObjectPtr<UStaticMesh> CubeMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> SphereMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> CylinderMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> PlaneMesh;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> BaseMaterial;

	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(Transient) TObjectPtr<USpotLightComponent> Beam;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> LensHousing;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Ferry;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> FerryLamp;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> FerryLampMaterial;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> FerryLampMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Buoy;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> BuoyLamp;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Eye;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> EyeMaterial;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> EyeGlow;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> WakeTrail;
};
