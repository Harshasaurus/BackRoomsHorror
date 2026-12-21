#include "KeypadWidget.h"
#include "BackroomsInteractionHUDWidget.h"
#include "BackroomsPlayerCharacter.h"
#include "BackroomsUIStyle.h"
#include "LockedCage.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/UniformGridPanel.h"
#include "Components/UniformGridSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundClass.h"
#include "Styling/SlateBrush.h"
#include "Styling/SlateColor.h"
#include "Styling/SlateTypes.h"
#include "TimerManager.h"

namespace KeypadOSDPalette
{
	const FLinearColor PhosphorWhite(0.941f, 0.933f, 0.902f, 1.0f);       // #F0EEE6
	const FLinearColor InvertedBlack(0.039f, 0.039f, 0.031f, 1.0f);       // #0A0A08
	const FLinearColor DimOverlay(0.0f, 0.0f, 0.0f, 0.28f);
	const FLinearColor BracketColor(0.941f, 0.933f, 0.902f, 0.78f);
	const FLinearColor FooterMuted(0.941f, 0.933f, 0.902f, 0.62f);
	const FLinearColor ErrorCrimson(0.620f, 0.165f, 0.169f, 1.0f);        // #9E2A2B
	const FLinearColor SuccessGreen(0.45f, 0.85f, 0.52f, 1.0f);
	const FLinearColor DropShadow(0.0f, 0.0f, 0.0f, 0.85f);

	FSlateFontInfo MakeMonoFont(int32 Size, int32 LetterSpacing = 50)
	{
		return BackroomsUIStyle::MakeVCRFont(Size, LetterSpacing);
	}

	void ApplyShadow(UTextBlock* Text, bool bEnable)
	{
		if (!Text)
		{
			return;
		}
		Text->SetShadowOffset(bEnable ? FVector2D(2.0f, 2.0f) : FVector2D::ZeroVector);
		Text->SetShadowColorAndOpacity(bEnable ? DropShadow : FLinearColor::Transparent);
	}

	FButtonStyle MakeTransparentButtonStyle()
	{
		FSlateBrush EmptyBrush;
		EmptyBrush.DrawAs = ESlateBrushDrawType::NoDrawType;
		FButtonStyle Style;
		Style.SetNormal(EmptyBrush);
		Style.SetHovered(EmptyBrush);
		Style.SetPressed(EmptyBrush);
		Style.SetDisabled(EmptyBrush);
		Style.SetNormalPadding(FMargin(0.0f));
		Style.SetPressedPadding(FMargin(0.0f));
		return Style;
	}
}

TMap<TWeakObjectPtr<UWorld>, TWeakObjectPtr<UKeypadWidget>> UKeypadWidget::ActiveKeypadsByWorld;

UKeypadWidget* UKeypadWidget::GetActiveKeypad(const UObject* WorldContextObject)
{
	if (!WorldContextObject)
	{
		return nullptr;
	}
	UWorld* World = WorldContextObject->GetWorld();
	if (!World)
	{
		return nullptr;
	}
	if (TWeakObjectPtr<UKeypadWidget>* Found = ActiveKeypadsByWorld.Find(World))
	{
		if (Found->IsValid())
		{
			return Found->Get();
		}
		ActiveKeypadsByWorld.Remove(World);
	}
	return nullptr;
}

TSharedRef<SWidget> UKeypadWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
	return Super::RebuildWidget();
}

void UKeypadWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetIsFocusable(true);

	if (UWorld* World = GetWorld())
	{
		ActiveKeypadsByWorld.Add(World, this);
	}

	if (!SFXSoundClass)
	{
		SFXSoundClass = LoadObject<USoundClass>(nullptr, TEXT("/Game/Sound/Mix/SC_SFX.SC_SFX"));
	}

	SetGameplayHUDPromptHidden(true);

	if (APlayerController* PC = GetOwningPlayer())
	{
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(TakeWidget());
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(Mode);
		PC->bShowMouseCursor = true;
	}

	HoveredKeyIndex = INDEX_NONE;
	PressedKeyIndex = INDEX_NONE;
	bShowingError = false;
	RefreshDisplay();
	RefreshButtonHighlights();
}

void UKeypadWidget::NativeDestruct()
{
	if (UWorld* World = GetWorld())
	{
		FTimerManager& TM = World->GetTimerManager();
		TM.ClearTimer(CloseDelayTimerHandle);
		TM.ClearTimer(ErrorFlashTimerHandle);
		TM.ClearTimer(StaticTickTimerHandle);
		TM.ClearTimer(PressFlashTimerHandle);
		ActiveKeypadsByWorld.Remove(World);
	}

	SetGameplayHUDPromptHidden(false);
	RestoreGameplayInput();
	Super::NativeDestruct();
}

