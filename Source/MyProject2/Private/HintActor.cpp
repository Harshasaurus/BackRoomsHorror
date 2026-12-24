#include "HintActor.h"
#include "BackroomsPlayerCharacter.h"
#include "BackroomsUIStyle.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/BoxComponent.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextBlock.h"
#include "Components/TextRenderComponent.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Styling/SlateColor.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// Upright wall-facing plane (+X outward): local +X (U) -> -Y (left->right), local +Y (V) -> -Z (top->bottom).
	FRotator GetWallFacingPlaneRot()
	{
		return FRotationMatrix::MakeFromXY(
			FVector(0.0f, -1.0f, 0.0f),
			FVector(0.0f, 0.0f, -1.0f)).Rotator();
	}

	constexpr float GrimePlaneX = 0.4f;
	constexpr float GougePlaneX = 0.8f;
}

TSharedRef<SWidget> UHintInspectWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
	return Super::RebuildWidget();
}

void UHintInspectWidget::NativeConstruct()
{
	Super::NativeConstruct();
	bClosingNotified = false;
	ApplyModeVisuals();

	if (bEscapeNoteMode)
	{
		// Keep player live and vulnerable in real time (no UIOnly lock, no cursor hijack).
		SetIsFocusable(false);
		SetVisibility(ESlateVisibility::HitTestInvisible);
		return;
	}

	SetIsFocusable(true);
	if (APlayerController* PC = GetOwningPlayer())
	{
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(TakeWidget());
		PC->SetInputMode(Mode);
		PC->bShowMouseCursor = true;
	}
}

void UHintInspectWidget::NativeDestruct()
{
	if (bEscapeNoteMode)
	{
		if (!bClosingNotified)
		{
			bClosingNotified = true;
			if (ABackroomsPlayerCharacter* Player = Cast<ABackroomsPlayerCharacter>(GetOwningPlayerPawn()))
			{
				Player->NotifyEscapeNoteOverlayClosed();
			}
		}
	}
	else
	{
		RestoreInput();
	}
	Super::NativeDestruct();
}

