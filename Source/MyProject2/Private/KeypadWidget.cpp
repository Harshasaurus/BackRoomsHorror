#include "KeypadWidget.h"
#include "LockedCage.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/UniformGridPanel.h"
#include "Components/UniformGridSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Styling/SlateColor.h"
#include "TimerManager.h"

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

	if (APlayerController* PC = GetOwningPlayer())
	{
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(TakeWidget());
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(Mode);
		PC->bShowMouseCursor = true;
	}

	RefreshDisplay();
}

void UKeypadWidget::NativeDestruct()
{
	if (UWorld* World = GetWorld())
	{
		FTimerManager& TM = World->GetTimerManager();
		TM.ClearTimer(CloseDelayTimerHandle);
		TM.ClearTimer(ErrorFlashTimerHandle);
		TM.ClearTimer(StaticTickTimerHandle);
		ActiveKeypadsByWorld.Remove(World);
	}

	RestoreGameplayInput();
	Super::NativeDestruct();
}

void UKeypadWidget::BuildDefaultLayout()
{
	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("KeypadRoot"));
	WidgetTree->RootWidget = Root;

	// Subtle dim backdrop
	UBorder* Backdrop = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Backdrop"));
	Backdrop->SetBrushColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.55f));
	if (UCanvasPanelSlot* BgSlot = Root->AddChildToCanvas(Backdrop))
	{
		BgSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		BgSlot->SetOffsets(FMargin(0.0f));
	}

	// Main keypad panel
	UBorder* Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("KeypadPanel"));
	Panel->SetBrushColor(FLinearColor(0.07f, 0.07f, 0.08f, 0.96f));
	Panel->SetPadding(FMargin(24.0f));
	if (UCanvasPanelSlot* PanelSlot = Root->AddChildToCanvas(Panel))
	{
		PanelSlot->SetAnchors(FAnchors(0.5f, 0.5f));
		PanelSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		PanelSlot->SetSize(FVector2D(340.0f, 460.0f));
	}

	UVerticalBox* VBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("KeypadVBox"));
	Panel->SetContent(VBox);

	// Title
	TitleText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("TitleText"));
	TitleText->SetText(FText::FromString(TEXT("CAGE KEYPAD")));
	TitleText->SetColorAndOpacity(FSlateColor(FLinearColor(0.95f, 0.88f, 0.55f, 1.0f)));
	TitleText->SetJustification(ETextJustify::Center);
	if (UVerticalBoxSlot* TitleSlot = VBox->AddChildToVerticalBox(TitleText))
	{
		TitleSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 12.0f));
		TitleSlot->SetHorizontalAlignment(HAlign_Center);
	}

	// Readout box
	UBorder* ReadoutBg = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ReadoutBg"));
	ReadoutBg->SetBrushColor(FLinearColor(0.02f, 0.03f, 0.02f, 1.0f));
	ReadoutBg->SetPadding(FMargin(12.0f));
	if (UVerticalBoxSlot* ReadoutSlot = VBox->AddChildToVerticalBox(ReadoutBg))
	{
		ReadoutSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 8.0f));
	}

	CodeDisplayText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("CodeDisplayText"));
	CodeDisplayText->SetText(FText::FromString(TEXT("_ _ _ _")));
	CodeDisplayText->SetColorAndOpacity(FSlateColor(FLinearColor(0.85f, 0.96f, 0.72f, 1.0f)));
	CodeDisplayText->SetJustification(ETextJustify::Center);
	ReadoutBg->SetContent(CodeDisplayText);

	// Status line
	StatusText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("StatusText"));
	StatusText->SetText(FText::FromString(TEXT("ESC / Right-Click to close")));
	StatusText->SetColorAndOpacity(FSlateColor(FLinearColor(0.70f, 0.70f, 0.72f, 0.9f)));
	StatusText->SetJustification(ETextJustify::Center);
	if (UVerticalBoxSlot* StatusSlot = VBox->AddChildToVerticalBox(StatusText))
	{
		StatusSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 12.0f));
		StatusSlot->SetHorizontalAlignment(HAlign_Center);
	}

	// 3x4 keypad grid
	UUniformGridPanel* Grid = WidgetTree->ConstructWidget<UUniformGridPanel>(UUniformGridPanel::StaticClass(), TEXT("DigitGrid"));
	Grid->SetSlotPadding(FMargin(4.0f));
	if (UVerticalBoxSlot* GridSlot = VBox->AddChildToVerticalBox(Grid))
	{
		GridSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}

	auto MakeButton = [this](const FName& Name, const FString& Label, const FLinearColor& Color) -> UButton*
	{
		UButton* Btn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
		Btn->SetBackgroundColor(Color);
		UTextBlock* Txt = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), *FString::Printf(TEXT("%s_Label"), *Name.ToString()));
		Txt->SetText(FText::FromString(Label));
		Txt->SetJustification(ETextJustify::Center);
		Txt->SetColorAndOpacity(FSlateColor(FLinearColor::White));
		Btn->SetContent(Txt);
		return Btn;
	};

	const FLinearColor DigitColor(0.22f, 0.23f, 0.26f, 1.0f);
	const FLinearColor ActionColor(0.32f, 0.25f, 0.16f, 1.0f);
	const FLinearColor SubmitColor(0.16f, 0.42f, 0.22f, 1.0f);

	UButton* B1 = MakeButton(TEXT("Btn1"), TEXT("1"), DigitColor); B1->OnClicked.AddDynamic(this, &UKeypadWidget::OnBtn1);
	UButton* B2 = MakeButton(TEXT("Btn2"), TEXT("2"), DigitColor); B2->OnClicked.AddDynamic(this, &UKeypadWidget::OnBtn2);
	UButton* B3 = MakeButton(TEXT("Btn3"), TEXT("3"), DigitColor); B3->OnClicked.AddDynamic(this, &UKeypadWidget::OnBtn3);
	UButton* B4 = MakeButton(TEXT("Btn4"), TEXT("4"), DigitColor); B4->OnClicked.AddDynamic(this, &UKeypadWidget::OnBtn4);
	UButton* B5 = MakeButton(TEXT("Btn5"), TEXT("5"), DigitColor); B5->OnClicked.AddDynamic(this, &UKeypadWidget::OnBtn5);
	UButton* B6 = MakeButton(TEXT("Btn6"), TEXT("6"), DigitColor); B6->OnClicked.AddDynamic(this, &UKeypadWidget::OnBtn6);
	UButton* B7 = MakeButton(TEXT("Btn7"), TEXT("7"), DigitColor); B7->OnClicked.AddDynamic(this, &UKeypadWidget::OnBtn7);
	UButton* B8 = MakeButton(TEXT("Btn8"), TEXT("8"), DigitColor); B8->OnClicked.AddDynamic(this, &UKeypadWidget::OnBtn8);
	UButton* B9 = MakeButton(TEXT("Btn9"), TEXT("9"), DigitColor); B9->OnClicked.AddDynamic(this, &UKeypadWidget::OnBtn9);
	UButton* BClr = MakeButton(TEXT("BtnClear"), TEXT("CLR"), ActionColor); BClr->OnClicked.AddDynamic(this, &UKeypadWidget::OnBtnClear);
	UButton* B0 = MakeButton(TEXT("Btn0"), TEXT("0"), DigitColor); B0->OnClicked.AddDynamic(this, &UKeypadWidget::OnBtn0);
	UButton* BBsp = MakeButton(TEXT("BtnBsp"), TEXT("<--"), ActionColor); BBsp->OnClicked.AddDynamic(this, &UKeypadWidget::OnBtnBackspace);

	Grid->AddChildToUniformGrid(B1, 0, 0); Grid->AddChildToUniformGrid(B2, 0, 1); Grid->AddChildToUniformGrid(B3, 0, 2);
	Grid->AddChildToUniformGrid(B4, 1, 0); Grid->AddChildToUniformGrid(B5, 1, 1); Grid->AddChildToUniformGrid(B6, 1, 2);
	Grid->AddChildToUniformGrid(B7, 2, 0); Grid->AddChildToUniformGrid(B8, 2, 1); Grid->AddChildToUniformGrid(B9, 2, 2);
	Grid->AddChildToUniformGrid(BClr, 3, 0); Grid->AddChildToUniformGrid(B0, 3, 1); Grid->AddChildToUniformGrid(BBsp, 3, 2);

	// Bottom row: Close / Submit
	UHorizontalBox* BottomRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("BottomRow"));
	if (UVerticalBoxSlot* BottomSlot = VBox->AddChildToVerticalBox(BottomRow))
	{
		BottomSlot->SetPadding(FMargin(0.0f, 12.0f, 0.0f, 0.0f));
	}

	UButton* BClose = MakeButton(TEXT("BtnClose"), TEXT("EXIT"), FLinearColor(0.42f, 0.16f, 0.16f, 1.0f));
	BClose->OnClicked.AddDynamic(this, &UKeypadWidget::OnBtnClose);
	if (UHorizontalBoxSlot* CS = BottomRow->AddChildToHorizontalBox(BClose))
	{
		CS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		CS->SetPadding(FMargin(0.0f, 0.0f, 6.0f, 0.0f));
	}

	UButton* BSub = MakeButton(TEXT("BtnSubmit"), TEXT("ENTER"), SubmitColor);
	BSub->OnClicked.AddDynamic(this, &UKeypadWidget::OnBtnSubmit);
	if (UHorizontalBoxSlot* SS = BottomRow->AddChildToHorizontalBox(BSub))
	{
		SS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		SS->SetPadding(FMargin(6.0f, 0.0f, 0.0f, 0.0f));
	}

	// Full-screen static glitch overlay (hidden until Horror Event Director fires)
	StaticOverlayBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("StaticOverlayBorder"));
	StaticOverlayBorder->SetBrushColor(FLinearColor(0.85f, 0.85f, 0.88f, 0.0f));
	StaticOverlayBorder->SetVisibility(ESlateVisibility::Collapsed);
	if (UCanvasPanelSlot* StSlot = Root->AddChildToCanvas(StaticOverlayBorder))
	{
		StSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		StSlot->SetOffsets(FMargin(0.0f));
	}
}