void UKeypadWidget::SetGameplayHUDPromptHidden(bool bHide)
{
	if (bHide == bGameplayHUDHiddenByUs)
	{
		return;
	}
	bGameplayHUDHiddenByUs = bHide;

	if (APlayerController* PC = GetOwningPlayer())
	{
		if (ABackroomsPlayerCharacter* Player = Cast<ABackroomsPlayerCharacter>(PC->GetPawn()))
		{
			if (UBackroomsInteractionHUDWidget* HUD = Player->GetHUDWidget())
			{
				HUD->SetCrosshairVisible(!bHide);
				if (bHide)
				{
					HUD->SetInteractionPrompt(FText::GetEmpty());
				}
			}
		}
	}
}

void UKeypadWidget::PlayUISound(USoundBase* Sound, float Volume)
{
	if (!Sound)
	{
		return;
	}
	if (SFXSoundClass && Sound->SoundClassObject != SFXSoundClass)
	{
		Sound->SoundClassObject = SFXSoundClass;
	}
	UGameplayStatics::PlaySound2D(this, Sound, Volume, 1.0f, 0.0f, nullptr, nullptr, true);
}

void UKeypadWidget::BuildDefaultLayout()
{
	using namespace KeypadOSDPalette;

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("KeypadRoot"));
	WidgetTree->RootWidget = Root;

	// Light fullscreen dim — no blur, no modal card, live CRT/VHS Backrooms stays crisp behind OSD.
	UBorder* Backdrop = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Backdrop"));
	Backdrop->SetBrushColor(DimOverlay);
	if (UCanvasPanelSlot* BgSlot = Root->AddChildToCanvas(Backdrop))
	{
		BgSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		BgSlot->SetOffsets(FMargin(0.0f));
		BgSlot->SetZOrder(0);
	}

	// 4 outer L-shaped phosphor-white viewfinder corner brackets (42px arms, 2px stroke).
	auto AddBracketArm = [&](const TCHAR* Name, const FAnchors& Anchor, const FVector2D& Align, const FVector2D& Pos, const FVector2D& Size)
	{
		UBorder* Arm = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), Name);
		Arm->SetBrushColor(BracketColor);
		Arm->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (UCanvasPanelSlot* S = Root->AddChildToCanvas(Arm))
		{
			S->SetAnchors(Anchor);
			S->SetAlignment(Align);
			S->SetPosition(Pos);
			S->SetSize(Size);
			S->SetZOrder(1);
		}
	};
	constexpr float Inset = 28.0f;
	constexpr float ArmLen = 42.0f;
	constexpr float Stroke = 2.0f;
	AddBracketArm(TEXT("BracketTL_H"), FAnchors(0.0f, 0.0f), FVector2D(0.0f, 0.0f), FVector2D(Inset, Inset), FVector2D(ArmLen, Stroke));
	AddBracketArm(TEXT("BracketTL_V"), FAnchors(0.0f, 0.0f), FVector2D(0.0f, 0.0f), FVector2D(Inset, Inset), FVector2D(Stroke, ArmLen));
	AddBracketArm(TEXT("BracketTR_H"), FAnchors(1.0f, 0.0f), FVector2D(1.0f, 0.0f), FVector2D(-Inset, Inset), FVector2D(ArmLen, Stroke));
	AddBracketArm(TEXT("BracketTR_V"), FAnchors(1.0f, 0.0f), FVector2D(1.0f, 0.0f), FVector2D(-Inset, Inset), FVector2D(Stroke, ArmLen));
	AddBracketArm(TEXT("BracketBL_H"), FAnchors(0.0f, 1.0f), FVector2D(0.0f, 1.0f), FVector2D(Inset, -Inset), FVector2D(ArmLen, Stroke));
	AddBracketArm(TEXT("BracketBL_V"), FAnchors(0.0f, 1.0f), FVector2D(0.0f, 1.0f), FVector2D(Inset, -Inset), FVector2D(Stroke, ArmLen));
	AddBracketArm(TEXT("BracketBR_H"), FAnchors(1.0f, 1.0f), FVector2D(1.0f, 1.0f), FVector2D(-Inset, -Inset), FVector2D(ArmLen, Stroke));
	AddBracketArm(TEXT("BracketBR_V"), FAnchors(1.0f, 1.0f), FVector2D(1.0f, 1.0f), FVector2D(-Inset, -Inset), FVector2D(Stroke, ArmLen));

	// Top-left VCR header: "LOCK ACCESS"
	TitleText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("TitleText"));
	TitleText->SetText(FText::FromString(TEXT("LOCK ACCESS")));
	TitleText->SetFont(MakeMonoFont(28, 70));
	TitleText->SetColorAndOpacity(FSlateColor(PhosphorWhite));
	ApplyShadow(TitleText, true);
	TitleText->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (UCanvasPanelSlot* TitleSlot = Root->AddChildToCanvas(TitleText))
	{
		TitleSlot->SetAnchors(FAnchors(0.0f, 0.0f));
		TitleSlot->SetAlignment(FVector2D(0.0f, 0.0f));
		TitleSlot->SetPosition(FVector2D(66.0f, 54.0f));
		TitleSlot->SetAutoSize(true);
		TitleSlot->SetZOrder(2);
	}

	// Centered borderless column: 4-digit underline readout -> optional status -> 3x4 grid -> ESC CANCEL
	UVerticalBox* CenterVBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("CenterVBox"));
	if (UCanvasPanelSlot* CenterSlot = Root->AddChildToCanvas(CenterVBox))
	{
		CenterSlot->SetAnchors(FAnchors(0.5f, 0.5f));
		CenterSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		CenterSlot->SetPosition(FVector2D(0.0f, 14.0f));
		CenterSlot->SetAutoSize(true);
		CenterSlot->SetZOrder(2);
	}

	DigitSlotsRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("DigitSlotsRow"));
	if (UVerticalBoxSlot* RowSlot = CenterVBox->AddChildToVerticalBox(DigitSlotsRow))
	{
		RowSlot->SetHorizontalAlignment(HAlign_Center);
		RowSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 12.0f));
	}
	RebuildDigitSlots();

	// Hidden fallback CodeDisplayText (kept for BindWidgetOptional compatibility)
	CodeDisplayText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("CodeDisplayText"));
	CodeDisplayText->SetVisibility(ESlateVisibility::Collapsed);
	CenterVBox->AddChildToVerticalBox(CodeDisplayText);

	// Minimal status line (collapsed during clean idle entry; flashes on error / unlock)
	StatusText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("StatusText"));
	StatusText->SetText(FText::GetEmpty());
	StatusText->SetFont(MakeMonoFont(13, 140));
	StatusText->SetColorAndOpacity(FSlateColor(ErrorCrimson));
	StatusText->SetJustification(ETextJustify::Center);
	ApplyShadow(StatusText, true);
	StatusText->SetVisibility(ESlateVisibility::Hidden);
	if (UVerticalBoxSlot* StatusSlot = CenterVBox->AddChildToVerticalBox(StatusText))
	{
		StatusSlot->SetHorizontalAlignment(HAlign_Center);
		StatusSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 26.0f));
	}

	// 3x4 raw typographic grid: 1 2 3 / 4 5 6 / 7 8 9 / CLR 0 OK
	UUniformGridPanel* Grid = WidgetTree->ConstructWidget<UUniformGridPanel>(UUniformGridPanel::StaticClass(), TEXT("DigitGrid"));
	Grid->SetSlotPadding(FMargin(14.0f, 6.0f));
	if (UVerticalBoxSlot* GridSlot = CenterVBox->AddChildToVerticalBox(Grid))
	{
		GridSlot->SetHorizontalAlignment(HAlign_Center);
	}

	KeyVisuals.SetNum(12);
	const FButtonStyle TransparentStyle = MakeTransparentButtonStyle();

	auto MakeOSDKey = [&](int32 VisualIndex, const TCHAR* Name, const FString& Label) -> UButton*
	{
		USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), *FString::Printf(TEXT("%s_Size"), Name));
		Box->SetWidthOverride(92.0f);
		Box->SetHeightOverride(54.0f);

		UButton* Btn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
		Btn->SetStyle(TransparentStyle);
		Btn->SetClickMethod(EButtonClickMethod::DownAndUp);
		Btn->SetTouchMethod(EButtonTouchMethod::DownAndUp);

		UBorder* Bg = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), *FString::Printf(TEXT("%s_Bg"), Name));
		Bg->SetBrushColor(FLinearColor::Transparent);
		Bg->SetPadding(FMargin(0.0f));
		Bg->SetHorizontalAlignment(HAlign_Center);
		Bg->SetVerticalAlignment(VAlign_Center);

		UTextBlock* Txt = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), *FString::Printf(TEXT("%s_Label"), Name));
		Txt->SetText(FText::FromString(Label));
		Txt->SetFont(MakeMonoFont(Label.Len() > 1 ? 26 : 32, 40));
		Txt->SetColorAndOpacity(FSlateColor(PhosphorWhite));
		Txt->SetJustification(ETextJustify::Center);
		ApplyShadow(Txt, true);

		Bg->SetContent(Txt);
		Btn->SetContent(Bg);
		if (UButtonSlot* BtnSlot = Cast<UButtonSlot>(Bg->Slot))
		{
			BtnSlot->SetPadding(FMargin(0.0f));
			BtnSlot->SetHorizontalAlignment(HAlign_Fill);
			BtnSlot->SetVerticalAlignment(VAlign_Fill);
		}

		Box->AddChild(Btn);

		KeyVisuals[VisualIndex].Button = Btn;
		KeyVisuals[VisualIndex].Background = Bg;
		KeyVisuals[VisualIndex].Label = Txt;

		Btn->OnUnhovered.AddDynamic(this, &UKeypadWidget::OnUnhoverAny);
		// Store UButton returned inside a SizeBox wrapper via grid insertion below.
		return Btn;
	};

	auto AddGridKey = [&](int32 VisualIndex, const TCHAR* Name, const FString& Label, int32 Row, int32 Col) -> UButton*
	{
		UButton* Btn = MakeOSDKey(VisualIndex, Name, Label);
		if (UWidget* ParentBox = Btn->GetParent())
		{
			if (UUniformGridSlot* GSlot = Grid->AddChildToUniformGrid(ParentBox, Row, Col))
			{
				GSlot->SetHorizontalAlignment(HAlign_Center);
				GSlot->SetVerticalAlignment(VAlign_Center);
			}
		}
		return Btn;
	};

	UButton* B1 = AddGridKey(1, TEXT("Btn1"), TEXT("1"), 0, 0); B1->OnClicked.AddDynamic(this, &UKeypadWidget::OnBtn1); B1->OnHovered.AddDynamic(this, &UKeypadWidget::OnHoverBtn1);
	UButton* B2 = AddGridKey(2, TEXT("Btn2"), TEXT("2"), 0, 1); B2->OnClicked.AddDynamic(this, &UKeypadWidget::OnBtn2); B2->OnHovered.AddDynamic(this, &UKeypadWidget::OnHoverBtn2);
	UButton* B3 = AddGridKey(3, TEXT("Btn3"), TEXT("3"), 0, 2); B3->OnClicked.AddDynamic(this, &UKeypadWidget::OnBtn3); B3->OnHovered.AddDynamic(this, &UKeypadWidget::OnHoverBtn3);

	UButton* B4 = AddGridKey(4, TEXT("Btn4"), TEXT("4"), 1, 0); B4->OnClicked.AddDynamic(this, &UKeypadWidget::OnBtn4); B4->OnHovered.AddDynamic(this, &UKeypadWidget::OnHoverBtn4);
	UButton* B5 = AddGridKey(5, TEXT("Btn5"), TEXT("5"), 1, 1); B5->OnClicked.AddDynamic(this, &UKeypadWidget::OnBtn5); B5->OnHovered.AddDynamic(this, &UKeypadWidget::OnHoverBtn5);
	UButton* B6 = AddGridKey(6, TEXT("Btn6"), TEXT("6"), 1, 2); B6->OnClicked.AddDynamic(this, &UKeypadWidget::OnBtn6); B6->OnHovered.AddDynamic(this, &UKeypadWidget::OnHoverBtn6);

	UButton* B7 = AddGridKey(7, TEXT("Btn7"), TEXT("7"), 2, 0); B7->OnClicked.AddDynamic(this, &UKeypadWidget::OnBtn7); B7->OnHovered.AddDynamic(this, &UKeypadWidget::OnHoverBtn7);
	UButton* B8 = AddGridKey(8, TEXT("Btn8"), TEXT("8"), 2, 1); B8->OnClicked.AddDynamic(this, &UKeypadWidget::OnBtn8); B8->OnHovered.AddDynamic(this, &UKeypadWidget::OnHoverBtn8);
	UButton* B9 = AddGridKey(9, TEXT("Btn9"), TEXT("9"), 2, 2); B9->OnClicked.AddDynamic(this, &UKeypadWidget::OnBtn9); B9->OnHovered.AddDynamic(this, &UKeypadWidget::OnHoverBtn9);

	UButton* BClr = AddGridKey(10, TEXT("BtnClear"), TEXT("CLR"), 3, 0); BClr->OnClicked.AddDynamic(this, &UKeypadWidget::OnBtnClear); BClr->OnHovered.AddDynamic(this, &UKeypadWidget::OnHoverBtnClear);
	UButton* B0 = AddGridKey(0, TEXT("Btn0"), TEXT("0"), 3, 1); B0->OnClicked.AddDynamic(this, &UKeypadWidget::OnBtn0); B0->OnHovered.AddDynamic(this, &UKeypadWidget::OnHoverBtn0);
	UButton* BOk = AddGridKey(11, TEXT("BtnSubmit"), TEXT("OK"), 3, 2); BOk->OnClicked.AddDynamic(this, &UKeypadWidget::OnBtnSubmit); BOk->OnHovered.AddDynamic(this, &UKeypadWidget::OnHoverBtnSubmit);

	// Bottom dimmed footer hint: "ESC CANCEL"
	UTextBlock* FooterText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("EscCancelFooter"));
	FooterText->SetText(FText::FromString(TEXT("ESC CANCEL")));
	FooterText->SetFont(MakeMonoFont(15, 160));
	FooterText->SetColorAndOpacity(FSlateColor(FooterMuted));
	FooterText->SetJustification(ETextJustify::Center);
	ApplyShadow(FooterText, true);
	FooterText->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (UCanvasPanelSlot* FSlot = Root->AddChildToCanvas(FooterText))
	{
		FSlot->SetAnchors(FAnchors(0.5f, 1.0f));
		FSlot->SetAlignment(FVector2D(0.5f, 1.0f));
		FSlot->SetPosition(FVector2D(0.0f, -54.0f));
		FSlot->SetAutoSize(true);
		FSlot->SetZOrder(2);
	}

	// Full-screen static glitch overlay (hidden until Horror Event Director fires)
	StaticOverlayBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("StaticOverlayBorder"));
	StaticOverlayBorder->SetBrushColor(FLinearColor(0.85f, 0.85f, 0.88f, 0.0f));
	StaticOverlayBorder->SetVisibility(ESlateVisibility::Collapsed);
	if (UCanvasPanelSlot* StSlot = Root->AddChildToCanvas(StaticOverlayBorder))
	{
		StSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		StSlot->SetOffsets(FMargin(0.0f));
		StSlot->SetZOrder(10);
	}
}