void UHintInspectWidget::BuildDefaultLayout()
{
	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("HintRoot"));
	Root->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	WidgetTree->RootWidget = Root;

	BackdropBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("HintBackdrop"));
	BackdropBorder->SetBrushColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.55f));
	BackdropBorder->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (UCanvasPanelSlot* BgSlot = Root->AddChildToCanvas(BackdropBorder))
	{
		BgSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		BgSlot->SetOffsets(FMargin(0.0f));
		BgSlot->SetZOrder(0);
	}

	PaperCardBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("HintPaper"));
	PaperCardBorder->SetBrushColor(FLinearColor(0.11f, 0.09f, 0.07f, 0.96f));
	PaperCardBorder->SetPadding(FMargin(32.0f));
	if (UCanvasPanelSlot* PSlot = Root->AddChildToCanvas(PaperCardBorder))
	{
		PSlot->SetAnchors(FAnchors(0.5f, 0.5f));
		PSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		PSlot->SetSize(FVector2D(460.0f, 300.0f));
		PSlot->SetZOrder(1);
	}

	UVerticalBox* VBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("HintVBox"));
	PaperCardBorder->SetContent(VBox);

	HeaderText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("HeaderText"));
	HeaderText->SetText(FText::FromString(TEXT("WALL SCRATCHING")));
	HeaderText->SetFont(BackroomsUIStyle::MakeVCRFont(22, 60));
	HeaderText->SetColorAndOpacity(FSlateColor(FLinearColor(0.85f, 0.78f, 0.65f, 1.0f)));
	HeaderText->SetShadowOffset(FVector2D(2.0f, 2.0f));
	HeaderText->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.85f));
	HeaderText->SetJustification(ETextJustify::Center);
	if (UVerticalBoxSlot* HS = VBox->AddChildToVerticalBox(HeaderText))
	{
		HS->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 18.0f));
		HS->SetHorizontalAlignment(HAlign_Center);
	}

	CodeText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("CodeText"));
	CodeText->SetText(FText::FromString(TEXT("----")));
	CodeText->SetFont(BackroomsUIStyle::MakeVCRFont(36, 80));
	CodeText->SetColorAndOpacity(FSlateColor(FLinearColor(0.92f, 0.86f, 0.76f, 1.0f)));
	CodeText->SetShadowOffset(FVector2D(2.0f, 2.0f));
	CodeText->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.85f));
	CodeText->SetJustification(ETextJustify::Center);
	if (UVerticalBoxSlot* CS = VBox->AddChildToVerticalBox(CodeText))
	{
		CS->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 18.0f));
		CS->SetHorizontalAlignment(HAlign_Center);
	}

	ClueText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ClueText"));
	ClueText->SetAutoWrapText(true);
	ClueText->SetFont(BackroomsUIStyle::MakeVCRFont(16, 40));
	ClueText->SetColorAndOpacity(FSlateColor(FLinearColor(0.68f, 0.62f, 0.52f, 1.0f)));
	ClueText->SetShadowOffset(FVector2D(2.0f, 2.0f));
	ClueText->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.85f));
	ClueText->SetJustification(ETextJustify::Center);
	if (UVerticalBoxSlot* ClS = VBox->AddChildToVerticalBox(ClueText))
	{
		ClS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		ClS->SetHorizontalAlignment(HAlign_Center);
	}

	UButton* CloseBtn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("CloseBtn"));
	CloseBtn->SetBackgroundColor(FLinearColor(0.28f, 0.22f, 0.17f, 1.0f));
	UTextBlock* CloseLbl = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("CloseBtnLabel"));
	CloseLbl->SetText(FText::FromString(TEXT("CLOSE (ESC)")));
	CloseLbl->SetFont(BackroomsUIStyle::MakeVCRFont(16, 60));
	CloseLbl->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	CloseLbl->SetShadowOffset(FVector2D(2.0f, 2.0f));
	CloseLbl->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.85f));
	CloseBtn->SetContent(CloseLbl);
	CloseBtn->OnClicked.AddDynamic(this, &UHintInspectWidget::CloseInspect);
	if (UVerticalBoxSlot* BS = VBox->AddChildToVerticalBox(CloseBtn))
	{
		BS->SetPadding(FMargin(0.0f, 16.0f, 0.0f, 0.0f));
		BS->SetHorizontalAlignment(HAlign_Center);
	}

	// Borderless 1990s VCR Survivor Note overlay (zero modal box, zero blur, pure ASCII).
	const FLinearColor PhosphorWhite(0.941f, 0.933f, 0.902f, 1.0f); // #F0EEE6
	const FLinearColor DropShadowColor(0.0f, 0.0f, 0.0f, 0.92f);

	EscapeNoteContainer = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("EscapeNoteContainer"));
	EscapeNoteContainer->SetVisibility(ESlateVisibility::Collapsed);
	if (UCanvasPanelSlot* ESlot = Root->AddChildToCanvas(EscapeNoteContainer))
	{
		ESlot->SetAnchors(FAnchors(0.5f, 0.5f));
		ESlot->SetAlignment(FVector2D(0.5f, 0.5f));
		ESlot->SetAutoSize(true);
		ESlot->SetZOrder(2);
	}

	EscapeTitleText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("EscapeTitleText"));
	EscapeTitleText->SetText(FText::FromString(TEXT("SURVIVOR NOTE")));
	EscapeTitleText->SetFont(BackroomsUIStyle::MakeVCRFont(30, 80));
	EscapeTitleText->SetColorAndOpacity(FSlateColor(PhosphorWhite));
	EscapeTitleText->SetShadowOffset(FVector2D(2.0f, 2.0f));
	EscapeTitleText->SetShadowColorAndOpacity(DropShadowColor);
	EscapeTitleText->SetJustification(ETextJustify::Center);
	if (UVerticalBoxSlot* TS = EscapeNoteContainer->AddChildToVerticalBox(EscapeTitleText))
	{
		TS->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 26.0f));
		TS->SetHorizontalAlignment(HAlign_Center);
	}

	EscapeBodyText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("EscapeBodyText"));
	EscapeBodyText->SetText(FText::FromString(TEXT(
		"- FIND THE 4 KEYPAD CODES ON THE WALLS\n"
		"- UNLOCK THE 4 CAGES TO RECOVER THE TORN PHOTO PIECES\n"
		"- PLACE ALL 4 PIECES INTO THE PHOTO FRAME\n"
		"- WHEN THE RED LIGHT ABOVE THE EXIT TURNS GREEN, ESCAPE\n"
		"- STAY OUT OF ITS SIGHT - CROUCH [C / CTRL] TO STAY QUIET"
	)));
	EscapeBodyText->SetFont(BackroomsUIStyle::MakeVCRFont(20, 35));
	EscapeBodyText->SetColorAndOpacity(FSlateColor(PhosphorWhite));
	EscapeBodyText->SetShadowOffset(FVector2D(2.0f, 2.0f));
	EscapeBodyText->SetShadowColorAndOpacity(DropShadowColor);
	EscapeBodyText->SetLineHeightPercentage(1.55f);
	EscapeBodyText->SetJustification(ETextJustify::Left);
	if (UVerticalBoxSlot* BodyS = EscapeNoteContainer->AddChildToVerticalBox(EscapeBodyText))
	{
		BodyS->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 34.0f));
		BodyS->SetHorizontalAlignment(HAlign_Center);
	}

	EscapeFooterText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("EscapeFooterText"));
	EscapeFooterText->SetText(FText::FromString(TEXT("[ESC / N] CLOSE")));
	EscapeFooterText->SetFont(BackroomsUIStyle::MakeVCRFont(18, 60));
	EscapeFooterText->SetColorAndOpacity(FSlateColor(FLinearColor(0.941f, 0.933f, 0.902f, 0.88f)));
	EscapeFooterText->SetShadowOffset(FVector2D(2.0f, 2.0f));
	EscapeFooterText->SetShadowColorAndOpacity(DropShadowColor);
	EscapeFooterText->SetJustification(ETextJustify::Center);
	if (UVerticalBoxSlot* FS = EscapeNoteContainer->AddChildToVerticalBox(EscapeFooterText))
	{
		FS->SetHorizontalAlignment(HAlign_Center);
	}
}

