#include "BackroomsInteractionHUDWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateBrush.h"
#include "Styling/SlateColor.h"
#include "Styling/SlateTypes.h"
#include "TimerManager.h"

namespace BackroomsHUDPalette
{
	const FLinearColor PhosphorWhite(0.90f, 0.89f, 0.83f, 0.92f);
	const FLinearColor MutedText(0.70f, 0.69f, 0.63f, 0.72f);
	const FLinearColor AmberAccent(0.83f, 0.66f, 0.26f, 0.95f);
	const FLinearColor DriedCrimson(0.65f, 0.20f, 0.20f, 0.95f);
	const FLinearColor IcyBlue(0.42f, 0.65f, 0.80f, 0.95f);
	const FLinearColor PhosphorGreen(0.45f, 0.78f, 0.50f, 0.95f);
	const FLinearColor SmokedCard(0.04f, 0.04f, 0.03f, 0.58f);
	const FLinearColor PromptCard(0.04f, 0.04f, 0.03f, 0.55f);
	const FLinearColor BracketColor(0.90f, 0.89f, 0.83f, 0.22f);
	const FLinearColor SlotEmptyFill(0.04f, 0.04f, 0.03f, 0.52f);
	const FLinearColor SlotEmptyOutline(0.90f, 0.89f, 0.83f, 0.36f);
	const FLinearColor HealthEmptyOutline(0.65f, 0.20f, 0.20f, 0.40f);
	const FLinearColor HairlineMuted(0.90f, 0.89f, 0.83f, 0.28f);
	const FLinearColor DropShadow(0.0f, 0.0f, 0.0f, 0.75f);

	FSlateFontInfo MakeMonoFont(int32 Size, int32 LetterSpacing = 100)
	{
		FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Mono", Size);
		if (!Font.HasValidFont())
		{
			Font = FCoreStyle::GetDefaultFontStyle("Regular", Size);
		}
		Font.LetterSpacing = LetterSpacing;
		return Font;
	}

	void StyleText(UTextBlock* Text, int32 Size, const FLinearColor& Color, int32 LetterSpacing = 100)
	{
		if (!Text)
		{
			return;
		}
		Text->SetFont(MakeMonoFont(Size, LetterSpacing));
		Text->SetColorAndOpacity(FSlateColor(Color));
		Text->SetShadowOffset(FVector2D(1.0f, 1.0f));
		Text->SetShadowColorAndOpacity(DropShadow);
	}

	FSlateBrush MakeCircleBrush(float Diameter, const FLinearColor& Color)
	{
		FSlateBrush Brush;
		Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
		Brush.ImageSize = FVector2D(Diameter, Diameter);
		Brush.TintColor = FSlateColor(Color);
		Brush.OutlineSettings.CornerRadii = FVector4(Diameter * 0.5f, Diameter * 0.5f, Diameter * 0.5f, Diameter * 0.5f);
		Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		Brush.OutlineSettings.Width = 0.0f;
		return Brush;
	}
}

TSharedRef<SWidget> UBackroomsInteractionHUDWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
	return Super::RebuildWidget();
}

void UBackroomsInteractionHUDWidget::NativeDestruct()
{
	if (UWorld* World = GetWorld())
	{
		FTimerManager& TM = World->GetTimerManager();
		TM.ClearTimer(ToastTimerHandle);
		TM.ClearTimer(DamageFlashTimerHandle);
	}
	Super::NativeDestruct();
}