void UKeypadWidget::RebuildDigitSlots()
{
	using namespace KeypadOSDPalette;

	if (!DigitSlotsRow || !WidgetTree)
	{
		return;
	}

	DigitSlotsRow->ClearChildren();
	DigitSlotTexts.Empty();
	DigitSlotUnderlines.Empty();

	for (int32 i = 0; i < ExpectedCodeLength; ++i)
	{
		UVerticalBox* SlotCol = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		if (UHorizontalBoxSlot* ColSlot = DigitSlotsRow->AddChildToHorizontalBox(SlotCol))
		{
			ColSlot->SetPadding(FMargin(11.0f, 0.0f));
			ColSlot->SetVerticalAlignment(VAlign_Bottom);
		}

		USizeBox* DigitSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		DigitSize->SetWidthOverride(58.0f);
		DigitSize->SetHeightOverride(66.0f);

		UTextBlock* DigitTxt = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		DigitTxt->SetText(FText::FromString(TEXT("_")));
		DigitTxt->SetFont(MakeMonoFont(50, 0));
		DigitTxt->SetColorAndOpacity(FSlateColor(PhosphorWhite));
		DigitTxt->SetJustification(ETextJustify::Center);
		ApplyShadow(DigitTxt, true);
		DigitSize->AddChild(DigitTxt);

		if (UVerticalBoxSlot* TS = SlotCol->AddChildToVerticalBox(DigitSize))
		{
			TS->SetHorizontalAlignment(HAlign_Center);
			TS->SetVerticalAlignment(VAlign_Bottom);
			TS->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 4.0f));
		}

		USizeBox* LineSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		LineSize->SetWidthOverride(58.0f);
		LineSize->SetHeightOverride(3.0f);

		UBorder* Underline = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		Underline->SetBrushColor(PhosphorWhite);
		LineSize->AddChild(Underline);

		if (UVerticalBoxSlot* LS = SlotCol->AddChildToVerticalBox(LineSize))
		{
			LS->SetHorizontalAlignment(HAlign_Center);
		}

		DigitSlotTexts.Add(DigitTxt);
		DigitSlotUnderlines.Add(Underline);
	}
}

