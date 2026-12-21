#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "InteractableInterface.h"
#include "ExitGate.generated.h"

class UBoxComponent;
class UPointLightComponent;
class USoundBase;
class UStaticMeshComponent;
class UUserWidget;

UCLASS(Blueprintable, BlueprintType)
class MYPROJECT2_API AExitGate : public AActor, public IInteractableInterface
{
	GENERATED_BODY()

public:
	AExitGate();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|ExitGate")
	TObjectPtr<USceneComponent> Root = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|ExitGate")
	TObjectPtr<UStaticMeshComponent> GateFrameMesh = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|ExitGate")
	TObjectPtr<USceneComponent> GateDoorPivot = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|ExitGate")
	TObjectPtr<UStaticMeshComponent> GateDoorMesh = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|ExitGate")
	TObjectPtr<UBoxComponent> WinTriggerVolume = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|ExitGate")
	TObjectPtr<UPointLightComponent> IndicatorLight = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|ExitGate|Animation")
	bool bUseSlideAnimation = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|ExitGate|Animation")
	FVector GateOpenLocationOffset = FVector(0.0f, 0.0f, 260.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|ExitGate|Animation")
	FRotator GateOpenRotationOffset = FRotator(0.0f, -95.0f, 0.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|ExitGate|Animation", meta = (ClampMin = "0.5"))
	float GateOpenInterpSpeed = 2.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|ExitGate|Audio")
	TObjectPtr<USoundBase> GateOpenSound = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|ExitGate|UI")
	TSubclassOf<UUserWidget> WinWidgetClass;

	UFUNCTION(BlueprintCallable, Category = "Backrooms|ExitGate")
	void OpenGate();

	UFUNCTION(BlueprintImplementableEvent, Category = "Backrooms|ExitGate")
	void OnGateOpenedBP();

	UFUNCTION(BlueprintImplementableEvent, Category = "Backrooms|ExitGate")
	void OnPlayerEscapedBP();

	// IInteractableInterface
	virtual void Interact_Implementation(AActor* Interactor) override;
	virtual bool CanInteract_Implementation(AActor* Interactor) const override;
	virtual FText GetInteractionPrompt_Implementation(AActor* Interactor) const override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UFUNCTION()
	void HandleExitGateOpened();

	UFUNCTION()
	void HandleWinTriggerOverlap(UPrimitiveComponent* OverlappedComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	void StepGateAnimation();

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Backrooms|ExitGate", meta = (AllowPrivateAccess = "true"))
	bool bIsOpen = false;

	bool bWinTriggered = false;
	FVector ClosedLoc = FVector::ZeroVector;
	FRotator ClosedRot = FRotator::ZeroRotator;
	FVector TargetLoc = FVector::ZeroVector;
	FRotator TargetRot = FRotator::ZeroRotator;

	FTimerHandle GateAnimTimerHandle;
};