void UHintInspectWidget::ApplyModeVisuals()
{
	if (BackdropBorder)
	{
		BackdropBorder->SetBrushColor(bEscapeNoteMode
			? FLinearColor(0.0f, 0.0f, 0.0f, 0.35f)
			: FLinearColor(0.0f, 0.0f, 0.0f, 0.55f));
	}
	if (PaperCardBorder)
	{
		PaperCardBorder->SetVisibility(bEscapeNoteMode ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	}
	if (EscapeNoteContainer)
	{
		EscapeNoteContainer->SetVisibility(bEscapeNoteMode ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}

void UHintInspectWidget::ShowEscapeNoteMode()
{
	bEscapeNoteMode = true;
	ApplyModeVisuals();
	SetIsFocusable(false);
}

void UHintInspectWidget::SetHintData(const FHintData& InData)
{
	bEscapeNoteMode = false;
	ApplyModeVisuals();
	const FString Letter = AHintActor::GetPrefixLetterForCage(InData.TargetCageID);
	if (HeaderText)
	{
		HeaderText->SetText(InData.CageIdentifier);
		HeaderText->SetColorAndOpacity(FSlateColor(InData.IndicatorColor));
	}
	if (CodeText)
	{
		CodeText->SetText(FText::FromString(FString::Printf(TEXT("%s %s"), *Letter, *InData.NumericCode)));
	}
	if (ClueText)
	{
		ClueText->SetText(InData.bUseEnvironmentalClue ? InData.ClueText : FText::FromString(TEXT("Carved into the drywall...")));
	}
}

void UHintInspectWidget::CloseInspect()
{
	if (bEscapeNoteMode)
	{
		if (!bClosingNotified)
		{
			bClosingNotified = true;
			if (ABackroomsPlayerCharacter* Player = Cast<ABackroomsPlayerCharacter>(GetOwningPlayerPawn()))
			{
				Player->NotifyEscapeNoteOverlayClosed();
			}
		}
		RemoveFromParent();
		return;
	}
	RestoreInput();
	RemoveFromParent();
}

void UHintInspectWidget::RestoreInput()
{
	if (APlayerController* PC = GetOwningPlayer())
	{
		PC->bShowMouseCursor = false;
		FInputModeGameOnly Mode;
		PC->SetInputMode(Mode);
	}
}

FReply UHintInspectWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (Key == EKeys::Escape || Key == EKeys::E || (bEscapeNoteMode && Key == EKeys::N))
	{
		CloseInspect();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

FReply UHintInspectWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		CloseInspect();
		return FReply::Handled();
	}
	return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

AHintActor::AHintActor()
{
	PrimaryActorTick.bCanEverTick = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	// Legacy paper mesh kept hidden with no collision.
	NoteMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("NoteMesh"));
	NoteMesh->SetupAttachment(Root);
	NoteMesh->SetRelativeScale3D(FVector(0.02f, 0.45f, 0.32f));
	NoteMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	NoteMesh->SetVisibility(false);
	NoteMesh->SetHiddenInGame(true);
	NoteMesh->SetCastShadow(false);

	// Legacy text render kept hidden.
	WorldHintText = CreateDefaultSubobject<UTextRenderComponent>(TEXT("WorldHintText"));
	WorldHintText->SetupAttachment(Root);
	WorldHintText->SetRelativeLocation(FVector(2.5f, 0.0f, 0.0f));
	WorldHintText->SetHorizontalAlignment(EHTA_Center);
	WorldHintText->SetVerticalAlignment(EVRTA_TextCenter);
	WorldHintText->SetWorldSize(12.0f);
	WorldHintText->SetTextRenderColor(FColor(245, 225, 130));
	WorldHintText->SetText(FText::FromString(TEXT("HINT")));
	WorldHintText->SetVisibility(false);
	WorldHintText->SetHiddenInGame(true);

	// Query-only interaction volume matching the 120 x 45 cm gouged hint area so [E] never snags player movement.
	InteractBox = CreateDefaultSubobject<UBoxComponent>(TEXT("InteractBox"));
	InteractBox->SetupAttachment(Root);
	InteractBox->SetRelativeLocation(FVector(4.0f, 0.0f, 0.0f));
	InteractBox->SetBoxExtent(FVector(8.0f, 68.0f, 28.0f));
	InteractBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	InteractBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	InteractBox->SetGenerateOverlapEvents(false);

	const FRotator PlaneRot = GetWallFacingPlaneRot();

	auto MakeWallPlane = [&](const TCHAR* Name, const FVector& RelLoc, const FVector& RelScale) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Comp = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Comp->SetupAttachment(Root);
		Comp->SetRelativeLocation(RelLoc);
		Comp->SetRelativeRotation(PlaneRot);
		Comp->SetRelativeScale3D(RelScale);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCastShadow(false);
		Comp->SetGenerateOverlapEvents(false);
		return Comp;
	};

	GrimePlane = MakeWallPlane(TEXT("GrimePlane"), FVector(GrimePlaneX, 0.0f, 0.0f), FVector(1.42f, 0.64f, 1.0f));
	PrefixMesh = MakeWallPlane(TEXT("PrefixMesh"), FVector(GougePlaneX, 49.0f, 0.0f), FVector(0.28f, 0.45f, 1.0f));
	DigitMesh0 = MakeWallPlane(TEXT("DigitMesh0"), FVector(GougePlaneX, 17.0f, 0.0f), FVector(0.26f, 0.45f, 1.0f));
	DigitMesh1 = MakeWallPlane(TEXT("DigitMesh1"), FVector(GougePlaneX, -7.0f, 0.0f), FVector(0.26f, 0.45f, 1.0f));
	DigitMesh2 = MakeWallPlane(TEXT("DigitMesh2"), FVector(GougePlaneX, -31.0f, 0.0f), FVector(0.26f, 0.45f, 1.0f));
	DigitMesh3 = MakeWallPlane(TEXT("DigitMesh3"), FVector(GougePlaneX, -55.0f, 0.0f), FVector(0.26f, 0.45f, 1.0f));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> DefaultPlane(TEXT("/Engine/BasicShapes/Plane.Plane"));
	if (DefaultPlane.Succeeded())
	{
		GrimePlane->SetStaticMesh(DefaultPlane.Object);
		PrefixMesh->SetStaticMesh(DefaultPlane.Object);
		DigitMesh0->SetStaticMesh(DefaultPlane.Object);
		DigitMesh1->SetStaticMesh(DefaultPlane.Object);
		DigitMesh2->SetStaticMesh(DefaultPlane.Object);
		DigitMesh3->SetStaticMesh(DefaultPlane.Object);
	}

	static ConstructorHelpers::FObjectFinder<UStaticMesh> DefaultCube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (DefaultCube.Succeeded())
	{
		NoteMesh->SetStaticMesh(DefaultCube.Object);
	}

	InspectWidgetClass = UHintInspectWidget::StaticClass();
}

FString AHintActor::GetPrefixLetterForCage(ECageID CageID)
{
	switch (CageID)
	{
	case ECageID::Cage1: return TEXT("R");
	case ECageID::Cage2: return TEXT("B");
	case ECageID::Cage3: return TEXT("Y");
	case ECageID::Cage4: return TEXT("G");
	default: return TEXT("-");
	}
}

FLinearColor AHintActor::GetOxidizedColorForCage(ECageID CageID)
{
	// Dark, bruised, oxidized tints readable on yellow Backrooms wallpaper without glowing.
	switch (CageID)
	{
	case ECageID::Cage1: return FLinearColor(0.28f, 0.028f, 0.022f, 1.0f); // Dried blood red
	case ECageID::Cage2: return FLinearColor(0.035f, 0.075f, 0.22f, 1.0f); // Dark slate navy
	case ECageID::Cage3: return FLinearColor(0.32f, 0.22f, 0.028f, 1.0f);  // Dingy mustard ochre
	case ECageID::Cage4: return FLinearColor(0.032f, 0.145f, 0.045f, 1.0f);// Moldy forest black-green
	default: return FLinearColor(0.045f, 0.034f, 0.028f, 1.0f);
	}
}

FVector2D AHintActor::GetGlyphCellOffset(TCHAR Char)
{
	int32 Index = 15; // default space
	if (Char >= '0' && Char <= '9')
	{
		Index = Char - '0';
	}
	else
	{
		switch (FChar::ToUpper(Char))
		{
		case 'R': Index = 10; break;
		case 'B': Index = 11; break;
		case 'Y': Index = 12; break;
		case 'G': Index = 13; break;
		case '-': Index = 14; break;
		default:  Index = 15; break;
		}
	}

	const int32 Col = Index % 4;
	const int32 Row = Index / 4;
	return FVector2D(Col * 0.25f, Row * 0.25f);
}

void AHintActor::ApplyHintData(const FHintData& InData)
{
	HintData = InData;

	// Update hidden legacy text for debug inspection tools.
	if (WorldHintText)
	{
		const FString Letter = GetPrefixLetterForCage(InData.TargetCageID);
		WorldHintText->SetText(FText::FromString(FString::Printf(TEXT("%s %s"), *Letter, *InData.NumericCode)));
	}

	RefreshGougedWallVisuals();
	OnHintPopulatedBP(InData);
}

void AHintActor::RefreshGougedWallVisuals()
{
	const FVector Loc = GetActorLocation();
	const int32 Seed = static_cast<int32>(HashCombine(
		HashCombine(GetTypeHash(FMath::RoundToInt(Loc.X)), GetTypeHash(FMath::RoundToInt(Loc.Y))),
		GetTypeHash(FMath::RoundToInt(Loc.Z))));
	FRandomStream Rng(Seed);

	if (GrimePlane)
	{
		if (GrimeMaterial)
		{
			UMaterialInstanceDynamic* GrimeMID = UMaterialInstanceDynamic::Create(GrimeMaterial, this);
			if (GrimeMID)
			{
				if (GrimeTexture)
				{
					GrimeMID->SetTextureParameterValue(TEXT("GrimeTex"), GrimeTexture);
				}
				GrimeMID->SetScalarParameterValue(TEXT("OpacityStrength"), 0.55f);
				GrimePlane->SetMaterial(0, GrimeMID);
			}
		}
		const float GrimeRollDeg = Rng.FRandRange(-2.5f, 2.5f);
		const FQuat BaseQ = GetWallFacingPlaneRot().Quaternion();
		const FQuat TiltQ(FVector::ForwardVector, FMath::DegreesToRadians(GrimeRollDeg));
		GrimePlane->SetRelativeLocation(FVector(GrimePlaneX, 0.0f, Rng.FRandRange(-1.5f, 1.5f)));
		GrimePlane->SetRelativeRotation((TiltQ * BaseQ).Rotator());
		GrimePlane->SetVisibility(GrimeMaterial != nullptr);
	}

	const FString PrefixStr = GetPrefixLetterForCage(HintData.TargetCageID);
	const TCHAR PrefixChar = PrefixStr.IsEmpty() ? TEXT('-') : PrefixStr[0];
	const FLinearColor PrefixColor = GetOxidizedColorForCage(HintData.TargetCageID);
	// Exposed drywall charcoal #1B1512 mixed toward plaster #42372E via material; linear neutral tint preserves exact base shading.
	const FLinearColor DigitColor(0.055f, 0.042f, 0.034f, 1.0f);

	const float HalfSpan = TotalDisplayWidth * 0.5f;
	const float PrefixY = HalfSpan - 12.0f;         // +48 cm (left side when facing wall)
	const float FirstDigitY = HalfSpan - 44.0f;     // +16 cm (distinct word gap after letter)
	const float DigitStep = (TotalDisplayWidth - 52.0f) / 3.0f; // ~22.7 cm between digits

	const FVector2D PrefixBaseSize(27.0f, GlyphHeight);
	const FVector2D DigitBaseSize(24.0f, GlyphHeight * 0.96f);

	ApplyGlyphPlane(PrefixMesh, PrefixChar, PrefixColor, 0.98f, FVector(GougePlaneX, PrefixY, 0.0f), PrefixBaseSize, Rng, true);

	UStaticMeshComponent* DigitPlanes[4] = { DigitMesh0, DigitMesh1, DigitMesh2, DigitMesh3 };
	for (int32 i = 0; i < 4; ++i)
	{
		const TCHAR DigitChar = HintData.NumericCode.IsValidIndex(i) ? HintData.NumericCode[i] : TEXT('-');
		const float SlotY = FirstDigitY - i * DigitStep;
		ApplyGlyphPlane(DigitPlanes[i], DigitChar, DigitColor, 0.96f, FVector(GougePlaneX, SlotY, 0.0f), DigitBaseSize, Rng, false);
	}
}

void AHintActor::ApplyGlyphPlane(
	UStaticMeshComponent* PlaneComp,
	TCHAR GlyphChar,
	const FLinearColor& InkColor,
	float Opacity,
	const FVector& BaseLocalPos,
	const FVector2D& BaseSizeCm,
	FRandomStream& Rng,
	bool bIsPrefix)
{
	if (!PlaneComp)
	{
		return;
	}

	const bool bIsVisible = (GlyphChar != TEXT(' ')) && (GougedWallMaterial != nullptr);
	PlaneComp->SetVisibility(bIsVisible);
	if (!bIsVisible)
	{
		return;
	}

	const float RollJitterDeg = Rng.FRandRange(-8.0f, 8.0f);
	const float YJitter = Rng.FRandRange(-2.4f, 2.4f);
	const float ZJitter = Rng.FRandRange(-3.0f, 3.0f);
	const float ScaleJitter = Rng.FRandRange(0.90f, 1.15f) * (bIsPrefix ? 1.04f : 1.0f);

	const FQuat BaseQ = GetWallFacingPlaneRot().Quaternion();
	// Tilt strictly around outward +X wall normal so glyph planes never clip into drywall.
	const FQuat TiltQ(FVector::ForwardVector, FMath::DegreesToRadians(RollJitterDeg));

	PlaneComp->SetRelativeLocation(FVector(BaseLocalPos.X, BaseLocalPos.Y + YJitter, BaseLocalPos.Z + ZJitter));
	PlaneComp->SetRelativeRotation((TiltQ * BaseQ).Rotator());
	PlaneComp->SetRelativeScale3D(FVector(
		(BaseSizeCm.X * ScaleJitter) / 100.0f,
		(BaseSizeCm.Y * ScaleJitter) / 100.0f,
		1.0f));

	UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(GougedWallMaterial, this);
	if (MID)
	{
		if (GlyphAtlasTexture)
		{
			MID->SetTextureParameterValue(TEXT("GlyphAtlas"), GlyphAtlasTexture);
		}
		const FVector2D CellOffset = GetGlyphCellOffset(GlyphChar);
		MID->SetVectorParameterValue(TEXT("CellOffset"), FLinearColor(CellOffset.X, CellOffset.Y, 0.0f, 0.0f));
		MID->SetVectorParameterValue(TEXT("InkColor"), InkColor);
		MID->SetScalarParameterValue(TEXT("OpacityStrength"), Opacity);
		PlaneComp->SetMaterial(0, MID);
	}
}

bool AHintActor::CanInteract_Implementation(AActor* /*Interactor*/) const
{
	return !HintData.NumericCode.IsEmpty();
}

FText AHintActor::GetInteractionPrompt_Implementation(AActor* /*Interactor*/) const
{
	return FText::FromString(TEXT("[E] Inspect Wall Scratches"));
}

void AHintActor::Interact_Implementation(AActor* Interactor)
{
	if (!IsValid(Interactor) || HintData.NumericCode.IsEmpty())
	{
		return;
	}

	const APawn* Pawn = Cast<APawn>(Interactor);
	APlayerController* PC = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	if (!PC)
	{
		return;
	}

	TSubclassOf<UHintInspectWidget> WidgetCls = InspectWidgetClass
		? InspectWidgetClass
		: TSubclassOf<UHintInspectWidget>(UHintInspectWidget::StaticClass());

	if (UHintInspectWidget* Widget = CreateWidget<UHintInspectWidget>(PC, WidgetCls))
	{
		Widget->AddToViewport(12);
		Widget->SetHintData(HintData);
	}
}