void UKeypadWidget::InitializeForCage(ALockedCage* InTargetCage)
{
	using namespace KeypadOSDPalette;

	TargetCage = InTargetCage;
	CurrentInput.Empty();
	bInputLockedForUnlock = false;
	bShowingError = false;

	if (InTargetCage)
	{
		const int32 NewLen = FMath::Clamp(InTargetCage->GetCodeLength(), 3, 8);
		if (NewLen != ExpectedCodeLength)
		{
			ExpectedCodeLength = NewLen;
			RebuildDigitSlots();
		}
		if (TitleText)
		{
			TitleText->SetText(FText::FromString(TEXT("LOCK ACCESS")));
			TitleText->SetColorAndOpacity(FSlateColor(PhosphorWhite));
		}
		if (InTargetCage->StaticGlitchSound && !StaticGlitchSound)
		{
			StaticGlitchSound = InTargetCage->StaticGlitchSound;
		}
	}

	if (StatusText)
	{
		StatusText->SetText(FText::GetEmpty());
		StatusText->SetVisibility(ESlateVisibility::Hidden);
	}

	SetSlotColors(PhosphorWhite, PhosphorWhite);
	RefreshDisplay();
	RefreshButtonHighlights();
}

void UKeypadWidget::SetSlotColors(const FLinearColor& DigitColor, const FLinearColor& UnderlineColor)
{
	for (UTextBlock* Txt : DigitSlotTexts)
	{
		if (Txt)
		{
			Txt->SetColorAndOpacity(FSlateColor(DigitColor));
		}
	}
	for (UBorder* Line : DigitSlotUnderlines)
	{
		if (Line)
		{
			Line->SetBrushColor(UnderlineColor);
		}
	}
}