void UBackroomsInteractionHUDWidget::BuildDefaultLayout()
{
	using namespace BackroomsHUDPalette;

	FrameSlotOuters.Empty();
	FrameSlotFills.Empty();
	HealthSegOuters.Empty();
	HealthSegFills.Empty();
	LifePipOuters.Empty();
	LifePipFills.Empty();

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("HUDRoot"));
	WidgetTree->RootWidget = Root;

	// Group normal gameplay HUD elements so NO SIGNAL blackout hides them cleanly without covering GPU post-process shaders.
	UCanvasPanel* GameplayRoot = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("GameplayHUDGroup"));
	GameplayHUDGroup = GameplayRoot;
	GameplayRoot->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	if (UCanvasPanelSlot* GSlot = Root->AddChildToCanvas(GameplayRoot))
	{
		GSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		GSlot->SetOffsets(FMargin(0.0f));
	}

	// 0. Full-screen red damage flash BEHIND viewfinder & text readouts (non-hit-testable)
	DamageFlashBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("DamageFlashBorder"));
	DamageFlashBorder->SetBrushColor(FLinearColor(0.65f, 0.06f, 0.06f, 0.0f));
	DamageFlashBorder->SetVisibility(ESlateVisibility::Collapsed);
	if (UCanvasPanelSlot* FlashSlot = GameplayRoot->AddChildToCanvas(DamageFlashBorder))
	{
		FlashSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		FlashSlot->SetOffsets(FMargin(0.0f));
	}

	// 1. Viewfinder 4-corner L-brackets (2px thick, 56px arms, 24px inset)
	auto AddCornerStrip = [&](const TCHAR* Name, const FAnchors& Anchor, const FVector2D& Align, const FVector2D& Pos, const FVector2D& Size)
	{
		UBorder* Strip = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), Name);
		Strip->SetBrushColor(BracketColor);
		Strip->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (UCanvasPanelSlot* Slot = GameplayRoot->AddChildToCanvas(Strip))
		{
			Slot->SetAnchors(Anchor);
			Slot->SetAlignment(Align);
			Slot->SetPosition(Pos);
			Slot->SetSize(Size);
		}
	};

	constexpr float Arm = 56.0f;
	constexpr float Thick = 2.0f;
	constexpr float Inset = 24.0f;
	// Top-Left
	AddCornerStrip(TEXT("BracketTL_H"), FAnchors(0.0f, 0.0f), FVector2D(0.0f, 0.0f), FVector2D(Inset, Inset), FVector2D(Arm, Thick));
	AddCornerStrip(TEXT("BracketTL_V"), FAnchors(0.0f, 0.0f), FVector2D(0.0f, 0.0f), FVector2D(Inset, Inset), FVector2D(Thick, Arm));
	// Top-Right
	AddCornerStrip(TEXT("BracketTR_H"), FAnchors(1.0f, 0.0f), FVector2D(1.0f, 0.0f), FVector2D(-Inset, Inset), FVector2D(Arm, Thick));
	AddCornerStrip(TEXT("BracketTR_V"), FAnchors(1.0f, 0.0f), FVector2D(1.0f, 0.0f), FVector2D(-Inset, Inset), FVector2D(Thick, Arm));
	// Bottom-Left
	AddCornerStrip(TEXT("BracketBL_H"), FAnchors(0.0f, 1.0f), FVector2D(0.0f, 1.0f), FVector2D(Inset, -Inset), FVector2D(Arm, Thick));
	AddCornerStrip(TEXT("BracketBL_V"), FAnchors(0.0f, 1.0f), FVector2D(0.0f, 1.0f), FVector2D(Inset, -Inset), FVector2D(Thick, Arm));
	// Bottom-Right
	AddCornerStrip(TEXT("BracketBR_H"), FAnchors(1.0f, 1.0f), FVector2D(1.0f, 1.0f), FVector2D(-Inset, -Inset), FVector2D(Arm, Thick));
	AddCornerStrip(TEXT("BracketBR_V"), FAnchors(1.0f, 1.0f), FVector2D(1.0f, 1.0f), FVector2D(-Inset, -Inset), FVector2D(Thick, Arm));

	// 2. Top-Left: REC indicator + 2x2 Photo Frame Objective
	UVerticalBox* TopLeftBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("TopLeftBox"));
	TopLeftBox->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (UCanvasPanelSlot* TLSlot = GameplayRoot->AddChildToCanvas(TopLeftBox))
	{
		TLSlot->SetAnchors(FAnchors(0.0f, 0.0f));
		TLSlot->SetPosition(FVector2D(40.0f, 36.0f));
		TLSlot->SetAutoSize(true);
	}

	// Row 1: REC dot + REC
	UHorizontalBox* RecRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("RecRow"));
	TopLeftBox->AddChildToVerticalBox(RecRow);

	USizeBox* RecDotSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("RecDotSize"));
	RecDotSize->SetWidthOverride(8.0f);
	RecDotSize->SetHeightOverride(8.0f);
	RecDotBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("RecDotBorder"));
	RecDotBorder->SetBrush(MakeCircleBrush(8.0f, DriedCrimson));
	RecDotBorder->SetBrushColor(FLinearColor::White);
	RecDotSize->AddChild(RecDotBorder);
	if (UHorizontalBoxSlot* RD = RecRow->AddChildToHorizontalBox(RecDotSize))
	{
		RD->SetVerticalAlignment(VAlign_Center);
		RD->SetPadding(FMargin(0.0f, 0.0f, 7.0f, 0.0f));
	}

	UTextBlock* RecLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("RecLabel"));
	RecLabel->SetText(FText::FromString(TEXT("REC")));
	StyleText(RecLabel, 10, PhosphorWhite, 120);
	if (UHorizontalBoxSlot* RL = RecRow->AddChildToHorizontalBox(RecLabel))
	{
		RL->SetVerticalAlignment(VAlign_Center);
	}

	// Row 2: 2x2 mini photo-frame slot grid + FRAME X / 4
	UHorizontalBox* FrameRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("FrameRow"));
	if (UVerticalBoxSlot* FRSlot = TopLeftBox->AddChildToVerticalBox(FrameRow))
	{
		FRSlot->SetPadding(FMargin(0.0f, 8.0f, 0.0f, 0.0f));
	}

	UVerticalBox* MiniGrid = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("PhotoSlotGrid"));
	if (UHorizontalBoxSlot* GridSlot = FrameRow->AddChildToHorizontalBox(MiniGrid))
	{
		GridSlot->SetVerticalAlignment(VAlign_Center);
		GridSlot->SetPadding(FMargin(0.0f, 0.0f, 10.0f, 0.0f));
	}

	auto AddFrameSlotCell = [&](UHorizontalBox* Row, int32 Idx, bool bRightPad)
	{
		USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), *FString::Printf(TEXT("FrameSlotSize%d"), Idx));
		Box->SetWidthOverride(10.0f);
		Box->SetHeightOverride(10.0f);

		UBorder* Outer = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), *FString::Printf(TEXT("FrameSlotOuter%d"), Idx));
		Outer->SetBrushColor(SlotEmptyOutline);
		Outer->SetPadding(FMargin(1.0f));

		UBorder* Inner = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), *FString::Printf(TEXT("FrameSlotFill%d"), Idx));
		Inner->SetBrushColor(SlotEmptyFill);
		Outer->SetContent(Inner);
		Box->AddChild(Outer);

		if (UHorizontalBoxSlot* CellSlot = Row->AddChildToHorizontalBox(Box))
		{
			CellSlot->SetPadding(FMargin(0.0f, 0.0f, bRightPad ? 2.0f : 0.0f, 0.0f));
		}
		FrameSlotOuters.Add(Outer);
		FrameSlotFills.Add(Inner);
	};

	UHorizontalBox* GridRow0 = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("GridRow0"));
	UHorizontalBox* GridRow1 = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("GridRow1"));
	MiniGrid->AddChildToVerticalBox(GridRow0);
	if (UVerticalBoxSlot* GR1Slot = MiniGrid->AddChildToVerticalBox(GridRow1))
	{
		GR1Slot->SetPadding(FMargin(0.0f, 2.0f, 0.0f, 0.0f));
	}
	AddFrameSlotCell(GridRow0, 0, true);
	AddFrameSlotCell(GridRow0, 1, false);
	AddFrameSlotCell(GridRow1, 2, true);
	AddFrameSlotCell(GridRow1, 3, false);

	ObjectiveText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ObjectiveText"));
	ObjectiveText->SetText(FText::FromString(TEXT("FRAME  0 / 4")));
	StyleText(ObjectiveText, 11, PhosphorWhite, 100);
	if (UHorizontalBoxSlot* ObjSlot = FrameRow->AddChildToHorizontalBox(ObjectiveText))
	{
		ObjSlot->SetVerticalAlignment(VAlign_Center);
	}

	// 3. Top-Right: Minimalist Anomaly Countdown with 1px hairline underline
	UVerticalBox* EventBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("EventCountdownPanel"));
	EventCountdownPanel = EventBox;
	EventBox->SetVisibility(ESlateVisibility::Collapsed);
	if (UCanvasPanelSlot* EventSlot = GameplayRoot->AddChildToCanvas(EventBox))
	{
		EventSlot->SetAnchors(FAnchors(1.0f, 0.0f));
		EventSlot->SetAlignment(FVector2D(1.0f, 0.0f));
		EventSlot->SetPosition(FVector2D(-40.0f, 36.0f));
		EventSlot->SetAutoSize(true);
	}

	UHorizontalBox* EventRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("EventRow"));
	if (UVerticalBoxSlot* ERSlot = EventBox->AddChildToVerticalBox(EventRow))
	{
		ERSlot->SetHorizontalAlignment(HAlign_Right);
	}

	USizeBox* AnomDotSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("AnomalyDotSize"));
	AnomDotSize->SetWidthOverride(7.0f);
	AnomDotSize->SetHeightOverride(7.0f);
	AnomalyDotBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("AnomalyDotBorder"));
	AnomalyDotBorder->SetBrush(MakeCircleBrush(7.0f, DriedCrimson));
	AnomalyDotBorder->SetBrushColor(FLinearColor::White);
	AnomalyDotBorder->SetVisibility(ESlateVisibility::Collapsed);
	AnomDotSize->AddChild(AnomalyDotBorder);
	if (UHorizontalBoxSlot* ADSlot = EventRow->AddChildToHorizontalBox(AnomDotSize))
	{
		ADSlot->SetVerticalAlignment(VAlign_Center);
		ADSlot->SetPadding(FMargin(0.0f, 0.0f, 6.0f, 0.0f));
	}

	EventCountdownText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("EventCountdownText"));
	EventCountdownText->SetText(FText::FromString(TEXT("ANOMALY  --:--")));
	StyleText(EventCountdownText, 11, PhosphorWhite, 100);
	EventCountdownText->SetJustification(ETextJustify::Right);
	if (UHorizontalBoxSlot* ECTSlot = EventRow->AddChildToHorizontalBox(EventCountdownText))
	{
		ECTSlot->SetVerticalAlignment(VAlign_Center);
	}

	USizeBox* UnderlineSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("EventUnderlineSize"));
	UnderlineSize->SetHeightOverride(1.0f);
	EventCountdownUnderline = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("EventCountdownUnderline"));
	EventCountdownUnderline->SetBrushColor(HairlineMuted);
	UnderlineSize->AddChild(EventCountdownUnderline);
	if (UVerticalBoxSlot* ULSlot = EventBox->AddChildToVerticalBox(UnderlineSize))
	{
		ULSlot->SetPadding(FMargin(0.0f, 4.0f, 0.0f, 0.0f));
		ULSlot->SetHorizontalAlignment(HAlign_Fill);
	}

	// 4. Bottom-Left: Auto-hiding Debuff Tag + HP 3-Segment Bar + STM Bar
	UVerticalBox* VitalsBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("VitalsBox"));
	VitalsBox->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (UCanvasPanelSlot* VSlot = GameplayRoot->AddChildToCanvas(VitalsBox))
	{
		VSlot->SetAnchors(FAnchors(0.0f, 1.0f));
		VSlot->SetAlignment(FVector2D(0.0f, 1.0f));
		VSlot->SetPosition(FVector2D(40.0f, -38.0f));
		VSlot->SetAutoSize(true);
	}

	// Auto-hiding debuff chip directly above HP
	DebuffCard = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("DebuffCard"));
	DebuffCard->SetBrushColor(SmokedCard);
	DebuffCard->SetPadding(FMargin(8.0f, 3.0f));
	DebuffCard->SetVisibility(ESlateVisibility::Collapsed);
	DebuffText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("DebuffText"));
	DebuffText->SetText(FText::GetEmpty());
	StyleText(DebuffText, 9, DriedCrimson, 90);
	DebuffCard->SetContent(DebuffText);
	if (UVerticalBoxSlot* DebSlot = VitalsBox->AddChildToVerticalBox(DebuffCard))
	{
		DebSlot->SetHorizontalAlignment(HAlign_Left);
		DebSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 8.0f));
	}

	// LIVES row: label + 3 compact pip squares + X / 3 (stacked directly over STM)
	UHorizontalBox* LivesRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("LivesRow"));
	VitalsBox->AddChildToVerticalBox(LivesRow);

	USizeBox* LivesLblBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("LivesLblBox"));
	LivesLblBox->SetWidthOverride(42.0f);
	UTextBlock* LivesLbl = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("LivesLabel"));
	LivesLbl->SetText(FText::FromString(TEXT("LIVES")));
	StyleText(LivesLbl, 9, MutedText, 80);
	LivesLblBox->AddChild(LivesLbl);
	if (UHorizontalBoxSlot* LLSlot = LivesRow->AddChildToHorizontalBox(LivesLblBox))
	{
		LLSlot->SetVerticalAlignment(VAlign_Center);
	}

	for (int32 i = 0; i < 3; ++i)
	{
		USizeBox* PipBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), *FString::Printf(TEXT("LifePipBox%d"), i));
		PipBox->SetWidthOverride(8.0f);
		PipBox->SetHeightOverride(8.0f);

		UBorder* PipOuter = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), *FString::Printf(TEXT("LifePipOuter%d"), i));
		PipOuter->SetBrushColor(PhosphorWhite);
		PipOuter->SetPadding(FMargin(1.0f));

		UBorder* PipFill = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), *FString::Printf(TEXT("LifePipFill%d"), i));
		PipFill->SetBrushColor(PhosphorWhite);
		PipOuter->SetContent(PipFill);
		PipBox->AddChild(PipOuter);

		if (UHorizontalBoxSlot* PSlot = LivesRow->AddChildToHorizontalBox(PipBox))
		{
			PSlot->SetVerticalAlignment(VAlign_Center);
			PSlot->SetPadding(FMargin(0.0f, 0.0f, (i < 2) ? 4.0f : 0.0f, 0.0f));
		}
		LifePipOuters.Add(PipOuter);
		LifePipFills.Add(PipFill);
	}

	LivesText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("LivesText"));
	LivesText->SetText(FText::FromString(TEXT("3 / 3")));
	StyleText(LivesText, 9, PhosphorWhite, 80);
	if (UHorizontalBoxSlot* LTSlot = LivesRow->AddChildToHorizontalBox(LivesText))
	{
		LTSlot->SetVerticalAlignment(VAlign_Center);
		LTSlot->SetPadding(FMargin(8.0f, 0.0f, 0.0f, 0.0f));
	}

	// HP row kept built for Blueprint/method compatibility, collapsed by default for instant 1-hit kill HUD.
	UHorizontalBox* HpRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("HpRow"));
	HpRow->SetVisibility(ESlateVisibility::Collapsed);
	VitalsBox->AddChildToVerticalBox(HpRow);

	USizeBox* HpLblBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("HpLblBox"));
	HpLblBox->SetWidthOverride(42.0f);
	UTextBlock* HpLbl = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("HpLabel"));
	HpLbl->SetText(FText::FromString(TEXT("HP")));
	StyleText(HpLbl, 9, MutedText, 100);
	HpLblBox->AddChild(HpLbl);
	if (UHorizontalBoxSlot* HLSlot = HpRow->AddChildToHorizontalBox(HpLblBox))
	{
		HLSlot->SetVerticalAlignment(VAlign_Center);
	}

	for (int32 i = 0; i < 3; ++i)
	{
		USizeBox* SegBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), *FString::Printf(TEXT("HpSegBox%d"), i));
		SegBox->SetWidthOverride(56.0f);
		SegBox->SetHeightOverride(7.0f);

		UBorder* SegOuter = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), *FString::Printf(TEXT("HpSegOuter%d"), i));
		SegOuter->SetBrushColor(DriedCrimson);
		SegOuter->SetPadding(FMargin(1.0f));

		UBorder* SegFill = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), *FString::Printf(TEXT("HpSegFill%d"), i));
		SegFill->SetBrushColor(DriedCrimson);
		SegOuter->SetContent(SegFill);
		SegBox->AddChild(SegOuter);

		if (UHorizontalBoxSlot* SSlot = HpRow->AddChildToHorizontalBox(SegBox))
		{
			SSlot->SetVerticalAlignment(VAlign_Center);
			SSlot->SetPadding(FMargin(0.0f, 0.0f, (i < 2) ? 4.0f : 0.0f, 0.0f));
		}
		HealthSegOuters.Add(SegOuter);
		HealthSegFills.Add(SegFill);
	}

	// STM row: label + razor-thin flat 176x5 px UProgressBar
	UHorizontalBox* StmRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("StmRow"));
	if (UVerticalBoxSlot* StmRowSlot = VitalsBox->AddChildToVerticalBox(StmRow))
	{
		StmRowSlot->SetPadding(FMargin(0.0f, 7.0f, 0.0f, 0.0f));
	}

	USizeBox* StmLblBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("StmLblBox"));
	StmLblBox->SetWidthOverride(42.0f);
	UTextBlock* StmLbl = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("StmLabel"));
	StmLbl->SetText(FText::FromString(TEXT("STM")));
	StyleText(StmLbl, 9, MutedText, 100);
	StmLblBox->AddChild(StmLbl);
	if (UHorizontalBoxSlot* SLSlot = StmRow->AddChildToHorizontalBox(StmLblBox))
	{
		SLSlot->SetVerticalAlignment(VAlign_Center);
	}

	USizeBox* StmBarBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("StmBarBox"));
	StmBarBox->SetWidthOverride(176.0f);
	StmBarBox->SetHeightOverride(5.0f);
	StaminaBar = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), TEXT("StaminaBar"));
	FProgressBarStyle BarStyle = StaminaBar->GetWidgetStyle();
	FSlateBrush BgBrush;
	BgBrush.DrawAs = ESlateBrushDrawType::Box;
	BgBrush.SetResourceObject(nullptr);
	BgBrush.ImageSize = FVector2D(16.0f, 16.0f);
	BgBrush.TintColor = FSlateColor(SlotEmptyFill);
	FSlateBrush FillBrush;
	FillBrush.DrawAs = ESlateBrushDrawType::Box;
	FillBrush.SetResourceObject(nullptr);
	FillBrush.ImageSize = FVector2D(16.0f, 16.0f);
	FillBrush.TintColor = FSlateColor(FLinearColor::White);
	BarStyle.SetBackgroundImage(BgBrush);
	BarStyle.SetFillImage(FillBrush);
	StaminaBar->SetWidgetStyle(BarStyle);
	StaminaBar->SetPercent(1.0f);
	StaminaBar->SetFillColorAndOpacity(AmberAccent);
	StmBarBox->AddChild(StaminaBar);
	if (UHorizontalBoxSlot* SBSlot = StmRow->AddChildToHorizontalBox(StmBarBox))
	{
		SBSlot->SetVerticalAlignment(VAlign_Center);
	}

	// 5. Bottom-Right: Auto-Hiding Held-Item Card (3px amber left stripe + smoked glass)
	UHorizontalBox* HeldCardBox = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("HeldItemCard"));
	HeldItemCard = HeldCardBox;
	HeldCardBox->SetVisibility(ESlateVisibility::Collapsed);
	if (UCanvasPanelSlot* HeldSlot = GameplayRoot->AddChildToCanvas(HeldCardBox))
	{
		HeldSlot->SetAnchors(FAnchors(1.0f, 1.0f));
		HeldSlot->SetAlignment(FVector2D(1.0f, 1.0f));
		HeldSlot->SetPosition(FVector2D(-40.0f, -38.0f));
		HeldSlot->SetAutoSize(true);
	}

	USizeBox* StripeSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("HeldStripeSize"));
	StripeSize->SetWidthOverride(3.0f);
	UBorder* Stripe = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("HeldAccentStripe"));
	Stripe->SetBrushColor(AmberAccent);
	StripeSize->AddChild(Stripe);
	if (UHorizontalBoxSlot* StSlot = HeldCardBox->AddChildToHorizontalBox(StripeSize))
	{
		StSlot->SetVerticalAlignment(VAlign_Fill);
	}

	UBorder* HeldBg = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("HeldItemBg"));
	HeldBg->SetBrushColor(SmokedCard);
	HeldBg->SetPadding(FMargin(12.0f, 7.0f));
	HeldCardBox->AddChildToHorizontalBox(HeldBg);

	UVerticalBox* HeldTextVBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("HeldTextVBox"));
	HeldBg->SetContent(HeldTextVBox);

	HeldItemText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("HeldItemText"));
	HeldItemText->SetText(FText::GetEmpty());
	StyleText(HeldItemText, 10, PhosphorWhite, 90);
	HeldTextVBox->AddChildToVerticalBox(HeldItemText);

	HeldItemSubText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("HeldItemSubText"));
	HeldItemSubText->SetText(FText::FromString(TEXT("[G] DROP")));
	StyleText(HeldItemSubText, 8, MutedText, 100);
	if (UVerticalBoxSlot* SubSlot = HeldTextVBox->AddChildToVerticalBox(HeldItemSubText))
	{
		SubSlot->SetPadding(FMargin(0.0f, 3.0f, 0.0f, 0.0f));
	}

	// 6. Center: Minimal 4x4 Crosshair (expands to 6x6 when targeting interactable)
	CrosshairDot = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("CrosshairDot"));
	CrosshairDot->SetBrushColor(FLinearColor(0.90f, 0.89f, 0.83f, 0.55f));
	CrosshairDot->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (UCanvasPanelSlot* DotSlot = GameplayRoot->AddChildToCanvas(CrosshairDot))
	{
		DotSlot->SetAnchors(FAnchors(0.5f, 0.5f));
		DotSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		DotSlot->SetSize(FVector2D(4.0f, 4.0f));
	}

	// Sleek smoked interaction prompt strip below crosshair
	InteractionPromptCard = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("InteractionPromptCard"));
	InteractionPromptCard->SetBrushColor(PromptCard);
	InteractionPromptCard->SetPadding(FMargin(10.0f, 5.0f));
	InteractionPromptCard->SetVisibility(ESlateVisibility::Collapsed);
	InteractionPromptText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("InteractionPromptText"));
	InteractionPromptText->SetText(FText::GetEmpty());
	StyleText(InteractionPromptText, 10, PhosphorWhite, 90);
	InteractionPromptText->SetJustification(ETextJustify::Center);
	InteractionPromptCard->SetContent(InteractionPromptText);
	if (UCanvasPanelSlot* PromptSlot = GameplayRoot->AddChildToCanvas(InteractionPromptCard))
	{
		PromptSlot->SetAnchors(FAnchors(0.5f, 0.5f));
		PromptSlot->SetAlignment(FVector2D(0.5f, 0.0f));
		PromptSlot->SetPosition(FVector2D(0.0f, 32.0f));
		PromptSlot->SetAutoSize(true);
	}

	// Auto-clearing toast card centered above bottom third
	ToastCard = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ToastCard"));
	ToastCard->SetBrushColor(SmokedCard);
	ToastCard->SetPadding(FMargin(12.0f, 6.0f));
	ToastCard->SetVisibility(ESlateVisibility::Collapsed);
	ToastText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ToastText"));
	ToastText->SetText(FText::GetEmpty());
	StyleText(ToastText, 10, AmberAccent, 80);
	ToastText->SetJustification(ETextJustify::Center);
	ToastCard->SetContent(ToastText);
	if (UCanvasPanelSlot* ToastSlot = GameplayRoot->AddChildToCanvas(ToastCard))
	{
		ToastSlot->SetAnchors(FAnchors(0.5f, 0.72f));
		ToastSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		ToastSlot->SetAutoSize(true);
	}

	// 7. Signal Cut / Dead Tape Blackout Overlay (ZOrder 105, below GameOverOverlay at 120)
	// Note: UMG scanlines/edge-strips/tear-bars removed in favor of real GPU Post-Process Materials.
	auto MakeFlatBox = [&](const TCHAR* Name, const FLinearColor& Color, int32 ZOrder, ESlateVisibility Vis) -> UBorder*
	{
		UBorder* Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), Name);
		FSlateBrush BoxBrush;
		BoxBrush.DrawAs = ESlateBrushDrawType::Box;
		BoxBrush.SetResourceObject(nullptr);
		BoxBrush.ImageSize = FVector2D(16.0f, 16.0f);
		BoxBrush.TintColor = FSlateColor(FLinearColor::White);
		Panel->SetBrush(BoxBrush);
		Panel->SetBrushColor(Color);
		Panel->SetVisibility(Vis);
		if (UCanvasPanelSlot* PanelSlot = Root->AddChildToCanvas(Panel))
		{
			PanelSlot->SetAutoSize(false);
			PanelSlot->SetOffsets(FMargin(0.0f));
			PanelSlot->SetZOrder(ZOrder);
		}
		return Panel;
	};

	SignalBlackoutOverlay = MakeFlatBox(
		TEXT("SignalBlackoutOverlay"),
		FLinearColor(0.0f, 0.0f, 0.0f, 0.0f),
		105,
		ESlateVisibility::Collapsed);
	SignalBlackoutOverlay->SetHorizontalAlignment(HAlign_Center);
	SignalBlackoutOverlay->SetVerticalAlignment(VAlign_Center);
	if (UCanvasPanelSlot* BoSlot = Cast<UCanvasPanelSlot>(SignalBlackoutOverlay->Slot))
	{
		BoSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		BoSlot->SetOffsets(FMargin(0.0f));
	}

	SignalBlackoutText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("SignalBlackoutText"));
	SignalBlackoutText->SetText(FText::GetEmpty());
	StyleText(SignalBlackoutText, 18, PhosphorWhite, 220);
	SignalBlackoutText->SetJustification(ETextJustify::Center);
	SignalBlackoutText->SetVisibility(ESlateVisibility::HitTestInvisible);
	SignalBlackoutOverlay->SetContent(SignalBlackoutText);

	// 8. C++ Found-Footage Game Over Overlay (ZOrder 120 — ultra-light transparent backing so live VHS/CRT dead-tape stays visible behind it)
	GameOverOverlay = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("GameOverOverlay"));
	FSlateBrush GoBgBrush;
	GoBgBrush.DrawAs = ESlateBrushDrawType::Box;
	GoBgBrush.SetResourceObject(nullptr);
	GoBgBrush.TintColor = FSlateColor(FLinearColor(0.01f, 0.01f, 0.01f, 0.12f));
	GameOverOverlay->SetBrush(GoBgBrush);
	GameOverOverlay->SetBrushColor(FLinearColor::White);
	GameOverOverlay->SetVisibility(ESlateVisibility::Collapsed);
	if (UCanvasPanelSlot* GoSlot = Root->AddChildToCanvas(GameOverOverlay))
	{
		GoSlot->SetAutoSize(false);
		GoSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		GoSlot->SetOffsets(FMargin(0.0f));
		GoSlot->SetZOrder(120);
	}

	UVerticalBox* GoCenter = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("GameOverCenter"));
	GameOverOverlay->SetContent(GoCenter);
	GameOverOverlay->SetHorizontalAlignment(HAlign_Center);
	GameOverOverlay->SetVerticalAlignment(VAlign_Center);

	UHorizontalBox* GoHeaderRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("GameOverHeaderRow"));
	if (UVerticalBoxSlot* GHS = GoCenter->AddChildToVerticalBox(GoHeaderRow))
	{
		GHS->SetHorizontalAlignment(HAlign_Center);
		GHS->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 10.0f));
	}

	USizeBox* GoDotSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("GameOverDotSize"));
	GoDotSize->SetWidthOverride(14.0f);
	GoDotSize->SetHeightOverride(14.0f);
	UBorder* GoDot = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("GameOverDot"));
	GoDot->SetBrush(MakeCircleBrush(14.0f, DriedCrimson));
	GoDot->SetBrushColor(FLinearColor::White);
	GoDotSize->AddChild(GoDot);
	if (UHorizontalBoxSlot* GDS = GoHeaderRow->AddChildToHorizontalBox(GoDotSize))
	{
		GDS->SetVerticalAlignment(VAlign_Center);
		GDS->SetPadding(FMargin(0.0f, 0.0f, 14.0f, 0.0f));
	}

	UTextBlock* GoTitle = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("GameOverTitle"));
	GoTitle->SetText(FText::FromString(TEXT("SIGNAL LOST")));
	StyleText(GoTitle, 38, DriedCrimson, 160);
	GoTitle->SetJustification(ETextJustify::Center);
	if (UHorizontalBoxSlot* GTS = GoHeaderRow->AddChildToHorizontalBox(GoTitle))
	{
		GTS->SetVerticalAlignment(VAlign_Center);
	}

	UTextBlock* GoSub = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("GameOverSubtitle"));
	GoSub->SetText(FText::FromString(TEXT("ALL LIVES EXHAUSTED")));
	StyleText(GoSub, 12, MutedText, 140);
	GoSub->SetJustification(ETextJustify::Center);
	if (UVerticalBoxSlot* GSS = GoCenter->AddChildToVerticalBox(GoSub))
	{
		GSS->SetHorizontalAlignment(HAlign_Center);
		GSS->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 18.0f));
	}

	USizeBox* GoLineSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("GameOverDividerSize"));
	GoLineSize->SetWidthOverride(340.0f);
	GoLineSize->SetHeightOverride(1.0f);
	UBorder* GoLine = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("GameOverDivider"));
	GoLine->SetBrushColor(DriedCrimson);
	GoLineSize->AddChild(GoLine);
	if (UVerticalBoxSlot* GLS = GoCenter->AddChildToVerticalBox(GoLineSize))
	{
		GLS->SetHorizontalAlignment(HAlign_Center);
		GLS->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 28.0f));
	}

	auto MakeGoButton = [&](const TCHAR* Name, const TCHAR* Label, const FLinearColor& BgColor, const FLinearColor& TextColor) -> UButton*
	{
		USizeBox* BtnSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), *FString::Printf(TEXT("%sSize"), Name));
		BtnSize->SetWidthOverride(220.0f);
		BtnSize->SetHeightOverride(42.0f);
		UButton* Btn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
		Btn->SetBackgroundColor(BgColor);
		UTextBlock* Txt = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), *FString::Printf(TEXT("%sLabel"), Name));
		Txt->SetText(FText::FromString(Label));
		StyleText(Txt, 11, TextColor, 140);
		Txt->SetJustification(ETextJustify::Center);
		Btn->SetContent(Txt);
		BtnSize->AddChild(Btn);
		if (UVerticalBoxSlot* BSlot = GoCenter->AddChildToVerticalBox(BtnSize))
		{
			BSlot->SetHorizontalAlignment(HAlign_Center);
			BSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 12.0f));
		}
		return Btn;
	};

	RestartButton = MakeGoButton(TEXT("RestartButton"), TEXT("RESTART"), FLinearColor(0.28f, 0.09f, 0.09f, 0.95f), PhosphorWhite);
	RestartButton->OnClicked.AddDynamic(this, &UBackroomsInteractionHUDWidget::OnRestartClicked);

	QuitButton = MakeGoButton(TEXT("QuitButton"), TEXT("QUIT"), FLinearColor(0.08f, 0.08f, 0.07f, 0.92f), MutedText);
	QuitButton->OnClicked.AddDynamic(this, &UBackroomsInteractionHUDWidget::OnQuitClicked);
}