void UKeypadWidget::InitializeForCage(ALockedCage* InTargetCage)
{
	TargetCage = InTargetCage;
	CurrentInput.Empty();
	bInputLockedForUnlock = false;

	if (InTargetCage)
	{
		ExpectedCodeLength = FMath::Clamp(InTargetCage->GetCodeLength(), 3, 8);
		if (TitleText)
		{
			TitleText->SetText(InTargetCage->GetCageDisplayLabel());
			TitleText->SetColorAndOpacity(FSlateColor(InTargetCage->GetIndicatorColor()));
		}
		if (InTargetCage->StaticGlitchSound && !StaticGlitchSound)
		{
			StaticGlitchSound = InTargetCage->StaticGlitchSound;
		}
	}

	RefreshDisplay();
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

	CurrentInput.AppendChar(Ch);
	if (KeypressSound)
	{
		UGameplayStatics::PlaySound2D(this, KeypressSound, 0.5f);
	}
	RefreshDisplay();
}

void UKeypadWidget::Backspace()
{
	if (bInputLockedForUnlock || CurrentInput.IsEmpty())
	{
		return;
	}
	CurrentInput.LeftChopInline(1);
	RefreshDisplay();
}

void UKeypadWidget::ClearInput()
{
	if (bInputLockedForUnlock)
	{
		return;
	}
	CurrentInput.Empty();
	RefreshDisplay();
}