void UKeypadWidget::RefreshButtonHighlights()
{
	using namespace KeypadOSDPalette;

	for (int32 i = 0; i < KeyVisuals.Num(); ++i)
	{
		const FKeyVisual& KV = KeyVisuals[i];
		const bool bHighlighted = (i == HoveredKeyIndex) || (i == PressedKeyIndex);
		if (KV.Background.IsValid())
		{
			KV.Background->SetBrushColor(bHighlighted ? PhosphorWhite : FLinearColor::Transparent);
		}
		if (KV.Label.IsValid())
		{
			KV.Label->SetColorAndOpacity(FSlateColor(bHighlighted ? InvertedBlack : PhosphorWhite));
			ApplyShadow(KV.Label.Get(), !bHighlighted);
		}
	}
}

void UKeypadWidget::HandleKeyPressedVisual(int32 VisualIndex)
{
	PressedKeyIndex = VisualIndex;
	RefreshButtonHighlights();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PressFlashTimerHandle);
		World->GetTimerManager().SetTimer(PressFlashTimerHandle, this, &UKeypadWidget::ClearPressedVisual, 0.11f, false);
	}
}

void UKeypadWidget::ClearPressedVisual()
{
	PressedKeyIndex = INDEX_NONE;
	RefreshButtonHighlights();
}