void UBackroomsInteractionHUDWidget::SetInteractionPrompt(const FText& Prompt)
{
	using namespace BackroomsHUDPalette;

	const bool bHasPrompt = !Prompt.IsEmpty();
	if (CrosshairDot)
	{
		CrosshairDot->SetBrushColor(FLinearColor(0.90f, 0.89f, 0.83f, bHasPrompt ? 0.95f : 0.55f));
		if (UCanvasPanelSlot* DotSlot = Cast<UCanvasPanelSlot>(CrosshairDot->Slot))
		{
			DotSlot->SetSize(bHasPrompt ? FVector2D(6.0f, 6.0f) : FVector2D(4.0f, 4.0f));
		}
	}

	if (!InteractionPromptText)
	{
		return;
	}

	if (!bHasPrompt)
	{
		InteractionPromptText->SetText(FText::GetEmpty());
		InteractionPromptText->SetVisibility(ESlateVisibility::Collapsed);
		if (InteractionPromptCard)
		{
			InteractionPromptCard->SetVisibility(ESlateVisibility::Collapsed);
		}
		return;
	}

	FString Upper = Prompt.ToString().ToUpper();
	// Add clean double-space after [E] keycap when present.
	Upper.ReplaceInline(TEXT("[E] "), TEXT("[E]  "));
	InteractionPromptText->SetText(FText::FromString(Upper));
	InteractionPromptText->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (InteractionPromptCard)
	{
		InteractionPromptCard->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
}

void UBackroomsInteractionHUDWidget::SetHeldPiece(EPhotoPieceID PieceID)
{
	const bool bEmpty = (PieceID == EPhotoPieceID::None);
	if (HeldItemCard)
	{
		HeldItemCard->SetVisibility(bEmpty ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}

	if (!HeldItemText)
	{
		return;
	}

	if (bEmpty)
	{
		HeldItemText->SetText(FText::GetEmpty());
		HeldItemText->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	const int32 PieceNum = static_cast<int32>(PieceID);
	HeldItemText->SetText(FText::FromString(FString::Printf(TEXT("HOLDING  PHOTO PIECE %d"), PieceNum)));
	HeldItemText->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UBackroomsInteractionHUDWidget::ShowToastMessage(const FText& Message, float DurationSeconds)
{
	const bool bEmpty = Message.IsEmpty();
	if (ToastText)
	{
		ToastText->SetText(bEmpty ? FText::GetEmpty() : FText::FromString(Message.ToString().ToUpper()));
		ToastText->SetVisibility(bEmpty ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
	if (ToastCard)
	{
		ToastCard->SetVisibility(bEmpty ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ToastTimerHandle);
		if (!bEmpty && DurationSeconds > 0.0f)
		{
			World->GetTimerManager().SetTimer(ToastTimerHandle, this, &UBackroomsInteractionHUDWidget::ClearToast, DurationSeconds, false);
		}
	}
}

void UBackroomsInteractionHUDWidget::ClearToast()
{
	if (ToastText)
	{
		ToastText->SetText(FText::GetEmpty());
		ToastText->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (ToastCard)
	{
		ToastCard->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UBackroomsInteractionHUDWidget::UpdateObjectiveProgress(int32 PlacedCount, int32 TotalCount, bool bGateOpen)
{
	using namespace BackroomsHUDPalette;

	for (int32 i = 0; i < FrameSlotOuters.Num() && i < FrameSlotFills.Num(); ++i)
	{
		UBorder* Outer = FrameSlotOuters[i];
		UBorder* Fill = FrameSlotFills[i];
		if (!Outer || !Fill)
		{
			continue;
		}
		if (bGateOpen)
		{
			Outer->SetBrushColor(PhosphorGreen);
			Fill->SetBrushColor(PhosphorGreen);
		}
		else if (i < PlacedCount)
		{
			Outer->SetBrushColor(AmberAccent);
			Fill->SetBrushColor(AmberAccent);
		}
		else
		{
			Outer->SetBrushColor(SlotEmptyOutline);
			Fill->SetBrushColor(SlotEmptyFill);
		}
	}

	if (!ObjectiveText)
	{
		return;
	}

	if (bGateOpen)
	{
		ObjectiveText->SetText(FText::FromString(TEXT("EXIT GATE OPEN")));
		ObjectiveText->SetColorAndOpacity(FSlateColor(PhosphorGreen));
	}
	else
	{
		ObjectiveText->SetText(FText::FromString(FString::Printf(TEXT("FRAME  %d / %d"), PlacedCount, TotalCount)));
		ObjectiveText->SetColorAndOpacity(FSlateColor(PhosphorWhite));
	}
}

void UBackroomsInteractionHUDWidget::UpdateStamina(float NormalizedStamina, bool bExhausted, bool bStaminaFrozen)
{
	using namespace BackroomsHUDPalette;

	if (!StaminaBar)
	{
		return;
	}

	StaminaBar->SetPercent(FMath::Clamp(NormalizedStamina, 0.0f, 1.0f));
	if (bStaminaFrozen)
	{
		StaminaBar->SetFillColorAndOpacity(IcyBlue);
	}
	else if (bExhausted)
	{
		StaminaBar->SetFillColorAndOpacity(DriedCrimson);
	}
	else
	{
		StaminaBar->SetFillColorAndOpacity(AmberAccent);
	}
}

void UBackroomsInteractionHUDWidget::SetActiveDebuffText(const FText& DebuffLabel)
{
	using namespace BackroomsHUDPalette;

	const bool bEmpty = DebuffLabel.IsEmpty();
	if (DebuffCard)
	{
		DebuffCard->SetVisibility(bEmpty ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
	if (!DebuffText)
	{
		return;
	}

	if (bEmpty)
	{
		DebuffText->SetText(FText::GetEmpty());
		DebuffText->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	const FString Upper = DebuffLabel.ToString().ToUpper();
	const FString Formatted = Upper.StartsWith(TEXT("[!]")) ? Upper : FString::Printf(TEXT("[!] %s"), *Upper);
	DebuffText->SetText(FText::FromString(Formatted));
	DebuffText->SetColorAndOpacity(FSlateColor(Upper.Contains(TEXT("HEAVY AIR")) && !Upper.Contains(TEXT("SLOWED")) ? IcyBlue : DriedCrimson));
	DebuffText->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UBackroomsInteractionHUDWidget::UpdateHealth(float NormalizedHealth)
{
	using namespace BackroomsHUDPalette;

	const float Clamped = FMath::Clamp(NormalizedHealth, 0.0f, 1.0f);
	// Matches exact 3-hit lethal threshold: 100->3, 65->2, 30->1, 0->0.
	const int32 FilledSegments = FMath::Clamp(FMath::CeilToInt(Clamped * 3.0f), 0, 3);

	for (int32 i = 0; i < HealthSegOuters.Num() && i < HealthSegFills.Num(); ++i)
	{
		UBorder* Outer = HealthSegOuters[i];
		UBorder* Fill = HealthSegFills[i];
		if (!Outer || !Fill)
		{
			continue;
		}
		if (i < FilledSegments)
		{
			Outer->SetBrushColor(DriedCrimson);
			Fill->SetBrushColor(DriedCrimson);
		}
		else
		{
			Outer->SetBrushColor(HealthEmptyOutline);
			Fill->SetBrushColor(SlotEmptyFill);
		}
	}

	// Keep legacy optional bindings updated if a custom Blueprint provides them.
	if (HealthBar)
	{
		HealthBar->SetPercent(Clamped);
	}
	if (HealthText)
	{
		HealthText->SetText(FText::FromString(FString::Printf(TEXT("HP: %d%%"), FMath::RoundToInt(Clamped * 100.0f))));
	}
}

void UBackroomsInteractionHUDWidget::UpdateLives(int32 RemainingLives, int32 MaxLives)
{
	using namespace BackroomsHUDPalette;

	const int32 ClampedMax = FMath::Max(1, MaxLives);
	const int32 ClampedRem = FMath::Clamp(RemainingLives, 0, ClampedMax);
	const bool bCritical = (ClampedRem <= 1);
	const FLinearColor AliveColor = bCritical ? DriedCrimson : PhosphorWhite;

	for (int32 i = 0; i < LifePipOuters.Num() && i < LifePipFills.Num(); ++i)
	{
		UBorder* Outer = LifePipOuters[i];
		UBorder* Fill = LifePipFills[i];
		if (!Outer || !Fill)
		{
			continue;
		}
		if (i < ClampedRem)
		{
			Outer->SetBrushColor(AliveColor);
			Fill->SetBrushColor(AliveColor);
		}
		else
		{
			Outer->SetBrushColor(HealthEmptyOutline);
			Fill->SetBrushColor(SlotEmptyFill);
		}
	}

	if (LivesText)
	{
		LivesText->SetText(FText::FromString(FString::Printf(TEXT("%d / %d"), ClampedRem, ClampedMax)));
		LivesText->SetColorAndOpacity(FSlateColor(bCritical ? DriedCrimson : PhosphorWhite));
	}
}

void UBackroomsInteractionHUDWidget::SetRecDotOpacity(float Opacity01)
{
	if (RecDotBorder)
	{
		RecDotBorder->SetRenderOpacity(FMath::Clamp(Opacity01, 0.0f, 1.0f));
	}
}

void UBackroomsInteractionHUDWidget::SetGameplayHUDVisible(bool bVisible)
{
	if (GameplayHUDGroup)
	{
		GameplayHUDGroup->SetVisibility(bVisible ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	}
}

void UBackroomsInteractionHUDWidget::SetSignalBlackout(float Alpha01, const FText& StatusText, float TextOpacity01)
{
	if (!SignalBlackoutOverlay)
	{
		return;
	}

	const float Clamped = FMath::Clamp(Alpha01, 0.0f, 1.0f);
	const bool bShowText = !StatusText.IsEmpty() && TextOpacity01 > 0.02f;
	if (Clamped <= 0.005f && !bShowText)
	{
		HideSignalBlackout();
		return;
	}

	// Keep UMG overlay fully transparent so GPU NoSignal + VHS + OldTV + Glitch post-process shaders stay 100% visible.
	SignalBlackoutOverlay->SetBrushColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.0f));
	SignalBlackoutOverlay->SetVisibility(ESlateVisibility::HitTestInvisible);

	if (SignalBlackoutText)
	{
		SignalBlackoutText->SetText(bShowText ? StatusText : FText::GetEmpty());
		SignalBlackoutText->SetRenderOpacity(FMath::Clamp(TextOpacity01, 0.0f, 1.0f));
		SignalBlackoutText->SetVisibility(bShowText ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}

void UBackroomsInteractionHUDWidget::HideSignalBlackout()
{
	if (SignalBlackoutOverlay)
	{
		SignalBlackoutOverlay->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (SignalBlackoutText)
	{
		SignalBlackoutText->SetText(FText::GetEmpty());
		SignalBlackoutText->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UBackroomsInteractionHUDWidget::ShowGameOverScreen()
{
	SetRecDotOpacity(1.0f);
	SetGameplayHUDVisible(false);
	HideSignalBlackout();
	if (GameOverOverlay)
	{
		GameOverOverlay->SetVisibility(ESlateVisibility::Visible);
	}
	if (RestartButton)
	{
		RestartButton->SetIsEnabled(true);
	}
	if (QuitButton)
	{
		QuitButton->SetIsEnabled(true);
	}
}

void UBackroomsInteractionHUDWidget::HideGameOverScreen()
{
	HideSignalBlackout();
	SetGameplayHUDVisible(true);
	if (GameOverOverlay)
	{
		GameOverOverlay->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UBackroomsInteractionHUDWidget::OnRestartClicked()
{
	UGameplayStatics::SetGamePaused(this, false);
	if (APlayerController* PC = GetOwningPlayer())
	{
		PC->bShowMouseCursor = false;
		FInputModeGameOnly Mode;
		PC->SetInputMode(Mode);
	}
	const FString LevelName = UGameplayStatics::GetCurrentLevelName(this, true);
	if (!LevelName.IsEmpty())
	{
		UGameplayStatics::OpenLevel(this, FName(*LevelName));
	}
}

void UBackroomsInteractionHUDWidget::OnQuitClicked()
{
	UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false);
}

void UBackroomsInteractionHUDWidget::TriggerDamageFlash(float StartAlpha)
{
	if (!DamageFlashBorder)
	{
		return;
	}

	DamageFlashAlpha = FMath::Clamp(StartAlpha, 0.0f, 0.85f);
	DamageFlashBorder->SetBrushColor(FLinearColor(0.65f, 0.06f, 0.06f, DamageFlashAlpha));
	DamageFlashBorder->SetVisibility(ESlateVisibility::HitTestInvisible);

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			DamageFlashTimerHandle, this, &UBackroomsInteractionHUDWidget::StepDamageFlash, 0.03f, true);
	}
}

void UBackroomsInteractionHUDWidget::StepDamageFlash()
{
	DamageFlashAlpha = FMath::FInterpTo(DamageFlashAlpha, 0.0f, 0.03f, 5.5f);
	if (!DamageFlashBorder || DamageFlashAlpha <= 0.01f)
	{
		DamageFlashAlpha = 0.0f;
		if (DamageFlashBorder)
		{
			DamageFlashBorder->SetBrushColor(FLinearColor(0.65f, 0.06f, 0.06f, 0.0f));
			DamageFlashBorder->SetVisibility(ESlateVisibility::Collapsed);
		}
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(DamageFlashTimerHandle);
		}
		return;
	}
	DamageFlashBorder->SetBrushColor(FLinearColor(0.65f, 0.06f, 0.06f, DamageFlashAlpha));
}

void UBackroomsInteractionHUDWidget::UpdateHorrorEventCountdown(float TimeRemainingSeconds, bool bEventActive, const FText& EventDisplayName)
{
	using namespace BackroomsHUDPalette;

	// Subtle analog camcorder REC dot blink driven by the existing 0.20s player timer (zero Tick).
	if (RecDotBorder)
	{
		RecBlinkTickCounter = (RecBlinkTickCounter + 1) % 8;
		const bool bRecLit = RecBlinkTickCounter < 5;
		RecDotBorder->SetRenderOpacity(bRecLit ? 1.0f : 0.22f);
	}

	if (!EventCountdownText)
	{
		return;
	}

	if (bEventActive)
	{
		const FText ActiveLabel = EventDisplayName.IsEmpty()
			? FText::FromString(TEXT("ANOMALY ACTIVE"))
			: FText::FromString(EventDisplayName.ToString().ToUpper());
		EventCountdownText->SetText(ActiveLabel);
		EventCountdownText->SetColorAndOpacity(FSlateColor(DriedCrimson));
		if (AnomalyDotBorder)
		{
			AnomalyDotBorder->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		if (EventCountdownUnderline)
		{
			EventCountdownUnderline->SetBrushColor(DriedCrimson);
		}
		if (EventCountdownPanel)
		{
			EventCountdownPanel->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		return;
	}

	if (AnomalyDotBorder)
	{
		AnomalyDotBorder->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (TimeRemainingSeconds < 0.0f)
	{
		if (EventCountdownPanel)
		{
			EventCountdownPanel->SetVisibility(ESlateVisibility::Collapsed);
		}
		return;
	}

	const int32 TotalSec = FMath::Max(0, FMath::CeilToInt(TimeRemainingSeconds));
	const int32 Mins = TotalSec / 60;
	const int32 Secs = TotalSec % 60;
	EventCountdownText->SetText(FText::FromString(FString::Printf(TEXT("ANOMALY  %02d:%02d"), Mins, Secs)));
	if (EventCountdownPanel)
	{
		EventCountdownPanel->SetVisibility(ESlateVisibility::HitTestInvisible);
	}

	if (TimeRemainingSeconds <= 5.0f)
	{
		bEventPulsePhase = !bEventPulsePhase;
		const FLinearColor WarnColor = bEventPulsePhase ? AmberAccent : DriedCrimson;
		EventCountdownText->SetColorAndOpacity(FSlateColor(WarnColor));
		if (EventCountdownUnderline)
		{
			EventCountdownUnderline->SetBrushColor(WarnColor);
		}
	}
	else
	{
		bEventPulsePhase = false;
		EventCountdownText->SetColorAndOpacity(FSlateColor(PhosphorWhite));
		if (EventCountdownUnderline)
		{
			EventCountdownUnderline->SetBrushColor(HairlineMuted);
		}
	}
}