void UKeypadWidget::SubmitCode()
{
	if (bInputLockedForUnlock || !TargetCage.IsValid())
	{
		return;
	}

	const bool bCorrect = TargetCage->TrySubmitCode(CurrentInput);
	OnCodeFeedback(bCorrect);

	if (bCorrect)
	{
		bInputLockedForUnlock = true;
		if (CodeDisplayText)
		{
			CodeDisplayText->SetColorAndOpacity(FSlateColor(FLinearColor(0.28f, 0.98f, 0.45f, 1.0f)));
		}
		if (StatusText)
		{
			StatusText->SetText(FText::FromString(TEXT("ACCESS GRANTED — OPENING...")));
			StatusText->SetColorAndOpacity(FSlateColor(FLinearColor(0.28f, 0.98f, 0.45f, 1.0f)));
		}
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().SetTimer(CloseDelayTimerHandle, this, &UKeypadWidget::CloseKeypad, 0.25f, false);
		}
	}
	else
	{
		CurrentInput.Empty();
		RefreshDisplay();
		if (CodeDisplayText)
		{
			CodeDisplayText->SetColorAndOpacity(FSlateColor(FLinearColor(1.0f, 0.22f, 0.20f, 1.0f)));
		}
		if (StatusText)
		{
			StatusText->SetText(FText::FromString(TEXT("INCORRECT CODE")));
			StatusText->SetColorAndOpacity(FSlateColor(FLinearColor(1.0f, 0.28f, 0.25f, 1.0f)));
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
	if (CodeDisplayText && !bInputLockedForUnlock)
	{
		CodeDisplayText->SetColorAndOpacity(FSlateColor(FLinearColor(0.85f, 0.96f, 0.72f, 1.0f)));
	}
	if (StatusText && !bInputLockedForUnlock)
	{
		StatusText->SetText(FText::FromString(TEXT("ESC / Right-Click to close")));
		StatusText->SetColorAndOpacity(FSlateColor(FLinearColor(0.70f, 0.70f, 0.72f, 0.9f)));
	}
}

void UKeypadWidget::CloseKeypad()
{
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
		// Keep HitTestInvisible so player can still type through psychological static.
		StaticOverlayBorder->SetVisibility(ESlateVisibility::HitTestInvisible);
	}

	if (StaticGlitchSound)
	{
		UGameplayStatics::PlaySound2D(this, StaticGlitchSound, 0.65f);
	}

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
	if (!CodeDisplayText)
	{
		return;
	}

	FString Display;
	Display.Reserve(ExpectedCodeLength * 2);
	for (int32 i = 0; i < ExpectedCodeLength; ++i)
	{
		if (i > 0)
		{
			Display.AppendChar(TEXT(' '));
		}
		if (i < CurrentInput.Len())
		{
			Display.AppendChar(CurrentInput[i]);
		}
		else
		{
			Display.AppendChar(TEXT('_'));
		}
	}
	CodeDisplayText->SetText(FText::FromString(Display));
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
void UKeypadWidget::OnBtnBackspace() { Backspace(); }
void UKeypadWidget::OnBtnSubmit() { SubmitCode(); }
void UKeypadWidget::OnBtnClose() { CloseKeypad(); }