void UKeypadWidget::AppendDigit(const FString& Digit)
{
	if (bInputLockedForUnlock || Digit.IsEmpty() || CurrentInput.Len() >= ExpectedCodeLength)
	{
		return;
	}

	const TCHAR Ch = Digit[0];
	if (Ch < TEXT('0') || Ch > TEXT('9'))
	{
		return;
	}

	if (bShowingError)
	{
		ResetErrorFlash();
	}

	CurrentInput.AppendChar(Ch);
	PlayUISound(KeypressSound, 0.5f);
	HandleKeyPressedVisual(Ch - TEXT('0'));
	RefreshDisplay();
	SetKeyboardFocus();
}

void UKeypadWidget::Backspace()
{
	if (bInputLockedForUnlock || CurrentInput.IsEmpty())
	{
		return;
	}
	CurrentInput.LeftChopInline(1);
	PlayUISound(KeypressSound, 0.35f);
	RefreshDisplay();
	SetKeyboardFocus();
}

void UKeypadWidget::ClearInput()
{
	if (bInputLockedForUnlock)
	{
		return;
	}
	CurrentInput.Empty();
	PlayUISound(KeypressSound, 0.35f);
	HandleKeyPressedVisual(10);
	RefreshDisplay();
	SetKeyboardFocus();
}

