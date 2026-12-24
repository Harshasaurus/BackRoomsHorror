#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameFramework/Actor.h"
#include "BackroomsTypes.h"
#include "InteractableInterface.h"
#include "HintActor.generated.h"

class UBorder;
class UBoxComponent;
class UMaterialInterface;
class UStaticMeshComponent;
class UTextBlock;
class UTextRenderComponent;
class UTexture2D;
class UVerticalBox;

// Lightweight close-up inspect modal built programmatically in C++.
UCLASS(Blueprintable, BlueprintType)
class MYPROJECT2_API UHintInspectWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Backrooms|Hint")
	void SetHintData(const FHintData& InData);

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Hint")
	void ShowEscapeNoteMode();

	UFUNCTION(BlueprintPure, Category = "Backrooms|Hint")
	bool IsEscapeNoteMode() const { return bEscapeNoteMode; }

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Hint")
	void CloseInspect();

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Backrooms|Hint")
	TObjectPtr<UTextBlock> HeaderText = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Backrooms|Hint")
	TObjectPtr<UTextBlock> CodeText = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Backrooms|Hint")
	TObjectPtr<UTextBlock> ClueText = nullptr;

private:
	void BuildDefaultLayout();
	void RestoreInput();
	void ApplyModeVisuals();

	UPROPERTY(Transient)
	TObjectPtr<UBorder> BackdropBorder = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> PaperCardBorder = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UVerticalBox> EscapeNoteContainer = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> EscapeTitleText = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> EscapeBodyText = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> EscapeFooterText = nullptr;

	bool bEscapeNoteMode = false;
	bool bClosingNotified = false;
};

UCLASS(Blueprintable, BlueprintType)
class MYPROJECT2_API AHintActor : public AActor, public IInteractableInterface
{
	GENERATED_BODY()

public:
	AHintActor();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Hint")
	TObjectPtr<USceneComponent> Root = nullptr;

	// Legacy components retained hidden so existing BP_Hint references stay valid.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Hint")
	TObjectPtr<UStaticMeshComponent> NoteMesh = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Hint")
	TObjectPtr<UTextRenderComponent> WorldHintText = nullptr;

	// Invisible interaction volume covering the full 120 x 45 cm scratched area for [E] inspection.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Hint")
	TObjectPtr<UBoxComponent> InteractBox = nullptr;

	// Background tear/grime debris plane at X = 0.4 cm.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Hint|GougedWall")
	TObjectPtr<UStaticMeshComponent> GrimePlane = nullptr;

	// 5 glyph planes at X = 0.8 cm: Prefix (R/B/Y/G) + 4 digits.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Hint|GougedWall")
	TObjectPtr<UStaticMeshComponent> PrefixMesh = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Hint|GougedWall")
	TObjectPtr<UStaticMeshComponent> DigitMesh0 = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Hint|GougedWall")
	TObjectPtr<UStaticMeshComponent> DigitMesh1 = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Hint|GougedWall")
	TObjectPtr<UStaticMeshComponent> DigitMesh2 = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Hint|GougedWall")
	TObjectPtr<UStaticMeshComponent> DigitMesh3 = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Hint|GougedWall")
	TObjectPtr<UTexture2D> GlyphAtlasTexture = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Hint|GougedWall")
	TObjectPtr<UTexture2D> GrimeTexture = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Hint|GougedWall")
	TObjectPtr<UMaterialInterface> GougedWallMaterial = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Hint|GougedWall")
	TObjectPtr<UMaterialInterface> GrimeMaterial = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Hint|GougedWall")
	float TotalDisplayWidth = 120.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Hint|GougedWall")
	float GlyphHeight = 45.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Hint")
	TSubclassOf<UHintInspectWidget> InspectWidgetClass;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Backrooms|Hint")
	FHintData HintData;

	UFUNCTION(BlueprintCallable, Category = "Backrooms|Hint")
	void ApplyHintData(const FHintData& InData);

	UFUNCTION(BlueprintPure, Category = "Backrooms|Hint")
	static FString GetPrefixLetterForCage(ECageID CageID);

	UFUNCTION(BlueprintPure, Category = "Backrooms|Hint")
	static FLinearColor GetOxidizedColorForCage(ECageID CageID);

	UFUNCTION(BlueprintImplementableEvent, Category = "Backrooms|Hint")
	void OnHintPopulatedBP(const FHintData& InData);

	// IInteractableInterface
	virtual void Interact_Implementation(AActor* Interactor) override;
	virtual bool CanInteract_Implementation(AActor* Interactor) const override;
	virtual FText GetInteractionPrompt_Implementation(AActor* Interactor) const override;

private:
	void RefreshGougedWallVisuals();
	static FVector2D GetGlyphCellOffset(TCHAR Char);
	void ApplyGlyphPlane(UStaticMeshComponent* PlaneComp, TCHAR GlyphChar, const FLinearColor& InkColor, float Opacity, const FVector& BaseLocalPos, const FVector2D& BaseSizeCm, FRandomStream& Rng, bool bIsPrefix);
};