void UKeypadWidget::SubmitCode()
{
	using namespace KeypadOSDPalette;

	if (bInputLockedForUnlock || !TargetCage.IsValid())
	{
		return;
	}

	HandleKeyPressedVisual(11);
	const bool bCorrect = TargetCage->TrySubmitCode(CurrentInput);
	OnCodeFeedback(bCorrect);

	if (bCorrect)
	{
		bInputLockedForUnlock = true;
		bShowingError = false;
		SetSlotColors(SuccessGreen, SuccessGreen);
		if (StatusText)
		{
			StatusText->SetText(FText::FromString(TEXT("ACCESS GRANTED")));
			StatusText->SetColorAndOpacity(FSlateColor(SuccessGreen));
			StatusText->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(ErrorFlashTimerHandle);
			World->GetTimerManager().SetTimer(CloseDelayTimerHandle, this, &UKeypadWidget::CloseKeypad, 0.25f, false);
		}
	}
	else
	{
		bShowingError = true;
		SetSlotColors(ErrorCrimson, ErrorCrimson);
		if (StatusText)
		{
			StatusText->SetText(FText::FromString(TEXT("DENIED")));
			StatusText->SetColorAndOpacity(FSlateColor(ErrorCrimson));
			StatusText->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(ErrorFlashTimerHandle);
			World->GetTimerManager().SetTimer(ErrorFlashTimerHandle, this, &UKeypadWidget::ResetErrorFlash, 0.65f, false);
		}
	}
}

void UKeypadWidget::ResetErrorFlash()
{
	using namespace KeypadOSDPalette;

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ErrorFlashTimerHandle);
	}
	if (bInputLockedForUnlock)
	{
		return;
	}
	bShowingError = false;
	CurrentInput.Empty();
	SetSlotColors(PhosphorWhite, PhosphorWhite);
	if (StatusText)
	{
		StatusText->SetText(FText::GetEmpty());
		StatusText->SetVisibility(ESlateVisibility::Hidden);
	}
	RefreshDisplay();
}

void UKeypadWidget::CloseKeypad()
{
	SetGameplayHUDPromptHidden(false);
	RestoreGameplayInput();
	RemoveFromParent();
}

void UKeypadWidget::RestoreGameplayInput()
{
	if (APlayerController* PC = GetOwningPlayer())
	{
		PC->bShowMouseCursor = false;
		FInputModeGameOnly Mode;
		PC->SetInputMode(Mode);
	}
}

void UKeypadWidget::TriggerStaticInterference(float DurationSeconds)
{
	if (DurationSeconds <= 0.0f)
	{
		return;
	}

	StaticTimeRemaining = DurationSeconds;
	if (StaticOverlayBorder)
	{
		StaticOverlayBorder->SetVisibility(ESlateVisibility::HitTestInvisible);
	}

	PlayUISound(StaticGlitchSound, 0.65f);
	OnStaticInterferenceStarted(DurationSeconds);

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StaticTickTimerHandle);
		World->GetTimerManager().SetTimer(StaticTickTimerHandle, this, &UKeypadWidget::UpdateStaticGlitchFrame, 0.06f, true);
	}
}

void UKeypadWidget::UpdateStaticGlitchFrame()
{
	StaticTimeRemaining -= 0.06f;
	if (StaticTimeRemaining <= 0.0f)
	{
		EndStaticInterference();
		return;
	}

	if (StaticOverlayBorder)
	{
		const float Shade = FMath::FRandRange(0.55f, 0.95f);
		const float Alpha = FMath::FRandRange(0.28f, 0.68f);
		StaticOverlayBorder->SetBrushColor(FLinearColor(Shade, Shade * 0.97f, Shade, Alpha));
	}
}

void UKeypadWidget::EndStaticInterference()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StaticTickTimerHandle);
	}
	if (StaticOverlayBorder)
	{
		StaticOverlayBorder->SetBrushColor(FLinearColor(0.85f, 0.85f, 0.88f, 0.0f));
		StaticOverlayBorder->SetVisibility(ESlateVisibility::Collapsed);
	}
	StaticTimeRemaining = 0.0f;
}

void UKeypadWidget::RefreshDisplay()
{
	FString Display;
	Display.Reserve(ExpectedCodeLength * 2);
	for (int32 i = 0; i < ExpectedCodeLength; ++i)
	{
		const bool bFilled = (i < CurrentInput.Len());
		const FString CharStr = bFilled ? FString::Chr(CurrentInput[i]) : TEXT("_");
		if (DigitSlotTexts.IsValidIndex(i) && DigitSlotTexts[i])
		{
			DigitSlotTexts[i]->SetText(FText::FromString(CharStr));
		}
		if (i > 0)
		{
			Display.AppendChar(TEXT(' '));
		}
		Display.Append(CharStr);
	}
	if (CodeDisplayText)
	{
		CodeDisplayText->SetText(FText::FromString(Display));
	}
}

FReply UKeypadWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (Key == EKeys::Escape)
	{
		CloseKeypad();
		return FReply::Handled();
	}
	if (Key == EKeys::BackSpace)
	{
		Backspace();
		return FReply::Handled();
	}
	if (Key == EKeys::Delete || Key == EKeys::C)
	{
		ClearInput();
		return FReply::Handled();
	}
	if (Key == EKeys::Enter)
	{
		SubmitCode();
		return FReply::Handled();
	}

	const FString KeyName = Key.GetFName().ToString();
	if (KeyName == TEXT("Zero") || KeyName == TEXT("NumPadZero")) { AppendDigit(TEXT("0")); return FReply::Handled(); }
	if (KeyName == TEXT("One") || KeyName == TEXT("NumPadOne")) { AppendDigit(TEXT("1")); return FReply::Handled(); }
	if (KeyName == TEXT("Two") || KeyName == TEXT("NumPadTwo")) { AppendDigit(TEXT("2")); return FReply::Handled(); }
	if (KeyName == TEXT("Three") || KeyName == TEXT("NumPadThree")) { AppendDigit(TEXT("3")); return FReply::Handled(); }
	if (KeyName == TEXT("Four") || KeyName == TEXT("NumPadFour")) { AppendDigit(TEXT("4")); return FReply::Handled(); }
	if (KeyName == TEXT("Five") || KeyName == TEXT("NumPadFive")) { AppendDigit(TEXT("5")); return FReply::Handled(); }
	if (KeyName == TEXT("Six") || KeyName == TEXT("NumPadSix")) { AppendDigit(TEXT("6")); return FReply::Handled(); }
	if (KeyName == TEXT("Seven") || KeyName == TEXT("NumPadSeven")) { AppendDigit(TEXT("7")); return FReply::Handled(); }
	if (KeyName == TEXT("Eight") || KeyName == TEXT("NumPadEight")) { AppendDigit(TEXT("8")); return FReply::Handled(); }
	if (KeyName == TEXT("Nine") || KeyName == TEXT("NumPadNine")) { AppendDigit(TEXT("9")); return FReply::Handled(); }

	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

FReply UKeypadWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		CloseKeypad();
		return FReply::Handled();
	}
	return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

void UKeypadWidget::OnBtn0() { AppendDigit(TEXT("0")); }
void UKeypadWidget::OnBtn1() { AppendDigit(TEXT("1")); }
void UKeypadWidget::OnBtn2() { AppendDigit(TEXT("2")); }
void UKeypadWidget::OnBtn3() { AppendDigit(TEXT("3")); }
void UKeypadWidget::OnBtn4() { AppendDigit(TEXT("4")); }
void UKeypadWidget::OnBtn5() { AppendDigit(TEXT("5")); }
void UKeypadWidget::OnBtn6() { AppendDigit(TEXT("6")); }
void UKeypadWidget::OnBtn7() { AppendDigit(TEXT("7")); }
void UKeypadWidget::OnBtn8() { AppendDigit(TEXT("8")); }
void UKeypadWidget::OnBtn9() { AppendDigit(TEXT("9")); }
void UKeypadWidget::OnBtnClear() { ClearInput(); }
void UKeypadWidget::OnBtnSubmit() { SubmitCode(); }

void UKeypadWidget::OnHoverBtn0() { HoveredKeyIndex = 0; RefreshButtonHighlights(); }
void UKeypadWidget::OnHoverBtn1() { HoveredKeyIndex = 1; RefreshButtonHighlights(); }
void UKeypadWidget::OnHoverBtn2() { HoveredKeyIndex = 2; RefreshButtonHighlights(); }
void UKeypadWidget::OnHoverBtn3() { HoveredKeyIndex = 3; RefreshButtonHighlights(); }
void UKeypadWidget::OnHoverBtn4() { HoveredKeyIndex = 4; RefreshButtonHighlights(); }
void UKeypadWidget::OnHoverBtn5() { HoveredKeyIndex = 5; RefreshButtonHighlights(); }
void UKeypadWidget::OnHoverBtn6() { HoveredKeyIndex = 6; RefreshButtonHighlights(); }
void UKeypadWidget::OnHoverBtn7() { HoveredKeyIndex = 7; RefreshButtonHighlights(); }
void UKeypadWidget::OnHoverBtn8() { HoveredKeyIndex = 8; RefreshButtonHighlights(); }
void UKeypadWidget::OnHoverBtn9() { HoveredKeyIndex = 9; RefreshButtonHighlights(); }
void UKeypadWidget::OnHoverBtnClear() { HoveredKeyIndex = 10; RefreshButtonHighlights(); }
void UKeypadWidget::OnHoverBtnSubmit() { HoveredKeyIndex = 11; RefreshButtonHighlights(); }
void UKeypadWidget::OnUnhoverAny() { HoveredKeyIndex = INDEX_NONE; RefreshButtonHighlights(); }
